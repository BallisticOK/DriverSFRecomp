#include "server_list.h"

#include <algorithm>
#include <format>

namespace driversf::lan {
namespace {
// Small changes of the ping are not worth drawing the page again.
std::string PingText(const FoundSession& s) {
  if (!s.measured) return "ping not known yet";
  if (s.pingMs < 20) return "ping under 20 ms";
  return std::format("ping about {} ms", (s.pingMs + 10) / 20 * 20);
}
}  // namespace

void ServerList::Open() {
  hosting_ = false;
  first_ = 0;
  servers_.clear();
  rows_.clear();
}

bool ServerList::Update(const std::vector<FoundSession>& found) {
  const auto same = [](const SessionId& id) { return [&id](const FoundSession& s) { return s.session.id == id; }; };
  std::erase_if(servers_, [&](const FoundSession& s) { return std::ranges::none_of(found, same(s.session.id)); });
  for (const auto& s : found) {
    const auto it = std::ranges::find_if(servers_, same(s.session.id));
    if (it != servers_.end()) *it = s;
    else servers_.push_back(s);
  }
  const auto before = std::move(rows_);
  Build();
  return rows_ != before;
}

void ServerList::Build() {
  using Kind = ServerRow::Kind;
  rows_.clear();
  std::vector<ServerRow> all;
  if (hosting_) {
    for (std::uint32_t i = 0; i < modes_.size(); ++i)
      all.push_back({Kind::kMode, modes_[i].name, "Open a server: " + modes_[i].description, i + 1, {}, false});
  } else {
    rows_.push_back({Kind::kHost, "OPEN A SERVER", "Choose the modes. Other players see it in this list.", 1, {}, false});
    for (const auto& s : servers_) {
      const auto filled = s.session.publicFilled, slots = s.session.publicSlots;
      const std::uint32_t playlist = s.session.playlist;
      const bool known = playlist >= 1 && playlist <= modes_.size();
      const bool full = filled >= slots;
      const auto name = s.session.name.empty() ? std::string("Server") : s.session.name;
      all.push_back({Kind::kServer, std::format("{}  {}/{}", name, filled, slots),
                     std::format("{}{} of {} players, {}{}", known ? modes_[playlist - 1].name + ". " : "", filled,
                                 slots, PingText(s), full ? ". Full" : ""),
                     known ? playlist : 1, s.session.id, full});
    }
    if (all.empty())
      all.push_back({Kind::kNotice, "NO SERVERS YET", "Looking for servers. The list updates by itself.", 1, {}, false});
  }
  const auto room = kRows - rows_.size();
  if (first_ >= all.size()) first_ = 0;
  const bool more = all.size() > room;
  const auto count = std::min(all.size() - first_, more ? room - 1 : room);
  for (std::size_t i = 0; i < count; ++i) rows_.push_back(std::move(all[first_ + i]));
  if (more) {
    const bool last = first_ + count >= all.size();
    rows_.push_back({Kind::kMore, last ? "FIRST PAGE" : "MORE", last ? "Back to the start" : "Show the next ones", 1, {}, false});
  }
}

ServerList::Choice ServerList::Press(std::size_t row) {
  using Kind = ServerRow::Kind;
  if (row >= rows_.size()) return {};
  const auto pressed = rows_[row];
  switch (pressed.kind) {
    case Kind::kHost:
      hosting_ = true;
      first_ = 0;
      break;
    case Kind::kMore:
      first_ = pressed.title == "MORE" ? first_ + kRows - (hosting_ ? 1 : 2) : 0;
      break;
    case Kind::kServer:
      if (pressed.full) return {};
      return {Choice::Kind::kJoin, pressed.playlist, pressed.id};
    case Kind::kMode: return {Choice::Kind::kHost, pressed.playlist, {}};
    case Kind::kNotice: return {};
  }
  Build();
  return {Choice::Kind::kRedraw, 1, {}};
}

}  // namespace driversf::lan
