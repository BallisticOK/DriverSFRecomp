// Turns the title's "Find Public Match" page into a list of open servers. The page
// draws its rows from a table of playlists; while it is open, that table holds our
// rows. Everything on screen is drawn by the title.
#include "generated/default/DriverSFRecomp_funcs.h"
#include "lan_guest.h"
#include "lan_sessions.h"
#include "server_list.h"
#include <rex/logging/logger.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <format>
#include <memory>
#include <string>
#include <string_view>

REX_EXTERN(__imp__sub_82815118);  // Opened(page): draws all rows and selects the first
REX_EXTERN(__imp__sub_82814B00);  // Selected(page, row): draws the details
REX_EXTERN(__imp__sub_8280F870);  // Update(page), every frame
REX_EXTERN(__imp__sub_8281B8D8);  // Pressed(page, ...)
REX_EXTERN(__imp__sub_82809CA8);  // Closed(page), shared with other pages
REX_EXTERN(__imp__sub_82175308);  // Returns the title's global object
REX_EXTERN(__imp__sub_828256D0);  // Finds a screen by name
REX_EXTERN(__imp__sub_82832090);  // SetVisible(screen, name, visible)
REX_EXTERN(__imp__sub_82A26690);  // TextOf(table, id): UTF-16 text of a translated string
REX_EXTERN(__imp__sub_827BDF80);  // Update(watch) of the players' input, every frame
REX_EXTERN(__imp__sub_828C3E50);  // Script function print(state)

using namespace driversf;
using namespace driversf::lan;

