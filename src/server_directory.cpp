#include "server_directory.h"

#include <algorithm>
#include <bit>

namespace driversf::directory {
namespace {

using namespace std::chrono_literals;
constexpr std::array<std::uint8_t, 5> kMagic{'D', 'S', 'F', 'D', 1};  // The last byte is the version.
constexpr std::size_t kHeader = kMagic.size() + 1 + 8, kListSize = 320;
constexpr auto kExpires = 30s;
constexpr std::int64_t kCookiePeriod = 300;  // Seconds. A cookie works for one to two periods.
constexpr std::uint32_t kMaxPerSecond = 10;
constexpr std::size_t kMaxSenders = 20000;

// SipHash-2-4 of two words.
std::uint64_t Hash(const std::array<std::uint64_t, 2>& key, std::uint64_t a, std::uint64_t b) {
  std::uint64_t v0 = key[0] ^ 0x736f6d6570736575, v1 = key[1] ^ 0x646f72616e646f6d, v2 = key[0] ^ 0x6c7967656e657261,
                v3 = key[1] ^ 0x7465646279746573;
  const auto round = [&] {
    v0 += v1; v1 = std::rotl(v1, 13) ^ v0; v0 = std::rotl(v0, 32);
    v2 += v3; v3 = std::rotl(v3, 16) ^ v2;
    v0 += v3; v3 = std::rotl(v3, 21) ^ v0;
    v2 += v1; v1 = std::rotl(v1, 17) ^ v2; v2 = std::rotl(v2, 32);
  };
  for (const std::uint64_t word : {a, b, std::uint64_t{16} << 56}) {
    v3 ^= word;
    round(); round();
    v0 ^= word;
  }
  v2 ^= 0xFF;
  round(); round(); round(); round();
  return v0 ^ v1 ^ v2 ^ v3;
}

}  // namespace

std::vector<std::uint8_t> Encode(const Message& message) {
  if (message.servers.size() > kMaxReply) return {};
  std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
  out.push_back(static_cast<std::uint8_t>(message.type));
  for (int shift = 56; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(message.cookie >> shift));
  if (message.type == Type::kServers)
    for (const auto& server : message.servers) out.insert(out.end(), server.begin(), server.end());
  if (message.type == Type::kList) out.resize(kListSize);
  return out;
}

std::optional<Message> Decode(std::span<const std::uint8_t> bytes) {
  if (bytes.size() < kHeader || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) return std::nullopt;
  const auto type = bytes[kMagic.size()];
  if (type > static_cast<std::uint8_t>(Type::kServers)) return std::nullopt;
  Message message;
  message.type = static_cast<Type>(type);
  for (std::size_t i = 0; i < 8; ++i) message.cookie = message.cookie << 8 | bytes[kMagic.size() + 1 + i];
  const auto rest = bytes.subspan(kHeader);
  if (message.type == Type::kList) return bytes.size() == kListSize ? std::optional(message) : std::nullopt;
  if (message.type != Type::kServers) return rest.empty() ? std::optional(message) : std::nullopt;
  if (rest.size() % 4 || rest.size() / 4 > kMaxReply) return std::nullopt;
  for (std::size_t i = 0; i < rest.size(); i += 4)
    message.servers.push_back({rest[i], rest[i + 1], rest[i + 2], rest[i + 3]});
  return message;
}

std::uint64_t List::CookieFor(const Endpoint& from, std::uint64_t period) const {
  const auto& a = from.address;
  const std::uint64_t who = std::uint64_t{a[0]} << 40 | std::uint64_t{a[1]} << 32 | std::uint64_t{a[2]} << 24 |
                            std::uint64_t{a[3]} << 16 | from.port;
  return Hash(secret_, who, period);
}

std::optional<Message> List::Handle(std::span<const std::uint8_t> bytes, const Endpoint& from, Clock::time_point now) {
  const auto message = Decode(bytes);
  if (!message || message->type > Type::kClose) return std::nullopt;
  const auto second = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
  if (second != second_) {
    second_ = second;
    recent_.clear();
    std::erase_if(servers_, [&](const auto& s) { return now - s.second > kExpires; });
  }
  if (!recent_.contains(from.address) && recent_.size() >= kMaxSenders) return std::nullopt;
  if (++recent_[from.address] > kMaxPerSecond) return std::nullopt;

  const auto period = static_cast<std::uint64_t>(second / kCookiePeriod);
  const auto cookie = CookieFor(from, period);
  if (message->cookie != cookie && message->cookie != CookieFor(from, period - 1))
    return Message{Type::kCookie, cookie, {}};
  if (message->type == Type::kOpen) {
    if (servers_.contains(from.address) || servers_.size() < kMaxServers) servers_[from.address] = now;
    return std::nullopt;
  }
  if (message->type == Type::kClose) {
    servers_.erase(from.address);
    return std::nullopt;
  }
  Message answer{Type::kServers, 0, {}};
  auto at = servers_.lower_bound(next_);
  for (std::size_t i = 0; i < std::min(servers_.size(), kMaxReply); ++i, ++at) {
    if (at == servers_.end()) at = servers_.begin();
    answer.servers.push_back(at->first);
  }
  if (servers_.size() > kMaxReply) next_ = at == servers_.end() ? Ipv4{} : at->first;
  return answer;
}

}  // namespace driversf::directory
