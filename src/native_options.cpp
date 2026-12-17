// PC SETTINGS inside the original Options page (main menu Extras > Options and
// the pause menu). Supported build only: 5553087E / 2F510839 / 0.0.0.2.
//
// The page, font, highlight and navigation are the title's own. This file calls
// the title's menu scripting functions on the menu thread to relabel the rows
// of the page that is already open, and puts the original labels back on exit.
// No game resource is changed on disk. See docs/NATIVE-SETTINGS.md for the ABI.
#include "native_options.h"

#include "generated/default/DriverSFRecomp_funcs.h"
#include <rex/app/app.h>
#include <rex/hid/input_system.h>
#include <rex/input_keys.h>
#include <rex/path_settings.h>
#include <rex/kernel/guest_memory.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/logger.h>
#include <rex/settings_registry.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "pc_settings.h"
#include "test_control.h"

REX_EXTERN(__imp__sub_824FB730);  // UpdateTextResource(1, resource, text)
REX_EXTERN(__imp__sub_824CE670);  // Menu::Update(menu, ...)
REX_EXTERN(__imp__sub_824FC668);  // SetObjectVisible(1, object, visible, children)
REX_EXTERN(__imp__sub_824FCB60);  // SetObjectResource(1, object, resource)
REX_EXTERN(__imp__sub_824FF840);  // DoAction(11, sound) plays a menu sound
REX_EXTERN(__imp__sub_824EF6E8);  // Scene of a script context, by path
REX_EXTERN(__imp__sub_824EF678);  // GetCurPage()
REX_EXTERN(__imp__sub_82501AF0);  // GetCurrentButtonIndex(list, 1, 0)
REX_EXTERN(__imp__sub_82505F90);  // ButtonSelect(1, 0, 1, list, button, 1)
REX_EXTERN(__imp__sub_825066B0);  // ButtonEnable(1, 0, 1, list, button, enabled)
REX_EXTERN(__imp__sub_82506EC0);  // ButtonGetObject(1, 0, 1, list, button)
#ifdef DRIVERSF_MENU_TRACE
void DriverSFTraceMenu(const char* name, PPCContext& ctx, std::uint8_t* base,
                       std::uint32_t context, std::uint32_t end, std::uint32_t argc);
#define TRACE_OWN_HOOK(name) DriverSFTraceMenu(name, ctx, base, context, end, argc)
#else
#define TRACE_OWN_HOOK(name) (void)0
#endif

