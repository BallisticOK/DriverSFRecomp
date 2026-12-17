// DriverSFRecomp - ReXGlue Recompiled Project

#include "generated/default/DriverSFRecomp_funcs.h"
#include <rex/kernel/title_runtime.h>
#include <rex/kernel/guest_memory.h>
#include <rex/kernel/object/kernel_thread.h>
#include <rex/logging/logger.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <optional>
#include <mutex>
#include <vector>
#include "native_menu_settings.h"
#include "native_options.h"
#include "test_control.h"

namespace {
std::atomic<bool> guiObserved{false};
std::uint32_t ReadBE(const std::byte* p) {
  return (std::to_integer<std::uint32_t>(p[0]) << 24) |
         (std::to_integer<std::uint32_t>(p[1]) << 16) |
         (std::to_integer<std::uint32_t>(p[2]) << 8) |
         std::to_integer<std::uint32_t>(p[3]);
}
void WriteBE(std::byte* p, std::uint32_t value) {
  for (unsigned i = 0; i < 4; ++i) p[i] = std::byte((value >> (24 - 8 * i)) & 255);
}
std::optional<std::string> ReadGuestCString(rex::kernel::GuestMemory& memory, std::uint32_t address) {
  if (!address || address > UINT32_MAX - 64) return std::nullopt;
  std::string text;
  for (unsigned i = 0; i < 64; ++i) {
    auto chr = memory.GetReadOnlySpan(address + i, 1);
    if (!chr) return std::nullopt;
    const auto c = std::to_integer<char>((*chr)[0]);
    if (!c) return text;
    text += c;
  }
  return std::nullopt;
}
std::optional<std::string> ReadGuiString(rex::kernel::GuestMemory& memory, const std::byte* arg) {
  auto address = ReadBE(arg + 4);
  const auto type = ReadBE(arg);
  if (type == 8) {
    auto ptr = memory.GetReadOnlySpan(address, 4);
    if (!ptr) return std::nullopt;
    address = ReadBE(ptr->data());
  } else if (type != 7) {
    return std::nullopt;
  }
  return ReadGuestCString(memory, address);
}
bool NativeMenuTraceEnabled() {
  static const bool enabled = [] {
    const char* flag = std::getenv("DRIVERSF_NATIVE_MENU_TRACE");
    return flag && std::string_view(flag) == "1";
  }();
  return enabled;
}
// Opt-in trace of actual menu-script invocations, capped to avoid noisy logs.
// This never changes arguments or forwards data outside the local runtime log.
void TraceGuiCall(const char* callback, PPCContext& ctx, rex::kernel::GuestMemory& memory) {
  guiObserved.store(true, std::memory_order_release);
  if (!NativeMenuTraceEnabled()) return;
  static std::atomic<unsigned> count{0};
  const auto argc = ctx.r6.u32;
  if (!argc || argc > 127 || ctx.r5.u32 < argc * 16) return;
  if (count.fetch_add(1, std::memory_order_relaxed) >= 256) return;
  auto args = memory.GetReadOnlySpan(ctx.r5.u32 - argc * 16, argc * 16);
  if (!args) return;
  std::string summary;
  for (unsigned i = 0; i < std::min(argc, 6u); ++i) {
    const auto* arg = args->data() + i * 16;
    if (i) summary += ", ";
    if (auto value = ReadGuiString(memory, arg)) {
      for (auto& c : *value) if (static_cast<unsigned char>(c) < 32) c = '?';
      summary += '"' + *value + '"';
    } else {
      summary += "type=" + std::to_string(ReadBE(arg)) + ":" + std::to_string(ReadBE(arg + 4));
    }
  }
  REXLOG_INFO("NativeMenu trace: {} argc={} [{}]", callback, argc, summary);
}
bool TryFrameLimitMessage(PPCContext& ctx, rex::kernel::GuestMemory& memory) {
  const auto end = ctx.r5.u32;
  const auto context = ctx.r3.u32;
  if (ctx.r6.u32 == 4 && end >= 64 && context && context <= UINT32_MAX - 44) {
    auto args = memory.GetReadOnlySpan(end - 64, 64);
    if (args) {
      auto command = ReadGuiString(memory, args->data() + 32);
      if (command && *command == driversf::kFrameLimitMessage) {
        auto result = memory.GetWritableSpan(context + 36, 8);
        if (result) {
          auto value = ReadGuiString(memory, args->data() + 48);
          const int applied = value ? driversf::FrameLimitMessage(*value) : -1;
          WriteBE(result->data(), 1);  // Integer result tag in the original GUI ABI.
          WriteBE(result->data() + 4, static_cast<std::uint32_t>(applied));
          ctx.r3.u32 = static_cast<std::uint32_t>(applied);
          REXLOG_INFO("NativeMenu: frame limit command result {}", applied);
          return true;
        }
      }
    }
  }
  return false;
}
}  // namespace

