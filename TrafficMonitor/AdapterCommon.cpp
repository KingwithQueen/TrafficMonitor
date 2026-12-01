#include "stdafx.h"
#include "AdapterCommon.h"
#include <objbase.h>
#pragma comment(lib, "Ole32.lib")

void CAdapterCommon::GetAdapterInfo(vector<NetWorkConection>& adapters)
{
    vector<MIB_IF_ROW2> rows;
    adapters.clear();
    if (traffic_monitor::ReadInterfaceTable(rows))
        GetConnections(adapters, rows, false);
}

void CAdapterCommon::GetConnections(vector<NetWorkConection>& adapters,
    const vector<MIB_IF_ROW2>& rows, bool show_all)
{
    adapters.clear();
    for (const auto& row : rows)
    {
        if (!show_all && (!traffic_monitor::IsTrafficInterface(row) || row.Type == IF_TYPE_TUNNEL))
            continue;
        NetWorkConection connection;
        connection.interface_luid = row.InterfaceLuid;
        connection.interface_index = row.InterfaceIndex;
        wchar_t guid[40]{};
        if (StringFromGUID2(row.InterfaceGuid, guid, _countof(guid)) > 0)
            connection.interface_id = CCommon::UnicodeToStr(guid);
        connection.description = connection.description_2 = CCommon::UnicodeToStr(row.Description);
        connection.alias = row.Alias;
        connection.in_bytes = row.InOctets;
        connection.out_bytes = row.OutOctets;
        adapters.push_back(connection);
    }
    RefreshIpAddress(adapters);
}

void CAdapterCommon::RefreshIpAddress(vector<NetWorkConection>& adapters)
{
    // This legacy API is used ONLY for optional IPv4 address metadata, not for
    // enumeration, adapter identity or traffic counters. IPv6-only NICs remain
    // selectable because GetIfTable2 is the source of the connection list.
    ULONG bytes = sizeof(IP_ADAPTER_INFO);
    vector<BYTE> buffer(bytes);
    ULONG status = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt != 4; ++attempt)
    {
        status = GetAdaptersInfo(reinterpret_cast<PIP_ADAPTER_INFO>(buffer.data()), &bytes);
        if (status != ERROR_BUFFER_OVERFLOW)
            break;
        buffer.resize(bytes);
    }
    if (status != NO_ERROR)
        return;
    for (auto current = reinterpret_cast<PIP_ADAPTER_INFO>(buffer.data()); current; current = current->Next)
    {
        NET_LUID luid{};
        if (ConvertInterfaceIndexToLuid(current->Index, &luid) != NO_ERROR)
            continue;
        for (auto& adapter : adapters)
        {
            if (adapter.interface_luid.Value != luid.Value)
                continue;
            adapter.ip_address = CCommon::StrToUnicode(current->IpAddressList.IpAddress.String);
            adapter.subnet_mask = CCommon::StrToUnicode(current->IpAddressList.IpMask.String);
            adapter.default_gateway = CCommon::StrToUnicode(current->GatewayList.IpAddress.String);
        }
    }
}
