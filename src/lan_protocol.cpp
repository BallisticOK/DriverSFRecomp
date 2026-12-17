#include "lan_protocol.h"

#include <algorithm>
#include <concepts>

namespace driversf::lan {
namespace {

constexpr std::array<std::uint8_t, 4> kMagic{'D', 'S', 'F', 'L'};
constexpr std::uint32_t kMaxSlots = 64;

class Writer {
 public:
  template <std::unsigned_integral T>
  void Number(T value) {
    for (int i = sizeof(T) - 1; i >= 0; --i) bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
  }
  void Bytes(std::span<const std::uint8_t> data) { bytes.insert(bytes.end(), data.begin(), data.end()); }
  std::vector<std::uint8_t> bytes;
};

class Reader {
 public:
  explicit Reader(std::span<const std::uint8_t> data) : data_(data) {}
  template <std::unsigned_integral T>
  bool Number(T& value) {
    if (data_.size() < sizeof(T)) return false;
    value = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) value = static_cast<T>((std::uint64_t{value} << 8) | data_[i]);
    data_ = data_.subspan(sizeof(T));
    return true;
  }
  bool Bytes(std::span<std::uint8_t> out) {
    if (data_.size() < out.size()) return false;
    std::copy_n(data_.begin(), out.size(), out.begin());
    data_ = data_.subspan(out.size());
    return true;
  }
  bool Block(std::vector<std::uint8_t>& out, std::size_t size) {
    if (data_.size() < size) return false;
    out.assign(data_.begin(), data_.begin() + static_cast<std::ptrdiff_t>(size));
    data_ = data_.subspan(size);
    return true;
  }
  bool Skip() {
    data_ = {};
    return true;
  }
  bool Done() const { return data_.empty(); }

 private:
  std::span<const std::uint8_t> data_;
};

bool Valid(const Session& s) {
  return s.name.size() <= kMaxName && std::ranges::all_of(s.name, [](char c) { return c >= ' ' && c <= '~'; }) &&
         s.contexts.size() <= kMaxFields && s.properties.size() <= kMaxFields && s.qosData.size() <= kMaxQosData &&
         s.publicSlots <= kMaxSlots && s.privateSlots <= kMaxSlots && s.publicFilled <= s.publicSlots &&
         s.privateFilled <= s.privateSlots &&
         std::ranges::all_of(s.properties, [](const Property& p) { return p.value.size() <= kMaxPropertySize; });
}

void Write(Writer& w, const Session& s) {
  w.Bytes(s.id);
  w.Bytes(s.key);
  w.Bytes(s.host);
  w.Number(s.nonce);
  w.Number(s.flags);
  for (auto slots : {s.publicSlots, s.privateSlots, s.publicFilled, s.privateFilled})
    w.Number(static_cast<std::uint8_t>(slots));
  w.Number(static_cast<std::uint8_t>(s.contexts.size()));
  for (const auto& c : s.contexts) {
    w.Number(c.id);
    w.Number(c.value);
  }
  w.Number(static_cast<std::uint8_t>(s.properties.size()));
  for (const auto& p : s.properties) {
    w.Number(p.id);
    w.Number(static_cast<std::uint8_t>(p.value.size()));
    w.Bytes(p.value);
  }
  w.Number(static_cast<std::uint16_t>(s.qosData.size()));
  w.Bytes(s.qosData);
  w.Number(s.playlist);
  w.Number(static_cast<std::uint8_t>(s.name.size()));
  for (char c : s.name) w.Number(static_cast<std::uint8_t>(c));
}

bool Read(Reader& r, Session& s) {
  std::uint8_t slots[4], count = 0;
  if (!r.Bytes(s.id) || !r.Bytes(s.key) || !r.Bytes(s.host) || !r.Number(s.nonce) || !r.Number(s.flags) ||
      !r.Bytes(slots) || !r.Number(count) || count > kMaxFields)
    return false;
  s.publicSlots = slots[0];
  s.privateSlots = slots[1];
  s.publicFilled = slots[2];
  s.privateFilled = slots[3];
  s.contexts.resize(count);
  for (auto& c : s.contexts)
    if (!r.Number(c.id) || !r.Number(c.value)) return false;
  if (!r.Number(count) || count > kMaxFields) return false;
  s.properties.resize(count);
  for (auto& p : s.properties) {
    std::uint8_t size = 0;
    if (!r.Number(p.id) || !r.Number(size) || size > kMaxPropertySize || !r.Block(p.value, size)) return false;
  }
  std::uint16_t size = 0;
  if (!r.Number(size) || size > kMaxQosData || !r.Block(s.qosData, size)) return false;
  if (!r.Number(s.playlist)) return false;
  std::vector<std::uint8_t> name;
  if (!r.Number(count) || count > kMaxName || !r.Block(name, count)) return false;
  s.name.assign(name.begin(), name.end());
  return Valid(s);
}

}  // namespace

std::vector<std::uint8_t> Encode(const Packet& packet) {
  Writer w;
  w.Bytes(kMagic);
  w.Number(kProtocolVersion);
  w.Number(static_cast<std::uint8_t>(packet.body.index()));
  w.Number(packet.instance);
  w.Bytes(packet.sender);
  if (auto* announce = std::get_if<Announce>(&packet.body)) {
    if (!Valid(announce->session)) return {};
    Write(w, announce->session);
  } else if (auto* withdraw = std::get_if<Withdraw>(&packet.body)) {
    w.Bytes(withdraw->id);
  } else if (auto* ping = std::get_if<Ping>(&packet.body)) {
    w.Number(ping->stamp);
  } else if (auto* pong = std::get_if<Pong>(&packet.body)) {
    w.Number(pong->stamp);
  } else if (auto* hello = std::get_if<Hello>(&packet.body)) {
    w.Bytes(hello->id);
  } else if (std::holds_alternative<Look>(packet.body)) {
    w.bytes.resize(kMaxPacket);
  }
  if (w.bytes.size() > kMaxPacket) return {};
  return std::move(w.bytes);
}

std::optional<Packet> Decode(std::span<const std::uint8_t> bytes) {
  if (bytes.size() > kMaxPacket) return std::nullopt;
  Reader r(bytes);
  std::array<std::uint8_t, 4> magic{};
  std::uint8_t version = 0, type = 0;
  Packet packet;
  if (!r.Bytes(magic) || magic != kMagic || !r.Number(version) || version != kProtocolVersion || !r.Number(type) ||
      !r.Number(packet.instance) || !r.Bytes(packet.sender))
    return std::nullopt;
  bool ok = false;
  switch (type) {
    case 0: ok = Read(r, packet.body.emplace<Announce>().session); break;
    case 1: ok = r.Bytes(packet.body.emplace<Withdraw>().id); break;
    case 2: ok = r.Number(packet.body.emplace<Ping>().stamp); break;
    case 3: ok = r.Number(packet.body.emplace<Pong>().stamp); break;
    case 4: ok = r.Bytes(packet.body.emplace<Hello>().id); break;
    case 5: packet.body.emplace<Look>(); ok = bytes.size() == kMaxPacket && r.Skip(); break;
    default: break;
  }
  if (!ok || !r.Done()) return std::nullopt;
  return packet;
}

Ipv4 AddressOf(const MachineAddress& machine) { return {machine[0], machine[1], machine[2], machine[3]}; }

void SetAddress(MachineAddress& machine, const Ipv4& address) {
  std::ranges::copy(address, machine.begin());
  std::ranges::copy(address, machine.begin() + 4);
}

}  // namespace driversf::lan
