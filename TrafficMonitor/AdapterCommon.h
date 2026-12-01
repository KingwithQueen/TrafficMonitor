#pragma once
#include "Common.h"
#include "NetworkInterface.h"

struct NetWorkConection
{
    NET_LUID interface_luid{};
    NET_IFINDEX interface_index{};
    string interface_id; // Persistent GUID; names are presentation only.
    string description;
    string description_2;
    wstring alias;
    unsigned __int64 in_bytes{};
    unsigned __int64 out_bytes{};
    wstring ip_address{ L"-.-.-.-" };
    wstring subnet_mask{ L"-.-.-.-" };
    wstring default_gateway{ L"-.-.-.-" };
};

class CAdapterCommon
{
public:
    static void GetAdapterInfo(vector<NetWorkConection>& adapters);
    static void RefreshIpAddress(vector<NetWorkConection>& adapters);
    static void GetConnections(vector<NetWorkConection>& adapters,
        const vector<MIB_IF_ROW2>& rows, bool show_all);
};
