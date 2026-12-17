#pragma once
// The player's multiplayer progress (experience, level, unlocks), kept in a
// text file on this PC. The publisher's server used to hold it. Host code only.
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <utility>

namespace driversf::lan {

struct StatValue {
  std::uint32_t type = 1;  // 1 whole number, 2 decimal number.
  std::uint32_t bits = 0;  // The number as the title stores it.
  bool operator==(const StatValue&) const = default;
};
using StatKey = std::pair<std::uint32_t, std::uint32_t>;

class StatStore {
 public:
  explicit StatStore(std::filesystem::path file);
  std::optional<StatValue> Get(const StatKey& key) const;
  bool Set(const StatKey& key, const StatValue& value);  // False for an unknown type or a full store.
  bool Save() const;                                     // Replaces the file only when the new one is complete.
  std::size_t Size() const { return values_.size(); }

 private:
  std::filesystem::path file_;
  std::map<StatKey, StatValue> values_;
};

// Where online identity and progress are kept. DRIVERSF_LAN_DATA replaces it,
// so a test never changes a real player's progress.
std::filesystem::path OnlineDataFolder();

}  // namespace driversf::lan
