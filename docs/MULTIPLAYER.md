# Multiplayer notes

Xbox 360 edition, title 5553087E. State on 2026-12-17. Off by default; the launcher's Multiplayer page and PC Settings turn it on.

## Split screen

Works without changes to the title. Player two joins with Start on a second controller. Freedrive showed two viewports, two HUDs and independent throttle at the title's own 30 FPS. Results are LOC-01 to LOC-03 in TEST-MATRIX.md.

## Project decision

The original services are gone: Xbox LIVE sign-in for this title, the publisher's RendezVous login and Uplay Passport. The project owner decided on 2026-12-17 that this project answers those three checks locally, so people who own the game can play its online mode again. Nothing contacts the old services. Players still need their own copy of the game.

## How the original online mode is built

- **Lobby, party, search and join** run on XSession and XNet calls. The SDK accepts these but does nothing with them. `src/lan_sessions.cpp` implements them on top of our own session service.
- **Match traffic** is Quazal NetZ, peer to peer, over UDP. It runs unchanged.
- **Publisher server**: login, playlists and tuning values, and player progress. `src/lan_multiplayer.cpp`, `src/lan_config.cpp` and `src/lan_stats*.cpp` replace them locally.

| UDP port | Used by |
|---|---|
| 1000 | Match data |
| 3075 | Our session service |
| 3076 | Internet server list (the list server only) |
| 10000 | NetZ discovery |
| 10002 | Party and matchmaking messages |

## Session service

`src/lan_protocol.*` is the wire format and `src/lan_service.*` the service. A host announces its session every second by broadcast and to each address in `DRIVERSF_LAN_PEERS`. Sessions expire after five seconds. Every packet is untrusted: sizes and ranges are checked, the sender's address comes from the datagram and not from its contents, and the number of sessions and peers is limited. There is no encryption yet, so use it on a network you trust.

Version 2 of the format adds the server name and playlist number. The title announces playlist 0 for every session, so the number is read from its mission manager.

## Server list

"Find Public Match" draws its rows from a table of playlists in the mission manager. `src/server_list_hooks.cpp` puts our rows in that table while the page is open and restores it when the page closes, so the title itself draws everything. `src/server_list.*` holds the rules and is unit-tested.

- Text fields on the page hold 15 to 19 characters. Longer texts go through the title's translation lookup (`82A26690`) under numbers it does not use.
- Choosing a server limits the title's own search to that session. "Open a Server" hides all sessions from the search, so the title opens its own.
- The scripts close a match after 120 seconds without enough players. For a server somebody opened, `waitingForPlayersTimeOut` in the script table `phaseManager` is raised. The title also removes a player after three minutes without input; the owner of a server is exempt.

## Internet list server

`src/server_directory.*` is the list and its wire format, `src/list_server.cpp` the program. It builds on Windows and Linux.

1. A server sends "open" every ten seconds. A player with the page open asks for the list every five seconds.
2. The first answer is always a cookie: a keyed hash of the sender's address and port. Only a sender that repeats it is served, so nobody can register or flood another address. Requests are never smaller than their answers, and each address gets ten requests per second.
3. The list answers with at most 64 addresses. The player's game asks each server directly for its name, mode, players and ping.

Privacy: the list holds IP addresses of open servers in memory, for 30 seconds after the last message. It prints only how many there are. It never receives names. The addresses are visible to anyone who asks.

## Server tuning values

The title asks for about 230 settings. Most of them overwrite a variable in the title's Lua scripts, and those variables start with usable values. `lan_config.cpp` answers with these starting values, so the match rules are the ones on the disc. Phase timers have no value on the disc; ours are a choice. A `0` for these settings stops the match: with no face-off enabled the script fails on an empty list.

## Fixes this needed

| Symptom | Cause | Fix |
|---|---|---|
| Match data never arrived | The runtime passes the "wait for all" flag of WSAWaitForMultipleEvents to a kernel wait whose meaning is reversed (0 is all). The title waited for all eight of its events | `src/lan_receive.cpp` |
| Crash after any script error | `setjmp` and `longjmp` were not declared to the recompiler, so a Lua error returned to the failing function. This affected the campaign too | `setjmp_address` and `longjmp_address` in the manifest |
| Both players stayed on "Joining match" | Our value for the checkpoint flash time broke a rule in the launch script (flashes x 2 x time must fit into the last phase). The script stopped without a message, before the host built its list of modes | `gateFlashTime` in `src/lan_config.cpp` |
| Main mode never started | The scripts waited for player statistics that had never been stored | `src/lan_stats_hooks.cpp` answers zero |
| Players lost each other when one PC hitched | The title drops a player after two seconds of silence | Ten seconds, `src/lan_streams.cpp` |
| Crash after creating a session | The title's progress request used a login that does not exist | Local progress store, `src/lan_stats*.cpp` |

## Settings

`src/lan_options.*` holds them, in `[community]` of the config file: `enabled`, `player_name`, `server_name`, `peers`, `list_server`. Environment variables win over the file, which is useful for tests:

| Variable | Meaning |
|---|---|
| `DRIVERSF_LAN=1` | Turns the mode on |
| `DRIVERSF_PLAYER_NAME` | Name shown to others |
| `DRIVERSF_SERVER_NAME` | Name of your server in the list, 24 characters. Default: the player name |
| `DRIVERSF_LIST_SERVER` | Internet server list, `name` or `name:port` |
| `DRIVERSF_LAN_PEERS` | Addresses to contact directly, separated by commas |
| `DRIVERSF_LAN_ADDRESS` | Bind everything to one address. Two copies on one PC can use 127.0.0.2 and 127.0.0.3 |
| `DRIVERSF_LAN_DATA` | Folder for the player's ID and progress |
| `DRIVERSF_LAN_TRACE=1` | Logs the title's own network trace and packet counts. Contents are never logged |

## State

Two copies on one PC: open a server from the list, see it in the other copy with name, mode, players and ping, join it, spawn together, full qualifying round, scores, main mode (Tag) for over four minutes with both players. Freezing one copy for 2, 4 and 7 seconds no longer ends the match. An open server stayed up for almost four minutes without players. Two copies that did not know each other's address also found each other through the list server on the same PC and played a round.

When the host quits during Tag, the other copy becomes host after ten seconds, gets its win and result screen, and the next round starts.

Open: a main mode decided by score, rejoining, a chosen server that disappears while joining (the title then opens its own session), two separate PCs, internet play.

The title removes a player who gives no input for a while during a round. That is its own rule; automated tests must press a button.

## Wrappers

| Function | Address |
|---|---|
| XSessionCreate, Delete | 82417470, 824176E0 |
| XSessionJoinLocal, JoinRemote | 82417790, 82417840 |
| XSessionLeaveLocal, LeaveRemote | 824178F0, 82417998 |
| XSessionModify, GetDetails, MigrateHost | 82417620, 82417D50, 82418700 |
| XSessionSearch, SearchEx, SearchByID | 82417A40, 82417B28, 82417C10 |
| XNetGetTitleXnAddr, link status | 824169F8, 82416A18 |
| Online status, problem message, config lookup | 82992EB0, 829B5248, 82989828 |
