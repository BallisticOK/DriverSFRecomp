#include "pc_settings.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace driversf {
namespace {

PcItem Toggle(std::string label, std::string setting) {
  return {std::move(label), {std::move(setting)}, {{"OFF", {"false"}}, {"ON", {"true"}}}};
}

PcItem Key(std::string label, std::string name) {
  return {std::move(label), {"hid.keybind_" + std::move(name)}, {}, true};
}

std::vector<std::string> Keys(const std::string& text) {
  std::vector<std::string> keys;
  std::istringstream stream(text);
  for (std::string key; std::getline(stream, key, ',');) {
    if (!key.empty()) keys.push_back(key);
  }
  return keys;
}
std::string Join(const std::vector<std::string>& keys) {
  std::string text;
  for (const auto& key : keys) text += (text.empty() ? "" : ",") + key;
  return text;
}

PcItem Deadzone(std::string label, std::string setting) {
  PcItem item{std::move(label), {std::move(setting)}, {}};
  for (const char* value : {"0", "0.05", "0.1", "0.15", "0.2", "0.25", "0.3"}) {
    const auto percent = static_cast<int>(std::lround(std::strtod(value, nullptr) * 100));
    item.choices.push_back({std::to_string(percent), {value}});
  }
  return item;
}

std::vector<PcCategory> AllCategories() {
  std::vector<PcCategory> all;

  PcCategory display{"DISPLAY", {}};
  display.items.push_back({"MODE",
                           {"ui.fullscreen", "ui.fullscreen_exclusive"},
                           {{"WINDOWED", {"false", "false"}},
                            {"BORDERLESS", {"true", "false"}},
                            {"EXCLUSIVE", {"true", "true"}}}});
  display.items.push_back({"WINDOW",
                           {"ui.window_width", "ui.window_height"},
                           {{"1280X720", {"1280", "720"}},
                            {"1600X900", {"1600", "900"}},
                            {"1920X1080", {"1920", "1080"}},
                            {"2560X1440", {"2560", "1440"}},
                            {"3440X1440", {"3440", "1440"}},
                            {"3840X2160", {"3840", "2160"}}}});
  // The title waits for its guest vblank, 60 Hz by default, so a higher cap needs
  // a faster vblank too. Its simulation uses elapsed time and keeps its speed.
  PcItem cap{"FRAME CAP", {"gpu.frame_limit", "gpu.vblank_rate"}, {{"30", {"30", "0"}}, {"60", {"60", "0"}}}};
  for (const char* value : {"90", "120", "144", "165", "240"}) {
    cap.choices.push_back({value, {value, value}});
  }
  cap.choices.push_back({"MAX", {"0", "240"}});
  display.items.push_back(std::move(cap));
  display.items.push_back(Toggle("VSYNC", "gpu.vsync"));
  display.items.push_back(
      {"MONITOR", {"ui.monitor"}, {{"1", {"0"}}, {"2", {"1"}}, {"3", {"2"}}, {"4", {"3"}}}});
  display.items.push_back({"HIDE CURSOR",
                           {"ui.cursor_timeout"},
                           {{"NEVER", {"0"}}, {"1 S", {"1"}}, {"3 S", {"3"}}, {"5 S", {"5"}}}});
  all.push_back(std::move(display));

  PcCategory graphics{"GRAPHICS", {}};
  graphics.items.push_back({"RENDERER",
                            {"gpu.driver"},
                            {{"AUTO", {"any"}}, {"D3D12", {"d3d12"}}, {"VULKAN", {"vulkan"}}}});
  graphics.items.push_back(
      {"RENDER SCALE",
       {"gpu.resolution_scale_x", "gpu.resolution_scale_y"},
       {{"1X", {"1", "1"}}, {"2X", {"2", "2"}}, {"3X", {"3", "3"}}, {"4X", {"4", "4"}}}});
  graphics.items.push_back({"TEXTURE FILTER",
                            {"gpu.anisotropic_override"},
                            {{"GAME", {"-1"}},
                             {"OFF", {"0"}},
                             {"2X", {"2"}},
                             {"4X", {"3"}},
                             {"8X", {"4"}},
                             {"16X", {"5"}}}});
  graphics.items.push_back(
      {"ANTI-ALIASING",
       {"gpu.xenos.swap_post_effect"},
       {{"GAME", {"none"}}, {"FXAA", {"fxaa"}}, {"FXAA HIGH", {"fxaa_extreme"}}}});
  graphics.items.push_back({"ASPECT",
                            {"gpu.xenos.present_letterbox"},
                            {{"GAME", {"true"}}, {"STRETCH", {"false"}}}});
  graphics.items.push_back({"SHADER LOADING",
                            {"gpu.xenos.async_shader_compilation"},
                            {{"SMOOTH", {"true"}}, {"EXACT", {"false"}}}});
  all.push_back(std::move(graphics));

  PcCategory audio{"AUDIO", {}};
  PcItem gain{"MASTER VOLUME", {"apu.gain"}, {}};
  for (int step = 0; step <= 10; ++step) {
    gain.choices.push_back(
        {std::to_string(step * 10), {step == 10 ? "1" : "0." + std::to_string(step)}});
  }
  audio.items.push_back(std::move(gain));
  audio.items.push_back(Toggle("MUTE", "apu.mute"));
  audio.items.push_back(Toggle("MUTE IN BACKGROUND", "apu.mute_unfocused"));
  audio.items.push_back(Toggle("FORCE STEREO", "apu.force_stereo"));
  all.push_back(std::move(audio));

  // Names and addresses need a text field, so they are in the launcher.
  PcCategory multiplayer{"MULTIPLAYER", {}};
  multiplayer.items.push_back(Toggle("COMMUNITY ONLINE", "community.enabled"));
  all.push_back(std::move(multiplayer));

  // Keyboard input itself is launcher-only. Turning it off here could leave a
  // player without a pad unable to turn it back on.
  // The menu shows six rows, one of them the title's own, so there is one category for
  // all controls: the pad on the first page, then mouse and keyboard.
  PcCategory controls{"CONTROLS", {}};
  controls.items.push_back(Toggle("PAD VIBRATION", "hid.vibration"));
  controls.items.push_back(Deadzone("LEFT DEADZONE", "hid.left_stick_deadzone"));
  controls.items.push_back(Deadzone("RIGHT DEADZONE", "hid.right_stick_deadzone"));
  controls.items.push_back(Toggle("BACKGROUND INPUT", "hid.background_input"));
  controls.items.push_back(Toggle("SHARE ALL PADS", "hid.shared_pads"));
  controls.items.push_back(Toggle("MOUSE CAMERA", "hid.mnk_mouse"));
  PcItem speed{"MOUSE SPEED", {"hid.mnk_sensitivity"}, {}};
  for (const char* value : {"0.25", "0.5", "0.75", "1", "1.5", "2", "3", "4"}) {
    speed.choices.push_back({value, {value}});
  }
  controls.items.push_back(std::move(speed));
  // Named after the title's own driving layout, preset 1.
  for (const auto& [label, name] : {std::pair{"ACCELERATE", "right_trigger"},
                                    {"BRAKE/REVERSE", "left_trigger"},
                                    {"STEER LEFT", "lstick_left"},
                                    {"STEER RIGHT", "lstick_right"},
                                    {"HANDBRAKE/BACK", "b"},
                                    {"SHIFT/CONFIRM", "a"},
                                    {"RAPID SHIFT", "right_shoulder"},
                                    {"RAM", "left_shoulder"},
                                    {"BOOST/UP", "lstick_up"},
                                    {"STICK DOWN", "lstick_down"},
                                    {"MINI-MAP", "y"},
                                    {"OBJECTIVE", "x"},
                                    {"CAMERA VIEW", "back"},
                                    {"PAUSE", "start"},
                                    {"LOOK UP", "rstick_up"},
                                    {"LOOK DOWN", "rstick_down"},
                                    {"LOOK LEFT", "rstick_left"},
                                    {"LOOK RIGHT", "rstick_right"},
                                    {"D-PAD UP", "dpad_up"},
                                    {"D-PAD DOWN", "dpad_down"},
                                    {"TUNES/LEFT", "dpad_left"},
                                    {"D-PAD RIGHT", "dpad_right"},
                                    {"LEFT STICK", "lstick_press"},
                                    {"RIGHT STICK", "rstick_press"}}) {
    controls.items.push_back(Key(label, name));
  }
  all.push_back(std::move(controls));
  return all;
}

std::optional<double> Number(std::string_view text) {
  double value = 0;
  const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return std::nullopt;
  return value;
}

bool SameValue(std::string_view a, std::string_view b) {
  if (a == b) return true;
  const auto x = Number(a), y = Number(b);
  return x && y && std::abs(*x - *y) < 1e-9;
}

}  // namespace

