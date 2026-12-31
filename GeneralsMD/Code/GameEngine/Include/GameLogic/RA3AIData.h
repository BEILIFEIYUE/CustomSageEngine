/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// ---------------------------------------------------------------------------
// RA3AIData.h -- CustomSageEngine (R8.1): Red Alert 3's skirmish AI data, as the game has it.
//
// The skirmish AI is data (SageXml/SkirmishAI in the SDK; compiled into the "global" stream):
//
//   AIPersonalityDefinition    a personality: the strategic, budget and build states it may be in (each with the
//                              difficulties it is for), its openings, unit caps, the protocols it chooses, the
//                              money cheat, and many parameters. One serves all four difficulties.
//   AIStrategicStateDefinition when to do something (heuristics), on what (target heuristics) and how (tactics,
//                              each with a team template: who joins, its micro manager)
//   AIBuildStateDefinition     when to build (heuristics) and what (build entries)
//   AIBudgetStateDefinition    how the money is split between the accounts
//   AIMicroManagerData         how a team behaves (retreat, gather, crush, garrison, abilities...)
//   AITargetingHeuristic       what a target is and how targets are sorted
//   SkirmishOpeningMove        what is built first
//   ArmyDefinition             a faction's builder, gatherer, power, repair...
//   AIStrategicStateName, AIData
//
// They are "Xml"-group assets: read with Sage::XmlView through their compiled layout
// (GameLogic/AI/RA3AILayout.inl, made by tools/ra3/gen_ai_layout.py from the SDK's schemas).
//
// -ra3aidump <file>: writes every such asset as XML (as tools/sage/xmldecode.py does), then the program quits;
// tools/ra3/aicheck.py compares it with what tools/sage decodes from the game's streams.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/KindOf.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/SageXmlView.h"
#include "Common/GameCommon.h"    // (E132 12-01) ObjectID

#include <vector>

class Object;
class Player;
class RA3SpecialPowerTemplate;
class RA3UpgradeTemplate;
namespace Sage { class TokenObject; }
class ThingTemplate;
class WeaponTemplate;

