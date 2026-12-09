#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include "../TrafficMonitor/TrafficCounter.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include "../TrafficMonitor/NetworkInterface.h"
#endif

static int checks = 0;
#define CHECK(expression) do { ++checks; if (!(expression)) throw std::runtime_error( \
    std::string("check failed at line ") + std::to_string(__LINE__) + ": " #expression); } while(false)

using namespace traffic_monitor;
void TestCounters()
{
    TrafficCounter counter;
    auto d = counter.Update({{1, 0, 0}}, 0);
    CHECK(d.received == 0 && d.receive_rate == 0);
    d = counter.Update({{1, 1000, 500}}, 1000);
    CHECK(d.received == 1000 && d.sent == 500);
    CHECK(d.receive_rate == 1000 && d.send_rate == 500);
    d = counter.Update({{1, 3000, 1500}}, 3000);
    CHECK(d.receive_rate == 1000 && d.send_rate == 500); // real interval, not configured timer

    counter.Reset();
    const std::uint64_t four_gib = std::uint64_t{1} << 32;
    counter.Update({{1, four_gib - 100, four_gib + 9}}, 100);
    d = counter.Update({{1, four_gib + 100, four_gib + 209}}, 1100);
    CHECK(d.received == 200 && d.sent == 200); // formerly wrapped DWORD
    d = counter.Update({{1, 3 * four_gib + 100, 2 * four_gib + 209}}, 2100);
    CHECK(d.received == 2 * four_gib && d.sent == four_gib);
    CHECK(d.receive_rate == 2 * four_gib);

    counter.Reset();
    counter.Update({{1, 100, 100}}, 100);
    CHECK(counter.Update({{1, 150, 150}}, 100).received == 0); // same millisecond
    CHECK(counter.Update({{1, 160, 160}}, 50).received == 0);  // reject backward timestamp
    d = counter.Update({{1, 300, 500}}, 300);
    CHECK(d.received == 200 && d.sent == 400); // previous zero-time read consumed no bytes
    CHECK(d.receive_rate == 1000 && d.send_rate == 2000);

    counter.Reset();
    counter.Update({{1, 100, 100}, {2, 1000, 1000}}, 1000);
    d = counter.Update({{2, 1200, 1300}, {1, 5, 120}}, 2000); // reorder + RX reset on one interface
    CHECK(d.received == 200 && d.sent == 320);
    d = counter.Update({{1, 15, 5}, {2, 1210, 1310}, {3, 90000000000ULL, 80000000000ULL}}, 3000);
    CHECK(d.received == 20 && d.sent == 10); // new adapter contributes no lifetime total
    d = counter.Update({{2, 1220, 1320}, {3, 90000000010ULL, 80000000020ULL}}, 4000);
    CHECK(d.received == 20 && d.sent == 30); // adapter removal cannot make negative totals
    d = counter.Update({{2, 1230, 1330}, {1, 800, 800}}, 5000); // same count, different identity
    CHECK(d.received == 10 && d.sent == 10);
    d = counter.Update({{2, 1240, 1340}, {2, 1240, 1340}, {1, 810, 810}, {0, 9999, 9999}}, 6000);
    CHECK(d.received == 20 && d.sent == 20); // duplicate identity and invalid ID

    counter.Reset(); // selection change or API failure
    d = counter.Update({{9, 9999999, 9999999}}, 7000);
    CHECK(d.received == 0 && d.sent == 0);
    CHECK(counter.Update({}, 8000).received == 0);
    CHECK(counter.Update({{9, 99999999, 99999999}}, 9000).received == 0);

    const auto maximum = (std::numeric_limits<std::uint64_t>::max)();
    CHECK(BytesPerSecond(1000, 0) == 0);
    CHECK(BytesPerSecond(1, 3) == 333);
    CHECK(BytesPerSecond(maximum, 1000) == maximum);
    CHECK(BytesPerSecond(maximum, 1) == maximum);
    CHECK(BytesPerSecond(maximum, maximum) == 1000);
    CHECK(BytesPerSecond(maximum - 1, maximum) == 999);
    CHECK(SaturatingAdd(maximum - 2, 4) == maximum);
    CHECK(TrafficPercent(1, 0) == 0);
    CHECK(TrafficPercent(100, 100) == 100);
    CHECK(TrafficPercent(maximum, 100) == 100);
    CHECK(TrafficPercent(maximum - 1, maximum) == 99);
    CHECK(TrafficPercent(maximum / 2, maximum) == 49);
    CHECK(TrafficPercent(33, 100) == 33);
    counter.Reset();
    counter.Update({{1, 0, 0}, {2, 0, 0}}, 1000);
    d = counter.Update({{1, maximum, maximum}, {2, maximum, maximum}}, 2000);
    CHECK(d.received == maximum && d.sent == maximum && d.receive_rate == maximum);

    // Deterministic reference coverage without overflowing the reference product.
    std::uint64_t seed = 42;
    for (int i = 0; i < 10000; ++i)
    {
        seed = seed * 6364136223846793005ULL + 1;
        const auto bytes = seed % 1000000000000ULL;
        const auto interval = 1 + (seed >> 40);
        CHECK(BytesPerSecond(bytes, interval) == bytes * 1000 / interval);
    }
}

