// Match data from other players. The title waits for "any" of its eight socket events,
// but the runtime hands that flag to a kernel wait where 0 means "all", so the wait
// never ended and the title never read what it had received.
#include "generated/default/DriverSFRecomp_funcs.h"

// WSAWaitForMultipleEvents(count, events, all, timeout, alertable)
REX_EXTERN(__imp__sub_82417288);
REX_HOOK_RAW(sub_82417288) {
  ctx.r5.u64 = ctx.r5.u32 == 0 ? 1 : 0;  // Kernel wait type: 0 is all, 1 is any.
  __imp__sub_82417288(ctx, base);
}
