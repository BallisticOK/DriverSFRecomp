#pragma once
// LAN session service: announces hosted sessions, keeps a list of sessions on
// the network and measures their ping. Runs its own UDP socket and thread.
#include "lan_protocol.h"
#include "server_directory.h"

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace driversf::lan {

struct ServiceOptions {
  MachineAddress machine{};
  Ipv4 bind{};              // 0.0.0.0 listens on every adapter.
  std::vector<Ipv4> peers;  // Direct addresses, for networks without broadcast.
  std::uint16_t port = 3075;
  std::string directory;    // Internet server list, "name" or "name:port". Empty: not used.
};

struct FoundSession {
  Session session;
  std::uint32_t pingMs = 0;
  bool measured = false;
};

struct PeerMachine {
  MachineAddress machine{};
  SessionId session{};
};

class Service {
 public:
  explicit Service(ServiceOptions options);
  ~Service();
  Service(const Service&) = delete;
  Service& operator=(const Service&) = delete;

  bool Running() const { return running_; }
  // Starts or updates the announcement of a session hosted here. False when
  // the session does not fit in one packet.
  bool Host(const Session& session);
  void Withdraw(const SessionId& id);
  std::vector<FoundSession> Sessions() const;
  std::optional<FoundSession> Find(const SessionId& id) const;
  // Tells the host which machine is about to connect.
  void Greet(const MachineAddress& host, const SessionId& id);
  std::optional<PeerMachine> MachineAt(const Ipv4& address) const;

  // Public for tests: handles one datagram as if `from` had sent it.
  void Receive(std::span<const std::uint8_t> bytes, const Ipv4& from, std::uint16_t port = 0);

 private:
  using Clock = std::chrono::steady_clock;
  struct Entry {
    FoundSession found;
    std::uint64_t instance = 0;
    Clock::time_point seen;
  };
  struct Peer {
    PeerMachine machine;
    Clock::time_point seen;
  };
  void Run(std::stop_token stop);
  void Tick();
  void Broadcast(const Packet& packet);
  void SendTo(const Packet& packet, const Ipv4& to, std::uint16_t port = 0);
  void FindDirectory();
  void AskDirectory(directory::Type type);
  void FromDirectory(std::span<const std::uint8_t> bytes);
  void TickInternet();
  Packet Make() const;
  std::uint64_t Now() const;

  ServiceOptions options_;
  std::uint64_t instance_ = 0, pingSecret_ = 0;
  std::uintptr_t socket_ = ~std::uintptr_t{0};
  bool running_ = false;
  mutable std::mutex mutex_;
  std::map<SessionId, Session> hosted_;
  std::map<SessionId, Entry> found_;
  std::map<Ipv4, Peer> peers_;
  // Only used on the service thread.
  std::optional<directory::Endpoint> directory_;
  std::uint64_t cookie_ = 0;
  std::map<Ipv4, Clock::time_point> remote_;  // Servers the internet list told us about.
  std::uint32_t ticks_ = 0;
  bool listed_ = false;

  mutable std::atomic<Clock::time_point> wanted_{};  // When somebody last asked for sessions.
  std::jthread thread_;
};

// Reads "192.168.1.20". Nothing for any other text.
std::optional<Ipv4> ParseIpv4(std::string_view text);

}  // namespace driversf::lan
