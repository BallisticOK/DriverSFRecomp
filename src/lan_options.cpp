#include "lan_options.h"

#include <rex/logging/logger.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>
#include <rex/types.h>

#include <cstdlib>
#include <string_view>

namespace driversf {
namespace {

using namespace rex;

class CommunitySettings : public SettingOwner {
 public:
  CommunitySettings() : SettingOwner("community") {}

  REX_SETTING(bool, enabled, false, "Play the online mode with other players of this project", kRequiresRestart);
  REX_SETTING(std::string, player_name, "", "Name shown to other players", kRequiresRestart);
  REX_SETTING(std::string, server_name, "", "Name of your server in the list, empty for the player name",
              kRequiresRestart);
  REX_SETTING(std::string, peers, "", "Addresses of other players, separated by commas", kRequiresRestart);
  REX_SETTING(std::string, list_server, "", "Internet server list, name or name:port", kRequiresRestart);
};

CommunitySettings settings;

}  // namespace

void RegisterLanOptions(SettingsRegistry& registry) {
  if (auto registered = registry.Register(settings); !registered)
    REXLOG_ERROR("LAN: the multiplayer options are not available");
}

bool LanEnabled() {
  static const bool enabled = [] {
    if (const char* flag = std::getenv("DRIVERSF_LAN")) return std::string_view(flag) == "1";
    return settings.enabled.Get();
  }();
  return enabled;
}

std::string LanText(LanOption option) {
  const auto read = [](const char* variable, const Setting<std::string>& setting) -> std::string {
    if (const char* text = std::getenv(variable); text && *text) return text;
    return setting.Get();
  };
  switch (option) {
    case LanOption::kPlayerName: return read("DRIVERSF_PLAYER_NAME", settings.player_name);
    case LanOption::kServerName: return read("DRIVERSF_SERVER_NAME", settings.server_name);
    case LanOption::kPeers: return read("DRIVERSF_LAN_PEERS", settings.peers);
    case LanOption::kListServer: return read("DRIVERSF_LIST_SERVER", settings.list_server);
  }
  return {};
}

}  // namespace driversf
