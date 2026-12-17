#pragma once
#include <cstdint>
#include <string>

namespace driversf {

// A random player identity for this installation, kept between runs. The SDK
// gives every installation the same one, so two players would look like one.
// `user` is the controller slot; split-screen players get their own value.
std::uint64_t OnlineId(std::uint32_t user);

// Writes the player's online name. DRIVERSF_PLAYER_NAME sets it; otherwise it
// is "Driver" and four digits. The Windows account name is never used.
void WritePlayerName(std::uint32_t address, std::uint32_t size, std::uint32_t user);

// The name of a server opened here: DRIVERSF_SERVER_NAME, or the player's name.
const std::string& ServerName();

}  // namespace driversf
