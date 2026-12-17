#include "lan_service.h"

#include "lan_address.h"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <random>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mstcpip.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#endif

namespace driversf::lan {
namespace {

using namespace std::chrono_literals;
constexpr auto kAnnounceEvery = 1s;
constexpr auto kSessionExpires = 5s;
constexpr auto kPeerExpires = 10min;
constexpr auto kRemoteExpires = 30s;
constexpr auto kBrowsing = 10s;  // Asks the internet list this long after the last look at the sessions.
constexpr std::size_t kMaxRemote = 256;
constexpr std::size_t kMaxSessions = 128, kMaxPeers = 256;

std::uint64_t RandomNumber() {
  std::random_device random;
  return (std::uint64_t{random()} << 32) | random();
}

#ifdef _WIN32
sockaddr_in SocketAddress(const Ipv4& address, std::uint16_t port) {
  sockaddr_in out{};
  out.sin_family = AF_INET;
  out.sin_port = htons(port);
  std::memcpy(&out.sin_addr, address.data(), 4);
  return out;
}
#endif

}  // namespace

std::optional<Ipv4> ParseIpv4(std::string_view text) {
  Ipv4 out{};
  const char *at = text.data(), *end = at + text.size();
  for (int i = 0; i < 4; ++i) {
    if (i && (at == end || *at++ != '.')) return std::nullopt;
    const auto [next, error] = std::from_chars(at, end, out[i]);
    if (error != std::errc{} || next == at) return std::nullopt;
    at = next;
  }
  if (at != end) return std::nullopt;
  return out;
}

Service::Service(ServiceOptions options)
    : options_(std::move(options)), instance_(RandomNumber()), pingSecret_(RandomNumber()) {
#ifdef _WIN32
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return;
  const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (s == INVALID_SOCKET) return;
  const BOOL yes = TRUE;
  setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
  // Without this a refused datagram to one peer makes the next receive fail.
  BOOL report = FALSE;
  DWORD returned = 0;
  WSAIoctl(s, SIO_UDP_CONNRESET, &report, sizeof(report), nullptr, 0, &returned, nullptr, nullptr);
  const auto local = SocketAddress(options_.bind, options_.port);
  if (bind(s, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) != 0) {
    closesocket(s);
    return;
  }
  socket_ = s;
  running_ = true;
  thread_ = std::jthread([this](std::stop_token stop) { Run(stop); });
#endif
}

Service::~Service() {
  if (thread_.joinable()) {
    thread_.request_stop();
    thread_.join();
  }
#ifdef _WIN32
  if (running_) closesocket(socket_);
#endif
}

std::uint64_t Service::Now() const {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());
}

Packet Service::Make() const {
  Packet packet;
  packet.instance = instance_;
  packet.sender = options_.machine;
  return packet;
}

void Service::SendTo(const Packet& packet, const Ipv4& to, std::uint16_t port) {
#ifdef _WIN32
  if (!running_) return;
  const auto bytes = Encode(packet);
  if (bytes.empty()) return;
  const auto address = SocketAddress(to, port ? port : options_.port);
  sendto(socket_, reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), 0,
         reinterpret_cast<const sockaddr*>(&address), sizeof(address));
#endif
}

void Service::Broadcast(const Packet& packet) {
  for (const auto& broadcast : QueryBroadcastAddresses()) SendTo(packet, broadcast);
  for (const auto& peer : options_.peers) SendTo(packet, peer);
}

bool Service::Host(const Session& session) {
  auto packet = Make();
  packet.body = Announce{session};
  if (Encode(packet).empty()) return false;
  {
    std::lock_guard lock(mutex_);
    hosted_[session.id] = session;
  }
  Broadcast(packet);
  return true;
}

void Service::Withdraw(const SessionId& id) {
  {
    std::lock_guard lock(mutex_);
    if (!hosted_.erase(id)) return;
  }
  auto packet = Make();
  packet.body = lan::Withdraw{id};
  Broadcast(packet);
}

std::vector<FoundSession> Service::Sessions() const {
  wanted_ = Clock::now();
  std::lock_guard lock(mutex_);
  std::vector<FoundSession> out;
  for (const auto& [id, entry] : found_) out.push_back(entry.found);
  return out;
}

