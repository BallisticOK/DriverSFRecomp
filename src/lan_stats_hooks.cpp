// LAN mode: answers the title's requests for the player's multiplayer progress
// from a local file. The title waits for this answer before it opens a lobby.
#include "generated/default/DriverSFRecomp_funcs.h"
#include "lan_guest.h"
#include "lan_identity.h"
#include "lan_stats.h"
#include <rex/logging/logger.h>

#include <mutex>
#include <vector>

using namespace driversf;
using namespace driversf::lan;

namespace {

struct Request {
  std::uint32_t id = 0;
  std::vector<StatKey> keys;
};

// A list in the title: end marker at `end`, first entry at end + 4, next entry
// at entry + 4, data at entry + 8.
template <typename F>
void ForEachEntry(std::uint32_t end, F&& visit) {
  auto entry = ReadNumber<std::uint32_t>(end + 4);
  for (int i = 0; entry && entry != end && i < 4096; ++i, entry = ReadNumber<std::uint32_t>(entry + 4)) visit(entry);
}

std::uint32_t GuestBlock() {
  static const std::uint32_t block = [] {
    auto made = REX_GUEST_MEMORY()->Allocate(128 * 1024, 4096, rex::kernel::GuestProtect::kReadWrite);
    return made ? *made : 0u;
  }();
  return block;
}

// Who asked: 1 is the title's scripts. They get one message for each value and wait
// until all have come, so they also need an answer for values never stored.
// The other askers keep their own starting value for anything missing.
std::uint32_t AskerOf(std::uint32_t manager, std::uint32_t id) {
  const auto end = manager + 2280;
  auto entry = ReadNumber<std::uint32_t>(manager + 2284);
  for (int i = 0; entry && entry != end && i < 4096; ++i, entry = ReadNumber<std::uint32_t>(entry + 4)) {
    if (ReadNumber<std::uint32_t>(entry + 12) == id) return ReadNumber<std::uint32_t>(entry + 16);
  }
  return 0;
}

std::mutex mutex;
std::vector<Request> waiting;
thread_local bool requesting = false;

StatStore& Store() {
  static auto* store = new StatStore(OnlineDataFolder() / "online_stats.txt");
  return *store;
}

}  // namespace

// RequestStats(manager, kind). Needs the publisher login object only for the
// player number stored in it.
REX_EXTERN(__imp__sub_829AAE60);
REX_HOOK_RAW(sub_829AAE60) {
  requesting = LanEnabled();
  __imp__sub_829AAE60(ctx, base);
  requesting = false;
}

REX_EXTERN(__imp__sub_82988BC0);
REX_HOOK_RAW(sub_82988BC0) {
  __imp__sub_82988BC0(ctx, base);
  if (!requesting || ctx.r3.u32 != 0) return;
  const auto player = GuestBlock();
  WriteNumber(player + 8, static_cast<std::uint32_t>(OnlineId(0)));
  ctx.r3.u64 = player;
}

// SendStatRequest(client, wanted stats, players, request id)
REX_EXTERN(__imp__sub_8298ABB0);
REX_HOOK_RAW(sub_8298ABB0) {
  if (!LanEnabled()) {
    __imp__sub_8298ABB0(ctx, base);
    return;
  }
  Request request{ctx.r6.u32, {}};
  ForEachEntry(ctx.r4.u32 + 492, [&](std::uint32_t e) {
    request.keys.push_back({ReadNumber<std::uint32_t>(e + 8), ReadNumber<std::uint32_t>(e + 12)});
  });
  std::lock_guard lock(mutex);
  waiting.push_back(std::move(request));
}

// UpdateStats(manager) runs every frame. Answers are given here and not inside
// the request, because the title expects them later.
REX_EXTERN(__imp__sub_829BB540);
REX_EXTERN(__imp__sub_829BB5F0);
REX_HOOK_RAW(sub_829BB540) {
  if (LanEnabled()) {
    std::vector<Request> ready;
    {
      std::lock_guard lock(mutex);
      ready.swap(waiting);
    }
    for (const auto& request : ready) {
      constexpr std::uint32_t kList = 2644, kEntry = 24, kMaxEntries = 4096;
      const auto answer = GuestBlock() + 64, end = answer + kList;
      const bool script = AskerOf(ctx.r3.u32, request.id) == 1;
      std::uint32_t last = end, count = 0, unknown = 0;
      for (const auto& key : request.keys) {
        auto value = Store().Get(key);
        if (!value) ++unknown;
        if (!value && script) value = StatValue{};
        if (!value || count == kMaxEntries) continue;
        const auto entry = end + 16 + kEntry * count++;
        const std::uint32_t fields[] = {last, end, key.first, key.second, value->type, value->bits};
        for (std::uint32_t i = 0; i < 6; ++i) WriteNumber(entry + 4 * i, fields[i]);
        WriteNumber(last + 4, entry);
        last = entry;
      }
      WriteNumber(end, last);
      if (!count) WriteNumber(end + 4, end);
      REXLOG_INFO("LAN: progress request {}: {} of {} values known", request.id,
                  request.keys.size() - unknown, request.keys.size());
      auto call = ctx;
      call.r4.u64 = answer;
      call.r5.u64 = request.id;
      __imp__sub_829BB5F0(call, base);
    }
  }
  __imp__sub_829BB540(ctx, base);
}

// SendStats(client, manager, flag). The caller empties the list afterwards.
REX_EXTERN(__imp__sub_82991BA8);
REX_HOOK_RAW(sub_82991BA8) {
  if (!LanEnabled()) {
    __imp__sub_82991BA8(ctx, base);
    return;
  }
  std::uint32_t count = 0;
  ForEachEntry(ctx.r4.u32 + 1516, [&](std::uint32_t e) {
    const StatKey key{ReadNumber<std::uint32_t>(e + 8), ReadNumber<std::uint32_t>(e + 12)};
    const StatValue value{ReadNumber<std::uint32_t>(e + 20), ReadNumber<std::uint32_t>(e + 24)};
    REXLOG_DEBUG("LAN: progress {}/{} rule {} type {} value {:X}", key.first, key.second,
                 ReadNumber<std::uint32_t>(e + 16), value.type, value.bits);
    count += Store().Set(key, value);
  });
  if (count && !Store().Save()) REXLOG_ERROR("LAN: the multiplayer progress could not be saved");
  REXLOG_INFO("LAN: {} progress values saved", count);
}
