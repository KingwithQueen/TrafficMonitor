#pragma once

// Include after the application's Windows/MFC precompiled header.
#include <winsock2.h>
#include <ws2ipdef.h>
#include <Iphlpapi.h>
#include <memory>
#include <set>
#include <vector>
#pragma comment(lib, "Iphlpapi.lib")

namespace traffic_monitor
{
inline bool ReadInterfaceTable(std::vector<MIB_IF_ROW2>& rows)
{
    PMIB_IF_TABLE2 table = nullptr;
    const auto status = GetIfTable2(&table);
    std::unique_ptr<MIB_IF_TABLE2, decltype(&FreeMibTable)> owner(table, &FreeMibTable);
    if (status != NO_ERROR || table == nullptr)
        return false;
    rows.assign(table->Table, table->Table + table->NumEntries);
    return true;
}

inline const MIB_IF_ROW2* FindInterface(const std::vector<MIB_IF_ROW2>& rows, ULONG64 luid)
{
    if (luid != 0)
        for (const auto& row : rows)
            if (row.InterfaceLuid.Value == luid)
                return &row;
    return nullptr;
}

inline bool IsTrafficInterface(const MIB_IF_ROW2& row)
{
    return row.InterfaceLuid.Value != 0 && !row.InterfaceAndOperStatusFlags.FilterInterface &&
        !row.InterfaceAndOperStatusFlags.EndPointInterface && row.Type != IF_TYPE_SOFTWARE_LOOPBACK;
}

inline bool IsPhysicalInterface(const MIB_IF_ROW2& row)
{
    return IsTrafficInterface(row) && row.InterfaceAndOperStatusFlags.HardwareInterface &&
        row.Type != IF_TYPE_TUNNEL;
}

inline std::set<ULONG64> InterfaceIdentities(const std::vector<MIB_IF_ROW2>& rows)
{
    std::set<ULONG64> result;
    for (const auto& row : rows)
        result.insert(row.InterfaceLuid.Value);
    return result;
}
}
