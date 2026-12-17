// LAN mode: the title's own session, address and ping calls, answered by the
// LAN session service. The SDK accepts these calls but does nothing with them.
#include "generated/default/DriverSFRecomp_funcs.h"
#include "lan_address.h"
#include "lan_guest.h"
#include "lan_identity.h"
#include "lan_sessions.h"
#include <rex/logging/logger.h>

#include <algorithm>
#include <atomic>
#include <format>
#include <random>
#include <set>

using namespace driversf;
using namespace driversf::lan;

namespace {

constexpr std::uint32_t kHost = 0x01;
constexpr std::uint32_t kNoUser = 0xFE;
constexpr Ipv4 kLoopback{127, 0, 0, 1};
constexpr std::uint32_t kSessionInfoSize = 60, kResultSize = 92, kPropertySize = 24;

struct LocalSession {
  Session session;
  bool hosted = false;
  std::map<std::uint64_t, bool> members;  // Player to "uses a private slot".
};

struct State {
  std::mutex mutex;
  std::map<std::uint32_t, LocalSession> sessions;  // By guest handle.
  std::map<std::uint32_t, std::uint32_t> contexts;
  std::map<std::uint32_t, std::vector<std::uint8_t>> properties;
  std::map<SessionId, std::vector<std::uint8_t>> qosData;
  SearchScope scope = SearchScope::kAny;
  SessionId wanted{};  // For SearchScope::kOne.
  std::set<std::uint32_t> qosUsed, qosFree;  // Guest blocks for ping results.
};

State& Shared() {
  static auto* state = new State;
  return *state;
}

void FillRandom(std::span<std::uint8_t> bytes) {
  static std::mutex mutex;
  static std::random_device random;
  std::lock_guard lock(mutex);
  for (auto& b : bytes) b = static_cast<std::uint8_t>(random());
}

std::optional<Ipv4> FixedAddress() {
  static const auto address = [] {
    const char* text = std::getenv("DRIVERSF_LAN_ADDRESS");
    return text ? ParseIpv4(text) : std::nullopt;
  }();
  return address;
}

// This PC's XNADDR. The identifying bytes are random for each start.
std::optional<MachineAddress> OwnMachine() {
  static const auto identity = [] {
    MachineAddress m{};
    FillRandom(m);
    m[8] = 0x0C;  // Port 3074.
    m[9] = 0x02;
    m[10] = static_cast<std::uint8_t>((m[10] & 0xFC) | 0x02);  // Locally administered MAC address.
    return m;
  }();
  auto machine = identity;
  if (auto fixed = FixedAddress()) {
    SetAddress(machine, *fixed);
    return machine;
  }
  const auto lan = QueryLanAddress();
  if (!lan.connected) return std::nullopt;
  SetAddress(machine, lan.ipv4);
  return machine;
}

Service& Lan() {
  // Never destroyed: guest threads can still call in while the process ends.
  static auto* service = [] {
    ServiceOptions options;
    options.machine = OwnMachine().value_or(MachineAddress{});
    if (auto fixed = FixedAddress()) options.bind = *fixed;
    if (const char* text = std::getenv("DRIVERSF_LIST_SERVER")) options.directory = text;
    if (const char* text = std::getenv("DRIVERSF_LAN_PEERS")) {
      std::string_view rest(text);
      while (!rest.empty() && options.peers.size() < 32) {
        const auto comma = rest.find(',');
        if (auto peer = ParseIpv4(rest.substr(0, comma))) options.peers.push_back(*peer);
        else REXLOG_WARN("LAN: ignored a peer that is not an IPv4 address");
        rest = comma == rest.npos ? std::string_view{} : rest.substr(comma + 1);
      }
    }
    auto* created = new Service(options);
    if (created->Running()) REXLOG_INFO("LAN: session service started, {} direct peers", options.peers.size());
    else REXLOG_ERROR("LAN: UDP port {} is in use, so other players cannot be found", options.port);
    return created;
  }();
  return *service;
}

void WriteInfo(std::uint32_t at, const Session& s) {
  WriteGuest(at, s.id);
  WriteGuest(at + 8, s.host);
  WriteGuest(at + 44, s.key);
}

void ReadInfo(std::uint32_t at, Session& s) {
  ReadGuest(at, s.id);
  ReadGuest(at + 8, s.host);
  ReadGuest(at + 44, s.key);
}

void NewIdentity(Session& s) {
  FillRandom(s.id);
  FillRandom(s.key);
  s.id[0] = static_cast<std::uint8_t>(0x80 | (s.id[0] & 0x1F));  // The console's mark for an online peer session.
  std::uint8_t nonce[8];
  FillRandom(nonce);
  for (auto b : nonce) s.nonce = (s.nonce << 8) | b;
  if (auto machine = OwnMachine()) s.host = *machine;
}

// The title announces 0 for the playlist of every session, so it is read from its
// mission manager.
std::uint8_t SelectedPlaylist() {
  const auto title = ReadNumber<std::uint32_t>(0x8380D38C);
  const auto manager = title ? ReadNumber<std::uint32_t>(title + 920) : 0;
  const auto playlist = manager ? ReadNumber<std::uint32_t>(manager + 5064) : 0;
  return playlist < 256 ? static_cast<std::uint8_t>(playlist) : std::uint8_t{0};
}

// Call with the lock held.
void Publish(State& state, LocalSession& local) {
  if (!local.hosted) return;
  auto& s = local.session;
  std::uint32_t priv = 0;
  for (const auto& [player, usesPrivate] : local.members) priv += usesPrivate;
  s.privateFilled = std::min(priv, s.privateSlots);
  s.publicFilled = std::min(static_cast<std::uint32_t>(local.members.size()) - s.privateFilled, s.publicSlots);
  s.contexts.clear();
  for (const auto& [id, value] : state.contexts)
    if (s.contexts.size() < kMaxFields) s.contexts.push_back({id, value});
  s.properties.clear();
  for (const auto& [id, value] : state.properties)
    if (s.properties.size() < kMaxFields) s.properties.push_back({id, value});
  s.qosData = state.qosData[s.id];
  s.name = ServerName();
  s.playlist = SelectedPlaylist();
  if (!Lan().Host(s)) REXLOG_ERROR("LAN: the session has too much data to announce");
}

void PublishAll(State& state) {
  for (auto& [handle, local] : state.sessions) Publish(state, local);
}

// XSESSION_SEARCHRESULT_HEADER, then the results, then their fields.
std::uint32_t WriteResults(std::uint32_t at, std::uint32_t size, std::uint32_t limit,
                           const std::vector<Session>& found) {
  if (size < 8) return 0;
  const auto room = std::min<std::size_t>({found.size(), limit, (size - 8) / kResultSize});
  std::uint32_t next = at + 8 + static_cast<std::uint32_t>(room) * kResultSize;
  const std::uint32_t end = at + size;
  std::uint32_t count = 0;
  for (std::size_t i = 0; i < room; ++i) {
    const auto& s = found[i];
    std::size_t need = s.contexts.size() * 8 + s.properties.size() * kPropertySize + 8;
    for (const auto& p : s.properties) need += (p.value.size() + 7) & ~std::size_t{7};
    if (end - next < need) break;
    const std::uint32_t result = at + 8 + count * kResultSize;
    next = (next + 7) & ~7u;
    const std::uint32_t properties = next;
    const std::uint32_t contexts = properties + static_cast<std::uint32_t>(s.properties.size()) * kPropertySize;
    next = contexts + static_cast<std::uint32_t>(s.contexts.size()) * 8;
    WriteInfo(result, s);
    const std::uint32_t numbers[] = {s.publicSlots - s.publicFilled,
                                     s.privateSlots - s.privateFilled,
                                     s.publicFilled,
                                     s.privateFilled,
                                     static_cast<std::uint32_t>(s.properties.size()),
                                     static_cast<std::uint32_t>(s.contexts.size()),
                                     s.properties.empty() ? 0 : properties,
                                     s.contexts.empty() ? 0 : contexts};
    for (std::uint32_t n = 0; n < 8; ++n) WriteNumber(result + kSessionInfoSize + 4 * n, numbers[n]);
    for (std::size_t n = 0; n < s.contexts.size(); ++n) {
      const auto entry = contexts + static_cast<std::uint32_t>(n) * 8;
      WriteNumber(entry, s.contexts[n].id);
      WriteNumber(entry + 4, s.contexts[n].value);
    }
    for (std::size_t n = 0; n < s.properties.size(); ++n) {
      const auto& p = s.properties[n];
      const std::uint32_t entry = properties + static_cast<std::uint32_t>(n) * kPropertySize;
      const std::uint32_t type = p.id >> 28;
      const std::uint8_t blank[kPropertySize]{};
      WriteGuest(entry, blank);
      WriteNumber(entry, p.id);
      WriteNumber(entry + 8, static_cast<std::uint8_t>(type));
      if (type == 4 || type == 6) {  // Text and binary are stored by pointer.
        WriteNumber(entry + 16, static_cast<std::uint32_t>(p.value.size()));
        WriteNumber(entry + 20, next);
        WriteGuest(next, p.value);
        next += static_cast<std::uint32_t>((p.value.size() + 7) & ~std::size_t{7});
      } else {
        WriteGuest(entry + 16, std::span(p.value).first(std::min<std::size_t>(p.value.size(), 8)));
      }
    }
    ++count;
  }
  WriteNumber(at, count);
  WriteNumber(at + 4, count ? at + 8 : 0);
  return count;
}

std::vector<Session> Searchable(const std::vector<Context>& wanted) {
  std::vector<Session> out;
  SearchScope scope;
  SessionId one;
  {
    auto& state = Shared();
    std::lock_guard lock(state.mutex);
    scope = state.scope;
    one = state.wanted;
  }
  if (scope == SearchScope::kNone) return out;
  for (auto& found : Lan().Sessions()) {
    const auto& s = found.session;
    if (!(s.flags & kListed) || s.publicFilled >= s.publicSlots) continue;
    if (scope == SearchScope::kOne) {
      if (s.id == one) out.push_back(std::move(found.session));
      continue;
    }
    // A context that both sides state must be equal, such as the game mode.
    const bool differs = std::ranges::any_of(wanted, [&](const Context& w) {
      return std::ranges::any_of(s.contexts, [&](const Context& c) { return c.id == w.id && c.value != w.value; });
    });
    if (!differs) out.push_back(std::move(found.session));
  }
  return out;
}

void Search(const char* name, std::uint32_t procedure, std::uint32_t limit, std::uint32_t propertyCount,
            std::uint32_t contextCount, std::uint32_t properties, std::uint32_t contexts, std::uint32_t sizeAt,
            std::uint32_t results) {
  std::vector<Context> wanted;
  for (std::uint32_t i = 0; i < std::min<std::uint32_t>(contextCount, 64); ++i)
    wanted.push_back({ReadNumber<std::uint32_t>(contexts + 8 * i), ReadNumber<std::uint32_t>(contexts + 8 * i + 4)});
  const auto count = WriteResults(results, ReadNumber<std::uint32_t>(sizeAt), limit, Searchable(wanted));
  REXLOG_INFO("LAN: {} procedure {} with {} properties, {} contexts: {} of {} sessions", name, procedure,
              propertyCount, contextCount, count, Lan().Sessions().size());
  for (const auto& w : wanted) REXLOG_DEBUG("LAN:   wanted context {:X} = {:X}", w.id, w.value);
  for (std::uint32_t i = 0; i < std::min<std::uint32_t>(propertyCount, 64); ++i)
    REXLOG_DEBUG("LAN:   wanted property {:X} = {:X}", ReadNumber<std::uint32_t>(properties + kPropertySize * i),
                 ReadNumber<std::uint64_t>(properties + kPropertySize * i + 16));
}

// Adds or removes `count` players of a session.
void ChangeMembers(std::uint32_t handle, std::uint32_t count, std::uint32_t players, std::uint32_t privateFlags,
                   bool local, bool join) {
  auto& state = Shared();
  std::lock_guard lock(state.mutex);
  auto it = state.sessions.find(handle);
  if (it == state.sessions.end()) return;
  for (std::uint32_t i = 0; i < std::min<std::uint32_t>(count, 64); ++i) {
    const std::uint64_t player =
        local ? ReadNumber<std::uint32_t>(players + 4 * i) : ReadNumber<std::uint64_t>(players + 8 * i);
    if (join) it->second.members[player] = privateFlags && ReadNumber<std::uint32_t>(privateFlags + 4 * i) != 0;
    else it->second.members.erase(player);
  }
  REXLOG_INFO("LAN: {} player {} session, now {}", local ? "local" : "remote", join ? "joined" : "left",
              it->second.members.size());
  Publish(state, it->second);
}

void TraceCall(const char* name, std::uint32_t caller) {
  static const bool trace = std::getenv("DRIVERSF_LAN_TRACE") != nullptr;
  if (trace) REXLOG_INFO("LAN: call {} from {:08X}", name, caller);
}

bool Accepted(std::uint32_t result) { return result == 0 || result == 997; }  // 997 is "pending".

}  // namespace