namespace driversf {
namespace {

using rex::kernel::GuestMemory;
using GuestFunction = void (*)(PPCContext&, std::uint8_t*);

// Kinds in the title's 20-byte object references, and the cell type that
// points to one. A reference is {kind, cached pointer, page, name, 0}.
enum Kind : std::uint32_t { kObject = 5, kTextResource = 6, kButtonList = 11 };
constexpr std::uint32_t kReferenceCell = 11;

std::uint32_t Load(const std::byte* p) {
  std::uint32_t value = 0;
  for (int i = 0; i < 4; ++i) value = value << 8 | std::to_integer<std::uint32_t>(p[i]);
  return value;
}
void Store(std::byte* p, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) p[i] = std::byte((value >> (24 - 8 * i)) & 255);
}
std::uint32_t Word(GuestMemory& memory, std::uint32_t address) {
  if (address < 0x10000 || address > UINT32_MAX - 4) return 0;
  auto span = memory.GetReadOnlySpan(address, 4);
  return span ? Load(span->data()) : 0;
}
std::string Text(GuestMemory& memory, std::uint32_t address) {
  std::string text;
  if (address < 0x10000 || address > UINT32_MAX - 128) return text;
  for (std::uint32_t i = 0; i < 128; ++i) {
    auto c = memory.GetReadOnlySpan(address + i, 1);
    if (!c || (*c)[0] == std::byte{0}) return text;
    text += std::to_integer<char>((*c)[0]);
  }
  return {};  // Not a short string.
}

struct Argument {
  enum Type { kInteger, kString, kReference } type;
  std::uint32_t value = 0;  // Integer, or the reference kind.
  std::string text;
};
Argument I(std::uint32_t value) { return {Argument::kInteger, value, {}}; }
Argument S(std::string text) { return {Argument::kString, 0, std::move(text)}; }
Argument R(Kind kind, std::string name) { return {Argument::kReference, kind, std::move(name)}; }

// Runs title menu functions on the menu thread, either nested in the script
// call that owns `context` or, with a context of 0, between scripts.
class Caller {
 public:
  Caller(PPCContext& ctx, std::uint8_t* base, GuestMemory& memory, std::uint32_t context,
         std::uint32_t page)
      : ctx_(ctx), base_(base), memory_(memory), context_(context), page_(page) {
    static std::uint32_t scratch = 0;
    if (!scratch) {
      auto block = memory.Allocate(kScratch + kContext, 4096, rex::kernel::GuestProtect::kReadWrite);
      if (block) scratch = *block;
    }
    scratch_ = scratch;
    if (!context_ && scratch_) {
      // Outside a script there is no call context. The functions used here
      // read only the menu instance from it, at +4.
      context_ = scratch_ + kScratch;
      if (auto blank = memory_.GetWritableSpan(context_, kContext)) {
        std::fill(blank->begin(), blank->end(), std::byte{0});
        Store(blank->data() + 4, page);
      }
    }
    // Offset 36 holds the result of the call this one is nested in.
    if (auto result = memory_.GetReadOnlySpan(context_ + 36, saved_.size())) {
      std::copy(result->begin(), result->end(), saved_.begin());
      ready_ = scratch_ != 0;
    }
  }
  ~Caller() {
    if (!ready_) return;
    if (auto result = memory_.GetWritableSpan(context_ + 36, saved_.size())) {
      std::copy(saved_.begin(), saved_.end(), result->begin());
    }
  }
  Caller(const Caller&) = delete;
  Caller& operator=(const Caller&) = delete;

  explicit operator bool() const { return ready_; }

  // Objects are looked up in this scene, or in the front page's scene for 0.
  // A component placed on a page, such as the pad diagram, is its own scene.
  void InScene(std::uint32_t scene) {
    if (auto span = memory_.GetWritableSpan(context_ + 28, 8)) {
      Store(span->data(), scene ? 0x00100000 : 0);
      Store(span->data() + 4, scene);
    }
  }
  // The scene that the script owning this context looks objects up in.
  std::uint32_t Scene() const {
    PPCContext call = ctx_;
    call.r1.u64 = (ctx_.r1.u32 - 1024) & ~15u;
    call.r3.u64 = context_;
    call.r4.u64 = 0x82103F58;  // "."
    __imp__sub_824EF6E8(call, base_);
    return call.r3.u32;
  }

  std::uint32_t operator()(GuestFunction function, const std::vector<Argument>& arguments) {
    auto block = memory_.GetWritableSpan(scratch_, kScratch);
    if (!block) return 0;
    std::fill(block->begin(), block->end(), std::byte{0});
    std::uint32_t pool = 512;
    const auto store = [&](const std::string& text) {
      const auto address = scratch_ + pool;
      std::memcpy(block->data() + pool, text.data(), std::min<std::size_t>(text.size(), 127));
      pool += 128;
      return address;
    };
    const auto count = static_cast<std::uint32_t>(arguments.size());
    for (std::uint32_t i = 0; i < count; ++i) {
      auto* cell = block->data() + i * 16;
      const auto& argument = arguments[i];
      if (argument.type == Argument::kInteger) {
        Store(cell, 1);
        Store(cell + 4, argument.value);
      } else if (argument.type == Argument::kString) {
        Store(cell, 7);
        Store(cell + 4, store(argument.text));
      } else {
        const auto name = store(argument.text);
        Store(block->data() + pool, argument.value);
        Store(block->data() + pool + 8, page_);
        Store(block->data() + pool + 12, name);
        Store(cell, kReferenceCell);
        Store(cell + 4, scratch_ + pool);
        pool += 32;
      }
    }
    PPCContext call = ctx_;
    call.r1.u64 = (ctx_.r1.u32 - 1024) & ~15u;
    call.r3.u64 = context_;
    call.r5.u64 = scratch_ + count * 16;
    call.r6.u64 = count;
    function(call, base_);
    return call.r3.u32;
  }

