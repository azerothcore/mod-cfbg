/*
 * Copyright (С) since 2019 Andrei Guluaev (Winfidonarleyan/Kargatum) https://github.com/Winfidonarleyan
 * Copyright (С) since 2019+ AzerothCore <www.azerothcore.org>
 * Licence MIT https://opensource.org/MIT
 */

#ifndef _CFBG_H_
#define _CFBG_H_

#include "DBCEnums.h"
#include "ObjectGuid.h"
#include "SharedDefines.h"
#include <array>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Player;
class Battlefield;
class Battleground;
class BattlegroundQueue;
class Group;
class WorldSession;

struct GroupQueueInfo;
struct PvPDifficultyEntry;

enum FakeMorphs
{
    FAKE_M_FEL_ORC        = 21267,
    FAKE_F_ORC            = 20316,
    FAKE_M_DWARF          = 20317,
    FAKE_M_NIGHT_ELF      = 20318,
    FAKE_F_DRAENEI        = 20323,
    FAKE_M_BROKEN_DRAENEI = 21105,
    FAKE_M_TROLL          = 20321,
    FAKE_M_HUMAN          = 19723,
    FAKE_F_HUMAN          = 19724,
    FAKE_M_BLOOD_ELF      = 20578,
    FAKE_F_BLOOD_ELF      = 20579,
    FAKE_F_GNOME          = 20320,
    FAKE_M_GNOME          = 20580,
    FAKE_F_TAUREN         = 20584,
    FAKE_M_TAUREN         = 20585
};

constexpr auto FACTION_FROSTWOLF_CLAN = 729;
constexpr auto FACTION_STORMPIKE_GUARD = 730;

// Cfbg settings
constexpr auto SETTING_CFBG_RACE = 0;

struct FakePlayer
{
    // Fake
    uint8   FakeRace;
    uint32  FakeMorph;
    TeamId  FakeTeamID;

    // Real
    uint8   RealRace;
    uint32  RealMorph;
    uint32  RealNativeMorph;
    TeamId  RealTeamID;

    // Session last shown the fake language (CFBG::RefreshShownFake). A
    // reconnect swaps the session and resends real fields with no login hook.
    WorldSession const* ShownSession = nullptr;
};

struct RaceData
{
    uint8 charClass;
    std::vector<uint8> availableRacesA;
    std::vector<uint8> availableRacesH;
};

struct CFBGRaceInfo
{
    uint8 RaceId;
    std::string RaceName;
    uint8 TeamId;
};

struct CrossFactionGroupInfo
{
    explicit CrossFactionGroupInfo(GroupQueueInfo* groupInfo);

    uint32 AveragePlayersLevel{ 0 };
    uint32 AveragePlayersItemLevel{ 0 };
    bool IsHunterJoining{ false };
    uint32 SumAverageItemLevel{ 0 };
    uint32 SumPlayerLevel{ 0 };

    CrossFactionGroupInfo() = delete;
    CrossFactionGroupInfo(CrossFactionGroupInfo&&) = delete;
};

// Precomputed numeric aggregates fed to CFBG::ResolveBalancedTeam, the single
// shared team-decision cascade. Each caller (formation / reinforcement) builds
// one from its own data source (queue tallies or live BG counts).
struct TeamBalanceContext
{
    int32  countA{ 0 };               // head counts, candidate EXCLUDED
    int32  countH{ 0 };
    uint32 levelSumA{ 0 };            // level sums, candidate EXCLUDED (like the counts)
    uint32 levelSumH{ 0 };
    uint32 avgIlvlA{ 0 };            // per-team ilvl metric (bg avg OR queue sum)
    uint32 avgIlvlH{ 0 };
    uint32 evenCountA{ 0 };          // denominators for the EvenTeams avg-level step
    uint32 evenCountH{ 0 };
    std::optional<TeamId> hunterOverride{ std::nullopt }; // set only when the bg-gated hunter step fires
    TeamId fallback{ TEAM_NEUTRAL }; // provisional / candidate team
};

// Players the gate-open repair moves, in GUID order.
struct CFBGStartMoves
{
    TeamId from = TEAM_NEUTRAL;
    TeamId to = TEAM_NEUTRAL;
    std::vector<Player*> players;
};

class CFBG
{
public:
    using RandomSkinInfo = std::pair<uint8/*race*/, uint32/*morph*/>;
    using GroupsList = std::vector<GroupQueueInfo*>;

