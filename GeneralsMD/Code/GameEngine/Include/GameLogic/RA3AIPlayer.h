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
// RA3AIPlayer.h -- CustomSageEngine (R8): Red Alert 3's skirmish AI, a computer player that plays by the game's own AI data
// (GameLogic/RA3AIData.h).
//
// In Red Alert 3 mode every computer player is one (Player::setPlayerType). It is part of the logic: it reads the
// game's state and acts on the logic directly, the same on every machine (its random choices are the logic's), so a
// network game or a replay needs nothing from it. What it plays by comes from its slot (GameSlot::getAILevel,
// getAIPersonality, in the game's slot list: replays have it):
//   - the difficulty (easy, medium, hard, brutal): which of the personality's states, openings, caps ... it uses;
//   - the personality (AIPersonalityDefinition; none: one of its side's skirmish personalities, at random).
// Only a slot with them makes one (a test scenario's computer players, a game recorded before R8 keep the engine's
// AI: with Red Alert 3's factions it does nothing).
//
// What it does (R8.2: the skeleton; R8.3: the opening, the base (RA3AIBase.cpp); R8.4: the units (RA3AIUnits.cpp); R8.5:
// the strategy (RA3AIStrategy.cpp); R8.6: the micromanagers (RA3AIMicro.cpp); R8.7: expansions, tech buildings; R8.8:
// the protocols, the player's powers, the red alert (RA3AIPowers.cpp), the emergencies (RA3AIEmergency.cpp)):
//   - the opening: chosen at the start among the personality's (their heuristics, weights);
//   - the states: budget (the best scoring one: how the income is split), build and strategic (every one that scores
//     above 0 is on). A state scores the product of its heuristics' values (heuristics: RA3AIData.h);
//   - the bank: its money split into accounts (RA3AI::Account) as the budget says; the resource cheat (the income of
//     its harvesters multiplied, Player::getRA3IncomeMultiplier);
//   - the opening's orders, then the build manager (the base's entries of the build states that are on), and where its
//     buildings go, where its nanocores unpack;
//   - the unit builder: the units and base defenses the build states ask for, by what is worth most against the enemy;
//   - the strategy: the strategic states' operations against their targets, their teams, their tactics.
//   - the micromanagers: how the teams' units fight; the protocols it buys, the powers it uses; its emergencies.
//
// RA3_AI_REPORT=<seconds>: every so often each one writes what it is doing to stderr ("[ra3ai] ..."); it is read only.
// ---------------------------------------------------------------------------

#pragma once

class Object;
class Player;
class RA3LogicCommandSet;
class RA3AIBuild;
class RA3PlayerTech;
class RA3SpecialPowerTemplate;
class RA3Weapon;
class RA3UpgradeTemplate;
class Team;
class TeamPrototype;
class ThingTemplate;
class Waypoint;

#include "GameLogic/SkirmishAI.h"
#include "GameLogic/RA3AIData.h"

#include <map>
#include <tuple>
#include <memory>
#include <set>
#include <vector>

namespace RA3AI
{
/// RA3_AI_REPORT=<seconds>: the report's interval in logic frames (0: no reports)
UnsignedInt reportFrames();
/// a line of the report ("[ra3ai] t=<frame> ..." on stderr)
void say(const char *fmt, ...);

// (the managers' helpers: RA3AIBase.cpp)
/// what a nanocore (an MCV, a Sputnik: a unit that unpacks into a building) becomes, and the power that does it
struct Unpacks
{
	const ThingTemplate *building = nullptr;
	const RA3SpecialPowerTemplate *power = nullptr;
};
const Unpacks &unpacksOf(const ThingTemplate *t);
/// the radius a building keeps round it (its footprint's larger half side)
Real radiusOf(const ThingTemplate *t);
Real radiusOf(const Object *o);
Real distance2(const Coord3D &a, const Coord3D &b);
/// its command set has a button that makes it (a factory's unit, a construction yard's building or nanocore)
Bool hasButtonFor(const Object *o, const ThingTemplate *t);
/// its command set (found by name via TheRA3LogicCommandSetStore; the caller keeps it for many questions)
const RA3LogicCommandSet *commandSetOf(const Object *o);
/// the same question of a command set found before
Bool hasButtonIn(const RA3LogicCommandSet *set, const ThingTemplate *t);
/// the same thing (or one the engine takes for it)
Bool same(const ThingTemplate *a, const ThingTemplate *b);
/// what an object is worth: its cost, as much of it as it has health
Real worthOf(const Object *o);
/// (R8.7) an ore mine (a supply source that is not a tech building: an oil derrick)
Bool isOreNode(const Object *o);
/// (R8.9) what is left in an ore mine (its trips times what a trip brings; an empty one brings a little still, without
/// end: 0); a large number for one that is not a Red Alert 3 ore mine
Int oreLeft(const Object *node);
/// it is carrying out a special power (a nanocore on its way to unpack, unpacking)
Bool usingPower(const Object *o);
/// (996020, 750E80, E1) a question about a place finds it: it does not sit in something
Bool isAbout(const Object *o);
/// (R8.8) what a building packs into (a construction yard: its MCV), and the power that does it
const Unpacks &packsOf(const ThingTemplate *t);
/// (R8.8) a power was used at a place (SpecialPowerModule, any player's): the skirmish AIs that are that player's enemies
/// keep their units out of where a player's power that harms comes down
void noticePower(const Object *source, const RA3SpecialPowerTemplate *power, const Coord3D *at);
/// (R8.8) a player's power's AI hints (the command sets of what has it, of its player's spell book; nullptr: none)
const AbilityDef *playerPowerOf(const Object *source, const RA3SpecialPowerTemplate *power);
/// (R8.8) how far round where it goes a player's power reaches (its weapon's damage radius, SearchRadius)
Real reachOf(const AbilityDef &a);
/// CustomSageEngine (rules 4, E89 11-29, R42A-2; CSE_RA3_AI_MICRO_STATE_OLD) 6A01A0 (RA3FsmTable.cpp's attackViewBlocker, 69FED0's line, its
/// current weapon's ATTACK_NEEDS_LINE_OF_SIGHT): the view from 'from' to the target (or 'to') is blocked; *blocker: what blocks
/// it (INVALID_ID: the terrain, or nothing). The micromanager's walls (8963A0)
Bool attackViewBlocked(Object *obj, const Coord3D &from, const Object *target, const Coord3D &to, ObjectID *blocker);
}

class RA3AIPlayer : public SkirmishAI
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AIPlayer, "RA3AIPlayer" )
	friend class RA3AIBuild;