 private:
  static constexpr std::uint32_t kScratch = 4096, kContext = 256;
  PPCContext& ctx_;
  std::uint8_t* base_;
  GuestMemory& memory_;
  std::uint32_t context_, page_, scratch_ = 0;
  std::array<std::byte, 16> saved_{};
  bool ready_ = false;
};

// Pad state shared with the input hook.
constexpr std::uint16_t kUpDown = 3, kLeft = 4, kRight = 8, kA = 0x1000, kB = 0x2000, kY = 0x8000;
constexpr std::uint16_t kAllButUpDown = 0xFFFF & ~kUpDown;
std::atomic<std::uint16_t> captured{0};  // Buttons kept from the title.
std::atomic<std::uint16_t> pressed{0};   // New presses, taken by the menu thread.
std::atomic<int> injectA{0};             // Remaining pad reads of a replayed A press.

constexpr const char* kPageName = "PauseMenu_Options";
constexpr const char* kList = "Button list";
constexpr const char* kRowLabel = "Options_UpdateSettings";
constexpr const char* kRowObject = "Text.Options_UpdateSettings";
constexpr const char* kEntryText = "PC SETTINGS";
constexpr const char* kPadImage = "Preset_360";
constexpr const char* kPadPicture = "Spr.controller (2)";
constexpr const char* kPadLines[] = {"360_LabelLines_Driving", "360_LabelLines_Shift_1",
                                     "360_LabelLines_Shift_2", "360_LabelLines_Shift_3"};
constexpr const char* kSparePrefix = "PauseMenu_Options_";
constexpr std::uint32_t kSpareSize = 27;
constexpr unsigned kRows = 6;  // The pause page has 6 rows, the main one has 8.

class OptionsPage {
 public:
  // The page fills in its vibration label each time it opens or a popup closes.
  void Opened(Caller& call, GuestMemory& memory, std::uint32_t page, std::uint32_t resource) {
    if (page != page_) diagram_ = 0;
    if ((dirty_ || mode_ != Mode::kOriginal) && page == page_) RestoreLabels(call);
    dirty_ = false;
    mode_ = Mode::kOriginal;
    page_ = page;
    wide_ = Object(call, memory, 8) == "Text.Options_StorageDevice";
    entryRow_ = 0;
    for (unsigned i = 1; i <= (wide_ ? 8 : kRows) && !entryRow_; ++i) {
      if (Object(call, memory, i) == kRowObject) entryRow_ = i;
    }
    resource_ = resource;
    Snapshot(memory);
    for (const auto& [name, text] : labels_) {
      if (name == kRowLabel && text != kEntryText) rowText_ = text;
    }
    open_ = entryRow_ != 0 && !labels_.empty();
    if (open_) SetLabel(call, kRowLabel, kEntryText);
    REXLOG_INFO("PC settings: options page open, row {}, {} labels, {} spare, diagram {:X}", entryRow_,
                labels_.size(), spare_.size(), diagram_);
  }

  void DiagramScene(std::uint32_t scene) { diagram_ = scene; }
  std::uint32_t Page() const { return page_; }
  bool Open() const { return open_; }