std::vector<FoundSession> driversf::OpenServers() {
  auto found = Lan().Sessions();
  std::erase_if(found, [](const FoundSession& s) { return !(s.session.flags & kListed); });
  return found;
}

void driversf::SetSearchScope(SearchScope scope, const SessionId& id) {
  auto& state = Shared();
  std::lock_guard lock(state.mutex);
  state.scope = scope;
  state.wanted = id;
}

// XSessionCreate(flags, user, public, private, nonce, info, overlapped, handle)
REX_EXTERN(__imp__sub_82417470);
REX_HOOK_RAW(sub_82417470) {
  const auto flags = ctx.r3.u32, pub = ctx.r5.u32, priv = ctx.r6.u32, nonce = ctx.r7.u32, info = ctx.r8.u32,
             handleAt = ctx.r10.u32;
  if (!LanEnabled()) {
    __imp__sub_82417470(ctx, base);
    return;
  }
  LocalSession local;
  local.hosted = flags & kHost;
  auto& s = local.session;
  s.flags = flags;
  s.publicSlots = std::min<std::uint32_t>(pub, 64);
  s.privateSlots = std::min<std::uint32_t>(priv, 64);
  if (local.hosted) {
    NewIdentity(s);
    WriteInfo(info, s);
    WriteNumber(nonce, s.nonce);
  } else {
    ReadInfo(info, s);
    if (auto found = Lan().Find(s.id)) WriteNumber(nonce, found->session.nonce);
  }
  __imp__sub_82417470(ctx, base);
  REXLOG_INFO("LAN: session {} flags {:X}, {} public and {} private slots, result {:X}",
              local.hosted ? "hosted" : "joined", flags, pub, priv, ctx.r3.u32);
  if (!Accepted(ctx.r3.u32)) return;
  auto& state = Shared();
  std::lock_guard lock(state.mutex);
  Publish(state, state.sessions.insert_or_assign(ReadNumber<std::uint32_t>(handleAt), std::move(local)).first->second);
}

