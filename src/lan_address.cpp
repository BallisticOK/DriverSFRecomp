#include "lan_address.h"

#include <cstring>
#include <memory>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#endif

namespace driversf {

namespace {

struct Adapter {
  LanAddress address;
  int rank = 0;  // Higher is better.
  unsigned long metric = 0;
};

std::vector<Adapter> Adapters() {
  std::vector<Adapter> out;
#ifdef _WIN32
  ULONG size = 32 * 1024;
  std::unique_ptr<std::uint64_t[]> storage;
  ULONG status = ERROR_BUFFER_OVERFLOW;
  for (int attempt = 0; attempt < 3 && status == ERROR_BUFFER_OVERFLOW; ++attempt) {
    storage = std::make_unique<std::uint64_t[]>(size / 8 + 1);
    status = GetAdaptersAddresses(
        AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
        nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(storage.get()), &size);
  }
  if (status != NO_ERROR) return out;
  for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(storage.get()); a; a = a->Next) {
    if (a->OperStatus != IfOperStatusUp) continue;
    if (a->IfType != IF_TYPE_ETHERNET_CSMACD && a->IfType != IF_TYPE_IEEE80211) continue;
    for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
      if (u->Address.lpSockaddr->sa_family != AF_INET) continue;
      Adapter adapter;
      auto& ip = adapter.address.ipv4;
      std::memcpy(ip.data(), &reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr)->sin_addr, 4);
      const ULONG prefix = u->OnLinkPrefixLength > 32 ? 32 : u->OnLinkPrefixLength;
      const std::uint32_t mask = prefix ? 0xFFFFFFFFu << (32 - prefix) : 0;
      for (int i = 0; i < 4; ++i)
        adapter.address.broadcast[i] = static_cast<std::uint8_t>(ip[i] | ~(mask >> (24 - 8 * i)));
      adapter.address.connected = true;
      const bool home = ip[0] == 10 || (ip[0] == 192 && ip[1] == 168) || (ip[0] == 172 && (ip[1] & 0xF0) == 16);
      // A virtual switch has a home range but no gateway.
      adapter.rank = (a->FirstGatewayAddress ? 2 : 0) + (home ? 1 : 0);
      adapter.metric = a->Ipv4Metric;
      out.push_back(adapter);
    }
  }
#endif
  return out;
}

}  // namespace

LanAddress QueryLanAddress() {
  Adapter best;
  for (const auto& a : Adapters())
    if (!best.address.connected || a.rank > best.rank || (a.rank == best.rank && a.metric < best.metric)) best = a;
  return best.address;
}

std::vector<std::array<std::uint8_t, 4>> QueryBroadcastAddresses() {
  std::vector<std::array<std::uint8_t, 4>> out;
  for (const auto& a : Adapters()) out.push_back(a.address.broadcast);
  return out;
}

}  // namespace driversf
