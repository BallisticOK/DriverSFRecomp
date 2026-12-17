#pragma once
// What the server list page needs from the session service.
#include "lan_service.h"

#include <vector>

namespace driversf {

// Sessions of other players that are open for joining, full ones included.
std::vector<lan::FoundSession> OpenServers();

// What the title's next search for a match may find.
enum class SearchScope {
  kAny,   // Any open session in the wanted mode.
  kOne,   // Only the given session, in any mode.
  kNone,  // Nothing, so the title opens its own session.
};
void SetSearchScope(SearchScope scope, const lan::SessionId& id = {});

}  // namespace driversf
