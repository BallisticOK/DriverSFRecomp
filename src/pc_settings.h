#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Model behind the PC SETTINGS page of the original Options menu. It stages
// edits, applies them through the shared settings registry and saves them to
// the config file the launcher uses. It knows nothing about the title's menus.
namespace driversf {

struct PcChoice {
  std::string label;
  std::vector<std::string> values;  // One per setting of the item.
};

struct PcItem {
  std::string label;
  std::vector<std::string> settings;
  std::vector<PcChoice> choices;
  bool key = false;  // A keyboard binding: one setting, no choices.
};

struct PcCategory {
  std::string label;
  std::vector<PcItem> items;
};

// Settings access, separate from the registry so that it can be tested.
struct PcSettingsBackend {
  std::function<std::optional<std::string>(const std::string&)> get;
  std::function<bool(const std::string&, const std::string&)> set;
  std::function<bool()> save;
  std::function<bool(const std::string&)> restartPending;
};

class PcSettings {
 public:
  explicit PcSettings(PcSettingsBackend backend);

  // Rereads every value and drops staged edits and unsupported items.
  void Reload();
  const std::vector<PcCategory>& Categories() const { return categories_; }
  std::string RowText(std::size_t category, std::size_t item) const;
  bool IsKey(std::size_t category, std::size_t item) const;
  // Stages a key for a binding and takes it from any other binding that has it.
  // A binding that would become empty gets the keys this one had.
  void StageKey(std::size_t category, std::size_t item, const std::string& key);
  // Moves a staged value, wrapping at both ends.
  void Step(std::size_t category, std::size_t item, int direction);
  bool HasChanges() const;
  void Discard();
  // Applies and saves every staged edit. On any failure the old values return.
  bool Apply();
  bool RestartPending() const;

 private:
  struct State {
    std::vector<std::string> current, staged;
  };
  // Choice index, or -1 for values outside the list.
  static int Match(const PcItem& item, const std::vector<std::string>& values);

  PcSettingsBackend backend_;
  std::vector<PcCategory> categories_;
  std::vector<std::vector<State>> states_;
};

PcSettingsBackend RegistryBackend();

// Sets one key of a [section] in TOML text as written by the settings registry.
// Every other line stays as it is. The value must already be a TOML literal.
std::string SetTomlValue(const std::string& text, const std::string& section,
                         const std::string& key, const std::string& literal);

}  // namespace driversf
