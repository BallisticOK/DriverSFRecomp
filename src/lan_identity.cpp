#include "lan_identity.h"

#include "lan_guest.h"
#include "lan_protocol.h"
#include "lan_stats.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <random>

namespace driversf {
namespace {

// The console's range for online identities. The last digit is the controller slot.
constexpr std::uint64_t kOnlinePrefix = 0x0009000000000000, kIdMask = 0x0000FFFFFFFFFFF0;

std::optional<std::uint64_t> ParseId(std::string_view text) {
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
  if (error != std::errc{} || end != text.data() + text.size() || !(value & kIdMask)) return std::nullopt;
  return kOnlinePrefix | (value & kIdMask);
}

std::uint64_t LoadId() {
  if (const char* fixed = std::getenv("DRIVERSF_LAN_ID"))
    if (auto id = ParseId(fixed)) return *id;
  const auto file = lan::OnlineDataFolder() / "online_id.txt";
  {
    std::string text;
    std::ifstream in(file);
    if (in >> text)
      if (auto id = ParseId(text)) return *id;
  }
  std::random_device random;
  const auto id = kOnlinePrefix | (((std::uint64_t{random()} << 32) | random()) & kIdMask);
  std::error_code ignored;
  std::filesystem::create_directories(file.parent_path(), ignored);
  std::ofstream(file) << std::format("{:016X}\n", id);
  return id;
}

}  // namespace

std::uint64_t OnlineId(std::uint32_t user) {
  static const auto id = LoadId();
  return id | (user & 3);
}

namespace {
std::string Printable(const std::string& text, std::size_t limit) {
  std::string out;
  for (const char c : text)
    if (c >= ' ' && c <= '~' && out.size() < limit) out += c;
  return out;
}
const std::string& PlayerName() {
  static const std::string name = [] {
    auto chosen = Printable(LanText(LanOption::kPlayerName), 12);
    return chosen.empty() ? std::format("Driver{:04}", (OnlineId(0) >> 4) % 10000) : chosen;
  }();
  return name;
}
}  // namespace

const std::string& ServerName() {
  static const std::string name = [] {
    auto chosen = Printable(LanText(LanOption::kServerName), lan::kMaxName);
    return chosen.empty() ? PlayerName() : chosen;
  }();
  return name;
}

void WritePlayerName(std::uint32_t address, std::uint32_t size, std::uint32_t user) {
  const auto& chosen = PlayerName();
  if (!size) return;
  auto name = user ? std::format("{}({})", chosen, user + 1) : chosen;
  name.resize(std::min<std::size_t>({name.size(), 15, size - 1}));
  WriteGuest(address, {reinterpret_cast<const std::uint8_t*>(name.c_str()), name.size() + 1});
}

}  // namespace driversf