public:
	RA3AIPlayer( Player *p );

	/// a player whose slot has a Red Alert 3 AI's difficulty (GameSlot::getAILevel): SkirmishAI::create makes one of
	/// these for it, beside the engine's AI (the others have only that one)
	static Bool wantedFor( const Player *p );

	// SkirmishAI (what it plays by is read from its slot at its first update: the game's objects are there then)
	virtual void update() override;
	virtual void onUnitProduced( Object *factory, Object *unit ) override;
	virtual void onStructureProduced( Object *factory, Object *structure ) override;

	// (88E7F0, 88E6E0, 88E7B0, 890BE0) what became of what it has in a queue
	virtual void onProductionCancelled( Object *factory, const ThingTemplate *what, ProductionID id ) override;
	virtual void onProductionFinished( Object *factory, const ThingTemplate *what, const RA3UpgradeTemplate *upgrade, ProductionID id ) override;
	virtual void onProductionLeft( Object *factory, const AsciiString &queueType ) override;

	// what its builder (RA3AIBuild) goes by, for whichever computer player it is about; nothing for the others
	static Bool yardPaysByAccount();		///< CSE_RA3_AI_YARD_PAID_OLD unset
	static void notePayment( Player *by, const ThingTemplate *what, Bool upgrade, UnsignedInt amount );	///< (8878E0) for what he is making
	static void notePowerPayment( Player *by, UnsignedInt amount );
	static void noteKill( const Object *killer, const Object *victim );			///< (857890, 84DF90) killer: nullptr when it is no one's kill

	/// it plays (FALSE: a passive player, or not started yet)
	Bool isActive() const { return m_personality != nullptr; }
	const RA3AI::Personality *getPersonality() const { return m_personality; }
	/// RA3AI::Difficulty (-1: passive)
	Int getLevel() const { return m_level; }
	/// what it is doing, one line (the report)
	AsciiString describe() const;
	/// (R8.8) the ones there are, in the order they were made (the players')
	/// (779710 -> 8B5700, E1) a building he has taken: a base there is none of his own making (AIBaseType's CAPTURED)
	void noteCaptured( const Object *building );
	static std::vector<RA3AIPlayer *> &livePlayers();
	/// (R8.8) the player it plays
	const Player *ownerPlayer() const { return m_player; }
	/// (R8.8) an enemy's power comes down there (RA3AI::noticePower)
	void noticeStrikeFrom( const Coord3D &at, Real radius );
	/// CustomSageEngine (rules 4, E152 12-05, package 8B; scenarios' teamstate / teamseen) the team micromanager's state of the unit's team (-1:
	/// in none of its teams) and the states it has been in (a bit each)
	Int teamStateOf( ObjectID id, UnsignedInt *seen ) const;

	// --- CustomSageEngine (rules 4, Phase 2: IDA-backed Campaign & Co-Commander SkirmishAI APIs; CSE_RA3_CAMPAIGN_SKIRMISH_AI_OLD) ---
	enum ManagerKind
	{
		MGR_BASE_BUILDER = 0,
		MGR_ECONOMY_BUILDER,
		MGR_OPENING_MOVER,
		MGR_UNIT_UPGRADER,
		MGR_SCIENCE_UPGRADER,
		MGR_TACTICAL,
		MGR_TEAM_BUILDER,
		MGR_UNIT_BUILDER,
		MGR_WALL_BUILDER,
		MGR_COUNT
	};
	enum DirectiveKind
	{
		DIR_NORMAL = 0,
		DIR_ASSAULT = 1,
		DIR_HOLD_POSITION = 2,
		DIR_HOLD_OBJECT = 3,
		DIR_HELP = 4
	};
	enum BeaconKind
	{
		BEACON_INVALID = -1,
		BEACON_ASSAULT = 0,
		BEACON_HOLD_POSITION = 1,
		BEACON_HOLD_OBJECT = 2
	};

	/// the RA3AIPlayer attached to p (nullptr if p is human, neutral, or uses engine AIPlayer)
	static RA3AIPlayer *of( Player *p );
	static const RA3AIPlayer *of( const Player *p );

	Bool isCampaignMode() const { return m_campaignMode; }
	void setCampaignModeForTest( Bool enable, Int level = -1, const char *personality = nullptr );
	Bool isBuildStarted() const { return m_buildStarted; }
	Bool isSkirmishAIPaused() const { return m_paused; }
	void startSkirmishAI( Bool restart = FALSE );	///< restart: its opening times count from now again
	void setSkirmishAIPaused( Bool paused );
	void setManagerEnabled( Int mgr, Bool enabled );
	Bool isManagerEnabled( Int mgr ) const;
	void setUseRepairs( Bool enable );
	Bool useRepairs() const { return m_useRepairs; }
	void setPersonalityOverride( const char *personalityName );

	/// explicit recruitability pool (active in campaign mode: factory-built or UNIT_AI_TRANSFER* / TEAM_AI_TRANSFER / SKIRMISH_AI_TRANSFER_ALL)
	Bool isUnitRecruitable( const Object *unit ) const;
	void transferUnit( Object *unit, Bool toAI );
	void transferTeam( ::Team *team, Bool toAI );
	void transferAll( Bool toAI, Bool alsoStart );
	void onObjectReplaced( Object *oldObj, Object *newObj );
	void dropFromOperations( ObjectID unit );
	void rebind( Object *thing, Bool toAI );
	/// TEAM_HUNT (57AA00): the members of this team that have nothing to do go for the nearest enemy, until it is gone
	void huntWith( ::Team *team );
	void updateScriptHunts();
	const Object *goHunting( Object *unit );			///< whom it goes for; nullptr: nobody
	static Bool huntsAsOriginal();
	Object *nearestHunted( const Object *unit ) const;

	/// AIEnemyManager scripted priority overrides (515..520, 459) & build-enemy mask (523..526)
	void setEnemyPriority( Int playerIndex, Int priority );
	void clearEnemyPriority( Int playerIndex );
	void setAllEnemyPriorities( Int priority );
	void clearAllEnemyPriorities();
	void setFavoredEnemy( Int playerIndex );
	void useAutomaticEnemyPriorityScheme( Int mode = -1 );	///< the mode: ra3EnemyModeOf (-1: the personality's)
	static Int ra3EnemyModeOf( const char *scheme );	///< (583EA0) -1: no such scheme
	void useDefaultEnemyPriorityScheme();
	Bool hasScriptedEnemyPriorities() const { return m_ra3ScriptedEnemyOverride; }
	void setConsiderEnemyWhenBuilding( Int playerIndex, Bool consider );
	void considerAllEnemiesWhenBuilding();
	/// (0x84D240) a script has made that player an enemy of this one's, or no enemy any more
	void ra3RelationChanged( Player *other, Bool enemyNow );
	void considerNoEnemiesWhenBuilding();
	Bool considersEnemyWhenBuilding( const Player *enemy ) const;

	/// scripted base centers (472 SKIRMISH_AI_MAKE_BASE) & structure rebuild system (460, 501)
	void makeBaseAt( const Coord3D &pos );
	const Coord3D *scriptedMainBase() const;
	Bool mainBaseForTest( Coord3D &pos ) const { return baseCenter(pos); }
	void setUseRebuildSystem( Bool enable );
	Bool isUsingRebuildSystem() const { return m_useRebuildSystem; }
	void scanRebuildSystem();
	void noteStructureLost( const Object *structure );

	/// Co-Commander (CoopAI) permission, strategic directives, and beacons (567, 571, 572, Msg 542, 0x008A9A00)
	void setCoopAllowed( Bool allowed );
	Bool isCoopAllowed() const { return m_coopAllowed; }
	void setStrategicDirective( Int directive, Int beaconType, const Coord3D *pos, ObjectID targetId );
	Int strategicDirective() const { return m_strategicDirective; }
	/// (0x923A20) AIStrategicDirectiveFeedback's Event: what his personality has him say of the order he has
	enum DirectiveEvent { DIRECTIVE_BEGIN = 0, DIRECTIVE_COMPLETE = 1, DIRECTIVE_CANCEL = 2 };
	void sayOfDirective( Int event );
	/// (0x923AA0) RA3Commander::Event: what it has him say of the skirmish; false: nothing
	Bool sayOfEvent( Int event );
	/// (0x8A04E0) AIMonitorFeedback: how he does, for his monitor on the human player's order panel ("OnGuard": MONITOR:OnGuard)
	const char *monitorStatus() const;
	Bool hasBeacon( Int beaconType = -1 ) const;
	Bool getBeaconTarget( Int beaconType, ObjectID &outTarget, Coord3D &outPos ) const;

	/// AITeamNameTable lookup (0x008B1580: "%s_%s_%u_%u" -> <StateName>_<TacticName>_<tacticIdx>_<teamIdx>)
	Bool collectOwnAITeamMembers( const char *teamName, std::vector<Object *> &out ) const;
	static Bool collectAITeamMembers( const char *teamName, std::vector<Object *> &out );
	Int runningOperationCount() const { return static_cast<Int>(m_ops.size()); }
	Int recruitableUnitCount() const;
	Int scriptedEnemyPriority( Int playerIndex ) const
	{
		auto it = m_scriptedEnemyPriorities.find(playerIndex);
		return it != m_scriptedEnemyPriorities.end() ? it->second : -1;
	}
	Int scriptedBaseCount() const { return static_cast<Int>(m_scriptedBases.size()); }
	Int rebuildSlotCount() const { return static_cast<Int>(m_rebuildSlots.size()); }

protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	std::unique_ptr<RA3AIBuild> m_build;	///< what it builds, as the original; nullptr: as before (CSE_RA3_AI_BUILD_OLD)
	Player *m_player;		///< the player it plays

	/// what it knows of the game while its states are scored (rebuilt each time)
	struct Seen
	{
		Object *obj;
		Int relation;			///< RA3AI::ObjectFilter's relationship bits: 1 ally, 2 enemy, 4 neutral, 8 its own
		Real nearBase;			///< (enemies) the distance to its nearest structure
	};

	void start();
	void choosePersonality();
	void chooseOpening();
	void updateBank();
	void updateStates();
	void look();
	Real score( const std::vector<RA3AI::Heuristic> &heuristics );
	Real stateScore( const RA3AI::StateDef &state );	///< (889960)
	void payIn( Real amount, const RA3AI::StateDef &budget );	///< (87F4E0)
	std::set<ObjectID> m_captured;						///< (SAVE, version 12) noteCaptured: a base there is of the kind CAPTURED
	const Player *firstEnemy() const;					///< (88A7E0)
	Bool originalValue( const RA3AI::Heuristic &h, Real &out ) const;	///< value()'s, by the original's rule
	Real value( const RA3AI::Heuristic &h );
	Real secondsSince( Int countFrom ) const;
	Real power( Bool own, const RA3AI::Heuristic &h ) const;
	Bool pathExists( const ThingTemplate *tester, Bool water );
	/// (89BC10) from by its own base to by that of the first of the enemies it goes for, for one with tester's locomotors
	Bool wayToTarget( const ThingTemplate *tester, Bool water ) const;
	Bool findPath( const ThingTemplate *tester ) const;	///< (pathExists, not held: from near its base to an enemy's)
	/// (rules 4, e12_ai) when a part that looks every `every` frames looks next (nextTick in RA3AIPlayer.cpp)
	UnsignedInt nextTick( UnsignedInt now, UnsignedInt every ) const;
	void report();

	// the base (RA3AIBase.cpp, R8.3)
	void updateOpening();
	void updateBuilding();
	void updatePlacement();
	/// what an entry asks for now (0: nothing; more: more urgent)
	Real structureNeed( const RA3AI::BuildEntry &e, Real seconds );
	/// starts making it (a construction yard's building, or a unit, a nanocore, at a factory), paid from that account
	/// (any: from all, as the base's buildings are); FALSE: it cannot now (no builder free, no money)
	Bool startBuild( const ThingTemplate *t, Int account, Bool any );
	Bool startResearch( const RA3UpgradeTemplate *u, Int account, Bool any );
	/// what the accounts let it spend, and paying
	Real affordable( Int account, Bool any ) const;
	/// (IDA round 15, 15.6.5) its money less what it still owes for the units in its factories' queues (paid for as they
	/// are made): what the accounts share out, what it may still spend
	Real cash() const;
	void spend( Real cost, Int account, Bool any );
	/// how many of it it has, or is building (a nanocore counts as its building)
	Int countHave( const ThingTemplate *t ) const;
	/// where to put it down (a building built at a yard: whyNotHere; a nanocore's building: where it may stand, turned
	/// any way); not near 'avoid' (where a nanocore could not unpack); (R8.8) round 'around' (else the base's middle)
	Bool findPlace( const ThingTemplate *t, const Object *builder, Bool atYard, Coord3D &pos, Real &angle,
	                const Coord3D *avoid = nullptr, const Coord3D *around = nullptr );
	Bool findRefineryPlace( const ThingTemplate *t, const Object *builder, Bool atYard, Coord3D &pos, Real &angle,
	                        const Coord3D *avoid = nullptr );
	/// CustomSageEngine (rules 4, E82 11-29, BASE1-4 / R41B-10; CSE_RA3_AI_REFINERY_SPOT_OLD) the original's refinery place (8C2370): the
	/// mines' suggested places first, then the rings at each mine's facing (RA3AIBase.cpp); FALSE: nowhere
	Bool ra3RefinerySpot( const ThingTemplate *t, const Object *builder, Bool atYard, const std::vector<const Object *> &nodes,
	                      Coord3D &pos, Real &angle, const Coord3D *avoid, Int pass = 0 );
	/// CustomSageEngine (rules 4, E104 11-30, R42A-13; CSE_RA3_AI_REFINERY_ORDER_OLD) the original's candidates for it (8A9780 / 8915F0 /
	/// 89FED0): every ore mine of its in the original's order, each mine's first pass, its second pass put back in
	/// (ra3RefinerySpot with pass 1 / 2: only the suggested place / only the rings; 0: both, every mine's first pass first)
	Bool ra3RefineryOrdered( const ThingTemplate *t, const Object *builder, Bool atYard, Coord3D &pos, Real &angle,
	                         const Coord3D *avoid );
	/// (the same) a mine's suggested place for that refinery (the mine's transform x its SuggestedOffset) and the angle its
	/// PlacementHint gives; FALSE: none (the mine without AssistedPlacementInfoBehavior, the refinery without
	/// AssistedPlacementBehavior)
	Bool ra3SuggestedSpot( const ThingTemplate *t, const Object *node, Coord3D &at, Real &angle ) const;
	/// (rules 4, R41B-11: 88BD30) the refinery places its other buildings keep off, at every ore mine, for a refinery of its own
	/// (STAND-IN for the original's table, filled when a refinery template is first used); its template, nullptr: none (not
	/// rules 4, CSE_RA3_AI_REFINERY_SPOT_OLD=1, no refinery of its yet)
	struct RefinerySpot
	{
		Coord3D at;
		Real angle;
	};
	const ThingTemplate *ra3RefinerySpots( std::vector<RefinerySpot> &out ) const;
	/// whether t at that place and angle is on one of them (88BD30)
	Bool ra3OnRefinerySpot( const ThingTemplate *refinery, const std::vector<RefinerySpot> &spots, const ThingTemplate *t,
	                        const Coord3D &at, Real angle ) const;
	/// an ore mine someone has a refinery at (or a nanocore of one is on its way to, but that one)
	Bool nodeTaken( const Object *node, const Object *exceptEgg ) const;
	/// (R8.7) where an expander unpacks by that ore mine: its building within 'reach' of the mine's edge (an outpost, the
	/// mine in its build radius; a refinery, as one is put by a mine); FALSE: nowhere
	Bool findExpansionPlace( const ThingTemplate *building, const Object *egg, const Object *node, Real reach, Coord3D &pos );
	Bool placeAllowed( const ThingTemplate *t, const Object *builder, Bool atYard, const Coord3D &pos, Real angle ) const;
	/// the base's middle (its first construction yard; else its first structure); FALSE: none
	Bool baseCenter( Coord3D &pos, const Object **yard = nullptr ) const;
	void startCenter( Coord3D &pos ) const;		///< (882010) where it started, not where its base is
	/// (R8.7) its bases: what builds its buildings (its construction yards first, then its outposts, cranes), the oldest
	/// first; held for the frame
	const std::vector<Object *> &bases() const;
	/// (R8.7) the ore mines near its bases (or near that one) that no one has a refinery at (R8.9: not empty), the nearest
	/// to it first
	void openNodes( std::vector<const Object *> &out, const Object *base, const Object *exceptEgg ) const;
	/// (R8.9) the ore mine a refinery is at (its nearest, as near as one is put for it); nullptr: none
	const Object *nodeOf( const Object *refinery ) const;
	Real aiSeconds() const;

	// the units (RA3AIUnits.cpp, R8.4)
	void updateUnits();
	/// the enemy it reckons with: a thing and how much of it (its worth)
	struct Mix
	{
		std::vector<std::pair<const ThingTemplate *, Real>> things;
		Real total = 0.0f;
		// (prepareMix: what of a unit's score does not depend on the unit, once for all the units scored)
		struct Part
		{
			Real share, cost, need;
		};
		Bool ready = FALSE;		///< FALSE: no use (nothing in it)
		Real average = 0.0f;		///< its average thing's cost
		std::vector<Part> parts;	///< (by things)
	};
	void enemyMixes( Mix &actual, Mix &expected );
	void prepareMix( Mix &mix, const std::vector<std::pair<const ThingTemplate *, Int>> &army ) const;
	/// how good one more of it would be against that enemy, with its army as it is (above 0; 0: no use)
	Real unitScore( const ThingTemplate *t, const Mix &mix, const std::vector<std::pair<const ThingTemplate *, Int>> &army ) const;
	/// makes it at that factory (or yard); FALSE: it cannot now
	Bool produceAt( Object *factory, const ThingTemplate *t, Int account, Bool forTeam = FALSE );
	/// (R8.6) makes one for a team (CreateUnits) at a factory that can: 1 made, 0 none can, -1 short of money (R8.7:
	/// then it is kept for it: m_teamReserve)
	Int makeFor( const ThingTemplate *t );
	/// (R8.6) a factory of its could make it (now or once the money is there)
	Bool canMake( const ThingTemplate *t ) const;
	/// (R8.7) its build states may make it for a team (a NEEDED_UNIT entry of one that is on)
	Bool needed( const ThingTemplate *t ) const;
	/// (R8.6) how many it is making (in its factories' queues)
	Int making( const ThingTemplate *t ) const;
	/// the place the factories send what they make (once each: their rally point)
	void setRallyPoints();
	/// a base defense (or the nanocore of one): placed towards the enemy, paid from the defense account
	static Bool isDefense( const ThingTemplate *t );

	// the strategy (RA3AIStrategy.cpp, R8.5)
	void updateStrategy();
	/// the enemies in their order (EnemySorting*), the ones it goes for first at the front
	void sortEnemies();
	/// a target heuristic's targets now, the best first (at most 'want'; none of 'used')
	void findTargets( const RA3AI::TargetDef &def, std::vector<Object *> &out, size_t want, const std::vector<ObjectID> &used,
	                  Bool expansion = FALSE );
	/// (Phase 2) resolves location-only TargetKinds (T_WAYPOINT, T_POINT, T_BEACON at location); TRUE when outPos is valid
	Bool findTargetSpot( const RA3AI::TargetDef &def, Coord3D &outPos, Object *&outObj, const std::vector<ObjectID> &used );
	/// (Phase 2) 0x008A9A00 Co-Op strategic directive monitor (30s enemy-clear / capture / target death auto-completion)
	void updateCoopMonitor();								///< (8A9A00) whether the order his human ally gave him is done
	void updateCoopMonitorOld();
	/// a unit a team of that template may have (for that target)
	Bool teamTakes( const RA3AI::TeamDef &team, const Object *unit, const Object *target ) const;
	/// an operation's end: its units are free again (home: sent back to the base first)
	void endOperation( size_t i, Bool home );
	/// the tactic's orders to a member
	void orderMember( Object *unit, size_t op, Bool started );
	/// (rules 4, e16_ai) may this order go to the unit now (and recorded when it may): orderMember's gate
	Bool mayOrder( const Object *unit, Int cmd, const Object *obj, const Coord3D *pos );
	void oldHuntOrder( Object *unit, class AIUpdateInterface *ai );	///< RA3AIStrategyOld.inl
	/// (rules 4, e21_amove) the unit already enters target (AI_ENTER, that goal): the micro's enter does not go again
	Bool alreadyEntering( const Object *unit, const Object *target ) const;
	/// (R8.6) a team's CreateUnits entry the unit is one of (-1: none)
	static Int createdAs( const RA3AI::TeamDef &team, const Object *unit );
	/// (R8.6) an attack by transport: the passengers get in, the transports take them there and let them out
	void updateLift( size_t i );
	/// (R8.6) a unit that carries others (not a building: a garrison is R8.7's)
	static Bool isTransport( const Object *o );
	/// (R8.7) a team of an operation has it
	Bool inOperation( ObjectID id ) const;
	/// (R8.7) an expansion: its expander told where to unpack by the ore mine, once near it
	void updateExpansion( size_t i );
	/// (R8.7) an expansion that is over: done (a base, a refinery of its by the mine), or its expander gone, or the mine
	/// someone else's
	Bool expansionOver( size_t i );
	/// (R8.6) a retreat by transport (begin: whether it is one; then: TRUE while they get in)
	Bool retreatLift( size_t i, const Coord3D &home, Bool begin );
	/// an enemy player's base (its first construction yard; else its first structure); FALSE: none
	Bool baseOf( const Player *p, Coord3D &pos ) const;

	// the micromanagers (RA3AIMicro.cpp, R8.6)
	void updateMicro();
	void updateMicroOld();
	/// its abilities: used when the AI's hints say so
	void useAbilities( Object *unit, size_t op, Real advantage, const std::vector<const Seen *> &foes );
	/// the worth of its units and of the enemies that can attack round a place
	void strengthAt( const Coord3D &at, Real radius, Real &mine, Real &theirs ) const;
	/// crush, garrisons, the stuck (walls): a team's units, with the enemies near the team
	void handleUnits( size_t op, const RA3AI::MicroDef &micro, const std::vector<Object *> &members,
	                  const std::vector<const Seen *> &foes );
	/// out of where the enemies' shots come down (DodgeThreats); (R8.8) and their powers
	void updateDodge();
	/// (rules 4, c50) the harvester manager (IsHarvesterManager): its idle miners back to work
	void updateHarvesters();
	/// (c50) CSE_RA3_AI_HARVESTER_OLD unset and rules 4
	static Bool harvesterNew();

	// the protocols, the player's powers, the red alert (RA3AIPowers.cpp, R8.8)
	void updatePowers();
	void buyProtocols();
	void usePlayerPowers();
	void usePlayerPowersOld();
	// (CSE_RA3_AI_PLAYER_POWERS_OLD)
	static Bool playerPowersAsOriginal();
	Object *whereToStrike( const RA3AI::AbilityDef &a, const Object *source ) const;
	Object *whereToHinder( const RA3AI::AbilityDef &a ) const;
	Object *whereToHelp( const RA3AI::AbilityDef &a ) const;
	Object *whereToPull( const RA3AI::AbilityDef &a, const Object *source ) const;
	Bool whatToUncover( Coord3D places[2] ) const;
	Bool whatToSwap( const RA3AI::AbilityDef &a, Object *&first, Object *&second ) const;
	void steerBeams();
	void steerBeamsOld();
	/// where a player's power goes (at a place; at an object: target), worth how much; FALSE: nowhere worth it (not
	/// within 'reach' of the places in 'taken')
	Bool aimPower( const RA3AI::AbilityDef &a, const Object *source, const std::vector<Coord3D> &taken, Coord3D &at,
	               Object *&target, Real &value );
	/// CustomSageEngine (rules 4, E132 12-01, STP-19 / STP-21, R44B-4 / R44B-11; CSE_RA3_AI_PLAYERPOWER_SPOT_OLD) the original's choice of
	/// where a player's power goes (898930 / 898220 / 8986C0 / 8B9630, E1; RA3AIPowers.cpp); FALSE: nowhere
	/// (rules 4, E149 12-05; 899060 / 8A5670, E1) second: PLAYER_AOE_SHROUD_CLEAR's second place (the sweep's two)
	Bool aimPowerR4( const RA3AI::AbilityDef &a, const Object *source, Coord3D &at, Object *&target, Real &value,
					 Coord3D *second = nullptr );
	/// (E132, R43A-18; CSE_RA3_AI_UNPACK_SPOT_OLD) 8893F0: where (pos: our planner's place in) and turned how a unit unpacks into
	/// the building (RA3AIBase.cpp); FALSE (nothing changed): the switch set or not rules 4
	Bool unpackSpot( Object *user, const RA3SpecialPowerTemplate *power, const ThingTemplate *building, Coord3D &pos, Real &angle );
	void updateRedAlert();
	void updateRedAlertOld();
	void packYardInDanger();
	void callOffUnderAttack();
	Bool mainBaseUnderAttack() const;
	/// an enemy's power comes down there (RA3AI::noticePower): its units get out of the way
	void noticeStrike( const Coord3D &at, Real radius );

	// the emergencies (RA3AIEmergency.cpp, R8.8: AIEmergencyManager)
	void updateEmergencies();
	/// what it builds while it has no income (Red Alert 3's SKIRMISH_AI_CAN_BUILD_DURING_EMERGENCY_NO_INCOME: power
	/// plants, refineries and their nanocores, miners, the MCV)
	Bool buildsWithoutIncome( const ThingTemplate *t ) const;
	/// an MCV of its (one that unpacks into a construction yard) told where to unpack, away from the enemy
	void deployMCV( Object *mcv );
	/// its things that are construction yards (its MCV's building)
	Bool isYard( const Object *o ) const;
	enum { EM_NO_YARD = 1, EM_NO_INCOME = 2, EM_YARD_IN_DANGER = 4, EM_UNDER_ATTACK = 8 };

	// the choices (saved)
	Int m_level;						///< RA3AI::Difficulty; -1 passive
	AsciiString m_personalityName;		///< the AIPersonalityDefinition chosen ("": not yet)
	Bool m_started;
	UnsignedInt m_startFrame;
	Int m_opening;						///< in the personality's openings (-1: none)
	Int m_openingStep;					///< its next order
	Bool m_openingDone;
	UnsignedInt m_lastExpansionFrame;

	// the bank (saved)
	Real m_account[RA3AI::ACCOUNT_COUNT];

	// the base (saved)
	UnsignedInt m_openingWait;			///< when its next order became due (0: not yet)
	UnsignedInt m_nextBuild;			///< when the build manager looks next
	UnsignedInt m_lastStructure;		///< when it last began a building
	struct EggOrder
	{
		ObjectID egg;
		Coord3D at;
		UnsignedInt frame;
	};
	std::vector<EggOrder> m_eggs;		///< nanocores (and the like) told where to unpack
	struct Waiting
	{
		const ThingTemplate *what;		///< a building at a yard, built, that it could not put down ...
		UnsignedInt since;				///< ... since then
	};
	std::vector<Waiting> m_waiting;		///< (not saved: begins again)
	// the units (saved)
	Real m_reserve;						///< the money the build manager is saving for a building (0: none): the unit builder leaves it
	Real m_teamReserve;					///< (R8.7) the production money kept for what its teams lack (CreateUnits): the unit builder leaves it
	UnsignedInt m_nextUnits;			///< when the unit builder looks next
	/// what the unit builder has chosen to make next, and saves for: a unit, a defense
	struct Plan
	{
		const ThingTemplate *what = nullptr;
		ObjectID factory = INVALID_ID;
		UnsignedInt since = 0;
		const char *state = "";			///< (the report: the state that chose it, how; not saved)
		Int heuristic = 0;
	};
	Plan m_plans[2];

	// the strategy (saved)
	/// CustomSageEngine (rules 4, E89 11-29, R42A-2 / R42A-6; CSE_RA3_AI_MICRO_STATE_OLD) a team's micromanager, as the original's
	/// AIMicroManager object (8D98D0 / 8C6780 / 8CDA90 / 8A4A20; claude_docs/r42_result_A.md 2.2-2.5): RA3AIMicro.cpp
	/// updateTeamMicro. Not saved (STAND-IN: after a load it begins again), not in the CRC
	struct TeamMicro
	{
		Real acc = 0.0f;					///< the seconds since it thought (it thinks at UpdateTime)
		Int state = 8;						///< (+0x198) its state (8A4A20: 0 ALPHA_STRIKE ... 6 OPEN_TARGET, 8 IDLE, 9 DEMOLISH_WALL)
		Int prevState = 8;					///< (+0x19C) the one before
		ObjectID target = INVALID_ID;		///< (+0x238) what it attacks (the operation's target in a circle, else a passive one)
		Bool wallsSeen = FALSE;				///< (+0x268) a wall in a member's circle (this time)
		Bool wallObstacle = FALSE;			///< (+0x269) the walls block most of its free members (kept while no wall is seen)
		ObjectID wallTest = INVALID_ID;		///< (+0x26C) what the walls were tested against (kept likewise)
		Bool tacticalInRange = FALSE;		///< (+0x245) the operation's target in a member's circle
		Bool hostiles = FALSE;				///< (+0x244) a hostile target in a member's circle (or one that hit a member lately)
		Real bonus = 1.0f;					///< (+0x274) the vision's temporary bonus ...
		UnsignedInt bonusFrame = 0;			///< (+0x278) ... set then
		std::vector<ObjectID> idle;			///< (+0x1BC) its free members (made after the targets: the walls' test reads the last)
		struct Assigned
		{
			ObjectID target;
			UnsignedInt until;
			Bool crushing;
		};
		std::map<ObjectID, Assigned> assigned;	///< (+0x98) each member's target, until when; crushing it
		// CustomSageEngine (rules 4, E132 12-01, the computer's powers package; CSE_RA3_AI_POWER_DRAWS_OLD / _AI_AOE_SPOT_OLD) its powers
		std::vector<ObjectID> hostileIds;   ///< (+0x1CC) its hostile targets of the last time (8C6780's order)
		UnsignedInt powerNext = 0;          ///< (+0xF0) the frame its global delay is over
		UnsignedInt useNext[RA3AI::PU_COUNT] = {};    ///< (+0xF4) each use's
		UnsignedInt toggleNext[RA3AI::TH_COUNT] = {};    ///< a TOGGLE's, by its hint
		struct Mark
		{
			ObjectID unit;
			const RA3SpecialPowerTemplate *power;
		};
		std::map<Int, Mark> used;           ///< (record +0x14) the uses marked used, by whom; none at the next look (8891C0)
		struct Block
		{
			Coord3D at;
			Real radius;
			UnsignedInt until;
			ObjectID by = INVALID_ID;		///< (+0xC8) who still uses the power: its time has not begun
			UnsignedInt frames = 0;			///< how long, from when that one is free again
		};
		std::vector<Block> blocks;          ///< (+0xC8 / +0xDC) where its AOE powers went lately (8C6F50)
		// CustomSageEngine (rules 4, E152 12-05, package 8B, the combat states: claude_docs/aicombat_los_1205.md; r43_result_C 2-(a)..(f))
		std::vector<ObjectID> army;         ///< (+0x1EC) the members whose query found an enemy, and those near the middle
		Coord3D hostileCenter = {0.0f, 0.0f, 0.0f};    ///< (+0x1B0) its hostile targets' mean place
		Real maxIdleRange = 0.0f;           ///< (+0x254) its free members' longest current weapon range
		Real maxHostileRange = 0.0f;        ///< (+0x258) its hostile targets' longest current weapon range
		UnsignedInt stateSince = 0;         ///< (+0x288) when it went into its state
		UnsignedInt seenStates = 0;         ///< (scenarios: teamseen) the states it has been in, a bit each
		struct Still
		{
			Coord3D pos;
			UnsignedInt since;
			Real stood = 0.0f;              ///< (seconds, 8B77F0)
		};
		// (RA3AITeamMoves.cpp)
		std::map<ObjectID, Int> errands;    ///< (+0x60) the members sent for something, and what
		UnsignedInt dodgeAt = 0;            ///< (+0x270) when it gets out of the way (0: nothing comes)
		Coord3D fellBackFrom = {0.0f, 0.0f, 0.0f};    ///< (+0x248) where it was when it began to fall back
		// (RA3AIToggles.cpp; made anew each time)
		Coord3D stoodAt = {0.0f, 0.0f, 0.0f};    ///< (+0x27C) where its middle was at stateSince
		Real powerAdvantage = FLT_MAX;      ///< (+0x23C) the hostile ones' time to destroy the army over its to destroy them
		Real costAdvantage = FLT_MAX;       ///< (+0x240) its cost over theirs
		Real searchMultiplier = 1.0f;       ///< its micromanager's
		ObjectID tactical = INVALID_ID;     ///< its operation's target
		std::map<ObjectID, UnsignedInt> toggleWaits;    ///< (the toggle's own +12) till when it waits for another target
		std::map<ObjectID, Still> still;    ///< (+0x224: 8B77F0, 8ACB40) where each member was, since when
	};
	struct Ride
	{
		ObjectID carrier;
		Int room;							///< TransportSlotCounts left
		std::vector<ObjectID> riders;
	};
	struct Team
	{
		Int def;							///< the tactic's team template
		std::vector<ObjectID> members;
		TeamMicro micro;					///< (rules 4, E89) its micromanager (not saved)
		Bool asked = FALSE;					///< (8DA720, +37) what it lacks of its CreateUnits is on the list of what is needed (RA3AIBuild)
		// (SAVE, version 14; RA3AITactics.cpp)
		Bool active = FALSE;				///< (+21) it has what it needs
		Bool waiting = FALSE;				///< (+37) units are made for it
		Bool fights = TRUE;					///< (+1184) its micromanager is at work
		std::vector<ObjectID> lookedAt;		///< (+1036) the units it looked at for its CreateUnits
		// (SAVE, version 15; RA3AITransport.cpp)
		std::vector<Ride> rides;			///< (+1192) its transports, and who came because one takes him there
		std::vector<std::pair<ObjectID, ObjectID> > boarding;	///< (AITeamInstance +4) who is on his way into which
		Bool onFoot = FALSE;				///< (+1224) its transports have loaded: nobody comes for them any more
	};
	struct Operation
	{
		Int state;							///< in the personality's strategic states
		Int tactic;							///< in the state's tactics
		ObjectID target;					///< (INVALID_ID: targetless, or a place)
		Coord3D at;							///< where it goes (the target's place when it was chosen)
		Bool started;						///< its teams got together: the tactic is carried out
		Bool retreating;					///< (R8.6) going home: too weak where it is
		Int lift;							///< (R8.6) by transport: 0 not yet looked at, 1 getting in, 2 on the way, 3 there
											///< (or on foot), 4 back in (retreating), 5 home by transport
		UnsignedInt liftSince;				///< (R8.6) when that began
		std::vector<ObjectID> lifted;		///< (R8.6) the transports and the passengers
		UnsignedInt since;					///< when it began
		UnsignedInt next;					///< when its orders are looked at next
		Int targetKind = -1;				///< (Phase 2) TargetKind that spawned it (-1: default/targetless; T_BEACON, T_WAYPOINT, ...)
		Int beaconKind = -1;				///< (Phase 2) AIBeaconType for T_BEACON (-1: any)
		std::vector<Team> teams;
		// (SAVE, version 14; RA3AITactics.cpp)
		UnsignedInt id = 0;					///< its number, from 1 up
		Int slot = -1;						///< its target slot (-1: none)
		Bool complete = FALSE;				///< all its teams are active
		UnsignedInt completeSince = 0;		///< when that was seen (0: not yet)
		Bool unitsComing = FALSE;			///< units are made for one of its teams
		UnsignedInt checkAt = 0;			///< when it is looked at whether it still makes sense
		Bool gathering = FALSE;				///< (+172) sent to where it gets together
		Bool rampages = FALSE;				///< (+74) its target is gone, it goes on against what is near
		Bool faced = FALSE;					///< a patrol: it stands before an enemy
		UnsignedInt idleSince = 0;			///< a patrol: since when it has stood still (0: it goes)
		Int step = 0;						///< the engineer's, the garrison's: how far it is
		Int countdown = 0;					///< the garrison's: looks left once inside; the reactive defense's till it looks again
		ObjectID engineer = INVALID_ID;		///< (SAVE, version 15, as the next) the one who captures
		UnsignedInt base = 0;				///< the reactive defense's: the number of the base it guards
		Coord3D aim = {0.0f, 0.0f, 0.0f};	///< where its teams were sent last
		std::vector<Coord3D> route;			///< the way round, FlankAttack and DefenseAvoidanceAttack
		Int routeStep = 0;					///< its next point
	};
	std::vector<Operation> m_ops;
	/// a place or an object it may go for (AITarget; 1.12's numbers of its fields)
	struct TargetSlot
	{
		Int state = -1;						///< the strategic state it is for
		Int heuristic = 0;					///< that filled it, in the state's
		ObjectID object = INVALID_ID;
		Coord3D at = {0.0f, 0.0f, 0.0f};
		Coord3D firstAt = {0.0f, 0.0f, 0.0f};	///< where it was when it was chosen
		Real radius = 400.0f;				///< the enemies this near are its threats
		Int whose = 0;
		Bool valid = FALSE;
		Bool expired = FALSE;				///< (+118)
		Bool byStatuses = FALSE;			///< the heuristic's statuses must stay true
		UnsignedInt filledAt = 0;			///< (+704)
		UnsignedInt triedAt = 0;			///< (+708)
		UnsignedInt tactic = 0;				///< the number of the one that holds it (0: none)
		std::vector<ObjectID> threats;		///< who can attack near it, as of
		UnsignedInt threatsAt = 0;
	};
	std::vector<TargetSlot> m_slots;			///< (SAVE, version 14, as the next four)
	enum { TACTIC_PARTS = 3 };
	UnsignedInt m_partsAt[TACTIC_PARTS] = {};	///< when the targets, the tactics, the teams are looked at next
	UnsignedInt m_nextOfKind[2] = {0, 0};		///< (8D3B80, 8D3CA0) from when on it may begin a ReactiveDefense, a Hunt again; not saved, a frame
	UnsignedInt m_tacticNumber = 0;				///< the last one's
	std::pair<UnsignedInt, Int> m_lastTeam = {0, -1};	///< the team last served: its tactic's number, its template
	std::vector<UnsignedInt> m_stateOutUntil;	///< by strategic state: not before then
	/// CSE_RA3_AI_TACTICS_OLD=1, and the other games: RA3AIStrategy.cpp's operations
	static Bool tacticsAsOriginal();
	void updateTactics();
	void refreshTargets();
	void updateTacticManager();
	void updateTeamMaker();
	void xferTactics( Xfer *xfer, XferVersion version );
	const RA3AI::StateDef &stateOf( const Operation &op ) const;
	const RA3AI::TacticDef &tacticOf( const Operation &op ) const;
	TargetSlot *slotOfTactic( const Operation &op );
	Operation *tacticNumber( UnsignedInt id );
	std::vector<Object *> livingOf( const Team &team ) const;
	std::vector<std::vector<Int> > enemyGroups() const;
	void aimSlot( TargetSlot &slot, const Object *object, const Coord3D &at, Int whose, Real radius );
	Bool slotLost( const TargetSlot &slot ) const;
	Coord3D slotPlace( const TargetSlot &slot ) const;
	Bool slotHolds( const TargetSlot &slot ) const;
	Bool slotIsBeacon( const TargetSlot &slot ) const;
	void loseBeaconSlots();
	Bool slotStale( const TargetSlot &slot );
	Bool isTargeted( const Object *object ) const;
	void fillSlot( TargetSlot &slot, const RA3AI::TargetDef &def, Bool expansion );
	static const Object *mainBuildingOf( Int player );		///< (844B20) his construction yard, else the dearest of his buildings
	Bool slotAt( const Coord3D &place ) const;
	const Player *humanAlly() const;
	Object *whoNeedsHelp() const;
	void chooseWhomToHelp();
	ObjectID m_helped = INVALID_ID;		///< (+2248)
	Int m_helpLeft = 0;					///< (+2252) frames till the next choice
	Object *bridgeToMend() const;
	Real threatAt( const Coord3D &at, Int sort ) const;
	/// (89CC40) whom a threat of that sort is held against: its first aircraft; one of its ships and one that is submerged
	void threatened( Int sort, Object *&first, Object *&second ) const;
	Object *nearestEnemy( const Coord3D &at, Real within, const Object *viewer, Bool noWalls = FALSE, const Object *but = nullptr ) const;
	Int drawState();
	void giveSlot( TargetSlot &slot, Int stateIndex, const Operation *by = nullptr );
	/// (state +32) its targets are places for what its team unpacks: no slot is given to it, its tactic takes one when the team is there
	Bool needsTeam( const RA3AI::StateDef &state ) const;
	Bool takeSlot( size_t i );					///< (8BE330) the first stale one no tactic holds; FALSE: none, or there is no place
	Object *unpackerOf( const Operation &op ) const;
	Bool expandersIdle( const Operation &op ) const;		///< (8AE090) its first two teams' micromanagers are at nothing
	void escortUnpacker( const Operation &op, const Object *unit, Bool all ) const;
	std::vector<Int> m_drawnInVain;				///< (not saved) by strategic state: how often one that needsTeam was drawn for a slot
	Bool stateOut( Int state ) const;
	void startTactic( Int state, Int tactic, Int slot );
	void endTactic( size_t i );
	Bool mayStart( const RA3AI::TacticDef &tactic, Bool hasSlot );
	Bool copiesFull( Int state, Bool inactiveToo ) const;
	void pickTactic();
	void startTargetless();
	Bool tacticGoesOn( size_t i );
	void runTactic( size_t i );
	void beginTactic( size_t i );
	void stepTactic( size_t i );
	void stepEngineer( size_t i );
	void stepReactive( size_t i );
	void stepExpansion( size_t i );
	void keepDistance( TeamMicro &ms );
	// (RA3AITeamMicro.cpp)
	struct MicroLook;
	static Bool teamMicroAsOriginal();
	void thinkTeam( size_t i, Team &team );
	void lookRound( MicroLook &look );
	void testWalls( MicroLook &look );
	void findFree( MicroLook &look );
	static void timeStanding( MicroLook &look, Real passed );
	Int chooseState( const MicroLook &look ) const;
	Bool dealsWith( const TeamMicro &ms, const Object *o ) const;
	Bool canDealWith( const std::vector<Object *> &members, Object *o ) const;
	Bool passesOver( const MicroLook &look, const Object *o ) const;
	Bool worthShooting( const MicroLook &look, const Object *o ) const;
	static Bool hasNothingToDo( const TeamMicro &ms, const RA3AI::MicroDef &micro, const Object *unit );
	/// (6D9AE0) its root is in state 0
	static Bool standsIdle( const Object *unit );
	static Bool asksRootState();
	Bool sendAt( Team &team, const RA3AI::MicroDef &micro, Object *unit, Object *target, Bool mayCrush, Bool &crushes );
	void allAt( MicroLook &look, Object *target, Bool mayCrush );
	void fight( MicroLook &look );
	void cleanUp( MicroLook &look );
	void besiege( MicroLook &look );
	void gather( MicroLook &look );
	void breakWall( MicroLook &look );
	void fetchCrate( MicroLook &look );
	// (RA3AIToggles.cpp)
	enum { POWER_SENT_AT = 0, POWER_USED = 1, POWER_NOTHING = 3 };	///< (8C6440) tryPower's
	static Bool togglesAsOriginal();
	static Object *targetIn( const TeamMicro &ms, const Object *unit );
	static Real damageRate( Object *unit, Object *target );		///< (86E880) a second
	static Real damageRateNow( Object *unit, Object *target );	///< (86E5F0) reckoned, not kept
	static void forgetRates();
	static Real weaponRate( const Object *unit, const RA3Weapon *weapon, const Object *target );	///< (86D970) by that weapon
	void weighTeam( const Operation &op, TeamMicro &ms, const RA3AI::MicroDef &micro, const std::vector<Object *> &members, const std::vector<Object *> &hostiles );
	Bool powerLetsGo( size_t i, Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &members, const std::vector<Object *> &hostiles,
					  const Coord3D &center, Object *unit );
	void tryPowers( size_t i, Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &members, const std::vector<Object *> &hostiles,
					const Coord3D &center );
	Int tryPower( size_t i, Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &members, const std::vector<Object *> &hostiles,
				  const Coord3D &center, Object *unit );
	Bool toggleMay( const Team &team, const Object *unit, const RA3AI::ToggleStateDef &state, const std::vector<Object *> &hostiles, const Object *target ) const;
	Bool otherWeaponBetter( const Team &team, const Object *unit, const RA3AI::ToggleStateDef &now, const RA3AI::ToggleStateDef &other,
							const std::vector<Object *> &hostiles ) const;
	Bool defendsItself( const TeamMicro &ms, const Object *unit, const RA3AI::ToggleStateDef &state, const std::vector<Object *> &hostiles ) const;
	Bool heldAlready( const Team &team, const Object *unit, const Object *target, Int hint, Bool first, const std::vector<Object *> &members ) const;
	Object *worthHolding( const Team &team, const Object *unit, const WeaponTemplate *weapon, Bool first, const std::vector<Object *> &members ) const;
	Object *worthLocking( const Team &team, const Object *unit, const RA3AI::ToggleStateDef &plain, const RA3AI::ToggleStateDef &holds, Bool first,
						  const std::vector<Object *> &members, const std::vector<Object *> &hostiles ) const;
	Bool shortRangeServes( const TeamMicro &ms, const Object *unit, const RA3AI::ToggleStateDef &state, const std::vector<Object *> &hostiles, Object *&goFor ) const;
	Bool strikesEnough( const TeamMicro &ms, const Object *unit, const RA3AI::ToggleStateDef &state, Bool goesOn, const std::vector<Object *> &hostiles ) const;
	static Bool mayTakeWeapon( const Object *unit, const Object *target, const RA3AI::ToggleStateDef &state );
	Bool leeches( const Team &team, const Object *unit, const RA3AI::ToggleStateDef &state, Bool goesOn, const std::vector<Object *> &members ) const;
	Bool hidesSomebody( const TeamMicro &ms, const Object *unit, const RA3AI::ToggleStateDef &state, const std::vector<Object *> &members ) const;
	Int toggleSays( Team &team, Object *unit, const RA3AI::AbilityDef &a, const std::vector<Object *> &members, const std::vector<Object *> &hostiles,
					Object *&goFor );
	void finishTactic( size_t i );
	void checkTactic( size_t i );
	Bool teamsReady( const Operation &op ) const;
	void sendTeam( Operation &op, Team &team, const Coord3D &to );
	void sendTeams( Operation &op, const Coord3D &to );
	void gatherTactic( Operation &op );
	Bool planesReload( const Operation &op ) const;
	void patrol( Operation &op, Team &team, const Coord3D &place, Real distance, Real sight );
	Bool teamHurts( const std::vector<Object *> &units, const Object *target ) const;
	Real safestSide( const Team &team, const Coord3D &to, Real dx, Real dy ) const;
	void layRoute( Operation &op, const TargetSlot &slot );
	Bool rampage( Operation &op );
	Bool homeAgain( Operation &op );
	Bool hasTime( const Operation &op, const Team &team, const Object *unit ) const;
	Bool canReach( const Operation &op, const Object *unit, const Coord3D &to, const Object *target );
	// (RA3AITransport.cpp)
	enum { CHECK_PATH = 0, CHECK_ATTACK_PATH, CHECK_NOTHING };	///< PathfindingCheckType
	/// who is asked to come into a team
	struct Recruits
	{
		Int check = CHECK_NOTHING;
		Bool asksWay = FALSE;
		Bool created = FALSE;				///< for the team's CreateUnits
		const Object *target = nullptr;
		Coord3D to = {0.0f, 0.0f, 0.0f};
		Int most = 0, maxTypes = -1, count = 0;
		Bool onFoot = FALSE;				///< no transports any more
		Bool wallsOpen = FALSE;				///< one of the team breaks walls
		std::vector<const ThingTemplate *> kinds;
		std::vector<Object *> coming;		///< those who do
		std::vector<Object *> waiting;		///< those who need a transport
		std::vector<Object *> siege;		///< (+72) siege weapons that come
		std::vector<Object *> siegeBefore;	///< (8BE700) the team's own, looked for when the first one comes
		Bool again = FALSE;					///< it looks at one who waited
		std::vector<Ride> rides;
	};
	struct WayKey
	{
		ObjectID unit;
		UnsignedInt surfaces;
		Int check;
		ObjectID target;
		Real x, y;
		Bool operator<( const WayKey &o ) const { return std::tie(unit, surfaces, check, target, x, y) < std::tie(o.unit, o.surfaces, o.check, o.target, o.x, o.y); }
	};
	struct Way
	{
		UnsignedInt until;
		Bool there;
	};
	std::map<WayKey, Way> m_ways;			///< (8AFB70's; not saved: asked again)
	std::map<std::pair<ObjectID, ObjectID>, Way> m_boards;	///< (8A89C0's: the carrier, the unit; not saved: asked again)
	Bool keptMayBoard( const Object *unit, const Object *carrier );
	// (AI +1804; SAVE, versions 15 and 16) its miners and refineries (8A3FF0, 8A4790)
	std::map<ObjectID, Bool> m_minersMade;	///< (+1912) the miners without a refinery; TRUE: made for a team, or the refinery is gone
	std::map<ObjectID, ObjectID> m_minerHome;		///< (+1848) the refinery of each other miner
	std::map<ObjectID, ObjectID> m_refineryMiner;	///< (+1816) and back
	std::set<ObjectID> m_freeRefineries;	///< (+1880) those whose first miner is not made yet, or gone
	std::set<ObjectID> m_refineriesSeen;
	void noteMiners();
	void giveRefinery( ObjectID miner, ObjectID refinery );
	static Bool minersAsOriginal();
	void minersWork( Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &hostiles );
	void sendToOre( TeamMicro &ms, const Object *miner );
	Coord3D m_unitsMiddle = {0.0f, 0.0f, 0.0f};		///< (89D590) the middle of its units: from there the targets' distances count
	void findUnitsMiddle();
	static Bool transportsAsOriginal();
	Int pathCheckOf( const Operation &op ) const;
	Bool breaksWalls( const Object *unit ) const;
	Bool teamBreaksWalls( const std::vector<Object *> &units ) const;
	Bool getsThere( const Operation &op, const Object *unit, const Coord3D &to, const Object *target, Bool inReach );
	Bool staysOnWay( Int check, const Object *unit, const Coord3D &to, const Object *target, Bool wallsOpen ) const;
	Bool hasWayTo( Int check, const Object *unit, const Object *carrier, const Coord3D &to, const Object *target, Bool wallsOpen, Bool siegeOpens = TRUE );
	static Bool waitsAsOriginal();
	Int weigh( Recruits &r, Object *unit );
	void consider( Recruits &r, Object *unit );
	Recruits recruitsFor( Operation &op, const Team &team, Int most, Int maxTypes );
	Bool loadUp( Team &team );
	Bool stillBoarding( Team &team );
	Coord3D throwTo( const Object *unit, const RA3AI::AbilityDef &a, const Team &team, const Coord3D *target ) const;
	void unload( Team &team, const Coord3D *target );
	void stopBoarding( Team &team );
	Bool cannotGetUp( const Operation &op, const Object *target ) const;
	std::vector<Int> missingOf( const RA3AI::TeamDef &def, const Team &team, Bool most ) const;
	Bool teamGives( ObjectID unit, const Team &taker, const RA3AI::TeamDef &def ) const;
	Bool mayRecruit( const Object *unit, const Operation &op, const Team &team, const RA3AI::TeamDef &def, const Object *target ) const;
	std::vector<Object *> choiceFor( const Operation &op, const RA3AI::TeamDef &def, Int set );
	void joinTeam( Object *unit, Team &team );
	Bool strongEnough( Operation &op, const Team &team, const RA3AI::TeamDef &def, const std::vector<Object *> &coming );
	Bool takeCreated( Operation &op, Team &team, const RA3AI::TeamDef &def, Bool mustMake );
	void recruit( Operation &op, Team &team );
	/// CSE_RA3_AI_TEAM_MOVES_OLD=1: updateMicro's own retreat, dodging, garrisons and repairs
	static Bool teamMovesAsOriginal();
	static Bool errandOver( const Player *player, TeamMicro &ms, const Object *unit );
	static void sendOff( TeamMicro &ms, ObjectID id, Int errand );
	void dodgeThreats( TeamMicro &ms, const RA3AI::MicroDef &micro );
	void dodgeWithMiners( Team &team, const RA3AI::MicroDef &micro );
	void clearGarrisons( Team &team, const RA3AI::MicroDef &micro, const std::vector<Object *> &hostiles );
	void enterBuildings( Team &team, const RA3AI::MicroDef &micro, const std::set<ObjectID> &buildings );
	void sendInjured( TeamMicro &ms, const RA3AI::MicroDef &micro );
	Bool fallbackBase( const RA3AI::MicroDef &micro, const Coord3D &from, Coord3D &at ) const;
	Bool fallsBack( const TeamMicro &ms, const RA3AI::MicroDef &micro, const std::vector<Object *> &hostiles, const Coord3D &middle, Real strength ) const;
	void fallBack( Team &team, const RA3AI::MicroDef &micro, const Coord3D &middle );
	static Real timeToDestroy( const std::vector<Object *> &units, const std::vector<Object *> &targets );
	/// CustomSageEngine (rules 4, E89 11-29, R42A-2) CSE_RA3_AI_MICRO_STATE_OLD unset and rules 4 (RA3Pathfinder::ra3Rules4Game)
	static Bool microStateNew();
	/// CustomSageEngine (rules 4, E152 12-05, package 8B) the combat states' switches (each: rules 4 and its CSE_RA3_AI_MICRO_*_OLD not 1):
	/// COMBAT, CLEANUP, SIEGE, GATHER, ALPHA_STRIKE's rules, the strength ratio, the query
	static Bool microCombatNew();
	static Bool microCleanupNew();
	static Bool microSiegeNew();
	static Bool microGatherNew();
	static Bool microAlphaNew();
	static Bool microAdvantageNew();
	static Bool microQueryNew();
	/// (E89) a team's micromanager (8D98D0): every frame its time; every UpdateTime its targets, its state, its orders
	void updateTeamMicro( size_t op, Team &t );
	/// (E89) 8C5850: the micromanager's order to a member at that target (flag 1: not to crush it); (E152 12-05, R43C-10) its answer: 0
	/// none (SKIRMISH_AI_DO_NOT_ATTACK, SKIRMISH_AI_DONT_MULTI_TARGET, already at it), 1 the attack branch (sent or not), 2 it goes to
	/// crush it, 3 it gets in, 5 it picks it up
	Int microOrder( Team &t, const RA3AI::MicroDef &micro, Object *m, Object *target, Int flag );
	Int microOrderOld( Team &t, const RA3AI::MicroDef &micro, Object *m, Object *target, Int flag );
	/// (E89) 8963A0: the member's view of x is blocked by an enemy's WALL_PIECE; *blocker: what blocks it, written whenever
	/// something does (the original's out-parameter: the last blocker read when no wall blocks; nullptr when it is gone)
	Bool viewBlockedByWall( Object *m, Object *x, Object **blocker ) const;
	/// (E89) the micromanager's state of the unit's team in that operation (-1: in none of its teams)
	Int teamMicroState( size_t op, ObjectID id ) const;
	/// CustomSageEngine (rules 4, E132 12-01, the computer's powers package: r44_result_B 2-(b), R44B-3; CSE_RA3_AI_POWER_DRAWS_OLD) the team
	/// micromanager's powers (8CE590 / 8C6440: RA3AIMicro.cpp) each time it thinks, before its orders
	void microPowers( size_t op, Team &t, const RA3AI::MicroDef &micro, const std::vector<Object *> &members,
					  const std::vector<Object *> &hostiles, const Coord3D &center );
	/// (E132) where and at what a power goes (the use object's vt+4 point, vt+8 angle, vt+0xC object, and the block 8C6F50 records)
	struct PowerAim
	{
		Object *target = nullptr;
		Coord3D at = {0.0f, 0.0f, 0.0f};
		Bool hasAt = FALSE;
		Real blockRadius = -1.0f;           ///< (>= 0: a block recorded there when it goes)
		UnsignedInt blockFrames = 0;
	};
	/// (E132) a use object's say for the member (vt+0x40: 0 not, 1 it and its team's records of that use marked, 2 it, 3 every
	/// member with that use), and its aim
	Int powerSays( size_t op, Team &t, Object *u, const RA3AI::AbilityDef &a, const std::vector<Object *> &members,
				   const std::vector<Object *> &hostiles, const Coord3D &center, Real advantage, PowerAim &aim );
	// (RA3AIAbilityUses.cpp)
	static Bool abilityUsesAsOriginal();
	Int abilitySays( const Operation &op, const Team &team, Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &members,
		const std::vector<Object *> &hostiles, PowerAim &aim ) const;
	Int saysArea( const Team &team, Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &hostiles, PowerAim &aim ) const;
	Int saysRush( const Team &team, const Object *unit, const RA3AI::AbilityDef &use, PowerAim &aim ) const;
	Int saysInvulnerable( const Team &team, const Object *unit, const RA3AI::AbilityDef &use ) const;
	Int saysDisguise( const Operation &op, const Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &members, PowerAim &aim ) const;
	Int saysDumbFire( const Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &hostiles ) const;
	Int saysDischarge( const Team &team, const Object *unit, const RA3AI::AbilityDef &use, const std::vector<Object *> &members ) const;
	/// (E132, 8970C0) sends the power as its TargetType says (CSE_RA3_AI_AOE_SPOT_OLD=1: as the Options say, atObjectOf /
	/// atPositionOf, as before); FALSE: nothing sent
	Bool sendPower( Object *u, const RA3AI::AbilityDef &a, const PowerAim &aim );
	Bool sendPowerOld( Object *u, const RA3AI::AbilityDef &a, const PowerAim &aim );
	/// (E132) CSE_RA3_AI_POWER_DRAWS_OLD unset and the team micromanagers on (microStateNew)
	static Bool powerDriverNew();
	/// (R8.6) an operation's transports and passengers (by transport) still there
	void liftedOf( const Operation &op, std::vector<Object *> &transports, std::vector<Object *> &passengers ) const;
	/// (R8.6) the passengers get in: TRUE while some still are to (at most BOARD_FRAMES from liftSince)
	Bool boardLifted( Operation &op );
	/// CustomSageEngine (rules 4, E259 12-14, the fourth cycle's no. 9 AI_PAIR_ORDER: R51-01 = R51A-1..-5, E2; R50-40 = R50B-32) AIEnemyManager's
	/// target players' table ([AI+1784]+52): {score, player} by the score up (unsigned; a tie: the later put in first), its mode (+0x20:
	/// AIEnemySortingType 0 NearestFirst_AllowTies, 1 NearestFirst_BreakTies, 2 Flat, 3 StrongestFirst_AllowTies, 4 StrongestFirst_
	/// BreakTies; -1 not made), when it may be made again (+0x1C). Made at its start (8C9F10), kept by 8BD910's rule (ra3EnemyTable); the
	/// sweep's places walk it from its end (aimPowerR4, 8ADC90). CSE_RA3_AI_PAIR_ORDER_OLD=1: never made (the HEAD's)
	struct RA3EnemyRank
	{
		UnsignedInt score;
		Int player;
	};
	std::vector<RA3EnemyRank> m_ra3EnemyTable;
	std::vector<UnsignedInt> m_scriptHunts;	///< the teams of huntWith
	Int m_ra3EnemyMode = -1;
	UnsignedInt m_ra3EnemyRemake = 0;
	/// (E259, AI_PAIR_ORDER) first: the mode taken, the table made now (8C9F10, at its start); else 8BD910 (each update): the players no
	/// longer valid taken out, made again when (its mode not 0 / 1 / 2, or the table empty) and its time has come
	void ra3EnemyTable( Bool first );
	/// (E259) 8BD690: the table made (the logic's random numbers drawn for the ties of modes 1 / 4)
	void ra3MakeEnemyTable();
	/// (E259) 88FE40: a target player's score by the mode
	UnsignedInt ra3EnemyScore( Player *p, Int mode ) const;
	/// (E259) 8BD690's / 8BD910's test: an enemy player still in play (not itself, not the neutral one, not "PlyrCreeps")
	Bool ra3EnemyValid( const Player *p ) const;
	void ra3ScriptEnemy( Int playerIndex, Int score );	///< (8BDB50) a script's score for one player of the table
	void ra3SyncScriptedPriorities();	///< the scripted scores and the target players, as the table has them
	std::vector<Int> m_enemies;			///< the enemy players (indexes), the first the ones it goes for first
	Int m_primaryEnemies;				///< how many of them are first
	UnsignedInt m_nextStrategy;			///< when the strategy is looked at next
	UnsignedInt m_nextEnemySort;
	UnsignedInt m_nextMicro;			///< (R8.6) when the micromanagers look next
	std::map<ObjectID, UnsignedInt> m_powerUsed;	///< (R8.6) a unit's last ability (not saved: begins again)
	struct Track
	{
		Coord3D pos;
		UnsignedInt frame;		///< since when it is there (a unit), when it was seen first (a shot)
	};
	std::map<ObjectID, Track> m_still;			///< (R8.6) its teams' units: where each was last, since when (not saved)
	struct Shot
	{
		Coord3D pos;			///< where it was last seen ...
		UnsignedInt last;		///< ... then
		UnsignedInt first;		///< when it was seen first
	};
	std::map<ObjectID, Shot> m_shotSeen;		///< (R8.6) the enemies' shots it has seen (not saved)
	std::map<ObjectID, UnsignedInt> m_dodging;	///< (R8.6) its units getting out of the way, until when (not saved)
	/// (rules 4, c50) the harvester manager's miners: since when each is idle; those it saw getting out of the way (not saved)
	std::map<ObjectID, UnsignedInt> m_minerIdleSince;
	std::map<ObjectID, UnsignedInt> m_minerDodged;
	UnsignedInt m_nextHarvest = 0;				///< (c50) when it looks at them next (not saved)
	/// (rules 4, e16_ai) the last order orderMember gave a unit (not saved)
	struct LastOrder { Int cmd; ObjectID obj; Coord3D pos; UnsignedInt frame; Coord3D unitPos; UnsignedInt quietUntil; };
	std::map<ObjectID, LastOrder> m_lastOrder;
	/// (rules 4, e19_exp) each unpacking unit's last failure seen (RA3SpecialAbilityUpdate::lastFailedAt), and the places an
	/// unpack failed at, kept off until when (not saved)
	std::map<ObjectID, UnsignedInt> m_expandFailSeen;
	struct ExpandFailed { Coord3D pos; UnsignedInt until; };
	std::vector<ExpandFailed> m_expandFailed;
	/// (rules 4, e19_exp) CSE_RA3_AI_EXPAND_PLACE_OLD unset and rules 4
	static Bool expandPlaceNew();
	/// (e19_exp) a place an unpack failed at in the last 60 s is that near
	Bool expandFailedNear( const Coord3D &c ) const;
	UnsignedInt m_nextDodge;					///< (R8.6) (not saved)
	// (R8.8) the powers, the emergencies (saved)
	UnsignedInt m_nextPowers;			///< when the player's powers are looked at next
	UnsignedInt m_nextProtocols;		///< ... the protocols
	UnsignedInt m_nextEmergencies;		///< ... the emergencies
	UnsignedInt m_nextRedAlert;			///< ... the red alert
	UnsignedInt m_redAlertFrame;		///< when it called its red alert (0: it has not)
	Int m_emergency;					///< the emergencies it is in (EM_*)
	UnsignedInt m_packedFrame;			///< since when its construction yards are attacked (0: not; CSE_RA3_AI_EMERGENCY_OLD=1: when it last packed one up)
	UnsignedInt m_nextDefend;			///< when its idle units are sent to its buildings under attack next
	std::map<ObjectID, UnsignedInt> m_mcvSeen;	///< its MCVs, since when (one no operation takes is the emergency manager's)
	struct Strike
	{
		Coord3D at;
		Real radius;
		UnsignedInt until;
	};
	std::vector<Strike> m_strikes;		///< (R8.8) where the enemies' powers come down (not saved: begins again)
	/// CustomSageEngine (rules 4, E132 12-01, R44B-8; CSE_RA3_AI_MAXUPDATABLES_OLD) its magnetic satellites' effects (the original's
	/// AISpecialPowerUpdatableAttackObject list, AI player +2152): the power, its target (STAND-IN: one while its target lives; not
	/// saved)
	/// (rules 4, E149 12-05, spec E: 882FF0 +0x20 / +0x2C / +0x24, E1) a record: the power, its target, the frame it was made, its
	/// UpdateObject, the beam it holds (INVALID_ID: none yet)
	struct Updatable
	{
		const RA3SpecialPowerTemplate *power;
		ObjectID target;
		UnsignedInt made;
		const ThingTemplate *updateObject;
		ObjectID controlled;
		Bool stays = FALSE;		///< (87FDD0) its time ran out to the very frame: it waits for ever
	};
	void xferUpdatables( Xfer *xfer );
	std::vector<Updatable> m_updatables;
	std::vector<std::pair<const RA3PlayerTech *, Real>> m_protocols;	///< (R8.8) its PowerChoices: the PlayerTechs, their weights (found again)
	Bool m_protocolsFound;
	AsciiString m_why;					///< (the report) why startBuild could not
	mutable Int m_placeCodes[8];		///< (the report) why placeAllowed said no (LegalBuildCode), while finding a place

	// the states (saved)
	Int m_budget;						///< in the personality's budget states (-1: none)
	std::vector<Bool> m_buildOn;		///< by the personality's build states
	std::vector<Bool> m_strategicOn;	///< by its strategic states
	std::vector<Real> m_strategicScore;	///< their last scores (not saved: scored again within a second)
	UnsignedInt m_nextStates;			///< when they are scored next

	// (not saved: found again)
	const RA3AI::Personality *m_personality;
	const RA3AI::Army *m_army;			///< its side's (ArmyDefinition)
	std::vector<Seen> m_seen;
	std::vector<Coord3D> m_structures;	///< its structures' positions
	std::vector<const Object *> m_nodes;		///< the ore mines
	// (R8.6: parts of m_seen, made with it)
	std::vector<const Seen *> m_foes;			///< the enemies (not projectiles)
	std::vector<const Seen *> m_threats;		///< ... those that can attack
	std::vector<const Seen *> m_friends;		///< its and its allies' units that can attack
	std::vector<Object *> m_mine;				///< its units (not buildings, not projectiles; with an AI)
	std::vector<Object *> m_shots;				///< (R8.6) the enemies' projectiles
	std::vector<Object *> m_garrisons;			///< (R8.6) the buildings its infantry may get into (no one's, its, its allies')
	std::vector<const Object *> m_refineries;	///< everyone's refineries
	UnsignedInt m_seenFrame;
	mutable std::vector<Object *> m_bases;		///< (R8.7) bases(), of ...
	mutable UnsignedInt m_basesFrame;			///< ... this frame
	struct PathCheck
	{
		const ThingTemplate *tester;
		Bool water;
		Bool exists;
		UnsignedInt frame;
	};
	std::vector<PathCheck> m_paths;
	UnsignedInt m_nextReport;

	// --- CustomSageEngine (rules 4, Phase 2: Campaign & Scripted SkirmishAI state) ---
	Bool m_campaignMode = FALSE;			///< TRUE in GAME_SINGLE_PLAYER (or scenario test mode)
	Bool m_paused = FALSE;					///< (+2228) PLAYER_TOGGLE_SKIRMISH_AI
	Bool m_buildStarted = TRUE;				///< (+2236) FALSE initially in campaign until SKIRMISH_AI_START / UNIT_AI_TRANSFER_ALL
	Bool m_useRepairs = TRUE;				///< (+1672) FALSE initially in campaign until SKIRMISH_AI_USE_REPAIRS
	Bool m_mgrEnabled[MGR_COUNT] = {TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE};
	std::set<ObjectID> m_recruitableUnits;	///< explicit recruitable unit IDs when m_campaignMode is TRUE
	Bool m_ra3ScriptedEnemyOverride = FALSE;
	std::map<Int, Int> m_scriptedEnemyPriorities;	///< playerIndex -> priority (>0 active; highest = primary)
	enum { BUILD_ALL_ENEMIES = 0x80000000u };		///< in the mask, no player's bit: who becomes an enemy joins it (+38)
	UnsignedInt m_buildEnemyMask = 0xFFFFFFFFu;		///< bit playerIndex: CONSIDER_ENEMY_WHEN_BUILDING
	std::vector<ObjectID> m_scriptedBaseOf;			///< of each: the oldest building of the base it was before; INVALID_ID: a new one
	std::vector<Coord3D> m_scriptedBases;			///< SKIRMISH_AI_MAKE_BASE anchor positions
	Bool m_useRebuildSystem = FALSE;				///< SKIRMISH_AI_USE_REBUILD_SYSTEM
	struct RebuildSlot
	{
		const ThingTemplate *tmpl = nullptr;
		Coord3D pos = {0.0f, 0.0f, 0.0f};
		Real angle = 0.0f;
		ObjectID liveId = INVALID_ID;
		UnsignedInt lostFrame = 0;
	};
	std::vector<RebuildSlot> m_rebuildSlots;
	Bool m_coopAllowed = FALSE;						///< PLAYER_ALLOWED_TOBE_COOPAI (or CoopPersonality on Player_2)
	Int m_strategicDirective = DIR_NORMAL;			///< AIStrategicDirective (0 Normal .. 4 Help)
	Bool m_hasBeacon = FALSE;
	Int m_beaconType = BEACON_INVALID;				///< AIBeaconType (0 Assault, 1 HoldPosition, 2 HoldObject)
	Coord3D m_beaconPos = {0.0f, 0.0f, 0.0f};
	ObjectID m_beaconTarget = INVALID_ID;
	UnsignedInt m_nextCoopMonitor = 0;
	Int m_monitor = 13;								///< (+2296) AIMonitorFeedback; not saved, looked at again at once
	UnsignedInt m_nextMonitor = 0;					///< (+2300)
	Bool sayFeedback( UnsignedInt key );
	Bool isCommanderElsewhere() const;
	std::map<UnsignedInt, UnsignedInt> m_feedbackAgain;	///< a FeedbackKey is not said again before that frame (its entry's Timeout)
	void updateMonitorStatus();
	UnsignedInt m_coopClearSince = 0;				///< (+2292) frame when area around Assault/HoldPosition beacon became enemy-clear
};