// Record changes to the original XInput result before any smoke injection.
// The SDK defines a 16-byte, big-endian X_INPUT_STATE; only pad data is logged.
static void TracePadState(unsigned user, unsigned status, unsigned output) {
  static const bool enabled = [] {
    const auto* flag = std::getenv("DRIVERSF_INPUT_TRACE");
    return flag && std::string_view(flag) == "1";
  }();
  if (!enabled || (user >= 4 && user != 255)) return;
  struct State { unsigned status = UINT32_MAX; std::array<std::byte, 12> pad{}; };
  static std::array<State, 5> previous{};
  static std::mutex mutex;
  static unsigned count = 0;
  State next;
  next.status = status;
  if (status == 0 && output) {
    auto* memory = REX_GUEST_MEMORY();
    if (!memory) return;
    auto bytes = memory->GetReadOnlySpan(output, 16);
    if (!bytes) return;
    std::copy_n(bytes->data() + 4, 12, next.pad.begin());
  }
  std::lock_guard lock(mutex);
  auto& last = previous[user == 255 ? 4 : user];
  if (count >= 256 || (last.status == next.status && last.pad == next.pad)) return;
  last = next;
  ++count;
  auto byte = [&](unsigned i) { return std::to_integer<unsigned>(next.pad[i]); };
  auto axis = [&](unsigned i) { return static_cast<std::int16_t>((byte(i) << 8) | byte(i + 1)); };
  REXLOG_INFO("Input trace: user={} status={:08X} buttons={:04X} lt={} rt={} lx={} ly={} rx={} ry={}",
              user, status, (byte(0) << 8) | byte(1), byte(2), byte(3), axis(4), axis(6), axis(8), axis(10));
}

// Replace a slot's result with the automation pad when one is connected there.
static bool ApplyTestPad(PPCContext& ctx, unsigned user, unsigned output) {
  if (!driversf::TestControlActive()) return false;
  const auto pad = driversf::ReadTestPad((user & 0xFF) == 0xFF ? 0 : user);
  if (!pad) return false;
  if (output) {
    auto* memory = REX_GUEST_MEMORY();
    if (!memory) return false;
    auto state = memory->GetWritableSpan(output, 16);
    if (!state) return false;
    auto* out = state->data();
    WriteBE(out, pad->packet);
    out[4] = std::byte(pad->buttons >> 8);
    out[5] = std::byte(pad->buttons & 255);
    out[6] = std::byte(pad->leftTrigger);
    out[7] = std::byte(pad->rightTrigger);
    for (unsigned i = 0; i < 4; ++i) {
      const auto axis = static_cast<std::uint16_t>(pad->axes[i]);
      out[8 + i * 2] = std::byte(axis >> 8);
      out[9 + i * 2] = std::byte(axis & 255);
    }
  }
  ctx.r3.u32 = 0;
  return true;
}

// XInputGetCapabilities(user, flags, capabilities). The title uses it to find
// connected pads, so an automation pad must answer here as well.
REX_EXTERN(__imp__sub_822E2AB8);
REX_HOOK_RAW(sub_822E2AB8) {
  const auto user = ctx.r3.u32;
  const auto output = ctx.r5.u32;
  __imp__sub_822E2AB8(ctx, base);
  if (!output || !driversf::TestControlActive() || !driversf::ReadTestPad((user & 0xFF) == 0xFF ? 0 : user)) return;
  auto* memory = REX_GUEST_MEMORY();
  if (!memory) return;
  auto caps = memory->GetWritableSpan(output, 20);
  if (!caps) return;
  std::fill(caps->begin(), caps->end(), std::byte{0});
  (*caps)[0] = std::byte{1};  // Gamepad type and subtype.
  (*caps)[1] = std::byte{1};
  std::fill(caps->begin() + 4, caps->begin() + 20, std::byte{0xFF});
  ctx.r3.u32 = 0;
}

