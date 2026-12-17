#pragma once
// What the title's public match page shows: open servers, or the modes to open a
// server with. Host code only: no title or SDK types.
#include "lan_service.h"

#include <string>
#include <vector>

namespace driversf::lan {

struct ServerMode {  // One of the title's playlists.
  std::string name, description;
};

struct ServerRow {
  enum class Kind { kHost, kNotice, kServer, kMode, kMore };
  Kind kind = Kind::kNotice;
  std::string title, detail;
  std::uint32_t playlist = 1;  // Counted from 1, as the title does.
  SessionId id{};
  bool full = false;
  bool operator==(const ServerRow&) const = default;
};

class ServerList {
 public:
  static constexpr std::size_t kRows = 6;  // The page has room for this many below quick match.
  explicit ServerList(std::vector<ServerMode> modes) : modes_(std::move(modes)) {}

  void Open();  // The page opened: show the servers, from the first one.
  // Takes the servers known now. True when the rows on screen changed. A server
  // keeps its place while it is there, so a press never reaches a different one.
  bool Update(const std::vector<FoundSession>& found);
  const std::vector<ServerRow>& Rows() const { return rows_; }

  struct Choice {
    enum class Kind { kNothing, kRedraw, kJoin, kHost } kind = Kind::kNothing;
    std::uint32_t playlist = 1;
    SessionId id{};
  };
  Choice Press(std::size_t row);

 private:
  void Build();
  std::vector<ServerMode> modes_;
  std::vector<FoundSession> servers_;
  std::vector<ServerRow> rows_;
  std::size_t first_ = 0;
  bool hosting_ = false;
};

}  // namespace driversf::lan
