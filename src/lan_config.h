#pragma once
#include <string>
#include <string_view>

namespace driversf {

// Settings the title normally downloads from its publisher before it opens the
// multiplayer menu. These are this project's own values for LAN play.
// An unknown name returns "0", which the title reads as zero, false or empty.
std::string LanOnlineSetting(std::string_view section, std::string_view key);

}  // namespace driversf