PcSettings::PcSettings(PcSettingsBackend backend) : backend_(std::move(backend)) { Reload(); }

int PcSettings::Match(const PcItem& item, const std::vector<std::string>& values) {
  for (std::size_t choice = 0; choice < item.choices.size(); ++choice) {
    bool same = true;
    for (std::size_t i = 0; i < values.size(); ++i) {
      same = same && SameValue(values[i], item.choices[choice].values[i]);
    }
    if (same) return static_cast<int>(choice);
  }
  // The second setting of a mode or cap may differ, for example after an edit in
  // the config file. The first one still names the choice.
  if (item.settings.size() > 1 && item.settings[0] != "ui.window_width") {
    for (std::size_t choice = 0; choice < item.choices.size(); ++choice) {
      if (SameValue(values[0], item.choices[choice].values[0])) return static_cast<int>(choice);
    }
  }
  return -1;
}

void PcSettings::Reload() {
  categories_.clear();
  states_.clear();
  for (auto& category : AllCategories()) {
    PcCategory kept{category.label, {}};
    std::vector<State> states;
    for (auto& item : category.items) {
      State state;
      for (const auto& setting : item.settings) {
        if (auto value = backend_.get(setting)) state.current.push_back(std::move(*value));
      }
      if (state.current.size() != item.settings.size()) continue;
      state.staged = state.current;
      kept.items.push_back(std::move(item));
      states.push_back(std::move(state));
    }
    if (kept.items.empty()) continue;
    categories_.push_back(std::move(kept));
    states_.push_back(std::move(states));
  }
}