namespace {

// In the mission manager. Entry: name, description, ..., +36 twenty mode flags.
constexpr std::uint32_t kManager = 920, kSelected = 5064, kTable = 5084, kCount = 5532, kEntry = 56, kMaxEntries = 8;
// The title's text fields hold 15 to 19 characters. Longer texts must come from its
// translations as "ID:<number>", so our rows use numbers the title does not have.
constexpr std::uint32_t kTextSize = 320, kFirstText = 99000000, kTexts = kMaxEntries * 2, kIdSize = 16;
// Memory block: the "ID:" strings, one sprite name, then the texts.
constexpr std::uint32_t kNameAt = kTexts * kIdSize, kTextsAt = 512;
// Seconds the title keeps a match open without enough players.
constexpr float kTitleWait = 120.0f, kServerWait = 1.0e8f;

// Used only on the title's menu thread.
struct Page {
  std::uint32_t page = 0, row = 0;
  bool ours = false;  // The table holds our rows.
  std::array<std::uint8_t, kEntry * kMaxEntries> original{};
  std::uint32_t originalCount = 0;
  std::unique_ptr<ServerList> list;
  std::chrono::steady_clock::time_point checked{};
};
Page state;

std::uint32_t Manager(const PPCContext& ctx, std::uint8_t* base) {
  auto call = ctx;
  call.r1.u64 = (ctx.r1.u32 - 256) & ~15u;
  __imp__sub_82175308(call, base);
  return ReadNumber<std::uint32_t>(call.r3.u32 + kManager);
}

void Call(void (*function)(PPCContext&, std::uint8_t*), const PPCContext& ctx, std::uint8_t* base, std::uint32_t r3,
          std::uint32_t r4 = 0) {
  auto call = ctx;
  call.r1.u64 = (ctx.r1.u32 - 256) & ~15u;
  call.r3.u64 = r3;
  call.r4.u64 = r4;
  function(call, base);
}

bool TakeOriginal(std::uint32_t manager) {
  if (state.ours) return true;
  state.originalCount = ReadNumber<std::uint32_t>(manager + kCount);
  if (state.originalCount < 1 || state.originalCount > kMaxEntries) return false;
  if (!ReadGuest(manager + kTable, state.original)) return false;
  if (!state.list) {
    std::vector<ServerMode> modes;
    for (std::uint32_t i = 0; i < state.originalCount; ++i) {
      const auto entry = manager + kTable + kEntry * i;
      modes.push_back({ReadString(ReadNumber<std::uint32_t>(entry)), ReadString(ReadNumber<std::uint32_t>(entry + 4), 120)});
    }
    state.list = std::make_unique<ServerList>(std::move(modes));
  }
  return true;
}

std::uint32_t Memory() {
  static const std::uint32_t memory = [] {
    auto made = REX_GUEST_MEMORY()->Allocate(8192, 4096, rex::kernel::GuestProtect::kReadWrite);
    if (!made) return 0u;
    for (std::uint32_t i = 0; i < kTexts; ++i) {
      const auto id = std::format("ID:{}", kFirstText + i);
      WriteGuest(*made + kIdSize * i, {reinterpret_cast<const std::uint8_t*>(id.c_str()), id.size() + 1});
    }
    return *made;
  }();
  return memory;
}

// The title's own font has capitals only.
void PutText(std::uint32_t memory, std::uint32_t index, const std::string& text) {
  std::array<std::uint8_t, kTextSize> wide{};
  const auto length = std::min<std::size_t>(text.size(), kTextSize / 2 - 1);
  for (std::size_t i = 0; i < length; ++i) {
    const char c = text[i];
    wide[2 * i + 1] = static_cast<std::uint8_t>(c >= 'a' && c <= 'z' ? c - 32 : c);
  }
  WriteGuest(memory + kTextsAt + kTextSize * index, wide);
}

void PutRows(std::uint32_t manager) {
  const auto memory = Memory();
  if (!memory) return;
  const auto& rows = state.list->Rows();
  const auto count = static_cast<std::uint32_t>(std::min<std::size_t>(rows.size(), ServerList::kRows));
  for (std::uint32_t i = 0; i < count; ++i) {
    const auto source = std::clamp(rows[i].playlist, 1u, state.originalCount) - 1;
    std::array<std::uint8_t, kEntry> entry;
    std::copy_n(state.original.begin() + source * kEntry, kEntry, entry.begin());
    // No row is locked behind a player level.
    std::fill_n(entry.begin() + 16, 4, std::uint8_t{0});
    // Rows that are not about a match have no modes to show.
    if (rows[i].kind != ServerRow::Kind::kServer && rows[i].kind != ServerRow::Kind::kMode)
      std::fill(entry.begin() + 36, entry.end(), std::uint8_t{0});
    WriteGuest(manager + kTable + kEntry * i, entry);
    PutText(memory, 2 * i, rows[i].title);
    PutText(memory, 2 * i + 1, rows[i].detail);
    WriteNumber(manager + kTable + kEntry * i, memory + kIdSize * (2 * i));
    WriteNumber(manager + kTable + kEntry * i + 4, memory + kIdSize * (2 * i + 1));
  }
  WriteNumber(manager + kCount, count);
  state.ours = true;
}

void PutOriginal(std::uint32_t manager) {
  if (!state.ours) return;
  WriteGuest(manager + kTable, state.original);
  WriteNumber(manager + kCount, state.originalCount);
  state.ours = false;
}

// The page hides the padlock only on rows it uses, so this hides the others.
void HidePadlocks(const PPCContext& ctx, std::uint8_t* base) {
  constexpr std::uint32_t kPageName = 0x820CC8B8, kSetVisible = 0x82832090;
  auto call = ctx;
  call.r1.u64 = (ctx.r1.u32 - 256) & ~15u;
  call.r3.u64 = kPageName;
  __imp__sub_828256D0(call, base);
  const auto screen = call.r3.u32 ? ReadNumber<std::uint32_t>(call.r3.u32 + 40) : 0, memory = Memory();
  if (!screen || !memory || ReadNumber<std::uint32_t>(ReadNumber<std::uint32_t>(screen) + 52) != kSetVisible) return;
  for (auto row = static_cast<std::uint32_t>(state.list->Rows().size()) + 1; row <= ServerList::kRows; ++row) {
    const auto name = std::format("Spr.lock_icon_sprite_main ({})", row + 1);
    WriteGuest(memory + kNameAt, {reinterpret_cast<const std::uint8_t*>(name.c_str()), name.size() + 1});
    call.r3.u64 = screen;
    call.r4.u64 = memory + kNameAt;
    call.r5.u64 = 0;
    __imp__sub_82832090(call, base);
  }
}

// Scripts are Lua 5.1 with 32-bit numbers. Address of the value stored under a text key.
std::uint32_t Field(std::uint32_t value, std::string_view key) {
  if (!value || ReadNumber<std::uint32_t>(value + 4) != 5) return 0;
  const auto table = ReadNumber<std::uint32_t>(value);
  const auto shift = ReadNumber<std::uint8_t>(table + 7);
  const auto nodes = ReadNumber<std::uint32_t>(table + 16);
  if (shift > 16 || !nodes) return 0;
  for (std::uint32_t i = 0; i < 1u << shift; ++i) {
    const auto node = nodes + 20 * i;
    if (ReadNumber<std::uint32_t>(node + 12) != 4) continue;
    const auto text = ReadNumber<std::uint32_t>(node + 8);
    if (ReadNumber<std::uint32_t>(text + 12) == key.size() && ReadString(text + 16, 64) == key) return node;
  }
  return 0;
}

float wantedWait = kTitleWait, currentWait = kTitleWait;

void Redraw(const PPCContext& ctx, std::uint8_t* base, std::uint32_t manager, std::uint32_t row) {
  PutRows(manager);
  Call(__imp__sub_82815118, ctx, base, state.page);
  HidePadlocks(ctx, base);
  state.row = std::min<std::uint32_t>(row, static_cast<std::uint32_t>(state.list->Rows().size()));
  Call(__imp__sub_82814B00, ctx, base, state.page, state.row);
}

}  // namespace

