#pragma once
// The internet server list: wire format and the list itself. The list holds nothing
// but the addresses of open servers; everything shown to players comes from the
// servers directly. No title or SDK types, so it also builds on Linux.
#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace driversf::directory {

using Ipv4 = std::array<std::uint8_t, 4>;

inline constexpr std::uint16_t kPort = 3076;
inline constexpr std::size_t kMaxReply = 64;     // Addresses in one answer.
inline constexpr std::size_t kMaxServers = 4096;

enum class Type : std::uint8_t {
  kList,     // Player to list: which servers are open? Padded, so it is larger than the answer.
  kOpen,     // Server to list: I am open. Repeated every few seconds.
  kClose,    // Server to list: I am closed.
  kCookie,   // List to anyone: repeat that with this number.
  kServers,  // List to player.
};

struct Message {
  Type type = Type::kList;
  std::uint64_t cookie = 0;
  std::vector<Ipv4> servers;
};

std::vector<std::uint8_t> Encode(const Message& message);
std::optional<Message> Decode(std::span<const std::uint8_t> bytes);

struct Endpoint {
  Ipv4 address{};
  std::uint16_t port = 0;
};

// The list. The cookie proves that a sender really is at its address, so nobody can
// add somebody else's address or have the answer sent to somebody else.
class List {
 public:
  using Clock = std::chrono::steady_clock;
  explicit List(std::uint64_t secretA, std::uint64_t secretB) : secret_{secretA, secretB} {}
  // Handles one datagram. Returns the answer for the sender, or nothing.
  std::optional<Message> Handle(std::span<const std::uint8_t> bytes, const Endpoint& from, Clock::time_point now);
  std::size_t Size() const { return servers_.size(); }

 private:
  std::uint64_t CookieFor(const Endpoint& from, std::uint64_t period) const;
  std::array<std::uint64_t, 2> secret_;
  std::map<Ipv4, Clock::time_point> servers_;
  std::map<Ipv4, std::uint32_t> recent_;  // Requests per address in this second.
  std::int64_t second_ = 0;
  Ipv4 next_{};  // Where the next answer starts, when they do not all fit.
};

}  // namespace driversf::directory
