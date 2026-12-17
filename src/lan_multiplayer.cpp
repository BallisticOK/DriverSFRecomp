// LAN multiplayer, opt-in. Set DRIVERSF_LAN=1 to enable it.
//
// The title only opens its multiplayer menu for a player who is signed in to
// the console's online service. The SDK has no such service, so in LAN mode the
// local profile is reported as signed in. Nothing here contacts a remote server.
#include "generated/default/DriverSFRecomp_funcs.h"
#include "lan_address.h"
#include "lan_config.h"
#include "lan_guest.h"
#include "lan_identity.h"
#include <rex/logging/logger.h>

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <format>
#include <map>
#include <mutex>
#include <string>
#include <string_view>

namespace {

using namespace driversf;

constexpr std::uint32_t kSignedInToLive = 2;

// Guest copy of a setting. The title keeps the pointer, so it is never freed.
std::uint32_t GuestSetting(const std::string& section, const std::string& key) {
  static std::mutex mutex;
  static std::map<std::string, std::uint32_t> known;
  static std::uint32_t page = 0, used = 0;
  constexpr std::uint32_t kPage = 64 * 1024;
  std::lock_guard lock(mutex);
  const auto name = section + "." + key;
  if (auto it = known.find(name); it != known.end()) return it->second;
  auto* memory = REX_GUEST_MEMORY();
  if (!memory) return 0;
  if (!page) {
    auto block = memory->Allocate(kPage, 4096, rex::kernel::GuestProtect::kReadWrite);
    if (!block) return 0;
    page = *block;
  }
  const std::string value = driversf::LanOnlineSetting(section, key);
  const auto size = static_cast<std::uint32_t>(value.size() + 1);
  if (used + size > kPage) return 0;
  auto out = memory->GetWritableSpan(page + used, size);
  if (!out) return 0;
  std::memcpy(out->data(), value.data(), value.size());
  (*out)[value.size()] = std::byte{0};
  const auto address = page + used;
  used += size;
  known.emplace(name, address);
  REXLOG_INFO("LAN: setting {} = \"{}\"", name, value);
  return address;
}

}  // namespace

// GetOnlineSetting(config, section, key) returns a string, or null when the
// configuration was not downloaded. Several callers do not check for null.
REX_EXTERN(__imp__sub_82989828);
REX_HOOK_RAW(sub_82989828) {
  const auto section = ctx.r4.u32, key = ctx.r5.u32;
  __imp__sub_82989828(ctx, base);
  if (LanEnabled() && ctx.r3.u32 == 0) ctx.r3.u64 = GuestSetting(ReadString(section), ReadString(key));
}

// SetOnlineStatus(service, status): 1 connected, 2 connecting, 3 failed.
// The title reaches 3 when it cannot log in to its publisher's server. LAN play
// does not need that server, so with a working network the step succeeds.
REX_EXTERN(__imp__sub_82992EB0);
REX_HOOK_RAW(sub_82992EB0) {
  if (LanEnabled()) {
    const auto status = ctx.r4.u32;
    if (status == 3 && driversf::QueryLanAddress().connected) ctx.r4.u64 = 1;
    REXLOG_INFO("LAN: online status {} -> {} from {:08X}", status, ctx.r4.u32, static_cast<std::uint32_t>(ctx.lr));
  }
  __imp__sub_82992EB0(ctx, base);
}

// ReportConnectionProblem(reporter, problem): 1 cable, 2 not signed in, 4 publisher server.
REX_EXTERN(__imp__sub_829B5248);
REX_HOOK_RAW(sub_829B5248) {
  if (LanEnabled()) {
    REXLOG_INFO("LAN: connection problem {} from {:08X}", ctx.r4.u32, static_cast<std::uint32_t>(ctx.lr));
    if (ctx.r4.u32 == 4 && driversf::QueryLanAddress().connected) return;
  }
  __imp__sub_829B5248(ctx, base);
}

// IsPassportRequired(). The title's own answer "no" skips the retired activation
// service, and the activation state itself is not changed.
REX_EXTERN(__imp__sub_8298BDD8);
REX_HOOK_RAW(sub_8298BDD8) {
  __imp__sub_8298BDD8(ctx, base);  // Called every frame, so not logged.
  if (!LanEnabled()) return;
  ctx.r3.u64 = 0;
}

// XUserGetSigninState(user)
REX_EXTERN(__imp__sub_822E1A28);
REX_HOOK_RAW(sub_822E1A28) {
  const auto caller = static_cast<std::uint32_t>(ctx.lr);
  __imp__sub_822E1A28(ctx, base);
  if (LanEnabled()) REXLOG_INFO("LAN: signin state {} from {:08X}", ctx.r3.u32, caller);
  if (LanEnabled() && ctx.r3.u32 == 1) ctx.r3.u64 = kSignedInToLive;
}