    static CFBG* instance();

    void LoadConfig();

    inline bool IsEnableSystem() const { return _IsEnableSystem; }
    inline bool IsEnableWGSystem() const { return _IsEnableWGSystem; }
    inline bool IsEnableWGTeamLock() const { return _IsEnableWGTeamLock; }
    inline bool IsEnableWGNativePriority() const { return _IsEnableWGNativePriority; }
    inline bool IsEnableWGReapplyOnResurrect() const { return _IsEnableWGReapplyOnResurrect; }
    inline bool IsWGSkipClass(uint8 playerClass) const { return _wgSkipClasses.count(playerClass) > 0; }
    inline bool IsEnableAvgIlvl() const { return _IsEnableAvgIlvl; }
    inline bool IsEnableBalancedTeams() const { return _IsEnableBalancedTeams; }
    inline bool IsEnableBestSplit() const { return _IsEnableBestSplit; }
    inline bool IsEnableBalanceClassLowLevel() const { return _IsEnableBalanceClassLowLevel; }
    inline bool IsEnableEvenTeams() const { return _IsEnableEvenTeams; }
    inline bool IsEnableResetCooldowns() const { return _IsEnableResetCooldowns; }
    inline bool IsEnableBalanceTeamsOnEntry() const { return _IsEnableBalanceTeamsOnEntry; }
    inline bool IsEnableBalanceTeamsAtStart() const { return _IsEnableBalanceTeamsAtStart; }
    inline uint32 EvenTeamsMaxPlayersThreshold() const { return _EvenTeamsMaxPlayersThreshold; }
    inline uint32 GetMaxPlayersCountInGroup() const { return _MaxPlayersCountInGroup; }
    inline uint8 GetBalanceClassMinLevel() const { return _balanceClassMinLevel; }
    inline uint8 GetBalanceClassMaxLevel() const { return _balanceClassMaxLevel; }
    inline uint8 GetBalanceClassLevelDiff() const { return _balanceClassLevelDiff; }
    inline bool RandomizeRaces() const { return _randomizeRaces; }

    uint32 GetBGTeamAverageItemLevel(Battleground* bg, TeamId team);
    uint32 GetBGTeamSumPlayerLevel(Battleground* bg, TeamId team);

    TeamId ResolveBalancedTeam(TeamBalanceContext const& ctx);

    bool IsPlayerFake(Player* player);
    FakePlayer const* GetFakePlayer(Player const* player) const;
    // The fake that CFBG_Unit shows to clients (race, language); none in
    // arenas.
    FakePlayer const* GetShownFake(Player const* player) const;

    static uint32 GetTeamLanguage(TeamId team)
    {
        return team == TEAM_ALLIANCE ? LANG_COMMON : LANG_ORCISH;
    }

    static uint16 GetTeamLanguageSkill(TeamId team)
    {
        return team == TEAM_ALLIANCE ? SKILL_LANG_COMMON : SKILL_LANG_ORCISH;
    }

    // Free skill slot where CFBG_Unit shows the fake faction's language to
    // the player's own client: the last one, away from where the core adds
    // skills.
    static std::optional<uint8> GetShownLanguageSlot(Player const* player);

    // Re-sends what CFBG_Unit patches (race, language skill) and the language
    // spell, so clients that already have the player get them after a fake
    // is applied/cleared.
    void RefreshShownFake(Player* player);
    void MarkShownRaceSent(Player const* player);

    // Re-sends the data of the player's race or faction restricted items.
    // CFBG_Server lifts the restriction in it while a fake is shown.
    static void ResendRestrictedItemData(Player* player);
    // Whether ResendRestrictedItemData reaches the item: equipped or in the
    // bags, not in the keyring.
    static bool IsItemDataResendable(Player const* player, uint32 entry);
    // Re-sends it to a client that reconnected since the last fake change.
    void UpdateItemDataSession(Player* player);
    void ClearItemDataSession(Player* player);
    // Per-tick service of the deferred language spell packet.
    void UpdatePendingLanguageSpell(Player* player);
    void ClearPendingLanguageSpell(Player* player);

    // Per-war WG team lock, GUID-keyed so it survives leaving the war/zone and
    // relog. Cleared when the war ends.
    std::optional<TeamId> GetWGWarAssignment(ObjectGuid guid) const;
    void SetWGWarAssignment(ObjectGuid guid, TeamId team);
    void ClearWGWarAssignments();

