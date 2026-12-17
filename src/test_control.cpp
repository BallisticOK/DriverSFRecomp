#include "test_control.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace driversf {
namespace {

// File layout, little-endian host order. The writer makes `sequence` odd while
// it updates the slots and even when they are consistent.
struct Slot {
  std::uint32_t connected;
  std::uint32_t packet;
  std::uint16_t buttons;
  std::uint8_t leftTrigger;
  std::uint8_t rightTrigger;
  std::int16_t axes[4];
};
struct Block {
  char magic[4];
  std::uint32_t version;
  std::uint32_t sequence;
  std::uint32_t key;
  Slot slots[4];
};
static_assert(sizeof(Slot) == 20 && sizeof(Block) == 96);

const volatile Block* MapBlock() {
#ifdef _WIN32
  const char* path = std::getenv("DRIVERSF_TEST_CONTROL");
  if (!path || !*path) return nullptr;
  HANDLE file = CreateFileW(std::filesystem::path(path).c_str(), GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (file == INVALID_HANDLE_VALUE) return nullptr;
  LARGE_INTEGER size{};
  const void* view = nullptr;
  if (GetFileSizeEx(file, &size) && size.QuadPart >= static_cast<LONGLONG>(sizeof(Block))) {
    if (HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr)) {
      view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(Block));
      CloseHandle(mapping);
    }
  }
  CloseHandle(file);
  if (!view) return nullptr;
  const auto* block = static_cast<const Block*>(view);
  if (std::memcmp(block->magic, "DSFC", 4) != 0 || block->version != 1) {
    UnmapViewOfFile(view);
    return nullptr;
  }
  return block;  // Mapped for the life of the process.
#else
  return nullptr;
#endif
}

const volatile Block* GetBlock() {
  static const volatile Block* const block = MapBlock();
  return block;
}

}  // namespace

bool TestControlActive() { return GetBlock() != nullptr; }

std::uint32_t ReadTestKey() {
  const auto* block = GetBlock();
  return block ? block->key : 0;
}

std::optional<TestPad> ReadTestPad(unsigned slot) {
  const auto* block = GetBlock();
  if (!block || slot >= 4) return std::nullopt;
  for (int attempt = 0; attempt < 64; ++attempt) {
    const auto before = block->sequence;
    std::atomic_thread_fence(std::memory_order_acquire);
    const volatile Slot& source = block->slots[slot];
    const bool connected = source.connected == 1;
    TestPad pad;
    pad.packet = source.packet;
    pad.buttons = source.buttons;
    pad.leftTrigger = source.leftTrigger;
    pad.rightTrigger = source.rightTrigger;
    for (unsigned i = 0; i < 4; ++i) pad.axes[i] = source.axes[i];
    std::atomic_thread_fence(std::memory_order_acquire);
    if ((before & 1) || before != block->sequence) continue;
    if (!connected) return std::nullopt;
    return pad;
  }
  return std::nullopt;
}

}  // namespace driversf
