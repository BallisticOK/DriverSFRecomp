#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace driversf {

// The PC's own address on the local network, in network byte order.
struct LanAddress {
  std::array<std::uint8_t, 4> ipv4{};
  std::array<std::uint8_t, 4> broadcast{};
  bool connected = false;
};

// Reads the active Ethernet or Wi-Fi adapter. Private home ranges win over
// other ranges, because virtual LAN programs often use public ones. `connected` is false when no such adapter has an address.
LanAddress QueryLanAddress();

// The broadcast address of every active Ethernet or Wi-Fi adapter. Virtual LAN
// adapters are included, so players on one can find each other.
std::vector<std::array<std::uint8_t, 4>> QueryBroadcastAddresses();

}  // namespace driversf