REX_HOOK_RAW(sub_82815118) {
  const auto before = ctx;
  if (LanEnabled()) {
    const auto manager = Manager(ctx, base);
    if (TakeOriginal(manager)) {
      state.page = ctx.r3.u32;
      state.list->Open();
      state.list->Update(OpenServers());
      PutRows(manager);
      REXLOG_INFO("Server list: opened, {} rows", state.list->Rows().size());
    }
  }
  __imp__sub_82815118(ctx, base);
  if (state.ours && before.r3.u32 == state.page) HidePadlocks(before, base);
}

REX_HOOK_RAW(sub_82A26690) {
  const auto id = ctx.r4.u32;
  if (id >= kFirstText && id < kFirstText + kTexts && Memory()) {
    ctx.r3.u64 = Memory() + kTextsAt + kTextSize * (id - kFirstText);
    return;
  }
  __imp__sub_82A26690(ctx, base);
}

// A server somebody opened waits for players for as long as they like. The scripts
// print a line at every change of the match state, which is soon enough.
REX_HOOK_RAW(sub_828C3E50) {
  if (wantedWait != currentWait) {
    const auto wait = Field(Field(ctx.r3.u32 + 68, "phaseManager"), "waitingForPlayersTimeOut");
    if (wait && ReadNumber<std::uint32_t>(wait + 4) == 3) {
      WriteNumber(wait, std::bit_cast<std::uint32_t>(wantedWait));
      currentWait = wantedWait;
      REXLOG_INFO("Server list: waiting time for players set to {} s", wantedWait);
    }
  }
  __imp__sub_828C3E50(ctx, base);
}

REX_HOOK_RAW(sub_82814B00) {
  if (ctx.r3.u32 == state.page) state.row = ctx.r4.u32;
  __imp__sub_82814B00(ctx, base);
}

REX_HOOK_RAW(sub_8280F870) {
  const auto page = ctx.r3.u32;
  __imp__sub_8280F870(ctx, base);
  if (!state.ours || page != state.page) return;
  const auto now = std::chrono::steady_clock::now();
  if (now - state.checked < std::chrono::milliseconds(500)) return;
  state.checked = now;
  const auto result = ctx.r3.u64;
  if (state.list->Update(OpenServers())) Redraw(ctx, base, Manager(ctx, base), state.row);
  ctx.r3.u64 = result;
}

REX_HOOK_RAW(sub_8281B8D8) {
  if (state.ours && ctx.r3.u32 == state.page) {
    const auto manager = Manager(ctx, base);
    std::uint32_t playlist = 1;
    bool opening = false;
    if (state.row == 0) {
      SetSearchScope(SearchScope::kAny);
      REXLOG_INFO("Server list: quick match");
    } else {
      const auto choice = state.list->Press(state.row - 1);
      using Kind = ServerList::Choice::Kind;
      if (choice.kind == Kind::kNothing) return;
      if (choice.kind == Kind::kRedraw) {
        Redraw(ctx, base, manager, state.row);
        return;
      }
      playlist = choice.playlist;
      opening = choice.kind == Kind::kHost;
      SetSearchScope(choice.kind == Kind::kJoin ? SearchScope::kOne : SearchScope::kNone, choice.id);
      REXLOG_INFO("Server list: {}, playlist {}", choice.kind == Kind::kJoin ? "join" : "open a server", playlist);
    }
    wantedWait = opening ? kServerWait : kTitleWait;
    PutOriginal(manager);
    WriteNumber(manager + kSelected, playlist);
  }
  __imp__sub_8281B8D8(ctx, base);
}

REX_HOOK_RAW(sub_82809CA8) {
  if (state.ours && ctx.r3.u32 == state.page) PutOriginal(Manager(ctx, base));
  __imp__sub_82809CA8(ctx, base);
}

// The title removes a player who gives no input for three minutes. That would close a
// server whose owner is waiting for others, so the owner's idle time stays at zero.
REX_HOOK_RAW(sub_827BDF80) {
  if (wantedWait == kServerWait) WriteNumber(ctx.r3.u32 + 1428, 0u);
  __imp__sub_827BDF80(ctx, base);
}