// XSessionDelete(session, overlapped)
REX_EXTERN(__imp__sub_824176E0);
REX_HOOK_RAW(sub_824176E0) {
  const auto handle = ctx.r3.u32;
  __imp__sub_824176E0(ctx, base);
  if (!LanEnabled()) return;
  auto& state = Shared();
  std::lock_guard lock(state.mutex);
  auto it = state.sessions.find(handle);
  if (it == state.sessions.end()) return;
  REXLOG_INFO("LAN: session deleted");
  if (it->second.hosted) Lan().Withdraw(it->second.session.id);
  state.qosData.erase(it->second.session.id);
  state.sessions.erase(it);
}

// XSessionModify(session, flags, public, private, overlapped)
REX_EXTERN(__imp__sub_82417620);
REX_HOOK_RAW(sub_82417620) {
  const auto handle = ctx.r3.u32, flags = ctx.r4.u32, pub = ctx.r5.u32, priv = ctx.r6.u32;
  __imp__sub_82417620(ctx, base);
  if (!LanEnabled()) return;
  auto& state = Shared();
  std::lock_guard lock(state.mutex);
  auto it = state.sessions.find(handle);
  if (it == state.sessions.end()) return;
  auto& s = it->second.session;
  REXLOG_INFO("LAN: session modified, flags {:X} to {:X}, {} public and {} private slots", s.flags, flags, pub, priv);
  s.flags = flags;
  s.publicSlots = std::min<std::uint32_t>(pub, 64);
  s.privateSlots = std::min<std::uint32_t>(priv, 64);
  Publish(state, it->second);
}

