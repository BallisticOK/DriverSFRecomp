#include "lan_config.h"

#include <array>

namespace driversf {
namespace {

struct Setting {
  std::string_view section, key;
  const char* value;
};

constexpr Setting kSettings[]{
    Setting{"Config", "Version", "1"},
    // The order in which the title lists the game modes.
    Setting{"MissionsOrder", "Missions", "9,1,3,5,6,2,7,4,0,8,10"},
    Setting{"Hermes", "UseMMQoSTimeout", "true"},
    Setting{"Hermes", "MMQoSTimeout", "3000"},
    Setting{"Hermes", "NBMMQoSProbes", "4"},
    Setting{"Hermes", "UsePartyQoSTimeout", "true"},
    Setting{"Hermes", "PartyQoSTimeout", "3000"},
    Setting{"Hermes", "NBPartyQoSProbes", "4"},
    Setting{"Matchmaking", "UseLanguageOn1stQuery", "false"},
    Setting{"Matchmaking", "MaxSearchAttempts", "3"},
    Setting{"Matchmaking", "NumJoinAttempts", "3"},
    // One band for every level: LAN players are never separated by skill.
    Setting{"Matchmaking", "MatchBanding_NumBands", "1"},
    Setting{"Matchmaking", "MatchBanding_Band1", "100"},
    Setting{"Matchmaking", "MatchBandSortingSubSort", "0"},

    // Seconds for each phase of a match. The disc has no values for these, so they
    // are this project's choice.
    Setting{"FaceoffTimersPublic", "PMFaceOffMinJoin", "20"},
    Setting{"FaceoffTimersPublic", "PMFaceOffLength", "60"},
    Setting{"FaceoffTimersPublic", "PMFaceOffIntroLength", "10"},
    Setting{"FaceoffTimersPublic", "PMFaceOffCompleteLength", "8"},
    Setting{"FaceoffTimersPrivate", "PMFaceOffLength", "60"},
    Setting{"FaceoffTimersPrivate", "PMFaceOffIntroLength", "10"},
    Setting{"FaceoffTimersPrivate", "PMFaceOffCompleteLength", "8"},
    Setting{"ModeTimersPublicComp", "PMModeMinJoin", "60"},
    Setting{"ModeTimersPublicComp", "PMWaitForPlayers", "20"},
    Setting{"ModeTimersPublicComp", "PMModeIntroLength", "10"},
    Setting{"ModeTimersPublicComp", "PMModeIntroTimeout", "30"},
    Setting{"ModeTimersPublicComp", "PMModeCompleteLength", "6"},
    Setting{"ModeTimersPublicComp", "PMRoundCompleteLength", "6"},
    Setting{"ModeTimersPublicComp", "PMResultsLength", "15"},
    Setting{"ModeTimersPublicComp", "SMModeResultLength", "8"},
    Setting{"ModeTimersPublicComp", "SMMinXPRewardShowTime", "3"},
    Setting{"ModeTimersPublicComp", "SMXPFillTime", "3"},
    Setting{"ModeTimersPrivateComp", "PMModeIntroLength", "10"},
    Setting{"ModeTimersPrivateComp", "PMModeIntroTimeout", "30"},
    Setting{"ModeTimersPrivateComp", "PMModeCompleteLength", "6"},
    Setting{"ModeTimersPrivateComp", "PMRoundCompleteLength", "6"},
    Setting{"ModeTimersPrivateComp", "PMResultsLength", "15"},

    // Match rules. The server values replaced variables in the title's scripts, and
    // these are the values those variables start with: the rules on the disc.
    Setting{"AvailableFaceoffs", "drift", "1"},
    Setting{"AvailableFaceoffs", "jump", "1"},
    Setting{"AvailableFaceoffs", "marathon", "1"},
    Setting{"AvailableFaceoffs", "overtake", "1"},
    Setting{"AvailableFaceoffs", "smash", "1"},
    Setting{"DriftSettings", "maps", "1,2,3"},
    Setting{"DriftSettings", "routeIndexProtLevel", "1"},
    Setting{"JumpSettings", "maps", "1,2,3"},
    Setting{"JumpSettings", "routeIndexProtLevel", "1"},
    Setting{"MarathonSettings", "maps", "1,2,3"},
    Setting{"MarathonSettings", "routeIndexProtLevel", "1"},
    Setting{"OvertakeSettings", "maps", "1,2,3"},
    Setting{"OvertakeSettings", "routeIndexProtLevel", "1"},
    Setting{"SmashSettings", "maps", "1,2,3"},
    Setting{"SmashSettings", "routeIndexProtLevel", "1"},
    Setting{"FaceoffSettings", "allowSidebarToggle", "0"},
    Setting{"FaceoffSettings", "rewardTarget", "0.5"},
    Setting{"FaceoffSettings", "reward1", "1.0"},
    Setting{"FaceoffSettings", "reward2", "1.0,0.5"},
    Setting{"FaceoffSettings", "reward3", "1.0,0.5,0.3"},
    Setting{"FaceoffSettings", "reward4", "1.0,0.5,0.3,0.2"},
    Setting{"FaceoffSettings", "reward5", "1.0,0.7,0.4,0.2,0.2"},
    Setting{"FaceoffSettings", "reward6", "1.0,0.7,0.5,0.4,0.2,0.2"},
    Setting{"FaceoffSettings", "reward7", "1.0,0.8,0.6,0.4,0.3,0.2,0.2"},
    Setting{"FaceoffSettings", "reward8", "1.0,0.8,0.6,0.5,0.4,0.3,0.2,0.2"},
    Setting{"TagSettings", "timeLimit", "480"},
    Setting{"TagSettings", "scoreLimit", "100"},
    Setting{"TagSettings", "timeTrigger", "1"},
    Setting{"TagSettings", "invunTime", "3"},
    Setting{"TagSettings", "maps", "1,2,3,4,5,6"},
    Setting{"TagSettings", "routeIndexProtLevel", "2"},
    Setting{"TrailblazerSettings", "timeLimit", "300"},
    Setting{"TrailblazerSettings", "scoreLimit", "100"},
    Setting{"TrailblazerSettings", "timeTrigger", "1"},
    Setting{"TrailblazerSettings", "maps", "1,2,3,4,5,6,7"},
    Setting{"TrailblazerSettings", "routeIndexProtLevel", "2"},
    Setting{"TakedownSettings", "timeLimit", "180"},
    Setting{"TakedownSettings", "maxRounds", "1"},
    Setting{"TakedownSettings", "maps", "1,2,3,4,5,6,7,8,9,10"},
    Setting{"TakedownSettings", "routeIndexProtLevel", "2"},
    Setting{"TakedownSettings", "damageMul1", "1.0"},
    Setting{"TakedownSettings", "damageMul2", "1.0"},
    Setting{"TakedownSettings", "damageMul3", "1.0"},
    Setting{"TakedownSettings", "damageMul4", "1.0"},
    Setting{"TakedownSettings", "damageMul5", "1.0"},
    Setting{"TakedownSettings", "damageMul6", "1.0"},
    Setting{"TakedownSettings", "damageMul7", "1.0"},
    Setting{"TakedownSettings", "damageMul8", "1.0"},
    Setting{"SprintRaceSettings", "timeLimit", "45"},
    Setting{"SprintRaceSettings", "rounds", "5"},
    Setting{"SprintRaceSettings", "overTimeLength", "15"},
    Setting{"SprintRaceSettings", "maps", "1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25"},
    Setting{"SprintRaceSettings", "routeIndexProtLevel", "2"},
    Setting{"SprintRaceSettings", "score1", "10"},
    Setting{"SprintRaceSettings", "score2", "10,5"},
    Setting{"SprintRaceSettings", "score3", "10,5,3"},
    Setting{"SprintRaceSettings", "score4", "10,5,3,2"},
    Setting{"SprintRaceSettings", "score5", "10,7,4,2,2"},
    Setting{"SprintRaceSettings", "score6", "10,7,5,4,2,2"},
    Setting{"SprintRaceSettings", "score7", "10,8,6,4,3,2,2"},
    Setting{"SprintRaceSettings", "score8", "10,8,6,5,4,3,2,2"},
    Setting{"PureRaceSettings", "timeLimit", "480"},
    Setting{"PureRaceSettings", "laps", "1"},
    Setting{"PureRaceSettings", "overTimeLength", "5"},
    Setting{"PureRaceSettings", "maps", "1,2,3,4,5,6,7,8,9"},
    Setting{"PureRaceSettings", "routeIndexProtLevel", "2"},
    Setting{"CircuitRaceSettings", "timeLimit", "480"},
    Setting{"CircuitRaceSettings", "laps", "2"},
    Setting{"CircuitRaceSettings", "overTimeLength", "5"},
    Setting{"CircuitRaceSettings", "maps", "1,2,3,4,5,6,7,8"},
    Setting{"CircuitRaceSettings", "routeIndexProtLevel", "2"},
    Setting{"CircuitRaceSettings", "damageMultiplier", "1.0,1.0,1.0,1.0,1.0,1.0,1.0,1.0"},
    Setting{"TugOfWarSettings", "timeLimit", "960"},
    Setting{"TugOfWarSettings", "groundResetTime", "20"},
    Setting{"TugOfWarSettings", "scoreLimit", "5"},
    Setting{"TugOfWarSettings", "rounds", "3"},
    Setting{"TugOfWarSettings", "flagCarrierToughness", "3.0"},
    Setting{"TugOfWarSettings", "maps", "1,2,3,4,5,6"},
    Setting{"TugOfWarSettings", "routeIndexProtLevel", "2"},
    Setting{"RushdownSettings", "timeLimit", "480"},
    Setting{"RushdownSettings", "scoreLimit", "20"},
    Setting{"RushdownSettings", "baseRadius", "450"},
    Setting{"RushdownSettings", "attackPointGain", "2"},
    Setting{"RushdownSettings", "defendPointGain", "1"},
    Setting{"RushdownSettings", "targetRadius", "12.5,9.0,9.0,12.0,9.0,15.0,8.0,10.0"},
    Setting{"RushdownSettings", "maps", "1,2,3,4,5,6,7,8"},
    Setting{"RushdownSettings", "routeIndexProtLevel", "2"},
    Setting{"BurningRubberSettings", "timeLimit", "480"},
    Setting{"BurningRubberSettings", "laps", "0"},
    Setting{"BurningRubberSettings", "InvunTime", "5"},
    Setting{"BurningRubberSettings", "decayTime", "10"},
    Setting{"BurningRubberSettings", "maps", "1,2,3,4,5,6"},
    Setting{"BurningRubberSettings", "routeIndexProtLevel", "2"},
    Setting{"TeamCircuitRaceSettings", "timeLimit", "480"},
    Setting{"TeamCircuitRaceSettings", "leadVehSpeedClamp", "0.9"},
    Setting{"TeamCircuitRaceSettings", "gateScore", "1"},
    Setting{"TeamCircuitRaceSettings", "phaseOneGateTime", "1.0"},
    Setting{"TeamCircuitRaceSettings", "phaseTwoGateTime", "0.7"},
    Setting{"TeamCircuitRaceSettings", "phaseThreeGateTime", "0.7"},
    Setting{"TeamCircuitRaceSettings", "numFlashes", "2"},
    // The scripts require flashes * 2 * time to fit into phase three.
    Setting{"TeamCircuitRaceSettings", "gateFlashTime", "0.15"},
    Setting{"TeamCircuitRaceSettings", "maps", "1,2,3,4,5"},
    Setting{"TeamCircuitRaceSettings", "routeIndexProtLevel", "2"},
    Setting{"ZapVehicleUnlocking", "unlockTime", "0.0"},
    Setting{"NitroSettings", "cost", "25"},
    Setting{"NitroSettings", "hold", "0"},
    Setting{"NitroSettings", "minCost", "51"},
    Setting{"NitroSettings", "holdDecayRate", "0.1"},
    Setting{"NitroSettings", "holdDecayMin", "0.7"},
    Setting{"ZapWeapon", "defaultCharge", "45"},
    Setting{"ZapWeapon", "upgradedCharge", "40"},
    Setting{"ZapWeapon", "attackLockOnTime", "1.25"},
    Setting{"ZapWeapon", "attackOffLockTime", "2.0"},
    Setting{"ZapWeapon", "overchargeTime", "10.0"},
    Setting{"ZapWeapon", "overchargeFlashTime", "3.0"},
    Setting{"ZapWeapon", "impulseStrengthMin", "0.4"},
    Setting{"ZapWeapon", "impulseStrengthMax", "1.0"},
    Setting{"ZapWeapon", "impulseStrengthScaleStart", "0.4"},
    Setting{"ZapWeapon", "impulseStrengthScale", "1.0"},
    Setting{"ZapWeapon", "impulseDamageMin", "0.0"},
    Setting{"ZapWeapon", "impulseDamageMax", "0.5"},
    Setting{"ZapWeapon", "impulseDamageScaleStart", "0.4"},
    Setting{"ZapWeapon", "impulseDamageScale", "0.833"},
    Setting{"ZapWeapon", "swapCost", "0.5"},
    Setting{"ZapWeapon", "impulseCost", "1.0"},
    Setting{"ZapWeapon", "impulseFailCost", "0.5"},
    Setting{"ZapWeapon", "spawnCost", "0.5"},
    Setting{"ZapWeapon", "takeCost", "1.0"},
    Setting{"zapCosts", "level1Cost", "25"},
    Setting{"zapCosts", "level1RegenPrimer", "0.0"},
    Setting{"zapCosts", "level1DegenPrimer", "1.0"},
    Setting{"zapCosts", "level1AbilityPrimer", "0.0"},
    Setting{"zapCosts", "level1Range0Regen", "3.85"},
    Setting{"zapCosts", "level1Range25Regen", "2.73"},
    Setting{"zapCosts", "level1Range0Degen", "1.82"},
    Setting{"zapCosts", "level1Range25Degen", "2.0"},
    Setting{"zapCosts", "level2Cost", "25"},
    Setting{"zapCosts", "level2RegenPrimer", "0.0"},
    Setting{"zapCosts", "level2DegenPrimer", "1.0"},
    Setting{"zapCosts", "level2AbilityPrimer", "0.0"},
    Setting{"zapCosts", "level2Range0Regen", "4.62"},
    Setting{"zapCosts", "level2Range25Regen", "3.276"},
    Setting{"zapCosts", "level2Range0Degen", "1.82"},
    Setting{"zapCosts", "level2Range25Degen", "2.0"},
    Setting{"vehicles", "rallyVehicles", "217,195,142,275,292"},
    Setting{"vehicles", "roadVehicles", "226,135,243,139,189,225"},
    Setting{"vehicles", "mixedVehicles", "229,182,228,143,139,133,299"},
    Setting{"vehicles", "muscleVehicles", "236,191,233,175,160,230"},
    Setting{"vehicles", "trafficVehicles", "241,173,158,194,242"},
};

// Game modes by the title's own number: 0 tug of war, 1 trail blazer, 2 pure
// race, 3 takedown, 4 rush down, 5 sprint race, 6 circuit race, 7 burning
// rubber, 8 team circuit race, 9 tag, 10 checkpoint rush.
struct Playlist {
  const char *name, *description, *modes;
};

// The title keeps at most eight.
constexpr std::array kPlaylists{
    Playlist{"All Modes", "Every multiplayer mode", "0,1,2,3,4,5,6,7,8,9,10"},
    Playlist{"Free For All", "Every driver alone", "1,2,5,6,9"},
    Playlist{"Team Games", "Two teams", "0,3,4,7,8,10"},
    Playlist{"Tag", "Be It for the longest time", "9"},
    Playlist{"Trailblazer", "Drive in the trails", "1"},
    Playlist{"Takedown", "Cops against a getaway driver", "3"},
    Playlist{"Races", "Sprint, circuit and classic", "2,5,6"},
    Playlist{"Team Races", "Relay and checkpoints", "8,10"},
};
static_assert(kPlaylists.size() <= 8);

}  // namespace

std::string LanOnlineSetting(std::string_view section, std::string_view key) {
  for (const auto& setting : kSettings)
    if (setting.section == section && setting.key == key) return setting.value;
  if (section == "Config" && key == "PlaylistsCount") return std::to_string(kPlaylists.size());
  if (section.starts_with("Playlist")) {
    std::size_t number = 0;
    for (char c : section.substr(8)) number = c >= '0' && c <= '9' && number < 100 ? number * 10 + (c - '0') : 100;
    if (number < 1 || number > kPlaylists.size()) return "0";
    const auto& playlist = kPlaylists[number - 1];
    if (key == "Name") return playlist.name;
    if (key == "Description") return playlist.description;
    if (key == "Missions") return playlist.modes;
    if (key == "Hidden" || key == "Locked") return "false";
    if (key == "MinPlayers") return "2";
    if (key == "MaxPlayers" || key == "IdealPlayers") return "8";
    return "0";
  }
  // Seconds. Generous, because both PCs load the city at their own speed.
  if (section == "Net" && key.starts_with("Sync_Timeout_")) return "60";
  return "0";
}

}  // namespace driversf
