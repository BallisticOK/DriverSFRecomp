#pragma once
// Shared by the LAN hooks: the opt-in switch and checked guest memory access.
#include <rex/kernel/guest_memory.h>
#include <rex/kernel/title_runtime.h>

#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

namespace driversf {

inline bool LanEnabled() {
  static const bool enabled = [] {
    const char* flag = std::getenv("DRIVERSF_LAN");
    return flag && std::string_view(flag) == "1";
  }();
  return enabled;
}

inline bool WriteGuest(std::uint32_t address, std::span<const std::uint8_t> bytes) {
  auto* memory = REX_GUEST_MEMORY();
  if (!memory || !address) return false;
  auto out = memory->GetWritableSpan(address, static_cast<std::uint32_t>(bytes.size()));
  if (!out) return false;
  std::memcpy(out->data(), bytes.data(), bytes.size());
  return true;
}

inline bool ReadGuest(std::uint32_t address, std::span<std::uint8_t> bytes) {
  auto* memory = REX_GUEST_MEMORY();
  if (!memory || !address) return false;
  auto in = memory->GetReadOnlySpan(address, static_cast<std::uint32_t>(bytes.size()));
  if (!in) return false;
  std::memcpy(bytes.data(), in->data(), bytes.size());
  return true;
}

// With a fixed address, messages the title sent to itself arrive from that address.
// Puts 127.0.0.1 back in the sender at `name`, as the title expects.
void RestoreLoopback(std::uint32_t name);

template <std::unsigned_integral T>
bool WriteNumber(std::uint32_t address, T value) {
  std::uint8_t bytes[sizeof(T)];
  for (std::size_t i = 0; i < sizeof(T); ++i)
    bytes[i] = static_cast<std::uint8_t>(std::uint64_t{value} >> (8 * (sizeof(T) - 1 - i)));
  return WriteGuest(address, bytes);
}

template <std::unsigned_integral T>
T ReadNumber(std::uint32_t address) {
  std::uint8_t bytes[sizeof(T)]{};
  ReadGuest(address, bytes);
  std::uint64_t value = 0;
  for (auto b : bytes) value = (value << 8) | b;
  return static_cast<T>(value);
}

inline std::string ReadString(std::uint32_t address, std::size_t limit = 64) {
  std::string text;
  std::uint8_t byte = 0;
  while (address && text.size() < limit &&
         ReadGuest(address + static_cast<std::uint32_t>(text.size()), {&byte, 1}) && byte)
    text += static_cast<char>(byte);
  return text;
}

}  // namespace driversf