    // Native-priority WG balancing: keep the minority native, flip only the
    // majority's surplus (latest accepters). The fair share is a ceiling; past
    // it a majority joiner flips only when the flip does not worsen the live
    // war counts. Census captured on the first call of a war, reset in
    // ClearWGWarAssignments.
    TeamId ResolveWGWarTeam(Player* player, uint32 nativeAllianceInvited, uint32 nativeHordeInvited, uint32 allianceInWar, uint32 hordeInWar);

    bool IsPlayingNative(Player* player);

    void ValidatePlayerForBG(Battleground* bg, Player* player);
    // Forces race/faction/m_team/fake-store into agreement with the player's
    // assigned BG team (GetBgTeamId()); idempotent and self-correcting.
    void EnforceBGTeamConsistency(Player* player);

    // Doors-open head-count repair: when declined/no-show invites left the teams
    // grossly uneven (diff >= 2) once the gates open, flip surplus solo entrants
    // to the smaller side so the match starts within 1 of even. Real BG premades
    // are never split. Fired from OnBattlegroundStart.
    void BalanceTeamsAtStart(Battleground* bg);
    void SetFakeRaceAndMorph(Player* player);
    void SetFakeRaceAndMorphForBF(Player* player, TeamId assignedTeam);
    void SetFactionForRace(Player* player, uint8 Race, TeamId teamId);
    void ClearFakePlayer(Player* player);
    void DropFakePlayerRecord(Player* player);
    void ReapplyFakePlayer(Player* player);
    void FitPlayerInTeam(Player* player, Battleground* bg);
    void DoForgetPlayersInBG(Player* player, Battleground* bg);
    void SetForgetBGPlayers(Player* player, bool value);
    bool ShouldForgetBGPlayers(Player* player);
    // Const, non-inserting flag probe for the per-tick update hook
    // (ShouldForgetBGPlayers' operator[] would default-insert an entry for
    // every online player every tick).
    bool HasPendingForget(Player* player) const;
    void UpdateForget(Player* player);
    void ForgetPlayerAtLogout(Player* player);
    void SendMessageQueue(BattlegroundQueue* bgQueue, Battleground* bg, PvPDifficultyEntry const* bracketEntry, Player* leader);

    bool FillPlayersToCFBG(BattlegroundQueue* bgqueue, Battleground* bg, BattlegroundBracketId bracket_id);
    bool CheckCrossFactionMatch(BattlegroundQueue* bgqueue, BattlegroundBracketId bracket_id, uint32 minPlayers, uint32 maxPlayers);

    bool IsRaceValidForFaction(uint8 teamId, uint8 race);
    TeamId getTeamWithLowerClass(Battleground* bg, Classes c);
    uint8 getBalanceClassMinLevel(const Battleground* bg) const;

    inline auto GetRaceData() { return &_raceData; }
    inline auto GetRaceInfo() { return &_raceInfo; }

private:
    friend struct CFBGTestAccess;

    bool isClassJoining(uint8 _class, Player* player, uint32 minLevel);

    // Live, bg-gated hunter-class override for the reinforcement path. Returns a
    // team only when EvenTeams + class-low-level balancing apply to the candidate.
    std::optional<TeamId> ResolveHunterOverride(Battleground* bg, CrossFactionGroupInfo const& cfGroupInfo);

    // Arrival-time head-count correction for solo entrants.
    void BalanceTeamsOnEntry(Battleground* bg, Player* player);

    // True when another member of `player`'s social party is already committed to
    // this bg instance (already entered, or holding an invite to it). Flipping the
    // player would then split a real premade that is materializing here, so the
    // head-count repairs leave them put. `group` is the social party: GetGroup()
    // before the BG raid is assigned (entry hook), GetOriginalGroup() once inside.
    bool IsPartyCommittedToBG(Player* player, Group* group, Battleground* bg);

    RandomSkinInfo GetRandomRaceMorph(TeamId team, uint8 playerClass, uint8 gender);

    uint32 GetMorphFromRace(uint8 race, uint8 gender);

    // Projected head counts per team: in-BG players plus invited-not-yet-entered
    // ones. bg == nullptr (formation) yields zeros.
    std::array<uint32, 2> GetProjectedBaseCounts(Battleground* bg, BattlegroundQueue* queue, BattlegroundBracketId bracketId) const;