#define DRIVERSF_MEMBERS(symbol, privateFlags, local, join)                             \
  REX_EXTERN(__imp__##symbol);                                                          \
  REX_HOOK_RAW(symbol) {                                                                \
    const auto handle = ctx.r3.u32, count = ctx.r4.u32, players = ctx.r5.u32;           \
    [[maybe_unused]] const auto slots = ctx.r6.u32;                                     \
    __imp__##symbol(ctx, base);                                                         \
    if (LanEnabled()) ChangeMembers(handle, count, players, privateFlags, local, join); \
  }
DRIVERSF_MEMBERS(sub_82417790, slots, true, true)   // XSessionJoinLocal
DRIVERSF_MEMBERS(sub_82417840, slots, false, true)  // XSessionJoinRemote
DRIVERSF_MEMBERS(sub_824178F0, 0, true, false)      // XSessionLeaveLocal
DRIVERSF_MEMBERS(sub_82417998, 0, false, false)     // XSessionLeaveRemote
#undef DRIVERSF_MEMBERS

// XSessionMigrateHost(session, user, info, overlapped). With a user this PC
// becomes the host; without one `info` describes the new host.
REX_EXTERN(__imp__sub_82418700);
REX_HOOK_RAW(sub_82418700) {
  const auto handle = ctx.r3.u32, user = ctx.r4.u32, info = ctx.r5.u32;
  if (LanEnabled()) {
    auto& state = Shared();
    std::lock_guard lock(state.mutex);
    if (auto it = state.sessions.find(handle); it != state.sessions.end()) {
      auto& local = it->second;
      if (local.hosted) Lan().Withdraw(local.session.id);
      local.hosted = user != kNoUser;
      if (local.hosted) {
        NewIdentity(local.session);
        local.session.flags |= kHost;
        WriteInfo(info, local.session);
      } else {
        local.session.flags &= ~kHost;
        ReadInfo(info, local.session);
      }
      REXLOG_INFO("LAN: host migration, this PC is {}", local.hosted ? "the host" : "a client");
      Publish(state, local);
    }
  }
  __imp__sub_82418700(ctx, base);
}

// XSessionSearch(procedure, user, limit, property count, context count,
//                properties, contexts, size, results, overlapped)
REX_EXTERN(__imp__sub_82417A40);
REX_HOOK_RAW(sub_82417A40) {
  const auto procedure = ctx.r3.u32, limit = ctx.r5.u32, propertyCount = ctx.r6.u32, contextCount = ctx.r7.u32,
             properties = ctx.r8.u32, contexts = ctx.r9.u32, sizeAt = ctx.r10.u32,
             results = ReadNumber<std::uint32_t>(ctx.r1.u32 + 84);
  __imp__sub_82417A40(ctx, base);
  if (LanEnabled() && Accepted(ctx.r3.u32))
    Search("search", procedure, limit, propertyCount, contextCount, properties, contexts, sizeAt, results);
}

// XSessionSearchEx has the number of players after the limit.
REX_EXTERN(__imp__sub_82417B28);
REX_HOOK_RAW(sub_82417B28) {
  const auto procedure = ctx.r3.u32, limit = ctx.r5.u32, propertyCount = ctx.r7.u32, contextCount = ctx.r8.u32,
             properties = ctx.r9.u32, contexts = ctx.r10.u32, sizeAt = ReadNumber<std::uint32_t>(ctx.r1.u32 + 84),
             results = ReadNumber<std::uint32_t>(ctx.r1.u32 + 92);
  __imp__sub_82417B28(ctx, base);
  if (LanEnabled() && Accepted(ctx.r3.u32))
    Search("extended search", procedure, limit, propertyCount, contextCount, properties, contexts, sizeAt, results);
}

// XSessionSearchByID(id, user, size, results, overlapped)
REX_EXTERN(__imp__sub_82417C10);
REX_HOOK_RAW(sub_82417C10) {
  SessionId id;
  for (int i = 0; i < 8; ++i) id[i] = static_cast<std::uint8_t>(ctx.r3.u64 >> (56 - 8 * i));
  const auto sizeAt = ctx.r5.u32, results = ctx.r6.u32;
  __imp__sub_82417C10(ctx, base);
  if (!LanEnabled() || !Accepted(ctx.r3.u32)) return;
  std::vector<Session> found;
  if (auto match = Lan().Find(id)) found.push_back(match->session);
  REXLOG_INFO("LAN: search by id found {}", WriteResults(results, ReadNumber<std::uint32_t>(sizeAt), 1, found));
}

// XUserSetContextEx(user, id, value, overlapped)
REX_EXTERN(__imp__sub_822E18C8);
REX_HOOK_RAW(sub_822E18C8) {
  const auto id = ctx.r4.u32, value = ctx.r5.u32;
  __imp__sub_822E18C8(ctx, base);
  if (!LanEnabled()) return;
  REXLOG_INFO("LAN: context {:X} = {:X}", id, value);
  auto& state = Shared();
  std::lock_guard lock(state.mutex);
  state.contexts[id] = value;
  PublishAll(state);
}

// XUserSetPropertyEx(user, id, size, value, overlapped)
REX_EXTERN(__imp__sub_822E1960);
REX_HOOK_RAW(sub_822E1960) {
  const auto id = ctx.r4.u32, size = ctx.r5.u32, at = ctx.r6.u32;
  __imp__sub_822E1960(ctx, base);
  if (!LanEnabled() || size > kMaxPropertySize) return;
  std::vector<std::uint8_t> value(size);
  if (!ReadGuest(at, value)) return;
  REXLOG_DEBUG("LAN: property {:X}, {} bytes, starts {:X}", id, size, size >= 4 ? ReadNumber<std::uint32_t>(at) : 0);
  auto& state = Shared();
  std::lock_guard lock(state.mutex);
  state.properties[id] = std::move(value);
  PublishAll(state);
}

// XNetGetTitleXnAddr(address)
REX_EXTERN(__imp__sub_824169F8);
REX_HOOK_RAW(sub_824169F8) {
  const auto out = ctx.r3.u32;
  __imp__sub_824169F8(ctx, base);
  if (!LanEnabled()) return;
  const auto machine = OwnMachine();
  constexpr std::uint32_t kNone = 0x01, kDhcp = 0x08, kGateway = 0x20, kDns = 0x40, kOnline = 0x80;
  ctx.r3.u64 = machine && WriteGuest(out, *machine) ? kDhcp | kGateway | kDns | kOnline : kNone;
}

// XNetCreateKey(id, key)
REX_EXTERN(__imp__sub_82416870);
REX_HOOK_RAW(sub_82416870) {
  const auto id = ctx.r3.u32, key = ctx.r4.u32;
  __imp__sub_82416870(ctx, base);
  if (!LanEnabled()) return;
  Session fresh;
  NewIdentity(fresh);
  fresh.id[0] &= 0x1F;  // The console's mark for system link.
  ctx.r3.u64 = WriteGuest(id, fresh.id) && WriteGuest(key, fresh.key) ? 0 : 1;
}

// Keys and secure associations belong to the console's network layer. LAN
// traffic uses plain UDP, so these steps succeed without doing anything.
#define DRIVERSF_LAN_ANSWER(symbol, answer) \
  REX_EXTERN(__imp__##symbol);              \
  REX_HOOK_RAW(symbol) {                    \
    const auto caller = static_cast<std::uint32_t>(ctx.lr); \
    __imp__##symbol(ctx, base);             \
    if (!LanEnabled()) return;              \
    ctx.r3.u64 = answer;                    \
    TraceCall(#symbol, caller);             \
  }
DRIVERSF_LAN_ANSWER(sub_82416880, 0)  // XNetRegisterKey
DRIVERSF_LAN_ANSWER(sub_82416890, 0)  // XNetUnregisterKey
DRIVERSF_LAN_ANSWER(sub_82416900, 0)  // XNetUnregisterInAddr
DRIVERSF_LAN_ANSWER(sub_82416920, 0)  // XNetConnect
DRIVERSF_LAN_ANSWER(sub_82416930, 2)  // XNetGetConnectStatus: connected
#undef DRIVERSF_LAN_ANSWER

// XNetXnAddrToInAddr(machine, session id, address)
REX_EXTERN(__imp__sub_824168A0);
REX_HOOK_RAW(sub_824168A0) {
  const auto machineAt = ctx.r3.u32, idAt = ctx.r4.u32;
  const auto caller = static_cast<std::uint32_t>(ctx.lr);
  __imp__sub_824168A0(ctx, base);
  if (LanEnabled()) TraceCall(ctx.r3.u32 ? "XNetXnAddrToInAddr failed" : "XNetXnAddrToInAddr", caller);
  if (!LanEnabled() || ctx.r3.u32 != 0) return;
  MachineAddress machine;
  SessionId id;
  if (!ReadGuest(machineAt, machine) || !ReadGuest(idAt, id)) return;
  if (const auto own = OwnMachine(); own && AddressOf(*own) == AddressOf(machine)) return;
  static std::mutex mutex;
  static std::map<Ipv4, std::pair<SessionId, std::chrono::steady_clock::time_point>> greeted;
  std::lock_guard lock(mutex);
  const auto now = std::chrono::steady_clock::now();
  if (greeted.size() > 256) greeted.clear();
  auto& last = greeted[AddressOf(machine)];
  if (last.first == id && now - last.second < std::chrono::seconds(1)) return;
  last = {id, now};
  Lan().Greet(machine, id);
}

// XNetInAddrToXnAddr(address, machine, session id)
REX_EXTERN(__imp__sub_824168D0);
REX_HOOK_RAW(sub_824168D0) {
  const auto address = ctx.r3.u32, machineAt = ctx.r4.u32, idAt = ctx.r5.u32;
  const auto caller = static_cast<std::uint32_t>(ctx.lr);
  __imp__sub_824168D0(ctx, base);
  if (!LanEnabled()) return;
  TraceCall("XNetInAddrToXnAddr", caller);
  const Ipv4 ip{static_cast<std::uint8_t>(address >> 24), static_cast<std::uint8_t>(address >> 16),
                static_cast<std::uint8_t>(address >> 8), static_cast<std::uint8_t>(address)};
  auto peer = Lan().MachineAt(ip);
  if (const auto own = OwnMachine(); !peer && own && AddressOf(*own) == ip) peer = PeerMachine{*own, {}};
  if (!peer) {
    REXLOG_WARN("LAN: an address without a known machine");
    ctx.r3.u64 = 10022;  // WSAEINVAL
    return;
  }
  if (machineAt) WriteGuest(machineAt, peer->machine);
  if (idAt) WriteGuest(idAt, peer->session);
  ctx.r3.u64 = 0;
}

// XNetQosListen(session id, data, size, bits per second, flags)
REX_EXTERN(__imp__sub_82416968);
REX_HOOK_RAW(sub_82416968) {
  const auto idAt = ctx.r3.u32, data = ctx.r4.u32, size = ctx.r5.u32, flags = ctx.r7.u32;
  __imp__sub_82416968(ctx, base);
  if (!LanEnabled()) return;
  ctx.r3.u64 = 0;
  SessionId id;
  if (!ReadGuest(idAt, id)) return;
  constexpr std::uint32_t kSetData = 0x04, kRelease = 0x10;
  auto& state = Shared();
  std::lock_guard lock(state.mutex);
  if (flags & kRelease) state.qosData.erase(id);
  if (!(flags & kSetData)) return;
  if (size > kMaxQosData) {
    REXLOG_ERROR("LAN: session data of {} bytes is too large to announce", size);
    return;
  }
  std::vector<std::uint8_t> bytes(size);
  if (!ReadGuest(data, bytes)) return;
  state.qosData[id] = std::move(bytes);
  PublishAll(state);
}

// XNetQosLookup(machine count, machines, ids, keys, address count, addresses,
//               services, probes, bits per second, flags, event, result)
REX_EXTERN(__imp__sub_82416988);
REX_EXTERN(__imp__NtSetEvent);
REX_HOOK_RAW(sub_82416988) {
  if (!LanEnabled()) {
    __imp__sub_82416988(ctx, base);
    return;
  }
  constexpr std::uint32_t kBlock = 64 * 1024, kInfoSize = 24, kMaxTargets = 64;
  const auto machines = std::min(ctx.r3.u32, kMaxTargets), ids = ctx.r5.u32,
             targets = std::min(machines + std::min(ctx.r7.u32, kMaxTargets), kMaxTargets), probes = ctx.r10.u32,
             event = ReadNumber<std::uint32_t>(ctx.r1.u32 + 100),
             resultAt = ReadNumber<std::uint32_t>(ctx.r1.u32 + 108);
  auto& state = Shared();
  std::uint32_t block = 0;
  {
    std::lock_guard lock(state.mutex);
    if (!state.qosFree.empty()) {
      block = *state.qosFree.begin();
      state.qosFree.erase(state.qosFree.begin());
    } else if (auto fresh = REX_GUEST_MEMORY()->Allocate(kBlock, 4096, rex::kernel::GuestProtect::kReadWrite)) {
      block = *fresh;
    }
    if (block) state.qosUsed.insert(block);
  }
  if (!block) {
    ctx.r3.u64 = 10055;  // WSAENOBUFS
    return;
  }
  // XNQOS: count, pending, then 24 bytes for each target.
  WriteNumber(block, targets);
  WriteNumber(block + 4, std::uint32_t{0});
  std::uint32_t data = block + 8 + kMaxTargets * kInfoSize, reached = 0;
  for (std::uint32_t i = 0; i < targets; ++i) {
    const std::uint32_t info = block + 8 + i * kInfoSize;
    std::uint8_t blank[kInfoSize]{};
    blank[0] = 0x01;  // Complete, not contacted.
    WriteGuest(info, blank);
    SessionId id;
    if (i >= machines || !ReadGuest(ReadNumber<std::uint32_t>(ids + 4 * i), id)) continue;
    const auto found = Lan().Find(id);
    if (!found) continue;
    ++reached;
    const auto& bytes = found->session.qosData;
    const auto ping = static_cast<std::uint16_t>(std::clamp<std::uint32_t>(found->pingMs, 1, 1000));
    const auto sent = static_cast<std::uint16_t>(std::clamp<std::uint32_t>(probes, 1, 100));
    WriteNumber(info, static_cast<std::uint8_t>(bytes.empty() ? 0x03 : 0x0B));  // Complete, contacted, data received.
    WriteNumber(info + 2, sent);
    WriteNumber(info + 4, sent);
    if (!bytes.empty()) {
      WriteNumber(info + 6, static_cast<std::uint16_t>(bytes.size()));
      WriteNumber(info + 8, data);
      WriteGuest(data, bytes);
      data += kMaxQosData;
    }
    WriteNumber(info + 12, ping);
    WriteNumber(info + 14, ping);
    WriteNumber(info + 16, std::uint32_t{10'000'000});
    WriteNumber(info + 20, std::uint32_t{10'000'000});
  }
  WriteNumber(resultAt, block);
  REXLOG_INFO("LAN: ping lookup reached {} of {} sessions", reached, targets);
  if (event) {
    auto call = ctx;
    call.r3.u64 = event;
    call.r4.u64 = 0;
    __imp__NtSetEvent(call, base);
  }
  ctx.r3.u64 = 0;
}

// XNetQosRelease(result)
REX_EXTERN(__imp__sub_824169E8);
REX_HOOK_RAW(sub_824169E8) {
  if (LanEnabled()) {
    auto& state = Shared();
    std::lock_guard lock(state.mutex);
    if (state.qosUsed.erase(ctx.r3.u32)) {
      state.qosFree.insert(ctx.r3.u32);
      ctx.r3.u64 = 0;
      return;
    }
  }
  __imp__sub_824169E8(ctx, base);
}

// bind(socket, name, length). With a fixed address the title's sockets use only
// that address, so two copies can run on one PC.
REX_EXTERN(__imp__sub_824170A0);
REX_HOOK_RAW(sub_824170A0) {
  const auto socket = ctx.r3.u32, name = ctx.r4.u32;
  const auto port = ReadNumber<std::uint16_t>(name + 2);
  const bool any = LanEnabled() && FixedAddress() && ReadNumber<std::uint32_t>(name + 4) == 0;
  if (any) WriteGuest(name + 4, *FixedAddress());
  __imp__sub_824170A0(ctx, base);
  if (any) WriteNumber(name + 4, std::uint32_t{0});
  if (LanEnabled()) REXLOG_INFO("LAN: title socket {:X} on port {}, result {}", socket, port, ctx.r3.s32);
}

namespace {
// With DRIVERSF_LAN_TRACE, counts the title's datagrams for each address. Packet
// contents are never logged.
void TraceDatagram(const char* direction, std::uint32_t socket, std::uint32_t name, std::int32_t result) {
  static const bool trace = std::getenv("DRIVERSF_LAN_TRACE") != nullptr;
  if (!trace || !name) return;
  static std::mutex mutex;
  static std::map<std::string, std::uint32_t> seen;
  Ipv4 ip{};
  ReadGuest(name + 4, ip);
  const auto key = std::format("{} socket {:X} {}.{}.{}.{}:{} {}", direction, socket, ip[0], ip[1], ip[2], ip[3],
                               ReadNumber<std::uint16_t>(name + 2), result < 0 ? "failed" : "ok");
  std::lock_guard lock(mutex);
  const auto count = ++seen[key];
  if (count == 1 || count == 10 || count % 1000 == 0) REXLOG_INFO("LAN: {} x{}", key, count);
}
}  // namespace

// sendto(socket, data, size, flags, address, length)
REX_EXTERN(__imp__sub_824171E0);
REX_HOOK_RAW(sub_824171E0) {
  const auto socket = ctx.r3.u32, name = ctx.r7.u32;
  // The title also sends messages to itself. With a fixed address it does not
  // listen on 127.0.0.1, so these go to the fixed address.
  Ipv4 to{};
  const bool self = LanEnabled() && FixedAddress() && ReadGuest(name + 4, to) && to == kLoopback;
  if (self) WriteGuest(name + 4, *FixedAddress());
  __imp__sub_824171E0(ctx, base);
  if (self) WriteGuest(name + 4, kLoopback);
  if (LanEnabled()) TraceDatagram("sent on", socket, name, ctx.r3.s32);
}

void driversf::RestoreLoopback(std::uint32_t name) {
  Ipv4 from{};
  if (name && FixedAddress() && ReadGuest(name + 4, from) && from == *FixedAddress()) WriteGuest(name + 4, kLoopback);
}

// recvfrom(socket, data, size, flags, address, length)
REX_EXTERN(__imp__sub_82417150);
REX_HOOK_RAW(sub_82417150) {
  const auto socket = ctx.r3.u32, name = ctx.r7.u32;
  __imp__sub_82417150(ctx, base);
  if (LanEnabled() && ctx.r3.s32 > 0) RestoreLoopback(name);
  if (LanEnabled() && ctx.r3.s32 > 0) TraceDatagram("received on", socket, name, ctx.r3.s32);
}

// WSASendTo(socket, buffers, count, sent, flags, address, length, overlapped)
REX_EXTERN(__imp__sub_82417200);
REX_HOOK_RAW(sub_82417200) {
  const auto socket = ctx.r3.u32, name = ctx.r8.u32;
  Ipv4 to{};
  const bool self = LanEnabled() && FixedAddress() && ReadGuest(name + 4, to) && to == kLoopback;
  if (self) WriteGuest(name + 4, *FixedAddress());
  __imp__sub_82417200(ctx, base);
  if (self) WriteGuest(name + 4, kLoopback);
  if (LanEnabled()) TraceDatagram("match data sent on", socket, name, ctx.r3.s32);
}

// WSARecvFrom(socket, buffers, count, received, flags, address, length, overlapped, routine)
REX_EXTERN(__imp__sub_82417170);
REX_HOOK_RAW(sub_82417170) {
  const auto socket = ctx.r3.u32, name = ctx.r8.u32;
  __imp__sub_82417170(ctx, base);
  if (LanEnabled() && ctx.r3.s32 == 0) {
    RestoreLoopback(name);
    TraceDatagram("match data received on", socket, name, 0);
  }
}