std::string PcSettings::RowText(std::size_t category, std::size_t item) const {
  const auto& entry = categories_.at(category).items.at(item);
  const auto& staged = states_.at(category).at(item).staged;
  if (entry.key) {
    // Every alternative key that fits the page's text field.
    std::string text;
    for (const auto& key : Keys(staged[0])) {
      if (!text.empty() && entry.label.size() + text.size() + key.size() > 24) break;
      text += (text.empty() ? "" : "/") + key;
    }
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return std::toupper(c); });
    return entry.label + ":" + (text.empty() ? "NONE" : text);
  }
  if (const int choice = Match(entry, staged); choice >= 0) {
    return entry.label + ":" + entry.choices[choice].label;
  }
  // A value set in the launcher or the config file that is not in the list.
  const bool size = entry.settings[0] == "ui.window_width";
  return entry.label + ":" + staged[0] + (size ? "X" + staged[1] : "");
}

bool PcSettings::IsKey(std::size_t category, std::size_t item) const {
  return categories_.at(category).items.at(item).key;
}

void PcSettings::StageKey(std::size_t category, std::size_t item, const std::string& key) {
  if (!IsKey(category, item)) return;
  auto& target = states_[category][item].staged[0];
  const auto previous = target;
  target = key;
  for (std::size_t i = 0; i < states_[category].size(); ++i) {
    if (i == item || !categories_[category].items[i].key) continue;
    auto& other = states_[category][i].staged[0];
    auto keys = Keys(other);
    if (std::erase(keys, key) == 0) continue;
    other = keys.empty() ? previous : Join(keys);
  }
}

void PcSettings::Step(std::size_t category, std::size_t item, int direction) {
  const auto& entry = categories_.at(category).items.at(item);
  if (entry.choices.empty()) return;
  const int count = static_cast<int>(entry.choices.size());
  auto& staged = states_.at(category).at(item).staged;
  const int choice = Match(entry, staged);
  const int next = choice < 0 ? (direction > 0 ? 0 : count - 1) : (choice + direction + count) % count;
  staged = entry.choices[next].values;
}

bool PcSettings::HasChanges() const {
  for (const auto& states : states_) {
    for (const auto& state : states) {
      if (!std::ranges::equal(state.staged, state.current, SameValue)) return true;
    }
  }
  return false;
}

void PcSettings::Discard() {
  for (auto& states : states_) {
    for (auto& state : states) state.staged = state.current;
  }
}

bool PcSettings::Apply() {
  std::vector<std::pair<std::string, std::string>> undo;
  bool ok = true;
  for (std::size_t c = 0; ok && c < categories_.size(); ++c) {
    for (std::size_t i = 0; ok && i < categories_[c].items.size(); ++i) {
      const auto& item = categories_[c].items[i];
      const auto& state = states_[c][i];
      for (std::size_t s = 0; ok && s < item.settings.size(); ++s) {
        if (SameValue(state.staged[s], state.current[s])) continue;
        undo.emplace_back(item.settings[s], state.current[s]);
        ok = backend_.set(item.settings[s], state.staged[s]);
      }
    }
  }
  if (ok && !undo.empty()) ok = backend_.save();
  if (!ok) {
    for (auto entry = undo.rbegin(); entry != undo.rend(); ++entry) {
      (void)backend_.set(entry->first, entry->second);
    }
    return false;
  }
  Reload();
  return true;
}

bool PcSettings::RestartPending() const {
  for (const auto& category : categories_) {
    for (const auto& item : category.items) {
      for (const auto& setting : item.settings) {
        if (backend_.restartPending(setting)) return true;
      }
    }
  }
  return false;
}

std::string SetTomlValue(const std::string& text, const std::string& section,
                         const std::string& key, const std::string& literal) {
  std::istringstream stream(text);
  std::string out, current;
  bool done = false;
  const auto entry = key + " = " + literal + "\n";
  for (std::string line; std::getline(stream, line);) {
    const auto start = line.find_first_not_of(" \t");
    const auto end = line.find_last_not_of(" \t\r");
    const auto body = start == std::string::npos ? "" : line.substr(start, end - start + 1);
    if (body.starts_with("[")) {
      current = body;
      out += line + "\n";
      if (!done && current == "[" + section + "]") {
        out += entry;
        done = true;
      }
      continue;
    }
    if (current == "[" + section + "]") {
      const auto name = body.substr(0, body.find_first_of(" \t="));
      if (name == key) continue;  // Replaced at the top of the section.
    }
    out += line + "\n";
  }
  if (!done) out += "\n[" + section + "]\n" + entry;
  return out;
}

}  // namespace driversf
