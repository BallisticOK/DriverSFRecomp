// Developer trace of the title's menu scripting API. Built only with
// -DDRIVERSF_MENU_TRACE=ON and silent unless DRIVERSF_NATIVE_MENU_TRACE=2.
// Entries come from the registration table at 82AB5750 of the supported build.
// Arguments are 16-byte cells ending at r5, with the count in r6.
#include "generated/default/DriverSFRecomp_funcs.h"
#include <rex/kernel/title_runtime.h>
#include <rex/kernel/guest_memory.h>
#include <rex/logging/logger.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace {
std::uint32_t Word(const std::byte* p) {
  std::uint32_t value = 0;
  for (int i = 0; i < 4; ++i) value = value << 8 | std::to_integer<std::uint32_t>(p[i]);
  return value;
}
std::string Text(rex::kernel::GuestMemory& memory, std::uint32_t address) {
  std::string text;
  if (address < 0x1000) return "<null>";
  for (unsigned i = 0; i < 160; ++i) {
    auto c = memory.GetReadOnlySpan(address + i, 1);
    if (!c) return "<bad>";
    const auto value = std::to_integer<unsigned char>((*c)[0]);
    if (!value) break;
    text += value < 32 || value > 126 ? '?' : static_cast<char>(value);
  }
  return text;
}
void Trace(const char* name, std::uint32_t end, std::uint32_t argc, std::uint32_t result) {
  static const bool enabled = [] {
    const char* flag = std::getenv("DRIVERSF_NATIVE_MENU_TRACE");
    return flag && std::string_view(flag) == "2";
  }();
  static std::atomic<unsigned> count{0};
  if (!enabled || argc > 32 || end < argc * 16 || count.fetch_add(1) > 200000) return;
  auto* memory = REX_GUEST_MEMORY();
  if (!memory) return;
  std::string line;
  if (argc) {
    auto args = memory->GetReadOnlySpan(end - argc * 16, argc * 16);
    if (!args) return;
    for (unsigned i = 0; i < argc; ++i) {
      const auto type = Word(args->data() + i * 16);
      const auto value = Word(args->data() + i * 16 + 4);
      if (i) line += ", ";
      if (type == 7) {
        line += '"' + Text(*memory, value) + '"';
      } else if (type == 8) {
        auto pointer = memory->GetReadOnlySpan(value, 4);
        line += "&\"" + (pointer ? Text(*memory, Word(pointer->data())) : "<bad>") + '"';
      } else if (type == 11 && value) {
        auto ref = memory->GetReadOnlySpan(value, 16);
        line += ref ? std::format("<{}:{:X}:{}>", Word(ref->data()), Word(ref->data() + 8), Text(*memory, Word(ref->data() + 12))) : "<bad ref>";
      } else if (type == 1) {
        line += std::to_string(static_cast<std::int32_t>(value));
      } else {
        float real;
        std::memcpy(&real, &value, 4);
        line += std::format("t{}:{:08X}/{:g}", type, value, real);
      }
    }
  }
  REXLOG_INFO("MenuApi {}({}) = {:X}", name, line, result);
}

using MenuFunction = void (*)(PPCContext&, std::uint8_t*);
std::map<std::string, MenuFunction, std::less<>>& Functions() {
  static std::map<std::string, MenuFunction, std::less<>> functions;
  return functions;
}
struct Register {
  Register(const char* name, MenuFunction function) { Functions().emplace(name, function); }
};

void Put(std::byte* p, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) p[i] = std::byte(value >> (24 - 8 * i));
}

