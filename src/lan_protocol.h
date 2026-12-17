#pragma once
// Wire format of the LAN session service. Host code only: no title or SDK types.
// All numbers are big-endian. Every packet comes from an untrusted peer.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace driversf::lan {

using SessionId = std::array<std::uint8_t, 8>;
using SessionKey = std::array<std::uint8_t, 16>;
// The console's XNADDR: IPv4, online IPv4, port, MAC address, 20 opaque bytes.
using MachineAddress = std::array<std::uint8_t, 36>;
using Ipv4 = std::array<std::uint8_t, 4>;

inline constexpr std::uint8_t kProtocolVersion = 2;
inline constexpr std::size_t kMaxPacket = 1200;  // Fits one Ethernet frame and most tunnels.
inline constexpr std::size_t kMaxFields = 32;
inline constexpr std::size_t kMaxPropertySize = 64;
inline constexpr std::size_t kMaxQosData = 512;
inline constexpr std::size_t kMaxName = 24;
inline constexpr std::uint32_t kListed = 0x08;  // Session flag: open to matchmaking.

struct Context {
  std::uint32_t id = 0, value = 0;
  bool operator==(const Context&) const = default;
};
struct Property {
  std::uint32_t id = 0;
  std::vector<std::uint8_t> value;  // Big-endian, as the title stores it.
  bool operator==(const Property&) const = default;
};

struct Session {
  SessionId id{};
  SessionKey key{};
  MachineAddress host{};
  std::uint64_t nonce = 0;
  std::uint32_t flags = 0;
  std::uint32_t publicSlots = 0, privateSlots = 0, publicFilled = 0, privateFilled = 0;
  std::vector<Context> contexts;
  std::vector<Property> properties;
  std::vector<std::uint8_t> qosData;
  std::uint8_t playlist = 0;  // Number of the mode list being played, 0 if unknown.
  std::string name;  // Shown in the server list. Printable ASCII only.
  bool operator==(const Session&) const = default;
};

struct Announce { Session session; };
struct Withdraw { SessionId id{}; };
struct Ping { std::uint64_t stamp = 0; };
struct Pong { std::uint64_t stamp = 0; };
struct Hello { SessionId id{}; };  // "I am about to connect to this session of yours."
struct Look {};  // "Which sessions do you host?" Padded, so it is never smaller than the answer.

struct Packet {
  std::uint64_t instance = 0;  // Random for each run. Used to ignore own broadcasts.
  MachineAddress sender{};
  std::variant<Announce, Withdraw, Ping, Pong, Hello, Look> body;
};

// Empty when the session does not fit in one packet.
std::vector<std::uint8_t> Encode(const Packet& packet);
// Nothing when any byte is missing, left over or out of range.
std::optional<Packet> Decode(std::span<const std::uint8_t> bytes);

Ipv4 AddressOf(const MachineAddress& machine);
void SetAddress(MachineAddress& machine, const Ipv4& address);

}  // namespace driversf::lan