  void Tick(Caller& call, GuestMemory& memory) {
    if (Text(memory, call(__imp__sub_824EF678, {})) != kPageName) {
      // This page is still opening, is behind a popup, or is gone. Do not touch
      // it. A new instance always reports through Opened before it is in front.
      dirty_ = dirty_ || mode_ != Mode::kOriginal;
      mode_ = Mode::kOriginal;
      captured = 0;
      return;
    }
    if (dirty_) {
      dirty_ = false;
      RestoreLabels(call);
    }
    const auto row = call(__imp__sub_82501AF0, {R(kButtonList, kList), I(1), I(0)}) + 1;
    auto events = pressed.exchange(0);
    if (mode_ == Mode::kOriginal) {
      const bool mine = row == entryRow_ && injectA.load() == 0;
      captured = mine ? kA : 0;
      if (mine && (events & kA)) Enter(call, memory);
      return;
    }
    // The page shows this again from its own selection script.
    ShowDiagram(call, false);
    if (binding_ != Binding::kOff) {
      PollKey(call, events);
      return;
    }
    if (events & kB) {
      Sound(call, "Menu_back");
      if (mode_ == Mode::kRoot) {
        Leave(call);
      } else {
        mode_ = Mode::kRoot;
        Draw(call, static_cast<unsigned>(category_) + 1);
      }
    } else if (events & kY) {
      const bool changes = settings_->HasChanges();
      failed_ = changes && !settings_->Apply();
      applied_ = applied_ || (changes && !failed_);
      if (changes) Sound(call, "Menu_select");
      if (changes) REXLOG_INFO("PC settings: apply {}", failed_ ? "failed" : "succeeded");
      Draw(call, 0);
    } else if (row < 1 || row > shown_) {
      return;
    } else if (mode_ == Mode::kRoot) {
      if (!(events & kA)) return;
      Sound(call, "Menu_select");
      first_ = 0;
      if (row <= settings_->Categories().size()) {
        category_ = row - 1;
        mode_ = Mode::kCategory;
        Draw(call, 1);
      } else {
        // The original feature of this row stays available.
        Leave(call);
        injectA = 12;
      }
    } else if (HasMore() && row == shown_) {
      if (!(events & kA)) return;
      Sound(call, "Menu_select");
      first_ += kRows - 1;
      if (first_ >= settings_->Categories()[category_].items.size()) first_ = 0;
      Draw(call, 1);
    } else if (settings_->IsKey(category_, first_ + row - 1)) {
      if (!(events & kA)) return;
      Sound(call, "Menu_select");
      binding_ = Binding::kRelease;
      bindingItem_ = first_ + row - 1;
      bindingTicks_ = 0;
      captured = 0xFFFF;
      Draw(call, 0);
    } else if (events & (kA | kLeft | kRight)) {
      Sound(call, "Menu_move");
      settings_->Step(category_, first_ + row - 1, events & kLeft ? -1 : 1);
      failed_ = false;
      Draw(call, 0);
    }
  }

 private:
  // Setting a key waits for the menu key's release, then for a press, then for
  // that key's release, so no press also acts as a menu button.
  enum class Binding { kOff, kRelease, kPress, kDone };
  enum class Mode { kOriginal, kRoot, kCategory };

  // Long lists are split, and their last row opens the next part.
  bool HasMore() const { return settings_->Categories()[category_].items.size() > kRows; }

  void PollKey(Caller& call, unsigned events) {
    auto* input = REX_INPUT();
    const auto testKey = ReadTestKey();
    const auto down = [&](rex::VirtualKey key) {
      return input->IsKeyDown(key) || (testKey && key == static_cast<rex::VirtualKey>(testKey));
    };
    if (!input || ++bindingTicks_ > 600) {  // Ten seconds at 60 Hz.
      binding_ = Binding::kOff;
    } else if (binding_ != Binding::kPress) {
      if (input->IsAnyKeyDown() || testKey) return;
      binding_ = binding_ == Binding::kDone ? Binding::kOff : Binding::kPress;
    } else {
      if (down(rex::VirtualKey::kEscape)) {
        binding_ = Binding::kDone;
        return;
      }
      for (unsigned code = 0x08; code < 0xFF; ++code) {
        const auto key = static_cast<rex::VirtualKey>(code);
        if ((code >= 0x10 && code <= 0x12) || !down(key)) continue;
        const auto name = rex::VirtualKeyToString(key);
        const auto parsed = rex::ParseKeyChordList(name);
        if (name.empty() || !parsed || parsed->size() != 1) continue;
        settings_->StageKey(category_, bindingItem_, name);
        Sound(call, "Menu_move");
        binding_ = Binding::kDone;
        break;
      }
      // A button without a key comes from a controller and cancels.
      if (binding_ == Binding::kPress && events && !input->IsAnyKeyDown()) binding_ = Binding::kOff;
    }
    if (binding_ == Binding::kOff) {
      pressed = 0;
      captured = kAllButUpDown;
      Draw(call, 0);
    }
  }

