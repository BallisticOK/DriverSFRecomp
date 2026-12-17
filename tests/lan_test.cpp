// Host-only tests of the LAN session service. Uses loopback addresses only.
// Run with scripts\native.cmd -Action Test.
#include <cstdio>
#include <fstream>
#include <random>

#include "../src/lan_service.h"
#include "../src/lan_stats.h"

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
  s.properties = {{0x10000001, {0, 0, 0, 7}}, {0x20000002, {1, 2, 3, 4, 5, 6, 7, 8}}};
  s.qosData = {9, 8, 7};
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
  for (int i = 0; i < 60; ++i) {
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
}  // namespace

int main() {
  Progress();
  RoundTrip();
  Malformed();
  Addresses();
  Trust();
  TwoMachines();
  if (failures) return std::printf("%d LAN checks failed\n", failures), 1;
  std::printf("LAN session tests passed\n");
  return 0;
}
