#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace driversf {
// Read only from the executable's mapped PE sections. Do not dump title data.
inline void ProbeNativeMenu(rex::kernel::TitleRuntime& title) {
  const auto handle = title.GetModuleRegistry().GetExecutable();
  if (!handle) return;
  auto module = title.GetObjectTable().Get<rex::kernel::ModuleObject>(*handle);
  if (!module || !module->GetXEX()) return;
  const auto sections = module->GetXEX()->GetBinarySections();
  constexpr std::array names{
      "SetSoundVolume", "GetSoundVolume", "GetDisplayWidth", "GetDisplayHeight",
      "Options_UpdateSettings", "PauseMenu_Options", "UserMessage", "ChangePage"};
  auto word = [](const std::uint8_t* p) -> std::uint32_t {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
           (std::uint32_t(p[2]) << 8) | p[3];
  };
  for (const auto* name : names) {
    const std::string_view needle(name);
    std::vector<std::uint32_t> addresses;
    for (const auto& section : sections) {
      if (!section.host_data || section.executable || section.virtual_size <= needle.size()) continue;
      const auto* end = section.host_data + section.virtual_size;
      for (auto* cursor = section.host_data; cursor < end;) {
        const auto* hit = std::search(cursor, end, needle.begin(), needle.end());
        if (hit == end) break;
        cursor = hit + needle.size();
        if (cursor == end || *cursor != 0 || (hit != section.host_data && hit[-1] != 0)) continue;
        const auto address = section.virtual_address + std::uint32_t(hit - section.host_data);
        addresses.push_back(address);
        REXLOG_INFO("NativeMenu probe: {} @ {:08X} ({})", name, address, section.name);
      }
    }
    for (const auto address : addresses) {
      unsigned refs = 0;
      for (const auto& section : sections) {
        if (!section.host_data) continue;
        for (std::uint32_t offset = 0; offset + 4 <= section.virtual_size; offset += 4) {
          const auto op = word(section.host_data + offset);
          const auto pc = section.virtual_address + offset;
          if (!section.executable && op == address) {
            if (refs++ < 40) {
              if (offset + 16 <= section.virtual_size) {
                const auto* entry = section.host_data + offset;
                REXLOG_INFO("NativeMenu probe: {} pointer @ {:08X}, following words {:08X} {:08X} {:08X}",
                            name, pc, word(entry + 4), word(entry + 8), word(entry + 12));
              } else {
                REXLOG_INFO("NativeMenu probe: {} pointer @ {:08X}", name, pc);
              }
            }
          }
          if (!section.executable || (op >> 26) != 15 || ((op >> 16) & 31) != 0) continue;
          const auto reg = (op >> 21) & 31;
          const auto high = (op & 0xffff) << 16;
          // Check nearby addi/ori instructions that complete a lis address.
          for (std::uint32_t delta = 4; delta <= 24 && offset + delta + 4 <= section.virtual_size; delta += 4) {
            const auto next = word(section.host_data + offset + delta);
            const auto opcode = next >> 26;
            if (((next >> 16) & 31) != reg) continue;
            const auto low = next & 0xffff;
            if ((opcode == 14 && high + std::uint32_t(std::int16_t(low)) == address) ||
                (opcode == 24 && (high | low) == address)) {
              if (refs++ < 40) REXLOG_INFO("NativeMenu probe: {} candidate code reference @ {:08X} / {:08X}", name, pc, pc + delta);
            }
          }
        }
      }
    }
    REXLOG_INFO("NativeMenu probe: {} found {} strings", name, addresses.size());
  }
}
}  // namespace driversf
