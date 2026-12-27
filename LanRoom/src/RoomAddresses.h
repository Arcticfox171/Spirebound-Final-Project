#pragma once

#include "lan/Session.h"

#include <algorithm>
#include <cwctype>
#include <utility>

namespace lan::net {

// Classify the adapter, not its subnet. Wi-Fi and a VPN can both use 100.64/10.
inline std::string networkLabel(std::wstring name, bool gateway, bool wifi, bool ethernet) {
    for (auto& ch : name) ch = std::towlower(ch);
    const auto has = [&](const wchar_t* key) { return name.find(key) != std::wstring::npos; };
    if (has(L"uu lanplay")) return "UU";
    if (has(L"tailscale")) return "Tailscale";
    if (has(L"zerotier")) return "ZeroTier";
    if (has(L"wsl") || has(L"default switch") || has(L"docker") ||
        has(L"virtualbox host-only") || has(L"vmware network adapter") ||
        has(L"vethernet (nat") || has(L"windows sandbox")) return {};
    // External Hyper-V switches can carry the host's actual LAN traffic.
    if (!gateway && (has(L"vethernet (") || has(L"hyper-v virtual ethernet"))) return {};
    if (wifi) return "Wi-Fi";
    if (ethernet && !has(L"hyper-v")) return "Ethernet";
    return "IPv4";
}

inline void addRoomAddress(std::vector<RoomAddress>& result, std::string ip,
                           const std::string& network) {
    if (network.empty() || ip.empty() || ip == "0.0.0.0" || ip.compare(0, 4, "127.") == 0 ||
        ip.compare(0, 8, "169.254.") == 0) return;
    for (const auto& entry : result) if (entry.ip == ip) return;
    result.push_back({std::move(ip), network});
}

}  // namespace lan::net
