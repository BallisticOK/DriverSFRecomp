#pragma once

#include <array>
#include <cstdint>
#include <optional>

// Opt-in automation input. DRIVERSF_TEST_CONTROL names an existing file that a
// local test driver (scripts/play.py) maps and writes. It is read-only here,
// is never created by the game, and does nothing when the variable is unset.
namespace driversf {

struct TestPad {
  std::uint32_t packet = 0;
  std::uint16_t buttons = 0;
  std::uint8_t leftTrigger = 0;
  std::uint8_t rightTrigger = 0;
  std::array<std::int16_t, 4> axes{};  // left x, left y, right x, right y
};

bool TestControlActive();
// Empty when automation is off or the slot is not marked connected.
std::optional<TestPad> ReadTestPad(unsigned slot);
// Virtual key held for the key capture of PC settings, or 0. It does not go
// through the SDK's keyboard input.
std::uint32_t ReadTestKey();

}  // namespace driversf