// Console. DRIVERSF_MENU_CONSOLE names a text file. A new first line (a serial)
// runs the remaining lines once, on the menu thread, after the current call:
//   Function i:1 f:0.5 s:literal o:<kind>:<page hex>:<object name>
void RunConsole(PPCContext& ctx, std::uint8_t* base) {
  static const char* path = std::getenv("DRIVERSF_MENU_CONSOLE");
  static bool busy = false;
  static std::string serial;
  static std::chrono::steady_clock::time_point next{};
  if (!path || busy || std::chrono::steady_clock::now() < next) return;
  next = std::chrono::steady_clock::now() + std::chrono::milliseconds(50);
  std::ifstream file(path);
  std::string line;
  if (!std::getline(file, line) || line == serial) return;
  serial = line;
  auto* memory = REX_GUEST_MEMORY();
  static std::uint32_t scratch = 0;
  if (!scratch) {
    auto page = memory->Allocate(65536, 4096, rex::kernel::GuestProtect::kReadWrite);
    if (!page) return;
    scratch = *page;
  }
  const auto context = ctx.r3.u32;
  busy = true;
  while (std::getline(file, line)) {
    std::vector<std::string> words;
    std::string word;
    for (char c : line) {
      if (c == '\r') continue;
      if (c == ' ') { if (!word.empty()) words.push_back(word); word.clear(); }
      else word += c == '~' ? ' ' : c;
    }
    if (!word.empty()) words.push_back(word);
    if (words.empty()) continue;
    const auto found = Functions().find(words[0]);
    auto block = memory->GetWritableSpan(scratch, 65536);
    if (found == Functions().end() || !block) { REXLOG_INFO("MenuConsole unknown: {}", line); continue; }
    std::fill(block->begin(), block->end(), std::byte{0});
    const auto argc = static_cast<std::uint32_t>(words.size() - 1);
    std::uint32_t pool = 4096;
    auto store = [&](std::string_view text) {
      const auto address = scratch + pool;
      std::memcpy(block->data() + pool, text.data(), text.size());
      pool += (static_cast<std::uint32_t>(text.size()) + 16) & ~15u;
      return address;
    };
    for (std::uint32_t i = 0; i < argc; ++i) {
      const auto& argument = words[i + 1];
      auto* cell = block->data() + i * 16;
      const auto value = argument.substr(2);
      if (argument[0] == 'i') { Put(cell, 1); Put(cell + 4, std::strtol(value.c_str(), nullptr, 0)); }
      else if (argument[0] == 'f') {
        const float real = std::strtof(value.c_str(), nullptr);
        std::uint32_t bits; std::memcpy(&bits, &real, 4);
        Put(cell, 3); Put(cell + 4, bits);
      } else if (argument[0] == 's') { Put(cell, 7); Put(cell + 4, store(value)); }
      else if (argument[0] == 'o') {
        const auto a = value.find(':'), b = value.find(':', a + 1);
        const auto name = store(value.substr(b + 1));
        const auto ref = scratch + pool;
        Put(block->data() + pool, std::strtoul(value.c_str(), nullptr, 16));
        Put(block->data() + pool + 8, std::strtoul(value.c_str() + a + 1, nullptr, 16));
        Put(block->data() + pool + 12, name);
        pool += 32;
        Put(cell, 11); Put(cell + 4, ref);
      }
    }
    PPCContext call = ctx;
    call.r1.u64 = (ctx.r1.u32 - 1024) & ~15u;
    call.r3.u64 = context;
    call.r5.u64 = scratch + argc * 16;
    call.r6.u64 = argc;
    found->second(call, base);
    REXLOG_INFO("MenuConsole {} -> {:X} {}", line, call.r3.u32, call.r3.u32 > 0x40000000 ? Text(*memory, call.r3.u32) : "");
  }
  busy = false;
}
// The console must not disturb the result of the call it follows.
void AfterCall(PPCContext& ctx, std::uint8_t* base, std::uint32_t context) {
  if (!std::getenv("DRIVERSF_MENU_CONSOLE")) return;
  auto* memory = REX_GUEST_MEMORY();
  auto result = memory ? memory->GetWritableSpan(context + 36, 16) : decltype(memory->GetWritableSpan(0, 0)){};
  if (!result) return;
  std::array<std::byte, 16> saved;
  std::copy(result->begin(), result->end(), saved.begin());
  PPCContext call = ctx;
  call.r3.u64 = context;
  RunConsole(call, base);
  std::copy(saved.begin(), saved.end(), result->begin());
}
}  // namespace