void TestSamplingRate()
{
    constexpr std::uint64_t minimum_rate_interval = 500; // 1 s monitor timer
    // Both snapshots are 1 s apart, but UI work after the first took 900 ms.
    TrafficCounter old_timing;
    old_timing.Update({{1, 0, 0}}, 1900);
    CHECK(old_timing.Update({{1, 120000, 60000}}, 2000).receive_rate == 1200000);

    TrafficCounter counter;
    counter.Update({{1, 0, 0}}, 1000, minimum_rate_interval);
    auto d = counter.Update({{1, 120000, 60000}}, 2000, minimum_rate_interval);
    CHECK(d.receive_rate == 120000 && d.send_rate == 60000);

    // A delayed callback can be followed by a short callback in which Windows
    // reports a burst. Count the bytes now, but don't use 100 ms as the rate window.
    d = counter.Update({{1, 210000, 110000}}, 2100, minimum_rate_interval);
    CHECK(d.received == 90000 && d.sent == 50000);
    CHECK(d.receive_rate == 120000 && d.send_rate == 60000);
    d = counter.Update({{1, 215000, 115000}}, 2100, minimum_rate_interval);
    CHECK(d.received == 0 && d.receive_rate == 120000);
    d = counter.Update({{1, 240000, 120000}}, 3000, minimum_rate_interval);
    CHECK(d.received == 30000 && d.sent == 10000);
    CHECK(d.receive_rate == 120000 && d.send_rate == 60000);
    d = counter.Update({{1, 250000, 125000}}, 3100, minimum_rate_interval);
    CHECK(d.received == 10000 && d.receive_rate == 120000);

    // A disconnected manually selected NIC has no sample. Reconnecting with
    // the same LUID starts a fresh baseline, without a stale rate or pending bytes.
    d = counter.Update({}, 3200, minimum_rate_interval);
    CHECK(d.received == 0 && d.receive_rate == 0 && d.send_rate == 0);
    d = counter.Update({{1, 5000000, 5000000}}, 3300, minimum_rate_interval);
    CHECK(d.received == 0 && d.receive_rate == 0);
    d = counter.Update({{1, 5001000, 5000500}}, 3800, minimum_rate_interval);
    CHECK(d.received == 1000 && d.sent == 500);
    CHECK(d.receive_rate == 2000 && d.send_rate == 1000);
    d = counter.Update({{1, 5001100, 5000600}}, 3900, minimum_rate_interval);
    CHECK(d.received == 100 && d.receive_rate == 2000);
    counter.Reset(); // API failure, interface selection, or resume
    d = counter.Update({{2, 4000000, 2000000}}, 4000, minimum_rate_interval);
    CHECK(d.received == 0 && d.receive_rate == 0);
    d = counter.Update({{2, 4002000, 2001000}}, 4500, minimum_rate_interval);
    CHECK(d.received == 2000 && d.receive_rate == 4000 && d.send_rate == 2000);
}

