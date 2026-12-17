#pragma once
// The player's multiplayer options: [community] in the config file, set by the launcher
// and the PC SETTINGS page. An environment variable of the same purpose wins.
#include <string>

namespace rex {
class SettingsRegistry;
}

namespace driversf {

enum class LanOption { kPlayerName, kServerName, kPeers, kListServer };

// Called once, before the config file is read.
void RegisterLanOptions(rex::SettingsRegistry& registry);
bool LanEnabled();  // Fixed for the whole run.
std::string LanText(LanOption option);

}  // namespace driversf