// XUserCheckPrivilege(user, privilege, result)
REX_EXTERN(__imp__sub_822E1A38);
REX_HOOK_RAW(sub_822E1A38) {
  const auto result = ctx.r5.u32;
  const auto privilege = ctx.r4.u32;
  __imp__sub_822E1A38(ctx, base);
  if (!LanEnabled()) return;
  REXLOG_INFO("LAN: privilege {} granted", privilege);
  WriteNumber<std::uint32_t>(result, 1);
  ctx.r3.u64 = 0;
}

// XUserGetSigninInfo(user, flags, info)
REX_EXTERN(__imp__sub_822E22F8);
REX_HOOK_RAW(sub_822E22F8) {
  const auto user = ctx.r3.u32, info = ctx.r5.u32;
  if (LanEnabled()) REXLOG_INFO("LAN: signin info from {:08X}", static_cast<std::uint32_t>(ctx.lr));
  __imp__sub_822E22F8(ctx, base);
  if (!LanEnabled() || ctx.r3.u32 != 0 || !info) return;
  // XUSER_SIGNIN_INFO: id, flags, state, guest number, sponsor, name[16].
  WriteNumber(info, OnlineId(user));
  WriteNumber<std::uint32_t>(info + 12, kSignedInToLive);
  WritePlayerName(info + 24, 16, user);
}

// XNetGetEthernetLinkStatus()
REX_EXTERN(__imp__sub_82416A18);
REX_HOOK_RAW(sub_82416A18) {
  __imp__sub_82416A18(ctx, base);
  constexpr std::uint32_t kActive = 0x01, k100Mbps = 0x02, kFullDuplex = 0x08;
  if (LanEnabled()) ctx.r3.u64 = driversf::QueryLanAddress().connected ? kActive | k100Mbps | kFullDuplex : 0;
}

// NetzTrace(level, format, ...). The network library's own trace calls; the
// retail title drops them. Shown only with DRIVERSF_LAN_TRACE=1, as they can
// include session identifiers.
REX_EXTERN(__imp__sub_8237B8D0);
REX_HOOK_RAW(sub_8237B8D0) {
  static const bool trace = std::getenv("DRIVERSF_LAN_TRACE") != nullptr;
  if (LanEnabled() && trace) {
    const auto format = ReadString(ctx.r4.u32, 200);
    const std::uint64_t values[] = {ctx.r5.u64, ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
    std::string text;
    unsigned next = 0;
    for (std::size_t i = 0; i < format.size(); ++i) {
      if (format[i] != '%') {
        text += format[i];
        continue;
      }
      while (++i < format.size() && !std::isalpha(static_cast<unsigned char>(format[i])) && format[i] != '%') {}
      while (i < format.size() && (format[i] == 'l' || format[i] == 'h' || format[i] == 'I')) ++i;
      if (i >= format.size() || format[i] == '%') continue;
      const auto value = next < std::size(values) ? values[next] : 0;
      ++next;
      const auto word = static_cast<std::uint32_t>(value);
      if (format[i] == 's') text += ReadString(word, 160);
      else if (format[i] == 'd' || format[i] == 'i') text += std::to_string(static_cast<std::int32_t>(word));
      else if (format[i] == 'u') text += std::to_string(word);
      else text += std::format("{:X}", value);
    }
    while (!text.empty() && text.back() == '\n') text.pop_back();
    REXLOG_INFO("NETZ {}: {} [{:08X}]", ctx.r3.u32, text, static_cast<std::uint32_t>(ctx.lr));
  }
  __imp__sub_8237B8D0(ctx, base);
}

// XUserGetXUID(user, id)
REX_EXTERN(__imp__sub_822E1B50);
REX_HOOK_RAW(sub_822E1B50) {
  const auto user = ctx.r3.u32, out = ctx.r4.u32;
  __imp__sub_822E1B50(ctx, base);
  if (LanEnabled() && ctx.r3.u32 == 0) WriteNumber(out, OnlineId(user));
}

// XUserGetName(user, buffer, size)
REX_EXTERN(__imp__sub_822E1A20);
REX_HOOK_RAW(sub_822E1A20) {
  const auto user = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32;
  __imp__sub_822E1A20(ctx, base);
  if (LanEnabled() && ctx.r3.u32 == 0) WritePlayerName(out, size, user);
}