// Isolated, explicitly enabled smoke input. No host keyboard or focus required.
REX_EXTERN(__imp__sub_822E2AC0);
REX_HOOK_RAW(sub_822E2AC0) {
  const auto user = ctx.r3.u32;
  const auto output = ctx.r4.u32;
  __imp__sub_822E2AC0(ctx, base);
  TracePadState(user, ctx.r3.u32, output);
  const bool automated = ApplyTestPad(ctx, user, output);
  if (auto* memory = REX_GUEST_MEMORY(); memory && ctx.r3.u32 == 0 && output) {
    if (auto state = memory->GetWritableSpan(output, 16)) {
      driversf::FilterOptionsPad((user & 0xFF) == 0xFF ? 0 : user, state->data());
    }
  }
  if (automated) return;
  struct Step { unsigned seconds; unsigned buttons; };
  static const auto steps = [] {
    std::vector<Step> result;
    const char* spec = std::getenv("DRIVERSF_SMOKE_PAD");
    if (!spec) return result;
    std::string_view remaining(spec);
    while (!remaining.empty()) {
      auto comma = remaining.find(',');
      auto item = remaining.substr(0, comma);
      auto colon = item.find(':');
      unsigned sec = 0, buttons = 0;
      if (colon == item.npos) return std::vector<Step>{};
      auto a = std::from_chars(item.data(), item.data()+colon, sec);
      auto b = std::from_chars(item.data()+colon+1, item.data()+item.size(), buttons, 16);
      if (a.ec != std::errc{} || a.ptr != item.data()+colon || b.ec != std::errc{} || b.ptr != item.data()+item.size() || sec > 600 || buttons > 65535) return std::vector<Step>{};
      result.push_back({sec, buttons});
      if (comma == remaining.npos) break;
      remaining.remove_prefix(comma+1);
    }
    return result;
  }();
  if (steps.empty() || user != 0 || !output || !guiObserved.load(std::memory_order_acquire)) return;
  static const auto start = std::chrono::steady_clock::now();
  auto* memory = REX_GUEST_MEMORY();
  if (!memory) return;
  auto state = memory->GetWritableSpan(output, 16);
  if (!state) return;
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
  unsigned buttons = 0, packet = 1;
  for (const auto& step : steps) {
    const auto delta = elapsed - static_cast<long long>(step.seconds)*1000;
    if (delta >= 0) ++packet;
    if (delta >= 300) ++packet;
    if (delta >= 0 && delta < 300) buttons |= step.buttons;
  }
  static std::atomic<unsigned> previous{0};
  if (previous.exchange(buttons) != buttons) REXLOG_INFO("NativeMenu smoke pad: buttons={:04X} elapsed={}ms", buttons, elapsed);
  std::fill(state->begin(), state->end(), std::byte{0});
  WriteBE(state->data(), packet);
  (*state)[4] = std::byte(buttons >> 8);
  (*state)[5] = std::byte(buttons & 255);
  ctx.r3.u32 = 0;
}

// Xbox 360 build 5553087E / 2F510839: the native GUI UserMessage callback.
// The original function consumes four or more 16-byte script arguments.
// Only the new, exact namespaced command is handled here. Every existing title
// message is forwarded unchanged. No menu resource is modified by this hook.
REX_EXTERN(__imp__sub_824F8790);
REX_HOOK_RAW(sub_824F8790) {
  if (auto* memory = REX_GUEST_MEMORY(); memory) {
    TraceGuiCall("UserMessage", ctx, *memory);
    if (TryFrameLimitMessage(ctx, *memory)) return;
  }
  __imp__sub_824F8790(ctx, base);
}

REX_EXTERN(__imp__sub_824F8968);
REX_HOOK_RAW(sub_824F8968) {
  if (auto* memory = REX_GUEST_MEMORY(); memory) TraceGuiCall("ChangePage", ctx, *memory);
  __imp__sub_824F8968(ctx, base);
}