#ifdef _WIN32
void TestWindowsInterfaces()
{
    static_assert(sizeof(MIB_IF_ROW2{}.InOctets) == 8, "RX must be a true 64-bit OS counter");
    static_assert(sizeof(MIB_IF_ROW2{}.OutOctets) == 8, "TX must be a true 64-bit OS counter");
    MIB_IF_ROW2 physical{};
    physical.InterfaceLuid.Value = 123;
    physical.InterfaceIndex = 7;
    physical.Type = IF_TYPE_ETHERNET_CSMACD;
    physical.InterfaceAndOperStatusFlags.HardwareInterface = true;
    physical.OperStatus = IfOperStatusUp;
    physical.InOctets = 1ULL << 40;
    wcscpy_s(physical.Description, L"identical description");
    auto filter = physical;
    filter.InterfaceLuid.Value = 124;
    filter.InterfaceAndOperStatusFlags.FilterInterface = true;
    auto loopback = physical;
    loopback.InterfaceLuid.Value = 125;
    loopback.Type = IF_TYPE_SOFTWARE_LOOPBACK;
    auto tunnel = physical;
    tunnel.InterfaceLuid.Value = 126;
    tunnel.Type = IF_TYPE_TUNNEL;
    auto endpoint = physical;
    endpoint.InterfaceLuid.Value = 127;
    endpoint.InterfaceAndOperStatusFlags.EndPointInterface = true;
    CHECK(IsPhysicalInterface(physical));
    CHECK(!IsPhysicalInterface(filter) && !IsTrafficInterface(filter));
    CHECK(!IsPhysicalInterface(loopback) && !IsTrafficInterface(loopback));
    CHECK(!IsPhysicalInterface(tunnel));
    CHECK(!IsTrafficInterface(endpoint));
    std::vector<MIB_IF_ROW2> rows{filter, loopback, physical};
    CHECK(FindInterface(rows, 123)->InOctets == (1ULL << 40));
    CHECK(FindInterface(rows, 124)->InterfaceAndOperStatusFlags.FilterInterface);
    CHECK(FindInterface(rows, 999) == nullptr && FindInterface(rows, 0) == nullptr);
    CHECK(InterfaceIdentities(rows) == InterfaceIdentities({physical, filter, loopback}));
    CHECK(InterfaceIdentities(rows) != InterfaceIdentities({physical, filter, tunnel}));

    // Read-only smoke test of the SAME timed adapter-table helper used by the application.
    const auto before = GetTickCount64();
    ULONGLONG sample_time_ms = 0;
    CHECK(ReadInterfaceTable(rows, &sample_time_ms));
    CHECK(sample_time_ms >= before && sample_time_ms <= GetTickCount64());
    std::size_t found = 0;
    for (const auto& row : rows)
    {
        CHECK(FindInterface(rows, row.InterfaceLuid.Value) != nullptr);
        MIB_IF_ROW2 current{};
        current.InterfaceLuid = row.InterfaceLuid;
        if (GetIfEntry2(&current) == NO_ERROR) // hot unplug is legitimate
        {
            CHECK(current.InterfaceIndex == row.InterfaceIndex);
            ++found;
        }
    }
    std::cout << "Windows table smoke test: " << rows.size() << " rows, " << found << " live identities\n";
}
#endif

int main()
{
    try
    {
        TestCounters();
        TestSamplingRate();
#ifdef _WIN32
        TestWindowsInterfaces();
#endif
        std::cout << "PASS: " << checks << " checks\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