  static std::string Object(Caller& call, GuestMemory& memory, unsigned button) {
    return Text(memory, call(__imp__sub_82506EC0, {I(1), I(0), I(1), R(kButtonList, kList),
                                                   S("button" + std::to_string(button))}));
  }

  // Text resource that the page itself binds to each button, in button order.
  std::vector<const char*> OwnLabels() const {
    std::vector<const char*> rows{"Options_Controls", "Options_Vibration_Button_Label",
                                  "Options_Volume", "Options_Subtitles_Button_Label"};
    if (wide_) rows.insert(rows.end(), {"Options_SpokenLanguage", "Options_TextLanguage"});
    rows.insert(rows.end(), {kRowLabel, wide_ ? "Options_StorageDevice" : "Option_StorageDevice"});
    return rows;
  }
  // Scene objects of every button, in button order.
  std::vector<const char*> RowObjects() const {
    std::vector<const char*> rows{"Text.Options_Controls", "Text.Options_Vibration_Button_Label",
                                  "Text.Options_Volume", "Text.Options_Subtitles_Button_Label"};
    if (wide_) rows.insert(rows.end(), {"Text.Options_SpokenLanguage", "Text.Options_TextLanguage"});
    rows.insert(rows.end(), {kRowObject, "Text.Options_StorageDevice"});
    return rows;
  }

  // Text resources are an array of 40-byte entries with the name at +4 and the
  // data at +28. The data holds the current text at +52, usually "ID:<number>",
  // and its fixed size with the terminator at +48. Several page labels are too
  // short for "NAME:VALUE", so the rows borrow longer ones the page never shows.
  void Snapshot(GuestMemory& memory) {
    const auto entry = resource_;
    labels_.clear();
    spare_.clear();
    const auto type = Word(memory, entry);
    if (!type) return;
    const auto visit = [&](std::uint32_t at) {
      const auto name = Text(memory, Word(memory, at + 4));
      if (name.starts_with("Option") || name.starts_with("Controls_Preset_S") ||
          name == "ButPrompt_ZapControls" || name.starts_with(kSparePrefix)) {
        const auto size = Word(memory, Word(memory, at + 28) + 48);
        if (name.starts_with(kSparePrefix) && size >= kSpareSize) spare_.push_back(name);
        labels_.emplace_back(name, Text(memory, Word(memory, Word(memory, at + 28) + 52)));
      }
    };
    auto at = entry;
    for (unsigned i = 0; i < 1024 && Word(memory, at) == type; ++i, at -= 40) visit(at);
    at = entry + 40;
    for (unsigned i = 0; i < 1024 && Word(memory, at) == type; ++i, at += 40) visit(at);
  }

  void SetLabel(Caller& call, const std::string& name, const std::string& text) {
    call(__imp__sub_824FB730, {I(1), R(kTextResource, name), S(text.empty() ? " " : text)});
  }
  void SetVisible(Caller& call, const char* object, bool visible) {
    call(__imp__sub_824FC668, {I(1), R(kObject, object), I(visible), I(1)});
  }
  static void Sound(Caller& call, const char* name) { call(__imp__sub_824FF840, {I(11), S(name)}); }
  void SetRows(Caller& call, unsigned count) {
    const auto objects = RowObjects();
    for (unsigned i = 0; i < objects.size(); ++i) {
      call(__imp__sub_825066B0, {I(1), I(0), I(1), R(kButtonList, kList),
                                 S("button" + std::to_string(i + 1)), I(i < count)});
      SetVisible(call, objects[i], i < count);
    }
  }
  void Select(Caller& call, unsigned row) {
    call(__imp__sub_82505F90, {I(1), I(0), I(1), R(kButtonList, kList),
                               S("button" + std::to_string(row)), I(1)});
  }
  void RestoreLabels(Caller& call) {
    for (const auto& [name, text] : labels_) SetLabel(call, name, text);
    SetLabel(call, kRowLabel, kEntryText);
    SetRows(call, wide_ ? 8 : kRows);
    const auto objects = RowObjects(), names = OwnLabels();
    for (std::size_t i = 0; i < objects.size(); ++i) Bind(call, objects[i], names[i]);
    ShowDiagram(call, true);
  }
  void ShowDiagram(Caller& call, bool visible) {
    if (!diagram_) return;
    call.InScene(diagram_);
    SetVisible(call, kPadPicture, visible);
    SetVisible(call, kPadImage, visible);
    // The page starts with the driving layout.
    if (visible) {
      for (const auto* lines : kPadLines) SetVisible(call, lines, lines == kPadLines[0]);
    }
    call.InScene(0);
  }
  static void Bind(Caller& call, const char* object, const std::string& resource) {
    call(__imp__sub_824FCB60, {I(1), R(kObject, object), R(kTextResource, resource)});
  }