// Native scene loader used by the original pause menu, including Options.
// Keep page transitions independent of the high-frequency script event trace.
REX_EXTERN(__imp__sub_824CD048);
REX_HOOK_RAW(sub_824CD048) {
  if (NativeMenuTraceEnabled()) {
    static std::atomic<unsigned> pages{0};
    if (auto* memory = REX_GUEST_MEMORY(); memory && pages.load(std::memory_order_relaxed) < 256) {
      if (auto name = ReadGuestCString(*memory, ctx.r4.u32); name && !name->empty() &&
          std::all_of(name->begin(), name->end(), [](unsigned char c) { return c >= 32 && c < 127; })) {
        pages.fetch_add(1, std::memory_order_relaxed);
        REXLOG_INFO("NativeMenu page: {} mode={} arg6={} arg7={}", *name, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
      }
    }
  }
  __imp__sub_824CD048(ctx, base);
}

// Opt-in smoke test: build the original GUI's observed argument layout in an
// isolated guest allocation and exercise the exact dispatch implementation.
bool driversf::NativeMenuSelfTest(rex::kernel::TitleRuntime& title) {
  auto& memory = title.GetGuestMemory();
  const auto allocation = memory.Allocate(4096, 4096, rex::kernel::GuestProtect::kReadWrite);
  if (!allocation) return false;
  const auto address = *allocation;
  auto page = memory.GetWritableSpan(address, 256);
  if (!page) {
    (void)memory.Free(address);
    return false;
  }
  std::fill(page->begin(), page->end(), std::byte{0});
  auto* data = page->data();
  const auto old = driversf::FrameLimitMessage("get");
  auto invoke = [&](std::string_view key, std::string_view value, int expected) {
    std::fill(data + 128, data + 256, std::byte{0});
    std::memcpy(data + 128, key.data(), key.size());
    std::memcpy(data + 192, value.data(), value.size());
    WriteBE(data + 32, 7);
    WriteBE(data + 36, address + 128);
    WriteBE(data + 48, 7);
    WriteBE(data + 52, address + 192);
    PPCContext ctx{};
    ctx.r3.u32 = address + 64;
    ctx.r5.u32 = address + 64;
    ctx.r6.u32 = 4;
    const bool handled = TryFrameLimitMessage(ctx, memory);
    return handled && ctx.r3.u32 == static_cast<std::uint32_t>(expected) &&
           ReadBE(data + 100) == 1 && ReadBE(data + 104) == static_cast<std::uint32_t>(expected);
  };
  // Test against the caller's actual cap, including custom launcher values.
  // Always restore the original registry text and isolated config after writes.
  auto& registry = REX_SETTINGS();
  auto entry = registry.Find("gpu.frame_limit");
  const auto original = entry ? (*entry)->GetText() : std::string{};
  const int target = old == 60 ? 30 : 60;
  const auto targetText = std::to_string(target);
  bool ok = old >= 0 && invoke(kFrameLimitMessage, "get", old) &&
            invoke(kFrameLimitMessage, targetText, target) &&
            invoke(kFrameLimitMessage, "get", target) &&
            invoke(kFrameLimitMessage, "999", -1) &&
            invoke(kFrameLimitMessage, "get", target) &&
            !invoke("Other.Game.Message", "60", 60);
  if (entry) {
    const bool restored = registry.SetText(rex::SettingLayer::kRuntime, "gpu.frame_limit", original) && rex::app::SaveSettings();
    ok = restored && invoke(kFrameLimitMessage, "get", old) && ok;
  }
  (void)memory.Free(address);
  return ok;
}

// Trace the title's own wrapper functions, preserving guest context and return values.
// Only opt-in diagnostics: no socket data, credentials, addresses or save contents.
namespace {
bool CompatibilityTraceEnabled() {
  static const bool enabled = [] {
    const char* flag = std::getenv("DRIVERSF_COMPAT_TRACE");
    return flag && std::string_view(flag) == "1";
  }();
  return enabled;
}
}
#define DRIVERSF_TRACE_WRAPPER(symbol, label) \
  REX_EXTERN(__imp__##symbol); \
  REX_HOOK_RAW(symbol) { \
    const auto caller = ctx.lr; \
    __imp__##symbol(ctx, base); \
    if (CompatibilityTraceEnabled()) { \
      static std::atomic<unsigned> calls{0}; \
      if (calls.fetch_add(1, std::memory_order_relaxed) < 32) \
        REXLOG_INFO("Compatibility trace: {} caller={:08X} result={:08X}", label, static_cast<std::uint32_t>(caller), ctx.r3.u32); \
    } \
  }
DRIVERSF_TRACE_WRAPPER(sub_82416798, "XNetStartup wrapper")
DRIVERSF_TRACE_WRAPPER(sub_82416FF0, "socket wrapper")
DRIVERSF_TRACE_WRAPPER(sub_824170B8, "connect wrapper")
DRIVERSF_TRACE_WRAPPER(sub_824170D0, "listen wrapper")
DRIVERSF_TRACE_WRAPPER(sub_822E4C50, "XexLoadImageHeaders containing function")
#undef DRIVERSF_TRACE_WRAPPER

// The reported shutdown entrypoint is a thunk: it calls the function stored
// at guest argument + 16. Trace that actual worker target and whether it returns.
REX_EXTERN(__imp__sub_82689570);
REX_HOOK_RAW(sub_82689570) {
  static std::atomic<unsigned> nextId{0};
  unsigned id = 0;
  std::uint32_t target = 0;
  if (CompatibilityTraceEnabled()) {
    const auto address = ctx.r3.u32;
    if (auto* memory = REX_GUEST_MEMORY(); memory && address && address <= UINT32_MAX - 20) {
      if (auto word = memory->GetReadOnlySpan(address + 16, 4)) target = ReadBE(word->data());
    }
    id = nextId.fetch_add(1, std::memory_order_relaxed) + 1;
    if (id <= 128) REXLOG_INFO("Worker trace: begin id={} target={:08X}", id, target);
  }
  __imp__sub_82689570(ctx, base);
  if (id && id <= 128) REXLOG_INFO("Worker trace: end id={} target={:08X}", id, target);
}

// One pass of the title's D3D wait for a GPU fence. It spins without a kernel
// call, so it never saw the stop request on exit. The GPU worker stops first,
// the fence then never arrives, and closing the game stalled for two seconds.
REX_EXTERN(__imp__sub_822BB268);
REX_HOOK_RAW(sub_822BB268) {
  rex::kernel::KernelThread::CheckStop();
  __imp__sub_822BB268(ctx, base);
}
