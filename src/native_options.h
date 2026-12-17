#pragma once

#include <cstddef>

namespace driversf {
// Applies PC SETTINGS input capture to a 16-byte big-endian X_INPUT_STATE.
void FilterOptionsPad(unsigned user, std::byte* state);
}  // namespace driversf