std::optional<FoundSession> Service::Find(const SessionId& id) const {
  std::lock_guard lock(mutex_);
  if (auto it = found_.find(id); it != found_.end()) return it->second.found;
  return std::nullopt;
}

void Service::Greet(const MachineAddress& host, const SessionId& id) {
  auto packet = Make();
  packet.body = Hello{id};
  // Twice, because a lost packet would leave the host without our address.
  SendTo(packet, AddressOf(host));
  SendTo(packet, AddressOf(host));
}

std::optional<PeerMachine> Service::MachineAt(const Ipv4& address) const {
  std::lock_guard lock(mutex_);
  if (auto it = peers_.find(address); it != peers_.end()) return it->second.machine;
  return std::nullopt;
}

void Service::Receive(std::span<const std::uint8_t> bytes, const Ipv4& from, std::uint16_t port) {
  auto packet = Decode(bytes);
  if (!packet || packet->instance == instance_) return;
  // The source of the datagram is the only address we trust.
  SetAddress(packet->sender, from);
  const auto now = Clock::now();
  std::unique_lock lock(mutex_);
  auto known = peers_.find(from);
  if (known == peers_.end()) {
    if (peers_.size() >= kMaxPeers) return;
    known = peers_.emplace(from, Peer{}).first;
  }
  known->second.machine.machine = packet->sender;
  known->second.seen = now;

  if (auto* announce = std::get_if<Announce>(&packet->body)) {
    auto& session = announce->session;
    if (hosted_.contains(session.id)) return;
    session.host = packet->sender;
    auto it = found_.find(session.id);
    if (it == found_.end()) {
      if (found_.size() >= kMaxSessions) return;
      it = found_.emplace(session.id, Entry{{}, packet->instance, now}).first;
    } else if (it->second.instance != packet->instance && now - it->second.seen < kSessionExpires) {
      return;  // Another machine cannot take over a live session.
    }
    it->second.instance = packet->instance;
    it->second.found.session = std::move(session);
    it->second.seen = now;
    auto ping = Make();
    ping.body = Ping{Now() ^ pingSecret_};
    lock.unlock();
    SendTo(ping, from, port);
  } else if (auto* withdraw = std::get_if<lan::Withdraw>(&packet->body)) {
    if (auto it = found_.find(withdraw->id); it != found_.end() && it->second.instance == packet->instance)
      found_.erase(it);
  } else if (auto* ping = std::get_if<Ping>(&packet->body)) {
    auto pong = Make();
    pong.body = Pong{ping->stamp};
    lock.unlock();
    SendTo(pong, from, port);
  } else if (auto* pong = std::get_if<Pong>(&packet->body)) {
    const std::uint64_t sent = pong->stamp ^ pingSecret_, received = Now();
    if (sent > received || received - sent > 5000) return;
    for (auto& [id, entry] : found_) {
      if (entry.instance != packet->instance) continue;
      entry.found.pingMs = static_cast<std::uint32_t>(received - sent);
      entry.found.measured = true;
    }
  } else if (auto* hello = std::get_if<Hello>(&packet->body)) {
    known->second.machine.session = hello->id;
  } else if (std::holds_alternative<Look>(packet->body) && !hosted_.empty()) {
    // One answer for one packet of full size, so this cannot be used to flood others.
    auto announce = Make();
    announce.body = Announce{hosted_.rbegin()->second};
    for (const auto& [id, session] : hosted_)
      if (session.flags & kListed) announce.body = Announce{session};
    lock.unlock();
    SendTo(announce, from, port);
  }
}

void Service::FindDirectory() {
#ifdef _WIN32
  if (options_.directory.empty()) return;
  std::string name = options_.directory;
  std::uint16_t port = directory::kPort;
  if (const auto colon = name.find(':'); colon != name.npos) {
    const char *at = name.data() + colon + 1, *end = name.data() + name.size();
    const auto [next, error] = std::from_chars(at, end, port);
    if (error != std::errc{} || next != end || !port) return;
    name.resize(colon);
  }
  addrinfo hints{}, *result = nullptr;
  hints.ai_family = AF_INET;
  if (getaddrinfo(name.c_str(), nullptr, &hints, &result) != 0 || !result) return;
  directory::Endpoint found{{}, port};
  std::memcpy(found.address.data(), &reinterpret_cast<const sockaddr_in*>(result->ai_addr)->sin_addr, 4);
  freeaddrinfo(result);
  directory_ = found;
#endif
}