#define TRACE_MENU(symbol, label)                       \
  REX_EXTERN(__imp__##symbol);                          \
  REX_HOOK_RAW(symbol) {                                \
    const auto end = ctx.r5.u32, argc = ctx.r6.u32;     \
    const auto context = ctx.r3.u32;                    \
    __imp__##symbol(ctx, base);                         \
    Trace(label, end, argc, ctx.r3.u32);                \
    AfterCall(ctx, base, context);                      \
  }                                                     \
  static const Register register_##symbol(label, __imp__##symbol);
TRACE_MENU(sub_824F23F0, "ContextGetPage")
TRACE_MENU(sub_824F2468, "ContextGetAction")
TRACE_MENU(sub_824F24F0, "ContextGetButtonList")
TRACE_MENU(sub_824F2578, "ContextGetButton")
TRACE_MENU(sub_824F26A0, "ContextGetButtonParamDirection")
TRACE_MENU(sub_824F26F0, "ContextInitializingButton")
TRACE_MENU(sub_824F2600, "ContextGetButtonParamAction")
TRACE_MENU(sub_824F2650, "ContextGetButtonParamType")
TRACE_MENU(sub_824F2750, "ContextGetScene")
TRACE_MENU(sub_824F7258, "ContextGetParameterInteger")
TRACE_MENU(sub_824F7380, "ContextGetParameterFloat")
TRACE_MENU(sub_824F74B0, "ContextGetParameterChar")
TRACE_MENU(sub_824F75E0, "ContextGetParameterString")
TRACE_MENU(sub_824F27D8, "GetDisplayWidth")
TRACE_MENU(sub_824F2860, "GetDisplayHeight")
TRACE_MENU(sub_824F7718, "SceneStart")
TRACE_MENU(sub_824F7BF8, "ScenePause")
TRACE_MENU(sub_824F7E98, "SceneGoTo")
TRACE_MENU(sub_824F8178, "SceneStop")
TRACE_MENU(sub_824F28E8, "SceneGetStatus")
TRACE_MENU(sub_824F2B00, "SceneGetCurrentWay")
TRACE_MENU(sub_824F2D18, "SceneGetCurrentFrame")
TRACE_MENU(sub_824F2F40, "SceneGetCurrentSpeed")
TRACE_MENU(sub_824F3168, "SceneGetDefaultFirstFrame")
TRACE_MENU(sub_824F3390, "SceneGetDefaultLastFrame")
TRACE_MENU(sub_824F35B8, "SceneGetDefaultSpeed")
TRACE_MENU(sub_824F83E8, "SceneSetSpeed")
TRACE_MENU(sub_824F86A0, "If")
TRACE_MENU(sub_824F8C88, "UnstackPageUntil")
TRACE_MENU(sub_824F8F68, "GoBackPage")
TRACE_MENU(sub_824F9110, "EndMenu")
TRACE_MENU(sub_824F37E0, "GetResourceType")
TRACE_MENU(sub_824F91F0, "GetSubResourceType")
TRACE_MENU(sub_824F93D0, "SetSubResource")
TRACE_MENU(sub_824F9660, "GetSubResource")
TRACE_MENU(sub_824F9848, "PlaySnd")
TRACE_MENU(sub_824F9AB8, "PauseSnd")
TRACE_MENU(sub_824F9D28, "StopSnd")
TRACE_MENU(sub_824F9F98, "SetSoundVolume")
TRACE_MENU(sub_824F3930, "GetSoundVolume")
TRACE_MENU(sub_824FA158, "SetSoundPan")
TRACE_MENU(sub_824F3AA0, "GetSoundPan")
TRACE_MENU(sub_824FA318, "SetSoundFrequency")
TRACE_MENU(sub_824F3C10, "GetSoundFrequency")
TRACE_MENU(sub_824FA6E8, "PlayVideo")
TRACE_MENU(sub_824FA4D8, "LoadVideo")
TRACE_MENU(sub_824FA9E0, "PauseVideo")
TRACE_MENU(sub_824FAC48, "StopVideo")
TRACE_MENU(sub_824FAEB0, "SetVideoPosRatio")
TRACE_MENU(sub_824F3D80, "GetVideoPosRatio")
TRACE_MENU(sub_824F3EE8, "GetVideoDuration")
TRACE_MENU(sub_824F4050, "IsVideoPaused")
TRACE_MENU(sub_824F41C0, "IsVideoPlaying")
TRACE_MENU(sub_824FB060, "PlayCamera")
TRACE_MENU(sub_824FB2C8, "StopCamera")
TRACE_MENU(sub_824FB530, "TakeCameraPicture")
TRACE_MENU(sub_824F4330, "GetTextObjectCursorPos")
TRACE_MENU(sub_824FB930, "MoveTextObjectCursor")
TRACE_MENU(sub_824FC3B8, "ShowObject")
TRACE_MENU(sub_824FC8B0, "EnableObjectHierarchy")
TRACE_MENU(sub_824F5790, "IsObjectVisible")
TRACE_MENU(sub_824FCE20, "GetObjectResource")
TRACE_MENU(sub_824FCFE8, "UpdateObjectTextResource")
TRACE_MENU(sub_824FD6E8, "UpdateObjectChannel")
TRACE_MENU(sub_824FD2C8, "UpdateObjectChannelEx")
TRACE_MENU(sub_824FDA58, "GetObjectChannel")
TRACE_MENU(sub_824F4550, "GetObjectNativeWidth")
TRACE_MENU(sub_824F4788, "GetObjectNativeHeight")
TRACE_MENU(sub_824F49C0, "GetObjectNativeDepth")
TRACE_MENU(sub_824F4BF8, "GetObjectRenderedWidth")
TRACE_MENU(sub_824F4E30, "GetObjectRenderedHeight")
TRACE_MENU(sub_824F5068, "GetObjectRenderedDepth")
TRACE_MENU(sub_824F52A0, "GetObjectBoundingBoxWidth")
TRACE_MENU(sub_824F54C0, "GetObjectBoundingBoxHeight")
TRACE_MENU(sub_824FBB90, "GetObjectWorldXCB")
TRACE_MENU(sub_824FBE60, "GetObjectWorldYCB")
TRACE_MENU(sub_824FC130, "GetObjectWorldZCB")
TRACE_MENU(sub_824FDD88, "KeyPress")
TRACE_MENU(sub_824FDF50, "KeyBackSpace")
TRACE_MENU(sub_824FE100, "KeyValidate")
TRACE_MENU(sub_824FE2B0, "StrLen")
TRACE_MENU(sub_824FE380, "StrClr")
TRACE_MENU(sub_824FE4B8, "StrCat")
TRACE_MENU(sub_824FE798, "StrCpyPart")
TRACE_MENU(sub_824FEA40, "StrCpy")
TRACE_MENU(sub_824FEBD8, "StrSup")
TRACE_MENU(sub_824FED20, "StrTrimLeft")
TRACE_MENU(sub_824FEE58, "StrTrimRight")
TRACE_MENU(sub_824FEF80, "StrReplace")
TRACE_MENU(sub_824FF160, "StrUpper")
TRACE_MENU(sub_824FF270, "StrLower")
TRACE_MENU(sub_824FF380, "StrGetAt")
TRACE_MENU(sub_824FF4B8, "StrSetAt")
TRACE_MENU(sub_824FE5F8, "StrCompare")
TRACE_MENU(sub_824FF650, "StrToInteger")
TRACE_MENU(sub_824FF768, "StrToFloat")
TRACE_MENU(sub_824FF840, "DoAction")
TRACE_MENU(sub_824FFB90, "SetCurBackgroundPage")
TRACE_MENU(sub_824FFE28, "SetCurFrontPage")
TRACE_MENU(sub_824EF598, "GetCurBackgroundPage")
TRACE_MENU(sub_824EF608, "GetCurFrontPage")
TRACE_MENU(sub_824EF678, "GetCurPage")
TRACE_MENU(sub_824F58F0, "GetHostPage")
TRACE_MENU(sub_825000C0, "SetDefaultPage")
TRACE_MENU(sub_82500280, "IsCurFrontPageSomethingToDo")
TRACE_MENU(sub_825003A0, "IsCurBackgroundPageSomethingToDo")
TRACE_MENU(sub_825004C0, "IsCurPageSomethingToDo")
TRACE_MENU(sub_825005E8, "PlayMenuScene")
TRACE_MENU(sub_82500980, "StopMenuScene")
TRACE_MENU(sub_82500BE0, "InitButtonZone")
TRACE_MENU(sub_824F5958, "InitButtonZoneOfPage")
TRACE_MENU(sub_82500EA8, "StartSwiping")
TRACE_MENU(sub_82501160, "StopSwiping")
TRACE_MENU(sub_825013E8, "IsSwiping")
TRACE_MENU(sub_825015D0, "EnableButtonListNext")
TRACE_MENU(sub_82501860, "EnableButtonListPrevious")
TRACE_MENU(sub_82501AF0, "GetCurrentButtonIndex")
TRACE_MENU(sub_825020D8, "SetCurButtonList")
TRACE_MENU(sub_82501CD8, "GetLastSelection")
TRACE_MENU(sub_82501EB8, "ForgetLastSelection")
TRACE_MENU(sub_825023C0, "UpdateStringVariable")
TRACE_MENU(sub_82502500, "GetObjectTextResource")
TRACE_MENU(sub_825027B0, "GetTextResource")
TRACE_MENU(sub_825029F8, "SetVariableArrayValue")
TRACE_MENU(sub_82502B98, "GetVariableArrayValue")
TRACE_MENU(sub_82502D40, "SetVariableValue")
TRACE_MENU(sub_82502F10, "GetVariableValue")
TRACE_MENU(sub_82503040, "IsInputConnected")
TRACE_MENU(sub_82503120, "GetMouseX")
TRACE_MENU(sub_825031E8, "GetMouseY")
TRACE_MENU(sub_825032B0, "GetMouseKey")
TRACE_MENU(sub_82503378, "SetDataListItem")
TRACE_MENU(sub_824F5BE0, "IsDataListText")
TRACE_MENU(sub_824F5DF8, "IsDataListInteger")
TRACE_MENU(sub_824F6018, "IsDataListFloat")
TRACE_MENU(sub_824F6238, "IsDataListChar")
TRACE_MENU(sub_824F59C8, "GetDataListSize")
TRACE_MENU(sub_82503690, "GetDataListItem")
TRACE_MENU(sub_825039C0, "GetDataListInt")
TRACE_MENU(sub_82503E90, "GetDataListFloat")
TRACE_MENU(sub_82503C20, "GetDataListChar")
TRACE_MENU(sub_82504100, "GetDataListString")
TRACE_MENU(sub_825046D0, "SearchIntegerInDataList")
TRACE_MENU(sub_82504980, "SearchFloatInDataList")
TRACE_MENU(sub_82504C38, "SearchCharInDataList")
TRACE_MENU(sub_82504380, "SearchStringInDataList")
TRACE_MENU(sub_82504EF0, "Rand")
TRACE_MENU(sub_82504FC8, "Abs")
TRACE_MENU(sub_825051C8, "Min")
TRACE_MENU(sub_825052D8, "Max")
TRACE_MENU(sub_825053E8, "Log")
TRACE_MENU(sub_825054B8, "Floor")
TRACE_MENU(sub_82505588, "Sqrt")
TRACE_MENU(sub_82505658, "Sin")
TRACE_MENU(sub_82505728, "Cos")
TRACE_MENU(sub_825057F8, "Tan")
TRACE_MENU(sub_825058C8, "ArcCos")
TRACE_MENU(sub_82505998, "ArcSin")
TRACE_MENU(sub_82505A68, "ArcTan")
TRACE_MENU(sub_82505B88, "EditTextObject")
TRACE_MENU(sub_82505F90, "ButtonSelect")
TRACE_MENU(sub_825063B8, "ButtonGray")
TRACE_MENU(sub_825066B0, "ButtonEnable")
TRACE_MENU(sub_82506C48, "ButtonIsGray")
TRACE_MENU(sub_825069C8, "ButtonIsEnabled")
TRACE_MENU(sub_82506EC0, "ButtonGetObject")
TRACE_MENU(sub_825071A8, "ButtonGetAnimationIndex")
TRACE_MENU(sub_82507818, "ButtonSetAnimationIndex")
TRACE_MENU(sub_825074C0, "ButtonSetCarouselRange")
TRACE_MENU(sub_824EFA18, "GetTime")
TRACE_MENU(sub_824EFA80, "GetDeltaTime")
TRACE_MENU(sub_824EFAE8, "GetHandlesCounter")
TRACE_MENU(sub_824FCB60, "SetObjectResource")

// src/native_options.cpp hooks these two itself.
REX_EXTERN(__imp__sub_824FC668);
REX_EXTERN(__imp__sub_824FB730);
static const Register registerText("UpdateTextResource", __imp__sub_824FB730);
static const Register registerVisible("SetObjectVisible", __imp__sub_824FC668);
void DriverSFTraceMenu(const char* name, PPCContext& ctx, std::uint8_t* base,
                       std::uint32_t context, std::uint32_t end, std::uint32_t argc) {
  Trace(name, end, argc, ctx.r3.u32);
  AfterCall(ctx, base, context);
}