  void Enter(Caller& call, GuestMemory& memory) {
    // Only now has the page filled in every label, such as SUBTITLES:OFF.
    Snapshot(memory);
    if (settings_) {
      settings_->Reload();
    } else {
      settings_ = std::make_unique<PcSettings>(RegistryBackend());
    }
    failed_ = applied_ = false;
    first_ = 0;
    binding_ = Binding::kOff;
    Sound(call, "Menu_select");
    mode_ = Mode::kRoot;
    captured = kAllButUpDown;
    ShowDiagram(call, false);
    Draw(call, 1);
    REXLOG_INFO("PC settings: entered");
  }
  void Leave(Caller& call) {
    if (settings_->HasChanges()) REXLOG_INFO("PC settings: unapplied edits discarded");
    settings_->Discard();
    mode_ = Mode::kOriginal;
    RestoreLabels(call);
    Select(call, entryRow_);
    captured = 0;
    REXLOG_INFO("PC settings: left");
  }

  void Draw(Caller& call, unsigned select) {
    std::vector<std::string> rows;
    std::string title = kEntryText;
    if (mode_ == Mode::kRoot) {
      for (const auto& category : settings_->Categories()) rows.push_back(category.label);
      rows.push_back(rowText_);
    } else {
      const auto& category = settings_->Categories()[category_];
      title = category.label;
      const auto count = category.items.size();
      const auto end = HasMore() ? std::min(count, first_ + kRows - 1) : count;
      for (auto i = first_; i < end; ++i) rows.push_back(settings_->RowText(category_, i));
      if (HasMore()) rows.push_back(end < count ? "MORE" : "FIRST PAGE");
    }
    if (rows.size() > kRows) rows.resize(kRows);
    shown_ = static_cast<unsigned>(rows.size());
    const auto objects = RowObjects(), own = OwnLabels();
    for (std::size_t i = 0; i < rows.size(); ++i) {
      // The title aligns a text object when its resource changes, not when the
      // text in the resource does.
      const bool borrow = i < spare_.size();
      if (borrow) Bind(call, objects[i], own[i]);
      SetLabel(call, borrow ? spare_[i] : own[i], rows[i]);
      if (borrow) Bind(call, objects[i], spare_[i]);
    }
    for (const auto& label : labels_) {
      if (label.first.starts_with("Options_Title")) SetLabel(call, label.first, title);
    }
    const bool binding = binding_ != Binding::kOff;
    const bool changes = settings_->HasChanges(), restart = settings_->RestartPending();
    SetLabel(call, "Controls_Preset_SelectedLabel",
             binding ? "PRESS A KEY" : failed_ ? "NOT SAVED" : changes ? "UNSAVED" : restart ? "RESTART GAME" : applied_ ? "SAVED" : " ");
    SetLabel(call, "Controls_Preset_Sublabel",
             binding ? "ESC CANCELS" : !failed_ && !changes && restart ? "TO USE ALL CHANGES" : " ");
    SetLabel(call, "ButPrompt_ZapControls", "APPLY");
    if (select) {
      SetRows(call, shown_);
      Select(call, select);
    }
  }