namespace RA3AI
{

/// the layout of the AI's asset types
const Sage::XmlLayout &layout();

/// the asset types of the AI (the layout's roots), in their dump order
extern const char *const ROOT_TYPES[];
extern const int ROOT_TYPE_COUNT;

/// an AI asset (newest version); invalid when there is none
Sage::XmlView find(const char *type, const char *name);
Sage::XmlView find(const char *type, UnsignedInt instanceId);
Sage::XmlView findOther(const char *type, const char *name);		///< of a type that is not the AI's (the game's whole layout)
/// every asset of an AI type (newest versions), by name
std::vector<Sage::XmlView> all(const char *type);

/// -ra3aidump: writes every AI asset to a file as XML; the number written (-1: the file could not be written)
Int dump(const char *path);

/// GameEngine::init: -ra3aidump given: dumps; TRUE when the program is to quit
Bool runDump();

// --- the data as the AI plays by it (R8.2) ------------------------------------------------------------------------

/// the four difficulties (bit n of the data's AIDifficultyBitFlags)
enum Difficulty
{
	DIFFICULTY_EASY,
	DIFFICULTY_MEDIUM,
	DIFFICULTY_HARD,
	DIFFICULTY_BRUTAL,
	DIFFICULTY_COUNT
};
/// "easy", "medium", "hard", "brutal"
const char *difficultyName(Int difficulty);
/// -1: none of them
Int difficultyByName(const char *name);

/// the bank's accounts (AIBankAccountType)
enum Account
{
	ACCOUNT_INVESTMENT,			///< refineries, harvesters, expansions
	ACCOUNT_SPECIAL_OPERATIONS,	///< engineers and such, powers
	ACCOUNT_PRODUCTION,			///< combat units
	ACCOUNT_DEFENSE,			///< base defenses
	ACCOUNT_TECHNOLOGY,			///< tech buildings and upgrades
	ACCOUNT_SLUSH_FUND,			///< the rest
	ACCOUNT_COUNT
};
const char *accountName(Int account);

/// CustomSageEngine (rules 4, KO-1; E1 our code, E2 the SkirmishAI data, claude_docs/kindof_map_1128.md 4-1) a KindOf list of the
/// data by Red Alert 3's bits (RA3GameObjectTemplate::kindOfBit: the table the import's RA3KindOf is in, base package 2a M-09),
/// the names the engine has not got too (WALL_*, CIVILIAN_BUILDING, NEUTRAL_TECH, MCV, SIEGE_WEAPON, FIGHTER_AIRCRAFT, ...;
/// the engine's masks beside it leave them out). Under rules 4 the AI's lists judge an object whose template has RA3KindOf
/// by these (ra3KindsFor); CSE_RA3_AI_KINDOF_OLD=1, not rules 4, or a template without RA3KindOf: by the engine's masks,
/// as before. Any / all as each list was read before (the original's reading: KQ-3 (c))
struct RA3Kinds
{
	std::vector<Int> bits;            ///< the game's bits of the names
	Bool unknown = FALSE;            ///< a name the game's table has not got
	Bool any() const { return !bits.empty(); }
	/// the template has one of them (none named: no)
	Bool anyOf(const ThingTemplate *t) const;
	/// the template has every one of them (none named: yes)
	Bool allOf(const ThingTemplate *t) const;
};
/// (rules 4, KO-1) rules 4 and CSE_RA3_AI_KINDOF_OLD not set
Bool aiKindOfNew();
/// CustomSageEngine (rules 4, Phase 2 SkirmishAI & Campaign AI; CSE_RA3_CAMPAIGN_SKIRMISH_AI_OLD) rules 4 and switch not 1:
/// single-player/campaign SkirmishAI instantiation, SidesInfo aiPersonality & 9 manager difficulty bitmasks,
/// explicit AI recruitable pool, scripted enemy priorities & base/rebuild/repair controls, AIScriptedTactic,
/// Co-Commander strategic directives & beacons, and remaining XML data fields
Bool campaignSkirmishAINew();
/// the map's own computers play: in the tutorial's lessons too (CSE_RA3_TUTORIAL_AI_OLD=1: there the engine's AIPlayer and what
/// RA3Scripts did in its place, as before)
Bool mapAIOn();
Bool coopPartnerOn();		///< one computer ally is a human player's co-commander, chosen as the original does (CSE_RA3_COOP_PARTNER_OLD)
Bool skirmishTeamOn();		///< the AI's units are those of the player's default team (CSE_RA3_AI_TEAM_OLD)
Bool enemyPrioNew();	///< CSE_RA3_AI_ENEMY_PRIO_OLD (RA3AIPlayer.cpp)
Bool enemyJoinOn();	///< CSE_RA3_SCRIPT_ENEMY_JOIN_OLD (RA3AIPowers.cpp)
/// (rules 4, KO-1) whether the AI's KindOf lists judge this template by Red Alert 3's bits (aiKindOfNew, it has RA3KindOf)
Bool ra3KindsFor(const ThingTemplate *t);
/// (rules 4, KO-1) a flag set of the data (a KindOf list: its names) by Red Alert 3's bits
RA3Kinds ra3KindsOf(const Sage::XmlView &v, const char *field);
/// CustomSageEngine (rules 4, E132 12-01, AIK-3; CSE_RA3_AI_STATUSNAMES_OLD) a status list of the data (ObjectStatusBitFlags: its names) by
/// Red Alert 3's numbers (RA3WeaponStatuses::statusIndex: the game's ObjectStatus table, the names the engine has not got too:
/// SUBMERGED, UNATTACKABLE, UNDER_IRON_CURTAIN, ATTACHED ...), as KO-1 keeps the KindOf lists. Under rules 4 the AI's lists judge
/// an object with Red Alert 3's statuses (one with the RA3WeaponStatuses module) by these (RA3WeaponStatuses::isOn), all / any as
/// each list was read before; CSE_RA3_AI_STATUSNAMES_OLD=1, not rules 4, or an object without the module: by the engine's mask
struct RA3Statuses
{
	std::vector<Int> index;           ///< the game's numbers of the names
	Bool unknown = FALSE;             ///< a name the game's table has not got
	Bool any() const { return !index.empty() || unknown; }
	/// one of them is on (none named: no)
	Bool anyOn(const Object *o) const;
	/// every one of them is on (none named: yes; an unknown name is never on)
	Bool allOn(const Object *o) const;
};
/// (rules 4, AIK-3) the AI's status lists judge this object by Red Alert 3's numbers: rules 4, the switch not set, it has the
/// RA3WeaponStatuses module
Bool ra3StatusesFor(const Object *o);
/// an ObjectFilter of the data, against the game's objects: the things it names, the kinds of object it includes and
/// excludes (the engine's KindOf, by name: Red Alert 3's kinds the engine has not got are left out, as by the import),
/// the statuses, the relationships to the player it is for, and its rule (ALL: everything not excluded; ANY, NONE: the
/// things it names and the kinds it includes, not excluded)
/// (rules 4, KO-1: the kinds by Red Alert 3's bits for a template with RA3KindOf, RA3Kinds)
class ObjectFilter
{
public:
	ObjectFilter() {}
	explicit ObjectFilter(const Sage::XmlView &filter) { compile(filter); }
	void compile(const Sage::XmlView &filter);
	void compileToken(const Sage::TokenObject &filter);
	Bool isSet() const { return m_set; }
	/// the object passes, for that player (the relationships: the object's owner's to him; none: not checked)
	Bool matches(const Object *obj, const Player *forPlayer) const;
	/// the kind of object passes (the things and kinds only)
	Bool matchesTemplate(const ThingTemplate *t) const;
	/// CustomSageEngine (rules 4, E88 11-29, R41C-6; 4DC740, E1) the kinds' rule on a template by Red Alert 3's bits: an excluded one
	/// rejects; ALL takes it, ANY one included, NONE every one included (none included: no), UNPARSED none; CSE_RA3_AI_FILTER_NONE_OLD=1
	/// (or not rules 4): NONE and UNPARSED as ANY, as before. Also the scenarios' "expect <unit> aifilter" (RA3Game.cpp)
	static Bool ra3KindsRule(Int rule, const RA3Kinds &include, const RA3Kinds &exclude, const ThingTemplate *t);
	/// the relationships it asks for: bits ALLIES 1, ENEMIES 2, NEUTRAL 4, SAME_PLAYER 8 (0: any)
	Int relationships() const { return m_relationships; }
	/// the things it names to include
	const std::vector<const ThingTemplate *> &includeThings() const { return m_include; }

private:
	Bool m_set = FALSE;
	Int m_rule = 0;			///< 0 unparsed, 1 ALL, 2 ANY, 3 NONE
	Int m_relationships = 0;
	KindOfMaskType m_kindInclude, m_kindExclude;
	ObjectStatusMaskType m_status, m_statusExclude;
	std::vector<const ThingTemplate *> m_include, m_exclude;
	RA3Kinds m_ra3Include, m_ra3Exclude;    ///< (rules 4, KO-1) Include, Exclude by Red Alert 3's bits
	RA3Statuses m_ra3Status, m_ra3StatusExclude;    ///< (rules 4, E132 12-01, AIK-3) StatusBitFlags, ...Exclude by Red Alert 3's numbers
};

/// the engine's template of a GameObject the data names (a weak reference: its instance id); nullptr: not in the game
const ThingTemplate *thingOf(UnsignedInt instanceId);

/// a heuristic: what a state's being on depends on (its kind: the element's name)
enum HeuristicKind
{
	H_CONSTANT, H_TIMER, H_INTERVAL, H_POWER_ADVANTAGE, H_INCOME_ADVANTAGE, H_ENEMY_NEARBY, H_UNDER_ATTACK,
	H_PRODUCTION_ADVANTAGE, H_OPENING_MOVE, H_HARVESTER_CAP, H_RESOURCE_NODE_SHARE, H_TECH_BUILDING_SHARE, H_MONEY,
	H_TIME_SINCE_EXPANSION, H_IS_BUILDING, H_ALL_NEARBY_NODES_FULL, H_OPEN_NODE, H_GARRISON, H_PATH_TO_TARGET,
	H_BRIDGE_EXISTS, H_OBJECT_EXISTS, H_CAN_BUILD_ON_SURFACE, H_SCRIPTED_FLAG, H_BEACON_EXISTS, H_STRATEGIC_DIRECTIVE,
	H_RED_ALERT, H_OPPONENT_FUNDS, H_LINEAR_COMBINATION,
	H_COUNT
};
const char *heuristicName(Int kind);

struct Heuristic
{
	HeuristicKind kind = H_CONSTANT;
	Sage::XmlView data;						///< its attributes
	ObjectFilter filter;					///< EnemyNearby's EnemyFilter, ObjectOfTypeExists' ObjectFilter
	std::vector<Real> weights;				///< LinearCombination: each one's weight ...
	std::vector<Heuristic> parts;			///< ... and the heuristics
};
/// the heuristics of a choice list (a state's Heuristic, an opening's)
std::vector<Heuristic> heuristicsOf(const std::vector<Sage::XmlView> &items);

/// the engine's upgrade of an UpgradeTemplate the data names (its instance id: RA3_<name>); nullptr: not in the game
const RA3UpgradeTemplate *upgradeOf(UnsignedInt instanceId);

/// how a build state's entry decides whether to build (AIBuildHeuristics)
enum BuildHeuristic
{
	B_CONSTANT, B_BEST_UNIT_EXPECTED, B_BEST_UNIT_ACTUAL, B_BEST_UNIT_WEIGHTED, B_FEWEST_UNIT, B_RANDOM_UNIT,
	B_WORST_UNIT, B_NEEDED_UNIT, B_FACTORY, B_TECH, B_POWER, B_REFINERY, B_HARVESTER, B_UNIQUE, B_UPGRADE,
	B_UPGRADE_TECH, B_BUILD_TEST, B_UPGRADE_TEST,
	B_COUNT
};
const char *buildHeuristicName(Int h);

/// a build state's entry: what (an object or an upgrade), how it is chosen, when
struct BuildEntry
{
	const ThingTemplate *build = nullptr;
	const RA3UpgradeTemplate *upgrade = nullptr;
	Int heuristic = B_CONSTANT;
	Real percentLow = 0.0f, percentHigh = 0.0f;			///< RANDOM_UNIT: its part of 0..100
	Real expectedWeight = 0.4f, actualWeight = 0.6f;	///< BEST_UNIT_WEIGHTED
	Int sampleSize = 10000;
	Real minTime = 0.0f;								///< not before (seconds since the AI began)
	Real forceTime = 99999.0f;							///< built after it whatever the heuristic says
	ObjectFilter blockNear;								///< not while such a thing is near the factory ...
	Real blockDistance = 150.0f;						///< ... this near
	Real countModifier = 1.0f;							///< FEWEST_UNIT
	Real score = 0.0f;									///< CONSTANT
};

/// (R8.5) a target heuristic (AITargetingHeuristic): what a strategic state's operations are aimed at
enum TargetKind
{
	T_ENEMY_STRUCTURE, T_FRIENDLY_STRUCTURE, T_ENEMY_UNIT, T_FRIENDLY_UNIT, T_UNDER_ATTACK_BY, T_ENEMY_UNIT_SHORE,
	T_ENEMY_STRUCTURE_SHORE, T_NEUTRAL_GARRISON, T_ENEMY_GARRISON, T_EXPANSION, T_TECH_BUILDING, T_BRIDGE, T_BEACON,
	T_CRATE, T_HELP, T_HUSK, T_POINT, T_UNPACK_PLACEMENT, T_NAMED_OBJECT, T_WAYPOINT, T_TEAM,
	T_COUNT
};
enum TargetSort { SORT_DISTANCE, SORT_THREAT_TO_GROUND, SORT_THREAT_TO_AIR, SORT_THREAT_TO_WATER, SORT_RANDOM, SORT_CLOSEST_TO_ENEMY,
                  SORT_COUNT };
enum { LOCATION_WATER = 1, LOCATION_LAND = 2 };
struct TargetDef
{
	const Sage::Asset *asset = nullptr;
	const char *name = "";
	Int kind = T_COUNT;
	Int sort = SORT_DISTANCE;
	KindOfMaskType vital, forbidden;		///< an object is one with all the vital kinds, none of the forbidden ones
	ObjectStatusMaskType vitalStatus, forbiddenStatus;	///< (likewise)
	RA3Kinds vitalRA3, forbiddenRA3;        ///< (rules 4, KO-1) by Red Alert 3's bits (vitalRA3.unknown: nothing is one)
	RA3Statuses vitalStatusRA3, forbiddenStatusRA3;    ///< (rules 4, E132 12-01, AIK-3) by Red Alert 3's numbers
	Bool vitalMCV = FALSE;					///< (vital kinds the engine has not) an MCV (an ArmyDefinition's) ...
	Bool vitalExpander = FALSE;				///< ... an expander (a Sputnik)
	Bool impossible = FALSE;				///< a vital kind the engine has not: nothing is one
	Bool primaryEnemiesOnly = TRUE;			///< HighestPriorityEnemyPlayersOnly
	Bool hasThreatRange = FALSE;			///< (486670, 8A8620) ThreatFinderRange explicitly set on heuristic
	Real threatRange = 400.0f;				///< ThreatFinderRange (the threat sorts)
	Real searchRange = 1500.0f;
	Int location = LOCATION_WATER | LOCATION_LAND;
	Real maxDistanceToShore = 1000.0f;
	Int relationships = 0;					///< ObjectFilter's bits (0: as the kind says)
	Bool underAttack = FALSE;
	Bool unique = FALSE;					///< RequireUniqueTarget
	Real minDistanceFromEnemy = 0.0f;
	// (Phase 2, RA3AILayout.inl AITargetingHeuristic) Beacon (+148), Name (+152), Destroyed (+192), ConyardEntrance (+172/+176), BuildingPlacementDistance (+184)
	Int beaconType = -1;					///< AIBeaconType (-1 Invalid/any, 0 Assault, 1 HoldPosition, 2 HoldObject)
	AsciiString targetName;					///< Name (NamedObject, Waypoint, Team)
	Bool destroyed = FALSE;					///< Destroyed (Bridge)
	Real minDistanceFromConyardEntrance = 0.0f;
	Real ignoreConyardEntranceTime = 0.0f;
	std::vector<Real> placementDistances;	///< BuildingPlacementDistance
};
const char *targetKindName(Int k);
/// CustomSageEngine (rules 4, E132 12-01, AIK-3) a target heuristic's statuses on the object (all vital, no forbidden one: by Red Alert 3's
/// numbers for an object with Red Alert 3's statuses; CSE_RA3_AI_STATUSNAMES_OLD=1: the engine's names); by name: known when there is one
Bool targetStatusesTake(const TargetDef &def, const Object *o);
Bool targetStatusesTake(const char *heuristic, const Object *o, Bool &known);

/// (R8.6) how a team's units are handled while it fights (AIMicroManagerData)
struct MicroDef
{
	const char *name = "";
	Sage::XmlView view;
	Real retreatPowerAdvantage = 0.25f;		///< it retreats below this strength against the enemies round it ...
	Real retreatMinDistanceFromBase = 900.0f;	///< ... when it is this far from home
	Bool pullbackInjured = TRUE;			///< a unit hurt below PullbackInjuredHealthPct goes home
	Real pullbackHealth = 0.2f;
	Bool useSpecialPowers = TRUE;
	Real powerDelayMin = 0.0f, powerDelayMax = 0.0f;	///< (seconds) SpecialPowerDelayMinimum, ...Maximum
	Bool harvesterManager = FALSE;
	Bool crush = FALSE;						///< a crusher runs over the infantry near (Crush, CrushPreference: how near)
	Real crushPreference = 1.0f;
	Bool enterGarrisons = FALSE;			///< infantry in a fight get into a building near (EnterGarrisonableStructureDistance)
	Real garrisonDistance = 0.0f;
	Bool clearGarrisons = FALSE;			///< the enemies' garrisons near are attacked
	Bool dodgeThreats = FALSE;				///< out of where an enemy shot comes down (DodgeThreatsReactionTime*: after that long)
	Real dodgeReaction = 0.0f;				///< (seconds)
	Real dodgeReactionMin = 0.0f, dodgeReactionMax = 0.0f;	///< (seconds) DodgeThreatsReactionTimeMin (+108), ...Max (+112)
	Real unitIdleTime = 10.0f;				///< (seconds) MaxUnitIdleTime: a unit that moved less than ...
	Real unitIdleDistance = 30.0f;			///< ... MaxUnitIdleDistanceChange in that time is stuck
	Real blockedToDestroyWalls = 0.5f;		///< FractionBlockedToDestroyWalls: that much of a team stuck: it breaks the walls near
	// CustomSageEngine (rules 4, E89 11-29, R42A-2 / R42A-18; CSE_RA3_AI_MICRO_STATE_OLD) the team micromanager's state machine
	// (RA3AIMicro.cpp updateTeamMicro): the names and defaults as the XSD's (AssetTypeAIMicroManager.xsd), the offsets as our
	// layout table (RA3AILayout.inl, E2)
	Real updateTime = 1.0f;					///< (seconds) UpdateTime: it thinks this often
	Bool engageHostile = TRUE;				///< EngageHostileTargets
	Bool engagePassive = TRUE;				///< EngagePassiveTargets
	Bool engageTactical = TRUE;				///< EngageTacticalTarget
	Real searchMultiplier = 1.25f;			///< EnemySearchDistanceVisionMultiplier: its members look this far (times their vision)
	Real tempBonusTime = 10.0f;				///< (seconds) MinTimeToKeepTempVisionRangeBonus
	Real gatherBonus = 1.5f;				///< GatherTempVisionRangeBonus
	Real retreatBonus = 1.5f;				///< RetreatTempVisionRangeBonus
	Real armyDistance = 600.0f;				///< MaxDistanceFromTeamToIncludeInArmy
	Real keepTargetMin = 0.0f, keepTargetMax = 0.0f;	///< (seconds) TimeToKeepTargetMin, ...Max
	Real cleanupAdvantage = 4.0f;			///< CleanupPowerAdvantage
	Bool useGather = TRUE;					///< UseGatherState
	Bool canSiege = TRUE;					///< CanUseSiegeState
	Real siegeBuffer = 1.15f;				///< SiegeWeaponBuffer
	Real alphaHealth = 0.5f;				///< AlphaStrikeTargetHealthPct
	Real alphaTimeToKill = 4.0f;			///< AlphaStrikeTargetTimeToKill
	Real alphaEngineerDistance = 200.0f;	///< AlphaStrikeEngineerDistanceFromStructure
	Real ignoreBaseDistance = 0.0f;			///< MinDistanceFromBaseToIgnoreTargets
	ObjectFilter ignoreTargets;				///< IgnoreTargets
	// CustomSageEngine (rules 4, E152 12-05, package 8B; r43_result_C-cont 7.4) RandomTargetScoreModifier (+0x2C: COMBAT's score drawn
	// within 1 / (1 + x) .. 1 + x when > 0), MaxTeamIdleTime (+0x8: GATHER waits at most this long); MaxUnitIdleTime /
	// MaxUnitIdleDistanceChange as above (GATHER's "there")
	Real randomScore = 0.0f;
	Real maxTeamIdleTime = 30.0f;            ///< (seconds)
	// CustomSageEngine (rules 4, E132 12-01, the computer's powers package; r44_result_B 2-(b), R44B-3; CSE_RA3_AI_POWER_DRAWS_OLD) the delay
	// after a power of one use (SpecificSpecialPowerDelay, the micromanager's +144 list of 16-byte items {PowerType,
	// TogglePowerSubType, MinimumDelay, MaximumDelay}); read whatever the switch (only the new driver reads it)
	struct PowerDelay
	{
		Int use = 0;                    ///< PowerType (PowerUse)
		Int hint = 0;                   ///< TogglePowerSubType (ToggleHint: a TOGGLE's)
		Real min = 0.0f, max = 0.0f;    ///< (seconds) MinimumDelay, MaximumDelay
	};
	std::vector<PowerDelay> powerDelays;
	// (Phase 2, RA3AILayout.inl AIMicroManagerData) remaining XSD fields
	Real passiveSearchDistance = 200.0f;	///< PassiveTargetSearchDistance (+24)
	Real maxTeamIdleDistanceChange = 50.0f;	///< MaxTeamIdleDistanceChange (+12)
	Real retreatMinDistanceToFallback = 300.0f;	///< RetreatMinDistanceToFallback (+64)
	Real retreatSpeedBuffer = 0.0f;			///< RetreatSpeedBuffer (+68)
	Real maxSecondaryDamageFraction = 0.25f;///< MaxSecondaryDamageFraction (+128)
	Bool reverseMove = FALSE;				///< ReverseMove (+169)
	Bool enterBaseDefenses = FALSE;			///< EnterBaseDefenses (+172)
	Bool enterBaseDefensesWhenIdle = FALSE;	///< EnterBaseDefensesWhenIdle (+173)
	Bool canCollectCratesWhenIdle = FALSE;	///< CanCollectCratesWhenIdle (+175)
	struct TargetBias
	{
		const ThingTemplate *unit = nullptr;
		Real healthMult = 1.0f;
		Real damageMult = 1.0f;
		Real healthOverride = -1.0f;
		Real damageOverride = -1.0f;
	};
	std::vector<TargetBias> targetBiases;	///< TargetBias (+136)
};
/// a micromanager, compiled once a game (nullptr: none)
const MicroDef *microOf(const Sage::Asset *asset);

/// (R8.6) how the AI uses one of a unit's abilities: its command set's LogicCommand's AISpecialPowerInfo (and, for a
/// toggle, its states' SkirmishAiInfo: ToggleStatusSpecialAbilityUpdate)
enum PowerUse
{
	PU_MOVEMENT, PU_CAPTURE, PU_UNPACK, PU_PACK, PU_AOE_ATTACK, PU_TOGGLE, PU_TIME_WARP, PU_DOMINATE, PU_DISGUISE, PU_JUMP,
	PU_DEPLOY, PU_SPEED_BOOST, PU_DUMB_FIRE, PU_UPGRADE, PU_INSTAKILL, PU_INVULNERABILITY, PU_ATTACHED_BOMB, PU_RUSH_ATTACK,
	PU_DISCHARGE, PU_PLAYER_AOE_ATTACK, PU_PLAYER_AOE_DEBUFF, PU_PLAYER_AOE_BUFF, PU_PLAYER_AOE_SHROUD_CLEAR,
	PU_PLAYER_POSITION_SWAP, PU_PLAYER_POWER_MAGNETIC_SATELLITE,
	PU_COUNT
};
const char *powerUseName(Int u);
enum ToggleHint
{
	TH_DEFAULT, TH_ALWAYS, TH_ONE_PER_TARGET, TH_DEFENSE_PROTECT_OTHERS, TH_DEFENSE_SELF_ONLY, TH_WEAPON, TH_TRANSFORM,
	TH_SHORT_RANGE_WEAPON, TH_IMMOBILIZE, TH_LOCKDOWN, TH_NO_HINT, TH_AOE_ATTACK, TH_LEECH_HEALTH_AND_WEAPON,
	TH_STEALTH_OTHERS, TH_SHIELD, TH_HARPOON,
	TH_COUNT
};
const char *toggleHintName(Int h);
enum { PM_SKIRMISH_AI, PM_TACTIC, PM_MICRO_MANAGER, PM_BUILDER };
struct ToggleStateDef
{
	Int hint = TH_DEFAULT;
	const WeaponTemplate *weapon = nullptr;	///< StateWeapon's (TOGGLE_WEAPON ...)
	Int totalValue = 0;						///< (its TotalValueGreaterThan)
	Real hysteresis = 0.0f;					///< ToggleRangeHysteresis
	Int otherAttackers = 1;					///< NumOtherAttackersOnTarget
	Real leechOn = 1.7f, leechOff = 1.2f;	///< LeechHealth(De)ActivatePowerAdvantage
	Bool dontUseIfInRange = FALSE;
	Int location = LOCATION_WATER | LOCATION_LAND;
	Bool onlyWithTarget = FALSE;			///< OnlyUseWhenHaveTarget
	// (rules 4, E132 12-01, AIK-4; CSE_RA3_AI_TOGGLE_NEVERKIND_OLD) NeverUseWhenTargetIsAnyKindOf (the SDK's XSD,
	// AIToggleSpecialPowerInfo, E2; the data: the Hammer's leech beam INFANTRY, the Apocalypse's harpoon INFANTRY AIRCRAFT
	// FS_BASE_DEFENSE): its kinds by Red Alert 3's bits and the engine's
	RA3Kinds neverRA3;
	KindOfMaskType never;
	Bool hasNever = FALSE;
	// (AIToggleSpecialPowerInfo's others; 88F140's order)
	struct Optional
	{
		Bool given = FALSE;
		Real value = 0.0f;
	};
	Bool hasInfo = FALSE;					///< a SkirmishAiInfo at all
	Optional powerAbove, powerBelow, costAbove, costBelow;	///< UseOnlyWhenPower / CostAdvantageIsAbove, ...Below
	Optional notFarther, notNearer;			///< NeverUseWhenFurtherThan / CloserThanNUnitsFromTarget
	Optional healthAbove;					///< NeverUseWhenHealthIsBelow
	Optional maxZ;							///< MaxZDifferenceFromTarget
	UnsignedInt neverInStates = 0, neverInTasks = 0;	///< NeverUseInState, NeverUseDuringTask
	Bool notWhenClear = FALSE;				///< NeverUseWhenClear
	Bool mustSee = FALSE;					///< EnemyMustBeInVisionRange
	Optional lookAhead, lookBehind, damagePart;	///< SelfDefenseDamageLookAheadTime, ...LookBehindTime, ...Fraction
	const RA3UpgradeTemplate *leechUpgrade = nullptr;	///< LeechWeaponUpgrade
	Real leechTargetPart = 0.1f;			///< LeechWeaponTargetHealthFraction
	Bool leechBySecondary = FALSE;			///< LeechWeaponSOLModuleId
	Bool stealthsOthers = FALSE;			///< StealthOthersInvisibilityModuleId
	Bool disabling = FALSE, affectsFriendlies = FALSE, affectsSelf = FALSE, atTarget = FALSE, forcesTarget = FALSE;	///< StateWeapon's
};
struct AbilityDef
{
	const RA3SpecialPowerTemplate *power = nullptr;
	const char *command = "";				///< (its LogicCommand's name: the report)
	Int use = PU_COUNT;
	Int manager = PM_MICRO_MANAGER;
	Bool atObject = FALSE;					///< (the command's Options) at an object ...
	Bool atPosition = FALSE;				///< ... at a place; neither: none
	Int targetType = 4;						///< (S-A2, SM-03) its power's TargetType (2 OBJECT, 3 OBJECT_OR_LOCATION, 4 NONE): RA3AIMicro
	Real distance = 100.0f;
	Real healthFraction = 0.0f;
	KindOfMaskType include, exclude;		///< TargetObjectInclude, TargetObjectExclude
	RA3Kinds includeRA3, excludeRA3;        ///< (rules 4, KO-1) by Red Alert 3's bits
	Real powerAdvantageAbove = -1.0f;		///< UseOnlyWhenPowerAdvantageIsAbove (-1: none)
	Bool notWhileRetreating = FALSE;
	const WeaponTemplate *weapon = nullptr;	///< SpecialPowerWeapon's
	Int totalValue = 0;
	Bool affectsFriendlies = FALSE;
	Int location = LOCATION_WATER | LOCATION_LAND;
	std::vector<ToggleStateDef> states;		///< a toggle's (TOGGLE): its states, the first the one it starts in
	// (R8.8) a player's power's (the skirmish AI's: PLAYER_*)
	Real maxTargetSpeed = 99999.0f;			///< MaxTargetSpeed: not at what moves faster (0: what stands still)
	Bool requireKill = TRUE;				///< RequireKillTargets: what it hits counts when it kills it ...
	Real minKillValue = 0.0f;				///< ... MinKillValue of the enemies' worth at least
	Int minTargetsHit = 1;					///< MinTargetsHit
	Int minEnemiesNearby = 1;				///< MinEnemiesNearby (a buff: the enemies its units fight)
	Real searchRadius = 150.0f;				///< SearchRadius (what it takes in round where it goes, at least)
	// CustomSageEngine (rules 4, E132 12-01, the computer's powers package; r44_result_B 2-(c)..(i), LCM-1..4, R35-10): what the original's
	// use objects read (whatever the switches: their readers are under them)
	Real invLookAhead = 1.0f, invLookBehind = 1.0f;    ///< (seconds) InvulnerabilityDamageLookAheadTime, ...LookBehindTime
	Real invOut = 0.3f, invIn = 0.6f;          ///< InvulnerabilityDamageFractionWhenOutOfRangeOfTarget, ...WhenInRangeOfTarget
	Real invAngle = 6.2831853f;                ///< (radians) InvulnerabilityAvoidUseIfAngleToNextPathNodeIsMoreThan
	UnsignedInt useInStates = 0;               ///< UseInMicroManagerState (bits by the micromanager's states, 0 ALPHA_STRIKE ...)
	Bool useNearTactical = FALSE;              ///< UseNearTacticalTarget
	Bool useWhenOutOfAmmo = FALSE;             ///< UseWhenOutOfAmmo
	Bool notWhilePullingBack = FALSE;          ///< NeverUseWhilePullingBack
	Bool counterGarrison = FALSE;              ///< UseToCounterGarrison (written and true)
	Bool hasMaxUpdatables = FALSE;             ///< MaxUpdatables written ...
	Int maxUpdatables = 0;                     ///< ... its value
	Bool disabling = FALSE;                    ///< SpecialPowerWeapon's IsDisablingAttack
	Bool affectsSelf = FALSE;                  ///< ... AffectsSelf
	Int locPref = 0;                           ///< ... AoeAttackPowerLocationPreference: 0 NEAREST, 1 CENTER_OF_ENEMIES, 2 MAXIMUM_DAMAGE
	Real blockTime = 0.0f;                     ///< ... (seconds) AoeAttackPowerBlockAreaAfterActivationTime
	Int emanation = 0;                         ///< ... AoeAttackEmanationLocation: 0 SELF, 1 TARGET
	Int numTargets = 1;                        ///< its power's NumTargets
	Bool playerPower = FALSE;                  ///< its power's Flags IS_PLAYER_POWER
	Real powerRadius = 0.0f;                   ///< 83C7B0: FIND_REACHABLE_TARGETS ? ReachableTargetsCircleDisplayRadius : RadiusCursorRadius
	Real maxCastRange = 1000000.0f;            ///< (rules 4, E149 12-05, spec F) its power's MaxCastRange (+228, E2 layout; the XSD's default) ...
	Real minCastRange = 0.0f;                  ///< ... MinCastRange (+232): 8A5DB0's DEPLOY distances
	const ThingTemplate *updateObject = nullptr;    ///< (rules 4, E149 12-05, spec E) AISpecialPowerInfo UpdateObject (the beam)
	Real startRange = 10000000.0f;             ///< the unit's ability module of the power: its StartAbilityRange (+12, E2; the XSD's default) ...
	const WeaponTemplate *specialWeapon = nullptr;    ///< ... its SpecialWeapon
	const RA3SpecialPowerTemplate *nextPower = nullptr;	///< that command's
	const char *nextLogicCommand = "";         ///< (Phase 2) NextLogicCommand (+128)
	ObjectFilter objectFilter;                 ///< (Phase 2) AISpecialPowerInfo ObjectFilter (+156)
	Bool toggleShortRangeForcesTarget = FALSE; ///< (Phase 2) SpecialPowerWeapon ToggleShortRangeTargetForcesTarget (+27)
};
/// the abilities of a thing the AI knows how to use (its command set's), compiled once a game
const std::vector<AbilityDef> &abilitiesOf(const ThingTemplate *t);
/// CustomSageEngine (rules 4, E149 12-05, the computer package: claude_docs/aipkg_1205.md, spec F / AP17 / R46A-19; 8A5DB0 / 883650 / 838460,
/// E1; CSE_RA3_AI_DEPLOY_SPOT_OLD) where the original's computer sends a unit's DEPLOY power (RA3AIBase.cpp; here for the scenarios'
/// "aideploy"); FALSE: not one place (NumTargets not 1). *how: the branch that gave it ("path", "along", "down", "up", "random",
/// "self")
Bool deployPoint(Object *unit, const AbilityDef &a, Coord3D &out, const char **how);
/// (E149 12-05) a Red Alert 3 game of rules 4 and CSE_RA3_AI_DEPLOY_SPOT_OLD not 1
Bool deploySpotOn();

/// CustomSageEngine (rules 4, E132 12-01, NBM-5 / NUG-7 / inf44; CSE_RA3_INFORM_TARGET_OLD) the original's TrackIncomingWeaponFireBehavior and
/// TrackDamage (r44_result_C 3-(a), E1: 7648F0 / 74D930 / 74D850 / 74D8D0, 768FF0 / 752050): what is coming at an object and the
/// damage it took lately, for the computer's INVULNERABILITY (897E90). STAND-IN: not imported as modules (no new pooled class): a
/// table here, kept for the templates whose Red Alert 3 GameObject has those modules (looked up in the asset once); not saved
/// (begins again after a load), not in the CRC
struct DamageTracking
{
	Bool incoming = FALSE;          ///< TrackIncomingWeaponFireBehavior
	Bool taken = FALSE;             ///< TrackDamage ...
	Real timeToTrack = 0.0f;        ///< ... (seconds) TimeToTrack
	Bool instantOnly = FALSE;       ///< ... InstantWeaponsOnly
};
const DamageTracking &damageTrackingOf(const ThingTemplate *t);
/// rules 4 and CSE_RA3_INFORM_TARGET_OLD not set
Bool informTargetNew();

/// CustomSageEngine (rules 4, E152 12-05, package 8B, the micromanager's combat states: claude_docs/aicombat_los_1205.md; r43_result_C 2-(a),
/// R43C-1 / R43C-7) a template's SkirmishAIInformation (AssetTypeGameObject.xsd; the original's GameObject +0x1CC): present (8D5D90
/// asks), OutOfRangePenalty (+0x10, 1.3: the COMBAT score of a target out of range), ConquerMetricsOverrideDPS (+20 set: 86E5F0 takes
/// it for the damage rate, 86E410: RA3ConquerMetrics). Read from the Red Alert 3 GameObject once (not imported: no new key). Not saved, not in the CRC
struct SkAIInfo
{
	Bool present = FALSE;
	Real outOfRangePenalty = 1.3f;
	Bool hasOverrideDps = FALSE;
	Real overrideDps = 0.0f;
	Real dodgeSafetyDistance = 300.0f;
	Bool combatUnit = FALSE;                ///< UnitBuilderStandardCombatUnit (+81)
	Bool containedProvideWeapon = FALSE;    ///< ContainedMembersProvideWeapon (+83)
	Bool canFireUpCliffs = FALSE;           ///< (+84)
	Bool targetDuringCrush = FALSE;         ///< TargetDuringCrush (+82)
	Bool doesSecondaryDamage = FALSE;       ///< DoesSecondaryDamage (+85)
	Real crushSpeedBonus = 0.0f;            ///< CrushSpeedBonus (+12), a second
	Bool hasInnerDistance = FALSE, hasOuterDistance = FALSE;
	Real innerDistance = 0.0f, outerDistance = 0.0f;	///< OverrideInnerDistanceToTarget (+52), OverrideOuterDistanceToTarget (+56)
	Bool blockIfCannotRebuild = TRUE;       ///< BlockIfUnpackTargetBuildingCannotBeRebuilt (+80)
	Int location = 0;                       ///< BaseBuildingLocation (+0): FRONT .. NEAR_RESOURCE_NODE
	Real rotation = 0.0f;                   ///< AdditionalRotation (+4)
	Int maxNudges = 3;                      ///< BaseBuildingMaxNudges (+8)
	Int nodeType = 1;                       ///< NearResourceNodeType (+44): 1 ORE
	/// AIBaseSelectionCriteria: which bases, the best first
	struct BaseChoice
	{
		Bool given = FALSE;
		UnsignedInt required = 0, excluded = 0, preferred = 0, preferredNot = 0;
		Int order = 1;
	};
	BaseChoice construction, closeness;     ///< ConstructionBaseSelectionCriteria (+68), ResourceNodeBaseClosenessTestSelectionCriteria (+72)
	RA3Statuses dodgingReqStatus;
	ObjectStatusMaskType dodgingReqEngineStatus;
	ObjectFilter dodgeWithUnits;
};
const SkAIInfo &skaiOf(const ThingTemplate *t);
/// (E152; scenarios' expect teamstate / teamseen) the skirmish AI team micromanager's state of the unit's team by the original's
/// name ("" in none) and the states its team has been in (a bit each); the name of a state
const char *teamMicroStateOf(const Object *unit, UnsignedInt *seen);
const char *microStateNameOf(Int state);
/// (6DCA80 -> 7648F0) a shot informs the object: {its firer, its weapon, the damage it would do, from, until} (frames); only one
/// with TrackIncomingWeaponFireBehavior keeps it
void informTarget(const Object *target, ObjectID firer, const WeaponTemplate *weapon, Real damage, UnsignedInt earliest,
				  UnsignedInt latest);
/// (74D930 / 768FF0) it took that damage from that source: its incoming record of the source dropped; with TrackDamage the damage
/// kept (an instant weapon's only, with InstantWeaponsOnly)
/// byWeapon FALSE: no weapon did it, no record of what is coming goes; else weapon nullptr: whichever it is
/// fired: the weapon that launched it
void noteDamage(const Object *victim, ObjectID source, const WeaponTemplate *weapon, Real amount, Bool instant, Bool byWeapon = TRUE,
	const WeaponTemplate *fired = nullptr);
/// (74D8D0) the damage coming that arrives within that many frames
Real incomingDamage(const Object *o, UnsignedInt frames);
/// (752050) the damage it took in the last that many frames
Real takenDamage(const Object *o, UnsignedInt frames);

/// (R8.5) a team a tactic gets together (AITeamTemplate)
enum TeamPriority { TP_DEFAULT, TP_DEFENSE, TP_LOW, TP_STANDARD, TP_DEFENSE_HIGH, TP_HIGH, TP_COOP, TP_SCRIPTED, TP_HOTSPOT };
enum TeamRelease { TR_ALWAYS, TR_TO_PRIORITY, TR_NEVER };
enum { MOVES_LAND = 1, MOVES_WATER = 2, MOVES_AMPHIBIOUS = 4, MOVES_AIR = 8 };
struct TeamDef
{
	Int minUnits = 1;
	Int maxUnits = -1;						///< (-1: no limit)
	Real minPowerAdvantage = -1.0f;			///< (-1: none)
	Int maxTypes = -1;
	KindOfMaskType include, exclude;		///< IncludeKindOf (any of them), ExcludeKindOf
	RA3Kinds includeRA3, excludeRA3;        ///< (rules 4, KO-1) by Red Alert 3's bits
	Int priority = TP_STANDARD;
	Int release = TR_TO_PRIORITY;
	Bool alwaysRecruit = FALSE;
	Bool recruitInCombat = FALSE;
	Bool requireCanAttack = FALSE;
	Bool sortByDistance = TRUE;
	Bool sortFromHome = FALSE;				///< DistanceSortPoint HOME_BASE (else TARGET_POINT)
	const Sage::Asset *microManager = nullptr;
	const MicroDef *micro = nullptr;		///< (R8.6) it, compiled
	Int moves = MOVES_LAND | MOVES_WATER | MOVES_AMPHIBIOUS | MOVES_AIR;	///< AllowedLocomotorTypes
	ObjectFilter filter;
	Bool baseDefenseTeam = FALSE;
	Int registeredObjectSet = 0;			///< (Phase 2) RegisteredObjectSet (+108)
	Real baseDefenseMaxDistance = -1.0f;	///< (Phase 2) BaseDefenseMaxDistance (+112)
	/// (R8.6) CreateUnits: units of a kind it has besides (made for it when there are none to take): a transport, ...
	struct Create
	{
		const ThingTemplate *thing = nullptr;
		Int minUnits = 1;
		Int maxUnits = 1;
		Int experienceLevel = 1;			///< (Phase 2) ExperienceLevel (+12)
	};
	std::vector<Create> create;
};

/// (R8.5) a strategic state's tactic (AIStateTactic)
enum TacticKind
{
	TK_SIMPLE_ATTACK, TK_FLANK_ATTACK, TK_DEFENSE_AVOIDANCE_ATTACK, TK_SIMPLE_SIEGE, TK_ENGINEER, TK_SIMPLE_DEFENSE,
	TK_STATIC_DEFENSE, TK_REACTIVE_DEFENSE, TK_SIMPLE_EXPANSION, TK_EXACT_EXPANSION, TK_HUNT, TK_ROAMING_DEFENSE,
	TK_GARRISON_BUILDING, TK_SCRIPTED, TK_NULL,
	TK_COUNT
};
enum TacticEnd { TE_RAMPAGE, TE_DISBAND, TE_RETURN_HOME_AND_DISBAND, TE_PICK_NEW_TARGET };
const char *tacticName(Int k);
struct TacticDef
{
	const char *name = "";					///< (its kind's name)
	Int kind = TK_NULL;
	Bool targetless = FALSE;
	Int end = TE_RAMPAGE;
	Int disbandAfterRetreat = 0;			///< DisbandAfterRetreatTeamSize (R8.6)
	Bool endIfStateTurnsOff = FALSE;
	Int difficulties = 0xF;					///< bit n: Difficulty n
	Real distance = 400.0f;
	Real leashSlack = 1.5f;					///< CombatLeashSlack
	Real updateTime = 1.0f;					///< seconds
	Bool useTransports = TRUE;
	AsciiString gatherWaypoint;				///< (Phase 2) GatherWaypoint (+40)
	Sage::XmlView view;
	Bool useAesthetics = FALSE;				///< UseAestheticsManager (+66): its teams go in formation
	Real patrolIdleTime = 0.0f;				///< (seconds) AestheticsManagerPatrolIdleTime (+16)
	Real harvesterDistance = 0.0f;			///< AestheticsManagerMinDistanceFromHarvester (+20)
	std::vector<TeamDef> teams;
};

/// a state (budget, build or strategic): when it is on
struct StateDef
{
	const Sage::Asset *asset = nullptr;
	Sage::XmlView view;
	const char *name = "";
	std::vector<Heuristic> heuristics;
	Real share[ACCOUNT_COUNT] = {};			///< a budget state's: the accounts' shares of the income
	std::vector<BuildEntry> entries;		///< a build state's
	// (R8.5) a strategic state's
	Int maxTargets = 1;
	Int maxCopies = -1;						///< (R8.7) MaxRunningCopies (-1: no limit but MaxTargets)
	Int maxInactiveCopies = -1;				///< (Phase 2) MaxInactiveCopies (+20; -1: no limit)
	Int pathfindingCheckType = 0;			///< (Phase 2) PathfindingCheckType (+24: 0 None, 1 Quick, 2 Full)
	Int cannotAttackTargetReaction = 0;		///< (Phase 2) CannotAttackTargetReaction (+28)
	struct Target
	{
		const TargetDef *def;
		Int priority;						///< (checked first: the higher)
	};
	std::vector<Target> targets;			///< by priority, the highest first
	std::vector<TacticDef> tactics;
};

/// an opening's order (SkirmishOpeningMoveOrder): not before its time; then builds something, puts money into an account
struct OpeningOrder
{
	Real time = 0.0f;						///< seconds since the AI began
	const ThingTemplate *build = nullptr;
	const RA3UpgradeTemplate *upgrade = nullptr;	///< (Build names an upgrade: researched)
	AsciiString buildName;					///< (what the data names, found or not)
	Int account = ACCOUNT_SLUSH_FUND;
	UnsignedInt deposit = 0;
};

/// an opening: the orders (SkirmishOpeningMove), when it may be chosen and how likely
struct Opening
{
	Sage::XmlView move;
	const char *name = "";
	Real weight = 1.0f;
	std::vector<Heuristic> heuristics;
	std::vector<OpeningOrder> orders;
};

/// a personality as it is played at a difficulty
struct Personality
{
	const Sage::Asset *asset = nullptr;
	Sage::XmlView view;
	const char *name = "";
	Int difficulty = DIFFICULTY_HARD;
	std::vector<const StateDef *> budgetStates, buildStates, strategicStates;
	std::vector<Opening> openings;
	Real resourceMultiplier = 1.0f;			///< ResourceMultiplierCheat: the income is multiplied by it
	Int unitCap = -1;						///< UnitCap (-1: none)
	struct UnitCap
	{
		const ThingTemplate *thing;
		Int cap;
	};
	std::vector<UnitCap> specificUnitCaps;	///< SpecificUnitCap
	struct PowerChoice
	{
		const Sage::Asset *power;			///< a PlayerTech
		Real weight;
	};
	std::vector<PowerChoice> powerChoices;
	Real buildDelay = 0.0f;					///< BuildDelay (seconds)
	/// (R8.4) the unit builder: how a unit's worth against the enemy is reckoned (AIPersonalityDefinition's UnitBuilder*)
	struct UnitModifier
	{
		const ThingTemplate *thing;
		Real offense, defense;				///< its offense and defense taken as that many times what they seem
	};
	std::vector<UnitModifier> unitModifiers;	///< UnitModifier
	Real costWeight = 1.0f;					///< UnitBuilderCostEffectivenessWeight: how much its price counts
	Real moneyVersusTime = 0.5f;			///< UnitBuilderMoneyVersusTimePreference: its price: 1 its cost, 0 its build time
	Real offensivePreference = 1.0f;		///< UnitBuilderOverallOffensivePreference
	Real defensivePreference = 1.0f;		///< UnitBuilderOverallDefensivePreference
	Real towerWeight = 1.0f;				///< UnitBuilderEnemyTowerWeight: the enemy's base defenses count that much
	Real enemyNearbyDistance = 800.0f;		///< UnitBuilderEnemyNearbyDistance: enemies this near its buildings ...
	Real enemyNearbyMultiplier = 4.0f;		///< ... count this many times
	Bool usePlayerPowers = TRUE;
	Bool repairBuildings = FALSE;
	ObjectFilter countAsStructure;			///< CountAsStructureForBuildPurposesFilter
	// (Phase 2, RA3AILayout.inl AIPersonalityDefinition) Co-Op, beacon radii, build/choice ranges & flags
	Bool skirmishPersonality = FALSE;		///< SkirmishPersonality (+508)
	Bool coopPersonality = FALSE;			///< CoopPersonality (+509)
	Bool canBuildInAlliedBuildRadii = FALSE;///< CanBuildInAlliedBuildRadii (+511)
	Bool handleNoPower = FALSE;				///< EmergencyManagerHandleNoPowerAtDifficulty (+108)
	Real secondsTillTargetsExpire = 14.0f;	///< SecondsTillTargetsExpire (+20)
	Real defaultThreatFindRadius = 500.0f;	///< DefaultThreatFindRadius (+32; 486670, 8A8620)
	Real buildTechEfficiencyThreshold = 0.0f;
	Real buildTechMinPowerAdvantage = 0.0f;
	Real buildExtraFactoryMinTime = 0.0f;
	Int maxStrategicTargets = 20;			///< MaxStrategicTargets (+188)
	Real assaultBeaconRadius = 250.0f;		///< AssaultBeaconRadius (+192)
	Real holdObjectBeaconRadius = 200.0f;	///< HoldObjectBeaconRadius (+196)
	Real holdPositionBeaconRadius = 250.0f;	///< HoldPositionBeaconRadius (+200)
	Real coopMonitorUpdateTime = 1.0f;		///< CoopMonitorUpdateTime (+232)
	Real structureSaveChance = 0.0f;		///< StructureSaveChanceEasy/Medium/Hard (+160..168)
	Real buildDelayMin = -1.0f;				///< BuildDelayRange.MinDelay
	Real buildDelayMax = -1.0f;				///< BuildDelayRange.MaxDelay
	Int unitChoiceShape = 0;				///< UnitBuilderUnitChoiceStrategy.Shape (0 BEST, 1 MIDDLE, 2 WORST, 3 FLAT)
	Real unitChoiceStdDev = 0.25f;			///< UnitBuilderUnitChoiceStrategy.StandardDeviation
	Real adaptiveMinEff = 0.0f, adaptiveMaxEff = 1.0f;
	Real adaptiveMinStdDev = 0.0f, adaptiveMaxStdDev = 0.5f;
	Real unitEvalMinDelay = -1.0f, unitEvalMaxDelay = -1.0f;
	Bool useAllAvailableQueues = FALSE;		///< UnitBuilderEvaluationDelayRange.UseAllAvailableQueues
};

/// a side's things the AI asks for by their part (ArmyDefinition)
struct Army
{
	const ThingTemplate *mcv = nullptr;
	const ThingTemplate *gatherer = nullptr;
	const ThingTemplate *expander = nullptr;
	const ThingTemplate *energyProducer = nullptr;
	const ThingTemplate *primaryCollector = nullptr;	///< what it needs to have an income
	const ThingTemplate *primaryThingToBuild = nullptr;	///< what it builds to get one again
	const ThingTemplate *secondaryCollector = nullptr;	///< (Phase 2) SecondaryResourceNodeCollector (+36)
	const ThingTemplate *vehicleRepair = nullptr;
	const ThingTemplate *navalRepair = nullptr;
	const ThingTemplate *aircraftRepair = nullptr;
	const ThingTemplate *wall = nullptr;
	std::vector<const ThingTemplate *> techStructures;	///< (Phase 2) TechStructure (+56)
};
/// a side's ("Allies", ...); nullptr: none
const Army *army(const char *side);
/// (8D5917) every side's WallPiece
const std::vector<const ThingTemplate *> &wallPieces();

/// a personality for a difficulty (compiled once a game; nullptr: no such personality)
const Personality *personality(const Sage::Asset *asset, Int difficulty);
/// the skirmish personalities for a side ("Allies", ...): those that list it (not the random one), by name
std::vector<const Sage::Asset *> skirmishPersonalities(const char *side);
/// a personality that plays any side (PersonalityMap, the random one's): the one for this side, else itself
const Sage::Asset *personalityForSide(const Sage::Asset *asset, const char *side);
/// a new game: what was compiled for the last is dropped (the engine's templates may have changed)
void resetData();
/// (R8.4) counts the resetData calls: what is kept by the engine's templates elsewhere is dropped when it changes
UnsignedInt dataGeneration();

/// (768FF0, 74D930, E1) the trackers hear of any damage, from the body. CSE_RA3_TRACK_DAMAGE_OLD=1: of a damage nugget's alone
Bool trackAnyDamage();
} // namespace RA3AI