    // Unified stage->repair->invite selection (formation + reinforcement): fills
    // m_SelectionPools keeping projected sizes within allowedDiff, premades atomic.
    void SelectBalancedGroups(BattlegroundQueue* queue,
        BattlegroundBracketId bracketId, Battleground* bg, uint32 maxPerTeam,
        uint32 allowedDiff, uint32 minPerTeam);

    bool IsBestSplitPass() const;

    Player* PickStartMoveByFaction(Battleground* bg, TeamId larger,
        TeamId smaller);
    bool UseStartMovesByLevel() const;
    std::vector<Player*> StartMoveSetByFaction(
        std::vector<Player*> const& eligible, std::size_t k, TeamId to);
    CFBGStartMoves SelectStartMovesByLevel(Battleground* bg);

    // Re-chooses the side of each staged group; per-side head counts and
    // the set of staged groups stay the same.
    void ApplyBestSplit(BattlegroundQueue* queue,
        BattlegroundBracketId bracketId, Battleground* bg,
        std::array<GroupsList, 2>& staged,
        std::array<uint32, 2> const& baseLevelSum);

    // Read from every map thread (CFBG_Unit, per-tick hooks) while fakes are
    // applied/cleared on others (Wintergrasp zone change, resurrect).
    // Returned pointers stay valid: nodes survive rehash and only the
    // player's own context erases its entry.
    // Keyed by ObjectGuid rather than Player* so a freed Player can never be
    // matched through a stale pointer or address reuse.
    std::unordered_map<ObjectGuid, FakePlayer> _fakePlayerStore;
    mutable std::shared_mutex _fakePlayerLock;
    std::unordered_map<ObjectGuid, TeamId> _wgWarAssignmentStore;
    // Players waiting for the language spell packet. True once their own
    // client was sent the race it has to follow.
    std::unordered_map<ObjectGuid, bool> _pendingLanguageSpellStore;
    std::mutex _pendingLanguageSpellLock;
    // Session last sent the item data of a fake applied or cleared.
    std::unordered_map<ObjectGuid, WorldSession const*> _itemDataSessionStore;
    std::mutex _itemDataSessionLock;

    // Per-war native census for ResolveWGWarTeam, reset in ClearWGWarAssignments.
    bool   _wgCensusValid        = false;
    TeamId _wgMajorityTeam       = TEAM_ALLIANCE;
    uint32 _wgMajorityFairShare  = 0;
    uint32 _wgMajorityNativeKept = 0;
    std::unordered_map<ObjectGuid, bool> _forgetBGPlayersStore;
    // Same cross-thread access as _fakePlayerStore (resurrect re-fit).
    mutable std::shared_mutex _forgetBGPlayersLock;

    std::array<RaceData, 12> _raceData{};
    std::array<CFBGRaceInfo, 9> _raceInfo{};

    // For config
    // = false so LoadConfig's disable-transition read is well-defined on the
    // very first load.
    bool _IsEnableSystem = false;
    bool _IsEnableWGSystem;
    bool _IsEnableWGTeamLock;
    bool _IsEnableWGNativePriority;
    bool _IsEnableWGReapplyOnResurrect;
    std::unordered_set<uint8> _wgSkipClasses;
    bool _IsEnableAvgIlvl;
    bool _IsEnableBalancedTeams;
    bool _IsEnableBestSplit;
    bool _IsEnableBalanceClassLowLevel;
    bool _IsEnableEvenTeams;
    bool _IsEnableResetCooldowns;
    bool _IsEnableBalanceTeamsOnEntry;
    bool _IsEnableBalanceTeamsAtStart;
    bool _showPlayerName;
    bool _randomizeRaces;
    uint32 _EvenTeamsMaxPlayersThreshold;
    uint32 _MaxPlayersCountInGroup;
    uint8 _balanceClassMinLevel;
    uint8 _balanceClassMaxLevel;
    uint8 _balanceClassLevelDiff;

    CFBG();
    ~CFBG() = default;

    CFBG(CFBG const&) = delete;
    CFBG(CFBG&&) = delete;
    CFBG& operator=(CFBG const&) = delete;
    CFBG& operator=(CFBG&&) = delete;
};

#define sCFBG CFBG::instance()

#endif // _KARGATUM_CFBG_H_