  Mode mode_ = Mode::kOriginal;
  bool open_ = false, wide_ = false, failed_ = false, applied_ = false;
  bool dirty_ = false;  // The page still shows our rows but was left by something else.
  std::uint32_t page_ = 0, resource_ = 0;
  unsigned entryRow_ = 0, shown_ = 0;
  std::size_t category_ = 0, first_ = 0;  // first_: first item on the page.
  Binding binding_ = Binding::kOff;
  std::size_t bindingItem_ = 0;
  unsigned bindingTicks_ = 0;
  std::vector<std::pair<std::string, std::string>> labels_;
  std::vector<std::string> spare_;  // Borrowed text resources, one per row.
  std::uint32_t diagram_ = 0;       // Scene of the pad diagram.
  std::string rowText_;  // Original text of the row used for PC SETTINGS.
  std::unique_ptr<PcSettings> settings_;
};

// Used only on the title's menu thread.
OptionsPage optionsPage;
bool nested = false;

}  // namespace

namespace {

// Settings that only accept a value before the game starts. The registry refuses
// them now, so they go straight to the config file for the next start. Every
// registry save writes the running value again, so this runs after each one.
std::map<std::string, std::string> nextStart;

bool WriteNextStart() {
  if (nextStart.empty()) return true;
  const std::filesystem::path file = REX_PATHS().config_file.Get();
  std::stringstream content;
  {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    content << in.rdbuf();
  }
  auto text = content.str();
  for (const auto& [name, value] : nextStart) {
    auto entry = REX_SETTINGS().Find(name);
    if (!entry) return false;
    const auto dot = name.rfind('.');
    const bool quoted = (*entry)->GetType() == rex::SettingType::kString;
    text = SetTomlValue(text, name.substr(0, dot), name.substr(dot + 1),
                        quoted ? "'" + value + "'" : value);
  }
  auto temporary = file;
  temporary += ".new";
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out << text;
    if (!out.flush()) return false;
  }
  std::error_code error;
  std::filesystem::rename(temporary, file, error);
  if (error) std::filesystem::remove(temporary, error);
  return !error;
}

}  // namespace

PcSettingsBackend RegistryBackend() {
  PcSettingsBackend backend;
  backend.get = [](const std::string& name) -> std::optional<std::string> {
    if (const auto next = nextStart.find(name); next != nextStart.end()) return next->second;
    auto entry = REX_SETTINGS().Find(name);
    if (!entry) return std::nullopt;
    return (*entry)->GetText();
  };
  backend.set = [](const std::string& name, const std::string& text) {
    auto entry = REX_SETTINGS().Find(name);
    if (!entry) return false;
    if ((*entry)->GetConstraints().mode == rex::SettingMode::kInitOnly) {
      if (text == (*entry)->GetText()) nextStart.erase(name);
      else nextStart[name] = text;
      return true;
    }
    return static_cast<bool>(REX_SETTINGS().SetText(rex::SettingLayer::kRuntime, name, text));
  };
  backend.save = [] { return rex::app::SaveSettings() && WriteNextStart(); };
  backend.restartPending = [](const std::string& name) {
    auto entry = REX_SETTINGS().Find(name);
    return nextStart.contains(name) || (entry && (*entry)->IsRestartPending());
  };
  return backend;
}

void FilterOptionsPad(unsigned user, std::byte* state) {
  if (user >= 4) return;
  static std::mutex mutex;
  static std::array<std::uint16_t, 4> previous{}, latched{};
  std::lock_guard lock(mutex);
  const auto half = [state](unsigned i) {
    return static_cast<std::uint16_t>(std::to_integer<unsigned>(state[i]) << 8 |
                                      std::to_integer<unsigned>(state[i + 1]));
  };
  unsigned buttons = half(4);
  const unsigned capture = captured.load();
  const auto x = static_cast<std::int16_t>(half(8));
  unsigned seen = buttons;
  if (capture & kLeft) seen |= x < -20000 ? kLeft : x > 20000 ? kRight : 0;
  pressed.fetch_or(static_cast<std::uint16_t>(seen & ~previous[user] & capture));
  previous[user] = static_cast<std::uint16_t>(seen);
  // A captured button stays hidden until its release. Otherwise the press that
  // leaves PC settings would also close the original page.
  latched[user] = static_cast<std::uint16_t>((latched[user] | capture) & buttons);
  buttons &= ~(capture | latched[user]);
  if (user == 0 && injectA.load() > 0) {
    // Three released reads, then a held press for the original row.
    if (injectA.fetch_sub(1) <= 9) buttons |= kA;
  }
  state[4] = std::byte((buttons >> 8) & 255);
  state[5] = std::byte(buttons & 255);
  if (capture & kLeft) state[8] = state[9] = std::byte{0};
}

}  // namespace driversf

