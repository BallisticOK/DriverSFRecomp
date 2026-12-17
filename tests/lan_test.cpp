// Host-only tests of the LAN session service. Uses loopback addresses only.
// Run with scripts\native.cmd -Action Test.
#include <cstdio>
#include <fstream>
#include <random>
#include <set>

#include "../src/lan_service.h"
#include "../src/lan_stats.h"
#include "../src/server_directory.h"
#include "../src/server_list.h"

using namespace driversf::lan;
using namespace std::chrono_literals;

namespace {
int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #condition); } } while (0)

Session Sample(std::uint8_t seed) {
  Session s;
  s.id.fill(seed);
  s.key.fill(static_cast<std::uint8_t>(seed + 1));
  s.nonce = 0x0102030405060708;
  s.flags = 0x1F;
  s.publicSlots = 8;
  s.publicFilled = 1;
  s.contexts = {{0x8001, 3}, {0x800A, 0}};
  s.playlist = 4;
  s.properties = {{0x10000001, {0, 0, 0, 7}}, {0x20000002, {1, 2, 3, 4, 5, 6, 7, 8}}};
  s.qosData = {9, 8, 7};
  s.name = "Alpha's server";
  return s;
}

Packet Wrap(decltype(Packet::body) body, std::uint64_t instance = 42) {
  Packet p;
  p.instance = instance;
  p.sender.fill(0x55);
  p.body = std::move(body);
  return p;
}

template <typename F>
bool Eventually(F&& test) {
  for (int i = 0; i < 240; ++i) {
    if (test()) return true;
    std::this_thread::sleep_for(50ms);
  }
  return false;
}

void RoundTrip() {
  const auto sample = Sample(1);
  const auto bytes = Encode(Wrap(Announce{sample}));
  const auto back = Decode(bytes);
  CHECK(back && back->instance == 42);
  CHECK(back && std::get<Announce>(back->body).session == sample);
  for (auto& p : {Wrap(Withdraw{sample.id}), Wrap(Ping{5}), Wrap(Pong{6}), Wrap(Hello{sample.id})}) {
    const auto again = Decode(Encode(p));
    CHECK(again && again->body.index() == p.body.index());
  }
}

void Malformed() {
  const auto good = Encode(Wrap(Announce{Sample(1)}));
  for (std::size_t n = 0; n < good.size(); ++n) CHECK(!Decode(std::span(good).first(n)));
  auto longer = good;
  longer.push_back(0);
  CHECK(!Decode(longer));
  for (std::size_t at : {0u, 4u, 5u}) {
    auto bad = good;
    bad[at] = 0xFF;  // Magic, version, type.
    CHECK(!Decode(bad));
  }
  CHECK(!Decode(std::vector<std::uint8_t>(5000, 0x44)));
  auto full = Sample(1);
  full.publicFilled = 9;  // More players than slots.
  CHECK(Encode(Wrap(Announce{full})).empty());
  auto large = Sample(1);
  large.qosData.resize(kMaxQosData + 1);
  CHECK(Encode(Wrap(Announce{large})).empty());
  // Random damage must never crash or produce an invalid session.
  std::mt19937 random(1);
  for (int i = 0; i < 200000; ++i) {
    auto bad = good;
    for (int k = 0; k < 3; ++k) bad[random() % bad.size()] = static_cast<std::uint8_t>(random());
    if (auto p = Decode(bad))
      if (auto* a = std::get_if<Announce>(&p->body)) {
        CHECK(a->session.publicFilled <= a->session.publicSlots);
        CHECK(a->session.contexts.size() <= kMaxFields);
      }
  }
}

void Addresses() {
  CHECK(ParseIpv4("192.168.1.20") == (Ipv4{192, 168, 1, 20}));
  for (auto text : {"", "1.2.3", "1.2.3.4.5", "1.2.3.256", "a.b.c.d", "1.2.3.4 ", "1..2.3"}) CHECK(!ParseIpv4(text));
}

void Trust() {
  Service s({.machine = {}, .bind = {127, 0, 0, 9}, .peers = {}, .port = 30791});
  const Ipv4 host{10, 0, 0, 2}, thief{10, 0, 0, 3};
  s.Receive(Encode(Wrap(Announce{Sample(1)}, 7)), host);
  auto found = s.Find(Sample(1).id);
  CHECK(found && AddressOf(found->session.host) == host);  // The claimed address is ignored.
  s.Receive(Encode(Wrap(Announce{Sample(1)}, 8)), thief);
  found = s.Find(Sample(1).id);
  CHECK(found && AddressOf(found->session.host) == host);
  s.Receive(Encode(Wrap(Withdraw{Sample(1).id}, 8)), thief);
  CHECK(s.Find(Sample(1).id));
  s.Receive(Encode(Wrap(Withdraw{Sample(1).id}, 7)), host);
  CHECK(!s.Find(Sample(1).id));
  for (int i = 0; i < 1000; ++i) {
    auto flood = Sample(2);
    flood.id = {0, 0, 0, 0, 0, 1, static_cast<std::uint8_t>(i >> 8), static_cast<std::uint8_t>(i)};
    s.Receive(Encode(Wrap(Announce{flood}, 7)), host);
  }
  CHECK(s.Sessions().size() <= 128);
}

void TwoMachines() {
  MachineAddress a{}, b{};
  a.fill(0xA1);
  b.fill(0xB2);
  const Ipv4 ipA{127, 0, 0, 2}, ipB{127, 0, 0, 3};
  Service host({.machine = a, .bind = ipA, .peers = {ipB}, .port = 30790});
  Service guest({.machine = b, .bind = ipB, .peers = {ipA}, .port = 30790});
  CHECK(host.Running() && guest.Running());
  auto session = Sample(3);
  host.Host(session);
  CHECK(Eventually([&] { auto f = guest.Find(session.id); return f && f->measured; }));
  const auto found = guest.Find(session.id);
  CHECK(found && AddressOf(found->session.host) == ipA && found->session.host[10] == 0xA1);
  CHECK(found && found->session.key == session.key && found->pingMs < 500);
  CHECK(host.Sessions().empty());  // Own sessions are not search results.
  if (found) guest.Greet(found->session.host, session.id);
  CHECK(Eventually([&] { auto m = host.MachineAt(ipB); return m && m->session == session.id; }));
  CHECK(host.MachineAt(ipB) && host.MachineAt(ipB)->machine[10] == 0xB2);
  session.publicFilled = 2;
  host.Host(session);
  CHECK(Eventually([&] { auto f = guest.Find(session.id); return f && f->session.publicFilled == 2; }));
  host.Withdraw(session.id);
  CHECK(Eventually([&] { return !guest.Find(session.id); }));
}

void InternetList() {
  using namespace driversf::directory;
  using namespace std::chrono_literals;
  List list(1, 2);
  const auto start = List::Clock::time_point{} + 100000s;
  const auto ask = [&](Type type, std::uint64_t cookie, Endpoint from, auto when) {
    return list.Handle(driversf::directory::Encode({type, cookie, {}}), from, when);
  };
  const Endpoint server{{10, 0, 0, 1}, 3075}, player{{10, 0, 0, 2}, 3075};
  auto first = ask(Type::kOpen, 0, server, start);
  CHECK(first && first->type == Type::kCookie && list.Size() == 0);  // Nothing without the cookie.
  const auto serverCookie = first->cookie, playerCookie = ask(Type::kList, 0, player, start)->cookie;
  CHECK(serverCookie != playerCookie);
  CHECK(ask(Type::kOpen, playerCookie, server, start)->type == Type::kCookie);
  CHECK(!ask(Type::kOpen, serverCookie, server, start) && list.Size() == 1);
  auto answer = ask(Type::kList, playerCookie, player, start + 1s);
  CHECK(answer && answer->servers == std::vector<driversf::directory::Ipv4>{server.address});
  CHECK(driversf::directory::Encode(*answer).size() < driversf::directory::Encode({Type::kList, 0, {}}).size());
  int answers = 0;
  for (int i = 0; i < 100; ++i) answers += ask(Type::kList, playerCookie, player, start + 2s).has_value();
  CHECK(answers == 10);  // Limited per address and second.
  ask(Type::kClose, serverCookie, server, start + 3s);
  CHECK(list.Size() == 0);
  ask(Type::kOpen, serverCookie, server, start + 4s);
  answer = ask(Type::kList, playerCookie, player, start + 60s);
  CHECK(answer && answer->servers.empty());  // A server that went silent is gone.
  Message full{Type::kServers, 0, std::vector<driversf::directory::Ipv4>(kMaxReply)};
  CHECK(driversf::directory::Encode(full).size() < driversf::directory::Encode({Type::kList, 0, {}}).size());
  full.servers.emplace_back();
  CHECK(driversf::directory::Encode(full).empty());
  std::mt19937 random(3);
  for (int i = 0; i < 100000; ++i) {
    std::vector<std::uint8_t> junk(random() % 400);
    for (auto& b : junk) b = static_cast<std::uint8_t>(random());
    if (junk.size() > 5) std::ranges::copy(std::array<std::uint8_t, 5>{'D', 'S', 'F', 'D', 1}, junk.begin());
    (void)driversf::directory::Decode(junk);
  }
}

// Host and guest do not know each other: only the list server connects them.
// The program itself is started by the test script on 127.0.0.1:30793.
void ThroughListServer(const std::string& list) {
  const Ipv4 ipA{127, 0, 0, 5}, ipB{127, 0, 0, 6};
  Service host({.machine = {}, .bind = ipA, .peers = {}, .port = 30794, .directory = list});
  Service guest({.machine = {}, .bind = ipB, .peers = {}, .port = 30794, .directory = list});
  auto session = Sample(4);
  session.flags |= kListed;
  host.Host(session);
  const auto seen = [&] {
    for (const auto& f : guest.Sessions())
      if (f.session.id == session.id && f.measured) return true;
    return false;
  };
  CHECK(Eventually([&] { return seen(); }));
  host.Withdraw(session.id);
  CHECK(Eventually([&] { return !seen(); }));
}

void Progress() {
  const auto folder = std::filesystem::temp_directory_path() / "driversf_lan_test";
  std::filesystem::remove_all(folder);
  const auto file = folder / "online_stats.txt";
  StatStore first(file);
  CHECK(first.Size() == 0 && !first.Get({1, 2}));
  CHECK(first.Set({1, 2}, {1, 500}) && first.Set({1, 3}, {2, 0x3F800000}) && !first.Set({1, 4}, {9, 1}));
  CHECK(first.Save());
  StatStore second(file);
  CHECK(second.Size() == 2 && second.Get({1, 2}) == (StatValue{1, 500}));
  CHECK(second.Get({1, 3}) == (StatValue{2, 0x3F800000}));
  CHECK(second.Set({1, 2}, {1, 900}) && second.Save());
  CHECK(StatStore(file).Get({1, 2}) == (StatValue{1, 900}));
  std::ofstream(file) << "DriverSF online stats 1\n1 2 1 7\nbroken\n1 2\n1 3 8 1\n1 5 1 1 extra\n";
  StatStore damaged(file);
  CHECK(damaged.Size() == 1 && damaged.Get({1, 2}) == (StatValue{1, 7}));
  std::filesystem::remove_all(folder);
}

void Names() {
  auto s = Sample(1);
  s.name.assign(kMaxName + 1, 'a');
  CHECK(Encode(Wrap(Announce{s})).empty());
  s.name = "tab\there";
  CHECK(Encode(Wrap(Announce{s})).empty());
  s.name = "Alpha";
  auto bytes = Encode(Wrap(Announce{s}));
  CHECK(Decode(bytes));
  bytes.back() = 7;  // The name is the last field.
  CHECK(!Decode(bytes));
}

FoundSession Server(std::uint8_t seed, std::uint32_t players = 1) {
  FoundSession f{Sample(seed), 33, true};
  f.session.name = "Server" + std::to_string(seed);
  f.session.publicFilled = players;
  f.session.playlist = 2;
  return f;
}

void Listing() {
  using Kind = ServerRow::Kind;
  using Did = ServerList::Choice::Kind;
  std::vector<ServerMode> modes;
  for (int i = 1; i <= 8; ++i) modes.push_back({"Mode" + std::to_string(i), "About"});
  ServerList list(modes);
  list.Open();
  CHECK(list.Update({}) && !list.Update({}));
  CHECK(list.Rows().size() == 2 && list.Rows()[1].kind == Kind::kNotice);
  CHECK(list.Press(1).kind == Did::kNothing && list.Press(99).kind == Did::kNothing);

  // A server that appears later never moves one that is already shown.
  CHECK(list.Update({Server(5)}));
  CHECK(list.Update({Server(1), Server(5), Server(7, 8)}));
  CHECK(list.Rows()[1].id == Server(5).session.id && list.Rows()[2].id == Server(1).session.id);
  CHECK(list.Rows()[1].title == "Server5  1/8" && list.Rows()[1].playlist == 2);
  const auto join = list.Press(1);
  CHECK(join.kind == Did::kJoin && join.playlist == 2 && join.id == Server(5).session.id);
  CHECK(list.Press(3).kind == Did::kNothing);  // Full.
  auto slower = Server(5);
  slower.pingMs = 38;
  CHECK(!list.Update({Server(1), slower, Server(7, 8)}));

  std::vector<FoundSession> many;
  for (std::uint8_t i = 1; i <= 9; ++i) many.push_back(Server(i));
  list.Open();
  list.Update(many);
  std::set<SessionId> seen;
  for (int page = 0; page < 3; ++page) {
    CHECK(list.Rows().size() <= ServerList::kRows && list.Rows().back().kind == Kind::kMore);
    for (const auto& row : list.Rows())
      if (row.kind == Kind::kServer) seen.insert(row.id);
    CHECK(list.Press(list.Rows().size() - 1).kind == Did::kRedraw);
  }
  CHECK(seen.size() == 9 && list.Rows()[1].id == many[0].session.id);
  list.Press(5);
  list.Update({});  // The second page disappears.
  CHECK(list.Rows().size() == 2);

  CHECK(list.Press(0).kind == Did::kRedraw && list.Rows()[0].kind == Kind::kMode);
  const auto host = list.Press(2);
  CHECK(host.kind == Did::kHost && host.playlist == 3);
  CHECK(list.Press(5).kind == Did::kRedraw && list.Press(2).playlist == 8);
}
}  // namespace

int main(int count, char** arguments) {
  Names();
  InternetList();
  Listing();
  Progress();
  RoundTrip();
  Malformed();
  Addresses();
  Trust();
  TwoMachines();
  if (count > 1) ThroughListServer(arguments[1]);
  if (failures) return std::printf("%d LAN checks failed\n", failures), 1;
  std::printf("LAN session tests passed\n");
  return 0;
}