void Service::AskDirectory(directory::Type type) {
#ifdef _WIN32
  const auto bytes = directory::Encode({type, cookie_, {}});
  const auto address = SocketAddress(directory_->address, directory_->port);
  sendto(socket_, reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), 0,
         reinterpret_cast<const sockaddr*>(&address), sizeof(address));
#endif
}

void Service::FromDirectory(std::span<const std::uint8_t> bytes) {
  const auto message = directory::Decode(bytes);
  if (!message) return;
  if (message->type == directory::Type::kCookie) {
    if (message->cookie == cookie_) return;
    cookie_ = message->cookie;
    ticks_ = 0;  // Ask again at the next tick.
  } else if (message->type == directory::Type::kServers) {
    for (const auto& server : message->servers)
      if (remote_.contains(server) || remote_.size() < kMaxRemote) remote_[server] = Clock::now();
  }
}

void Service::TickInternet() {
  if (options_.directory.empty()) return;
  if (!directory_) {
    if (ticks_++ % 30 == 0) FindDirectory();
    if (!directory_) return;
    ticks_ = 0;
  }
  const auto now = Clock::now();
  bool open = false;
  {
    std::lock_guard lock(mutex_);
    for (const auto& [id, session] : hosted_) open |= (session.flags & kListed) != 0;
  }
  const bool browsing = now - wanted_.load() < kBrowsing;
  std::erase_if(remote_, [&](const auto& r) { return now - r.second > kRemoteExpires; });
  // Until the list has answered once, ask more often: the first packet may be lost.
  const std::uint32_t openEvery = cookie_ ? 10 : 2, listEvery = cookie_ ? 5 : 2;
  if (open ? ticks_ % openEvery == 0 : listed_) AskDirectory(open ? directory::Type::kOpen : directory::Type::kClose);
  listed_ = open;
  if (browsing && ticks_ % listEvery == 0) AskDirectory(directory::Type::kList);
  if (browsing && ticks_ % 2 == 0) {
    auto look = Make();
    look.body = Look{};
    for (const auto& [address, seen] : remote_) SendTo(look, address);
  }
  ++ticks_;
}

void Service::Tick() {
  std::vector<Session> hosted;
  {
    std::lock_guard lock(mutex_);
    const auto now = Clock::now();
    std::erase_if(found_, [&](const auto& e) { return now - e.second.seen > kSessionExpires; });
    std::erase_if(peers_, [&](const auto& e) { return now - e.second.seen > kPeerExpires; });
    for (const auto& [id, session] : hosted_) hosted.push_back(session);
  }
  for (auto& session : hosted) {
    auto packet = Make();
    packet.body = Announce{std::move(session)};
    Broadcast(packet);
  }
}

void Service::Run(std::stop_token stop) {
#ifdef _WIN32
  auto next = Clock::now();
  std::array<std::uint8_t, kMaxPacket + 1> buffer;
  while (!stop.stop_requested()) {
    if (Clock::now() >= next) {
      Tick();
      TickInternet();
      next = Clock::now() + kAnnounceEvery;
    }
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(socket_, &readable);
    timeval wait{0, 100'000};
    if (select(0, &readable, nullptr, nullptr, &wait) <= 0) continue;
    sockaddr_in from{};
    int size = sizeof(from);
    const int count = recvfrom(socket_, reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0,
                               reinterpret_cast<sockaddr*>(&from), &size);
    if (count <= 0) continue;  // Includes datagrams larger than the buffer.
    Ipv4 address;
    std::memcpy(address.data(), &from.sin_addr, 4);
    const std::span<const std::uint8_t> bytes(buffer.data(), static_cast<std::size_t>(count));
    const auto port = ntohs(from.sin_port);
    if (directory_ && directory_->address == address && directory_->port == port) FromDirectory(bytes);
    else Receive(bytes, address, port);
  }
#endif
}

}  // namespace driversf::lan
