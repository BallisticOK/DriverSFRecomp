#include "lan_stats.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace driversf::lan {
namespace {
constexpr std::size_t kMaxStats = 4096;
constexpr const char* kHeader = "DriverSF online stats 1";
}  // namespace

StatStore::StatStore(std::filesystem::path file) : file_(std::move(file)) {
  std::ifstream in(file_);
  std::string line;
  if (!std::getline(in, line) || line != kHeader) return;
  while (std::getline(in, line)) {
    std::istringstream fields(line);
    StatKey key;
    StatValue value;
    std::string rest;
    if (fields >> key.first >> key.second >> value.type >> value.bits && !(fields >> rest)) Set(key, value);
  }
}

std::optional<StatValue> StatStore::Get(const StatKey& key) const {
  if (auto it = values_.find(key); it != values_.end()) return it->second;
  return std::nullopt;
}

bool StatStore::Set(const StatKey& key, const StatValue& value) {
  if (value.type != 1 && value.type != 2) return false;
  if (values_.size() >= kMaxStats && !values_.contains(key)) return false;
  values_[key] = value;
  return true;
}

bool StatStore::Save() const {
  std::error_code error;
  std::filesystem::create_directories(file_.parent_path(), error);
  auto fresh = file_;
  fresh += ".new";
  {
    std::ofstream out(fresh, std::ios::trunc);
    out << kHeader << '\n';
    for (const auto& [key, value] : values_)
      out << key.first << ' ' << key.second << ' ' << value.type << ' ' << value.bits << '\n';
    out.flush();
    if (!out) return false;
  }
  std::filesystem::rename(fresh, file_, error);
  return !error;
}

std::filesystem::path OnlineDataFolder() {
  if (const char* chosen = std::getenv("DRIVERSF_LAN_DATA"); chosen && *chosen) return chosen;
  if (const char* local = std::getenv("LOCALAPPDATA"); local && *local)
    return std::filesystem::path(local) / "DriverSFRecomp";
  return "online";
}

}  // namespace driversf::lan