REX_HOOK_RAW(sub_824FB730) {
  using namespace driversf;
  const auto context = ctx.r3.u32, end = ctx.r5.u32, argc = ctx.r6.u32;
  __imp__sub_824FB730(ctx, base);
  TRACE_OWN_HOOK("UpdateTextResource");
  auto* memory = REX_GUEST_MEMORY();
  if (nested || !memory || argc != 3 || end < 48) return;
  // The second of three 16-byte cells is the resource reference.
  const auto reference = Word(*memory, end - 28);
  if (Word(*memory, end - 32) != kReferenceCell || Word(*memory, reference) != kTextResource ||
      Word(*memory, reference + 8) < 0x10000) {
    return;
  }
  const auto name = Text(*memory, Word(*memory, reference + 12));
  if (name != "Options_Vibration_Button_Label") return;
  nested = true;
  const auto result = ctx.r3.u64;
  const auto page = Word(*memory, reference + 8);
  if (Caller call(ctx, base, *memory, context, page); call) {
    optionsPage.Opened(call, *memory, page, Word(*memory, reference + 4));
  }
  ctx.r3.u64 = result;
  nested = false;
}

// The pad diagram is a component with its own scene, which only its own script
// knows. Remember that scene when the script shows the diagram.
REX_HOOK_RAW(sub_824FC668) {
  using namespace driversf;
  const auto context = ctx.r3.u32, end = ctx.r5.u32, argc = ctx.r6.u32;
  __imp__sub_824FC668(ctx, base);
  TRACE_OWN_HOOK("SetObjectVisible");
  auto* memory = REX_GUEST_MEMORY();
  if (nested || !memory || argc < 3 || argc > 4 || end < 64) return;
  const auto object = end - argc * 16 + 16;
  const auto reference = Word(*memory, object + 4);
  if (Word(*memory, object) != kReferenceCell || Word(*memory, reference) != kObject ||
      Text(*memory, Word(*memory, reference + 12)) != kPadImage) {
    return;
  }
  nested = true;
  const auto result = ctx.r3.u64;
  if (Caller call(ctx, base, *memory, context, Word(*memory, reference + 8)); call) {
    optionsPage.DiagramScene(call.Scene());
  }
  ctx.r3.u64 = result;
  nested = false;
}

// Per-frame update of one menu instance, in r3. The global holds the instance
// that is being updated, which the title's own callers set around scripts.
REX_HOOK_RAW(sub_824CE670) {
  using namespace driversf;
  constexpr std::uint32_t kCurrentMenu = 0x82B208BC;
  auto* memory = REX_GUEST_MEMORY();
  const auto menu = ctx.r3.u32;
  // Text changed before the update would miss this frame's layout pass, which
  // leaves it aligned for the old width.
  __imp__sub_824CE670(ctx, base);
  const auto result = ctx.r3.u64;
  if (memory && !nested && optionsPage.Open() && menu == optionsPage.Page()) {
    const auto previous = Word(*memory, kCurrentMenu);
    const auto setCurrent = [&](std::uint32_t value) {
      if (auto span = memory->GetWritableSpan(kCurrentMenu, 4)) Store(span->data(), value);
    };
    nested = true;
    setCurrent(menu);
    if (Caller call(ctx, base, *memory, 0, menu); call) optionsPage.Tick(call, *memory);
    setCurrent(previous);
    nested = false;
  }
  ctx.r3.u64 = result;
}
