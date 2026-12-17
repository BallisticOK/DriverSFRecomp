#pragma once

#include <array>
#include <charconv>
#include <string>
#include <string_view>
#include <rex/app/app.h>
#include <rex/settings_registry.h>

namespace rex::kernel { class TitleRuntime; }

namespace driversf {
inline constexpr std::string_view kFrameLimitMessage = "DriverSF.PC.FrameLimit";
bool NativeMenuSelfTest(rex::kernel::TitleRuntime& title);

// Integer result is compatible with the original GUI's UserMessage callback.
// -1 is reserved for invalid values or a failed application/persistence.
inline int FrameLimitMessage(std::string_view value) {
  auto& registry = REX_SETTINGS();
  auto entry = registry.Find("gpu.frame_limit");
  if (!entry) return -1;
  const auto old = (*entry)->GetText();
  if (value == "get") {
    double current = 0;
    auto parsed = std::from_chars(old.data(), old.data() + old.size(), current);
    if (parsed.ec != std::errc{} || parsed.ptr != old.data() + old.size() ||
        !(current >= 0 && current <= 1000)) return -1;
    return static_cast<int>(current);
  }
  constexpr std::array<std::string_view, 8> choices{"0", "30", "60", "90", "120", "144", "165", "240"};
  bool valid = false;
  for (const auto choice : choices) if (choice == value) valid = true;
  if (!valid) return -1;
  int requested = 0;
  if (std::from_chars(value.data(), value.data() + value.size(), requested).ec != std::errc{}) return -1;
  if (!registry.SetText(rex::SettingLayer::kRuntime, "gpu.frame_limit", value)) return -1;
  if (!rex::app::SaveSettings()) {
    (void)registry.SetText(rex::SettingLayer::kRuntime, "gpu.frame_limit", old);
    return -1;
  }
  return requested;
}
}  // namespace driversf
