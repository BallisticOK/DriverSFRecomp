# Multiplayer notes

Xbox 360 edition, title 5553087E. State on 2026-12-17. Off by default; `DRIVERSF_LAN=1` turns it on.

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
| 10000 | NetZ discovery |
| 10002 | Party and matchmaking messages |

## Session service

`src/lan_protocol.*` is the wire format and `src/lan_service.*` the service. A host announces its session every second by broadcast and to each address in `DRIVERSF_LAN_PEERS`. Sessions expire after five seconds. Every packet is untrusted: sizes and ranges are checked, the sender's address comes from the datagram and not from its contents, and the number of sessions and peers is limited. There is no encryption yet, so use it on a network you trust.

## Server tuning values

The title asks for about 230 settings. Most of them overwrite a variable in the title's Lua scripts, and those variables start with usable values. `lan_config.cpp` answers with these starting values, so the match rules are the ones on the disc. Phase timers have no value on the disc; ours are a choice. A `0` for these settings stops the match: with no face-off enabled the script fails on an empty list.

## Fixes this needed

| Symptom | Cause | Fix |
|---|---|---|
| Match data never arrived | The runtime passes the "wait for all" flag of WSAWaitForMultipleEvents to a kernel wait whose meaning is reversed (0 is all). The title waited for all eight of its events | `src/lan_receive.cpp` |
| Crash after any script error | `setjmp` and `longjmp` were not declared to the recompiler, so a Lua error returned to the failing function. This affected the campaign too | `setjmp_address` and `longjmp_address` in the manifest |
| Both players stayed on "Joining match" | Our value for the checkpoint flash time broke a rule in the launch script (flashes x 2 x time must fit into the last phase). The script stopped without a message, before the host built its list of modes | `gateFlashTime` in `src/lan_config.cpp` |
| Crash after creating a session | The title's progress request used a login that does not exist | Local progress store, `src/lan_stats*.cpp` |

## Settings for testing

| Variable | Meaning |
|---|---|
| `DRIVERSF_LAN=1` | Turns the mode on |
| `DRIVERSF_PLAYER_NAME` | Name shown to others |
| `DRIVERSF_LAN_PEERS` | Addresses to contact directly, separated by commas |
| `DRIVERSF_LAN_ADDRESS` | Bind everything to one address. Two copies on one PC can use 127.0.0.2 and 127.0.0.3 |
| `DRIVERSF_LAN_DATA` | Folder for the player's ID and progress |
| `DRIVERSF_LAN_TRACE=1` | Logs the title's own network trace and packet counts. Contents are never logged |

## State

Two copies on one PC: find each other, join one session, both listed in the lobby, spawn together, countdown, and a full qualifying round with both players connected. In one of two runs the copies lost each other 15 seconds into the round; the cause is not known yet. Main mode with both players, leaving and host migration during a match, and two separate PCs are open.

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
