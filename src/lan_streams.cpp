// How long the title's network library waits for a silent player. The title allows
// two seconds, so one long hitch on somebody's PC broke up the match.
#include "generated/default/DriverSFRecomp_funcs.h"
#include "lan_guest.h"

#include <algorithm>

using namespace driversf;

namespace {
constexpr std::uint32_t kSilence = 10000;  // Milliseconds.
constexpr std::uint32_t kResends = 60;
}  // namespace

// Makes the settings of a connection, held twice, 88 bytes apart: +56 times a packet
// is sent again (20 in the title), +64 milliseconds of silence (5000).
REX_EXTERN(__imp__sub_823492A8);
REX_HOOK_RAW(sub_823492A8) {
  const auto settings = ctx.r3.u32;
  __imp__sub_823492A8(ctx, base);
  if (!LanEnabled()) return;
  for (const auto at : {settings, settings + 88}) {
    WriteNumber(at + 56, kResends);
    WriteNumber(at + 64, kSilence);
  }
}

// SetSilence(result, settings, milliseconds): the title asks for 2000 for its matches.
REX_EXTERN(__imp__sub_82341570);
REX_HOOK_RAW(sub_82341570) {
  if (LanEnabled()) ctx.r5.u64 = std::max(ctx.r5.u32, kSilence);
  __imp__sub_82341570(ctx, base);
}
