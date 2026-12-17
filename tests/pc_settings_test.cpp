// Host-only tests of the PC SETTINGS model. No title code or game data needed.
// Run with scripts\native.cmd -Action Test.
#include <cstdio>
#include <map>
#include <string>

#include "../src/pc_settings.h"

using namespace driversf;

namespace {
int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #condition); } } while (0)

struct Fake {
  std::map<std::string, std::string> values{
      {"ui.fullscreen", "false"},    {"ui.fullscreen_exclusive", "false"},
      {"ui.window_width", "1300"},   {"ui.window_height", "700"},
      {"gpu.frame_limit", "60.0"},   {"gpu.vblank_rate", "0.0"},
      {"gpu.driver", "any"},         {"hid.keybind_right_trigger", "E,O"},
      {"hid.keybind_left_trigger", "Q,I"}, {"hid.keybind_lstick_left", "A"}};
  std::string refuse;
  bool saveWorks = true;
  int saves = 0;
  PcSettingsBackend Backend() {
    return {[this](const std::string& n) -> std::optional<std::string> {
              auto it = values.find(n);
              if (it == values.end()) return std::nullopt;
              return it->second;
            },
            [this](const std::string& n, const std::string& v) {
              if (n == refuse) return false;
              values[n] = v;
              return true;
            },
            [this] { ++saves; return saveWorks; },
            [](const std::string& n) { return n == "gpu.driver"; }};
  }
};

std::pair<std::size_t, std::size_t> Find(const PcSettings& s, const std::string& label) {
  for (std::size_t c = 0; c < s.Categories().size(); ++c)
    for (std::size_t i = 0; i < s.Categories()[c].items.size(); ++i)
      if (s.Categories()[c].items[i].label == label) return {c, i};
  std::printf("FAIL missing item %s\n", label.c_str());
  std::exit(1);
}
std::string Row(const PcSettings& s, const std::string& label) {
  const auto [c, i] = Find(s, label);
  return s.RowText(c, i);
}
void Step(PcSettings& s, const std::string& label, int direction) {
  const auto [c, i] = Find(s, label);
  s.Step(c, i, direction);
}
}  // namespace

int main() {
  {  // Unregistered settings are left out, with their empty categories.
    Fake fake;
    PcSettings s(fake.Backend());
    CHECK(s.Categories().size() == 3);
    CHECK(Row(s, "WINDOW") == "WINDOW:1300X700");
    CHECK(Row(s, "FRAME CAP") == "FRAME CAP:60");
    CHECK(!s.HasChanges());
    CHECK(s.RestartPending());
  }
  {  // Staging changes nothing until Apply. Stepping back leaves no change.
    Fake fake;
    PcSettings s(fake.Backend());
    Step(s, "FRAME CAP", 1);
    CHECK(Row(s, "FRAME CAP") == "FRAME CAP:90" && s.HasChanges());
    CHECK(fake.values["gpu.frame_limit"] == "60.0");
    Step(s, "FRAME CAP", -1);
    CHECK(!s.HasChanges());
    Step(s, "FRAME CAP", 1);
    Step(s, "FRAME CAP", 1);
    CHECK(s.Apply() && fake.saves == 1 && !s.HasChanges());
    CHECK(fake.values["gpu.frame_limit"] == "120" && fake.values["gpu.vblank_rate"] == "120");
    Step(s, "FRAME CAP", -1);
    s.Discard();
    CHECK(Row(s, "FRAME CAP") == "FRAME CAP:120" && !s.HasChanges());
  }
  {  // A cap from a config without the vblank rate still names its choice.
    Fake fake;
    fake.values["gpu.frame_limit"] = "144";
    PcSettings s(fake.Backend());
    CHECK(Row(s, "FRAME CAP") == "FRAME CAP:144");
  }
  {  // A refused value or a failed save puts every old value back.
    Fake fake;
    fake.refuse = "gpu.vblank_rate";
    PcSettings s(fake.Backend());
    Step(s, "MODE", 1);
    Step(s, "FRAME CAP", 1);
    CHECK(!s.Apply() && s.HasChanges());
    CHECK(fake.values["ui.fullscreen"] == "false" && fake.values["gpu.frame_limit"] == "60.0");
    fake.refuse.clear();
    fake.saveWorks = false;
    CHECK(!s.Apply());
    CHECK(fake.values["ui.fullscreen"] == "false" && fake.values["gpu.vblank_rate"] == "0.0");
  }
  {  // Key bindings.
    Fake fake;
    PcSettings s(fake.Backend());
    CHECK(Row(s, "ACCELERATE") == "ACCELERATE:E/O");
    const auto [c, accelerate] = Find(s, "ACCELERATE");
    CHECK(s.IsKey(c, accelerate));
    s.StageKey(c, accelerate, "Q");  // Taken from BRAKE, which keeps I.
    CHECK(Row(s, "ACCELERATE") == "ACCELERATE:Q" && Row(s, "BRAKE/REVERSE") == "BRAKE/REVERSE:I");
    s.StageKey(c, accelerate, "A");  // STEER LEFT would be empty, so they swap.
    CHECK(Row(s, "STEER LEFT") == "STEER LEFT:Q");
    const auto before = Row(s, "ACCELERATE");
    s.Step(c, accelerate, 1);
    CHECK(Row(s, "ACCELERATE") == before);
    CHECK(s.Apply() && fake.values["hid.keybind_right_trigger"] == "A");
  }
  {  // TOML edits for settings that apply at the next start.
    const std::string text = "[gpu]\ndriver = 'any'\nvsync = true\n\n[ui]\ndriver = 'sdl3'\n\n    [ui.bind]\n    settings = ''\n";
    const auto changed = SetTomlValue(text, "gpu", "driver", "'vulkan'");
    CHECK(changed == "[gpu]\ndriver = 'vulkan'\nvsync = true\n\n[ui]\ndriver = 'sdl3'\n\n    [ui.bind]\n    settings = ''\n");
    CHECK(SetTomlValue(changed, "gpu", "driver", "'any'") == text);
    CHECK(SetTomlValue(text, "apu", "force_stereo", "true") == text + "\n[apu]\nforce_stereo = true\n");
    CHECK(SetTomlValue("", "a", "b", "1") == "\n[a]\nb = 1\n");
  }
  std::printf(failures ? "%d check(s) failed\n" : "PC settings model: all checks passed\n", failures);
  return failures != 0;
}
