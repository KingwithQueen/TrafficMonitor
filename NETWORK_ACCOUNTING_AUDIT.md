# Network accounting audit and regression guide

Baseline: `930f17533d6098989ebad62f210aa97d75ef174b` in KingwithQueen/TrafficMonitor.

## Confirmed defects and changes

The old network selection did not retain the adapter's actual interface identity. It matched GetAdaptersInfo descriptions against GetIfTable descriptions (including a fuzzy fallback), then retained an array position. A selected physical adapter could therefore resolve to a different interface, and table reordering could change what was measured. Missing matches also had unsafe bounds handling. Descriptions are now display-only: live selection uses NET_LUID and persisted manual selection uses the interface GUID. Identically named adapters are distinguished with their aliases. A missing manually selected adapter is shown as unavailable, rather than silently substituting another NIC.

`MIB_IFROW.dwInOctets/dwOutOctets` are DWORDs even in a 64-bit executable. The network backend and connection details now use the actual ULONG64 `MIB_IF_ROW2.InOctets/OutOctets` values through GetIfTable2/GetIfEntry2. GetAdaptersInfo remains only for optional IPv4 address metadata; it no longer determines network enumeration, identity or byte counts. IPv6-only interfaces remain selectable, but the details page still does not enumerate all IPv6 addresses.

Accounting is per interface, then summed. First observations, adapter replacement, removal, resets and duplicate identities cannot inject lifetime totals. Each direction resets independently. A successful read after an API failure or an observed disconnect of a manually selected NIC establishes a new baseline. Rate and total additions are checked against unsigned 64-bit overflow.

Each GetIfTable2 snapshot is timed at the midpoint of the monotonic GetTickCount64 readings around the OS call, before copying rows or rebuilding menus. Previously, a 900 ms delay processing the first of two snapshots taken 1 s apart could make their timestamps only 100 ms apart and inflate the displayed rate tenfold even on one NIC. If a timer callback runs less than half the configured interval after the last rate publication, bytes still count toward history immediately, but the display holds the last rate and incorporates those bytes in the next rate window. The denominator is the actual elapsed time, not a fixed timer interval. Repeated or backward timestamps leave the previous sample baseline and displayed rate intact.

Automatic selection and aggregate mode prefer connected physical interfaces and exclude loopback, filter and endpoint interfaces; tunnels are not added on top of physical egress. If no physical interface is available, connected ordinary virtual interfaces are the fallback, which is useful inside a VM. **This is an intentional aggregate-mode behavior change.** Generic deduplication across arbitrary VM/bridge/VPN topologies is not possible from interface counters alone. Manual selection of a specific interface remains exact; selecting a virtual interface intentionally measures that interface.

Network sampling, adapter selection, menu changes and history updates now belong to the UI thread. The hardware worker takes a locked snapshot of the published network speeds. Worker request/exit flags are atomic, and shutdown joins the worker while servicing sent messages instead of destroying its owner after an arbitrary timeout. This addresses the audited network/history races; it is not a claim that every existing hardware/plugin concurrency issue has been audited.

The connection-details dialog owns a snapshot of identities and queries current rows by LUID; it no longer borrows a pointer into a table that can be reallocated. Link speeds and byte totals stay 64-bit, and reset counters do not underflow. External-IP requests publish an owned result back to the UI timer, never a dangling CWnd pointer. Duplicate in-flight requests are prevented and IPv4/IPv6 results use distinct storage.

History saving now serializes the authoritative in-memory records, including the previous day after rollover, instead of replacing today's line while copying stale disk rows. It writes a temporary file and checks the write before replacing the original. Read loops terminate on stream failure, daily cache changes invalidate the view, full year/month/day changes are detected, and small changed totals are saved periodically. This preserves the prior file on ordinary write/replacement failures; it is not a guarantee against every filesystem or power-loss failure.

Three popup-menu HMENU values were narrowed to UINT in x64 builds; they now use UINT_PTR. The network graph percentage also uses bounded overflow-safe arithmetic, including its combined upload/download total.

## Fork maintenance

Fork changes belong on `主要` (the maintenance branch). Use `upstream/master` or a separate sync branch to bring in official changes; don't rewrite existing branches that contain older Fork commits.

```powershell
git fetch upstream
git switch 主要
git merge upstream/master
git push origin 主要
```

In a fresh clone, first register the upstream remote with `git remote add upstream https://github.com/zhongyang219/TrafficMonitor.git`.

## Automated validation

Run from the appropriate Visual Studio x64 or x86 Developer Command Prompt:

```bat
tests\run-network-tests.cmd
```

The test executable builds the same production counter and interface helpers with `/W4 /WX`. It covers zero-origin counters, crossing 4 GiB, intervals containing more than 4 GiB, actual elapsed time, duplicate/backward timestamps, independent RX/TX resets, table reorder, NIC addition/removal/replacement, duplicate LUIDs, selection/API-failure reset, saturation and graph arithmetic. It also covers a tenfold timing spike from delayed processing, closely spaced callbacks, and disconnect/reconnect without losing already-counted bytes. It includes 10,000 deterministic arithmetic reference checks and read-only GetIfTable2/GetIfEntry2 checks against the host's real interfaces. The final assertion count depends on the number of interfaces on the test host.

`.github/workflows/network-tests.yml` runs x86/x64 tests and Lite builds, and independently attempts a full x64 application build. Full and Lite use the same corrected accounting code. The full build additionally requires the original LibreHardwareMonitor dependency and C++/CLI/.NET Framework build components. Consult the actual workflow result and artifact, not the existence of the workflow file, for evidence that a particular build succeeded. No release is created automatically by this validation workflow.

## Reproducing the reported proxy symptom

Keep the same physical interface selected, use the same units and average over a stable interval. Compare system proxy off, v2rayN system proxy on, and (separately) TUN mode; those are different paths. Compare against the corresponding physical interface's Windows byte-counter deltas, not only the proxy application's payload counter. Exercise switching between two identically named adapters, unplug/replug, sleep/resume, and opening/closing connection details during interface changes. Check midnight and month/year transitions using a disposable profile, without modifying a production history file.

The source audit confirms defects capable of wrong-interface selection and bad accounting. Automated tests do **not** establish that the original v2rayN symptom has been reproduced on the reporter's exact NIC/driver configuration. A physical-interface counter also measures protocol overhead and other processes; it need not equal an individual application's payload speed. A remaining large discrepancy should be investigated using the selected GUID/LUID and OS counters, not corrected with an arbitrary division factor.

Modern GetIfTable2/GetIfEntry2 APIs require Windows Vista or later; the project's normal Windows 7+ target is supported. The historical COMPILE_FOR_WINXP variant is not supported by this backend. No XP build is claimed.

## API references

- Microsoft MIB_IF_ROW2: https://learn.microsoft.com/windows/win32/api/netioapi/ns-netioapi-mib_if_row2
- Microsoft GetIfTable2: https://learn.microsoft.com/windows/win32/api/netioapi/nf-netioapi-getiftable2
- Microsoft GetIfEntry2: https://learn.microsoft.com/windows/win32/api/netioapi/nf-netioapi-getifentry2
- Microsoft FreeMibTable: https://learn.microsoft.com/windows/win32/api/netioapi/nf-netioapi-freemibtable
