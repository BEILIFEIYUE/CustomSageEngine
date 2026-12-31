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
// RA3AIBuild.h -- Red Alert 3's skirmish AI: what it builds, as the game's (1.12) AIBuildManager does it.
//
// Every frame (8D7920): its bases (8CCDC0), the opening (8D8A10), how good each unit would be (8C4FB0), then each producer that has
// nothing to make asks the build states what is worth most (8C5490, 8B5A90); one building, or else one unit and one base defense, is
// ordered if its account can bear it over the time it takes (8D5BB0, 892B00). The opening's orders wait in a list by their priority.
// A building that is finished is put down by its base (8D7390). Six accounts share what comes in (87F4E0) and pay for what is made
// (8878E0). An emergency (8CBAF0, 8B1150) asks for one thing by a list the NEEDED_UNIT entries look at.
//
// A producer is a building and one of its queues: a construction yard is two.
//
// CSE_RA3_AI_BUILD_OLD=1, and the other games: none of this (RA3AIBase.cpp, RA3AIUnits.cpp)
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/RA3ConquerMetrics.h"

#include <map>
#include <set>
#include <unordered_map>
#include <vector>

class Object;
class Player;
class RA3AIPlayer;
class RA3SpecialPowerTemplate;
class RA3UpgradeTemplate;
class ThingTemplate;
class Xfer;

class RA3AIBuild
{
public:
	/// (8B5770) the scripts have given it a base
	void takeScriptedBases();
	/// ProductionQueueType
	enum Queue { Q_NONE = -1, Q_MAIN_STRUCTURE, Q_OTHER_STRUCTURE, Q_INFANTRY, Q_VEHICLE, Q_AIRCRAFT, Q_UPGRADE, Q_WATERCRAFT, Q_COUNT };
	/// AIBaseType
	enum BaseFlags
	{
		BASE_MAIN = 1 << 0, BASE_EXPANSION = 1 << 1, BASE_CAPTURED = 1 << 2, BASE_POINT = 1 << 3, BASE_LAND = 1 << 4, BASE_UNDER_ATTACK = 1 << 5,
		BASE_ENEMIES_IN = 1 << 6, BASE_OLDEST = 1 << 7, BASE_NEWEST = 1 << 8, BASE_NO_RADIUS = 1 << 9
	};
	/// AIBaseSelectionCriteria: a base with all of the required flags and none of the excluded; more preferred ones (less those not
	/// preferred) first, then by the order. The default is the program's for one that is not given
	struct Criteria
	{
		UnsignedInt required = 0, excluded = BASE_CAPTURED, preferred = 0, preferredNot = 0;
		Int order = 1;
	};

	explicit RA3AIBuild( RA3AIPlayer &ai );

	static Bool on();

	void start();											///< the accounts are opened, the opening chosen
	void personalityChanged();
	void update( Bool building );							///< once a frame; building: a script has let it (SkirmishAI +2236)
	void budgetChosen();									///< the budget state may be another one

	// what others tell it
	void notePaid( const ThingTemplate *what, Bool upgrade, UnsignedInt amount );	///< (8878E0) for what is being made
	void notePowerPaid( UnsignedInt amount );
	void noteKill( const Object *killer, const Object *victim );	///< (857890)
	void noteLoss( const Object *victim );					///< (84DF90)
	void noteBuilt( const ThingTemplate *what );
	void queueCancelled( const Object *factory, const ThingTemplate *what );	///< (88E7F0, 88E7B0)
	void queueFinished( const Object *factory, const ThingTemplate *what );		///< (88E6E0, 88E7B0)
	void queueLeft( const Object *factory, Int queue );		///< (88DB10)
	void noteCaptured( const Object *building );			///< (8B5700)
	void need( const ThingTemplate *t ) { m_needed.push_back( t ); }	///< (8AC770, 8DA720) a NEEDED_UNIT entry asks for it now

	// what others ask
	Bool enemyNearBase( Real radius, Int value, const RA3AI::ObjectFilter *filter ) const;	///< (8A0AC0)
	Bool isMaking( const Int *kinds, size_t count ) const;	///< (882370) a producer has one of these KindOfs at the head of its queue
	Bool isMaking( const RA3AI::RA3Kinds &kinds ) const;
	Bool openNodeExists( Real fromEnemy ) const;			///< (888310)
	Object *nodeToExpandTo( const RA3AI::TargetDef &def ) const;	///< (89C9A0, 88A360) the open mine nearest to its main base
	const Coord3D *home( Coord3D &at ) const;				///< (893320, 892E50) its oldest main base's place; nullptr: it has no base
	/// (893320, 892E50) the middle of the base those criteria take (none given: the newest that it has not captured); FALSE: none
	Bool baseBy( const Sage::XmlView &criteria, const Coord3D &from, Coord3D &at ) const;
	Bool baseBy( const RA3AI::TargetDef &def, Coord3D &at ) const;		///< by the heuristic's BaseSelection
	UnsignedInt baseNumberBy( const Sage::XmlView &criteria, const Coord3D &from ) const;	///< 0: none
	Bool baseNumbered( UnsignedInt number, Coord3D &at ) const;		///< that base's middle; FALSE: it is gone
	Bool mainBaseAttacked() const;							///< (895D70)
	Bool nearbyNodesFull() const;							///< (895B30)
	Int nodesHeld() const;									///< (8824F0)
	Int nodeCount() const { return (Int)m_nodes.size(); }
	Bool openingRunning() const;							///< (8803D0) there is one, and not all of its orders are out
	Bool noIncome() const { return m_noIncome; }
	Bool noYard() const { return m_noYard; }
	/// (8D0590) where one unpacks that a state places (UnpackBuildingPlacement), and how it is turned; FALSE: nowhere now
	Bool placeToUnpack( Object *unit, const ThingTemplate *building, const RA3AI::TargetDef &def, Coord3D &at, Real &angle );
	void unpackCores();										///< its nanocores and MCVs sent to where they unpack (CSE_RA3_AI_TACTICS_OLD=1)
	Bool placeFor( Object *unit, const RA3AI::TargetDef &def, Coord3D &at );	///< (8D0590) a place found and kept for it
	Bool tellToUnpack( Object *unit );						///< (8AE090) at the place kept for it; FALSE: there is none
	Bool goesOnUnpacking( Object *unit, Bool anew = FALSE );	///< (8C84E0) a step; FALSE: it gives up. anew: told again whatever it does
	void standsNoLonger( ObjectID unit ) { m_standing.erase( unit ); }	///< (8C84E0: +172 none) how long it stands counts from now
	/// (8893F0) where one unpacks that has gone to its place by itself, and how it is turned
	void whereToUnpack( Object *unit, const RA3SpecialPowerTemplate *power, const ThingTemplate *building, Coord3D &at, Real &angle ) const;
	void noteExpander( const Object *unit );
	/// (8C84E0, 8C8790) looked at with every step of its tactic: for more than 30 of them it has had nothing to do and has got no further
	Bool isStuck( const Object *unit );
	void abortOpening();									///< (8A5470) no opening any more; what of it has not begun is dropped

	void setStateScore( size_t state, Real score );			///< (8899F0) each second
	void statesScored();									///< (884510) all of them: made up to 1

	void xfer( Xfer *xfer );
	void crc( Xfer *xfer );

	/// the template has that KindOf (a literal: its number is looked up once)
	static Bool isKind( const ThingTemplate *t, const char *kind );
	static Int queueOf( const ThingTemplate *t );
	static Int queueByName( const char *name );

private:
	friend class RA3AIPlayer;

	/// 5535F0's options for a building of its (787489); PLACE_NOT_BY_HUMANS: not in the area of a person's (4E4120, 83C1A0)
	enum { PLACE_BY_AI = 0xC0421, PLACE_NOT_BY_HUMANS = 0x2000 };

	// the accounts (RA3AIBuildMoney.cpp)
	struct Claim											///< what is being made on an account
	{
		ObjectID producer;
		Int queue;
		Real left;											///< (seconds) till it is done
		Real rate;											///< money a second
		Real time;
	};
	struct Account
	{
		Real share = 0.0f;
		Real spent = 0.0f, given = 0.0f;
		std::vector<Claim> claims;							///< by the time left
	};
	void updateMoney();
	void payIn( Real amount );								///< (87F4E0)
	void takeOut( Int account, UnsignedInt amount );
	void applyBudget( const RA3AI::StateDef &budget );		///< (892C20, 88D9B0)
	Real income() const;									///< (89A9A0) a second, over the last 90
	static Real claimed( const Account &a, Real from, Real &to );	///< (88D920)
	Bool canBear( Int account, Real cost, Real seconds ) const;	///< (892B00)
	void claim( Int account, const Object *producer, Int queue, Real cost, Real seconds );	///< (8A2D10)
	void showAccounts();

	// producers
	struct Producer
	{
		ObjectID id;
		Int queue;
		Int timer = 0;
		Bool busy = FALSE;
		Bool asked = FALSE;
	};
	void findProducers();
	Bool lookAtProducers();									///< (882290) TRUE: one has nothing to do any more
	Producer *nextProducer();								///< (895020)
	static Bool isIdle( const Object *o, Int queue );
	static const ThingTemplate *headOf( const Object *o, Int queue, const RA3UpgradeTemplate **upgrade = nullptr, Real *progress = nullptr );
	static const ThingTemplate *firstOf( const Object *o, Int queue );	///< (its queue's +104) the first of it, on hold or not
	static Bool makes( const Object *o, Int queue );

	// what is worth making (RA3AIBuildChoice.cpp)
	struct Want												///< a thing or an upgrade, and how much it is worth
	{
		const ThingTemplate *what = nullptr;
		const RA3UpgradeTemplate *upgrade = nullptr;
		Real score = 0.0f;
	};
	Want chooseFor( const Producer &p );					///< (8C5490)
	Real scoreOf( const RA3AI::BuildEntry &e, const Producer &p );	///< (8B6DD0)
	Real thingScore( const RA3AI::BuildEntry &e, const Producer &p );	///< (8B5A90)
	Real upgradeScore( const RA3AI::BuildEntry &e, const Producer &p );	///< (8B5D50)
	Real worthOf( const RA3AI::BuildEntry &e );				///< each heuristic's own
	Real factoryWorth( const RA3AI::BuildEntry &e );		///< (8CCE40)
	Real techWorth( const RA3AI::BuildEntry &e );			///< (8B6170, 8B6EB0)
	Real powerWorth( const RA3AI::BuildEntry &e );			///< (8A31A0)
	Real refineryWorth( const RA3AI::BuildEntry &e );		///< (8B66A0)
	Bool powerFor( const ThingTemplate *t ) const;			///< (887E20)
	Bool powerToBegin( const ThingTemplate *t ) const;		///< (8950E0) for one of the list of what waits
	Bool capped( const ThingTemplate *t );			///< (890C50)
	Bool unitsCapped() const;								///< (8866D0)
	Real blended( const ThingTemplate *t, const RA3AI::BuildEntry &e );
	Real expected( const ThingTemplate *t );				///< (8AC6E0)
	mutable std::map<const ThingTemplate *, Real> m_dearest;	///< (+60) dearestRate by the maker. Not saved
	Real actual( const ThingTemplate *t, Real &sample ) const;	///< (88DD90)
	Real bestOfFactories( const RA3AI::BuildEntry &e );		///< (8B5F50)
	Real spendingRate() const;								///< (8CA850)
	Real powerAdvantage() const;							///< (887F70)
	Bool expansionRuns() const;								///< (884EB0)
	Bool isNeeded( const ThingTemplate *t ) const;			///< (882230)
	Bool inProduction( const ThingTemplate *t ) const;		///< (8881C0)
	Bool isOrdered( const ThingTemplate *t ) const;			///< (8906E0)
	Bool order( const Producer &p, const Want &w );			///< (8D5BB0)
	void updateEfficiency();								///< (8C4FB0)
	Real efficiencyOf( const ThingTemplate *t );			///< (8939C0)
	RA3ConquerMetrics::Army unitsOf( const Player *p ) const;	///< its units that live
	std::vector<Player *> enemiesInMind() const;			///< (AIEnemyManager +52) the enemies it builds against
	Real sampled( const ThingTemplate *t, const RA3AI::BuildEntry &e );	///< (8CCE40)
	Bool worthTeching( const RA3AI::BuildEntry &e ) const;	///< (8B6170, 8B6EB0) what tech buildings and their upgrades wait for
	Bool wasHit( UnsignedInt seconds ) const;				///< (8B2A40) one of its faction's buildings, that long ago or less, by one who is there
	Bool lacksHarvester( ObjectID refinery ) const;
	Real started() const;									///< seconds since it began

	// what has been ordered
	enum ItemState { ITEM_NEW, ITEM_BEGUN, ITEM_BUILT, ITEM_PLACED, ITEM_CANCELLED, ITEM_DONE, ITEM_FAILED };
	struct Item												///< (AIBuildable)
	{
		UnsignedInt number = 0;
		const ThingTemplate *what = nullptr;
		const RA3UpgradeTemplate *upgrade = nullptr;
		Real priority = 0.0f;
		ObjectID producer = INVALID_ID;
		Int queue = Q_NONE;
		Int state = ITEM_NEW;
		UnsignedInt since = 0;								///< since when it is built
		Bool fromOpening = FALSE;
		Bool tabled = FALSE;								///< (8B35E0) begun from the waiting list: isOrdered. Not saved
		// where it goes
		std::vector<UnsignedInt> bases;
		Int tries = 0, base = 0;
		Bool placed = FALSE;
		Coord3D at = {0.0f, 0.0f, 0.0f};
		Real angle = 0.0f;
	};
	Item *itemOf( UnsignedInt number );
	void updateItems();										///< (8A3480)
	void runOpeningList();									///< (8D7920's second half)
	Int canBegin( Item &item );								///< (89F6F0, 89DBA0, 89ED20)
	Bool begin( Item &item );								///< (8C0AB0, 8CA440, 89F1E0)
	void cancel( Item &item );								///< (885820)
	Object *yardFor( const ThingTemplate *t, Int queue ) const;	///< (89FAE0)
	Object *producerFor( const ThingTemplate *t ) const;	///< (8A8C00)
	Object *researcherOf( const RA3UpgradeTemplate *u ) const;	///< (844DD0, 8855D0)
	void dropItem( UnsignedInt number );

	// the opening
	void restartOpening();
	void chooseOpening();									///< (8ACF90)
	void updateOpening();									///< (8D8A10)
	void sendOpeningOrder( const RA3AI::OpeningOrder &o );	///< (8D6510)
	Bool openingAttacked() const;

	// emergencies
	void updateEmergencies();								///< (8D17F0)
	void updateNoIncome();									///< (8CBAF0)
	void raiseMoney( Int amount );							///< (8C0FB0)
	void cancelUnneeded();									///< (8946C0)
	void updateRepairs();									///< (894D10)
	void updateDelay();										///< (887F70)

	// its bases (RA3AIBuildPlace.cpp)
	struct Base												///< (AIBase)
	{
		UnsignedInt number = 0;
		ObjectID seat = INVALID_ID;
		Coord3D at = {0.0f, 0.0f, 0.0f};
		Coord3D ahead = {1.0f, 0.0f, 0.0f};					///< towards the middle of the map
		UnsignedInt flags = 0;
		std::vector<ObjectID> buildings;
		UnsignedInt underAttackTill = 0, enemiesNext = 0, attackNext = 0;
	};
	void updateBases();										///< (8CCDC0)
	void keepBases();
	Bool waitsForStart() const;								///< (+2236 is 0) a campaign's, not started by its scripts yet
	void addToBases( std::vector<ObjectID> &added );		///< (8CCB80)
	void joinBases( std::vector<ObjectID> &added );			///< (8B4CA0)
	void takeFromBases( ObjectID id );						///< (8CCC70, 8AC170)
	void scriptedBase( const Coord3D &pos );				///< (8B5770)
	Base &makeBase( UnsignedInt flags, const Coord3D &at );
	void addBuilding( Base &b, const Object *o );			///< (8AC0A0)
	void chooseSeat( Base &b );								///< (8ABED0)
	void makeBaseOf( const Object *o, UnsignedInt flags );	///< (8B45B0)
	Bool yardJoins( const Object *yard );					///< (8B46E0)
	void settle( Base &b );									///< (8A2E80)
	void markOldest();										///< (887A70)
	void watchBase( Base &b );								///< (8C48A0)
	void cleanUpRefineries();								///< (893400)
	void saveFromEngineers();								///< (893730)
	Bool isBaseBuilding( const Object *o ) const;			///< (887BF0)
	static Real buildReach( const Object *o );
	static Bool reaches( const Object *a, const Object *b );	///< (882080)
	Coord3D middleOf( const Base &b ) const;				///< (892E50)
	static void readCriteria( const Sage::XmlView &v, Criteria &out );
	static Bool passes( const Base &b, const Criteria &c );
	Bool isBetter( const Criteria &c, const Coord3D *from, const Base &a, const Base &b ) const;	///< (893060)
	const Base *closestBase( const Criteria &c, const Coord3D &from ) const;	///< (893320)
	std::vector<UnsignedInt> basesBy( const Criteria &c ) const;	///< (8D5A50)

	// where a building goes
	struct Site												///< (88B400)
	{
		const ThingTemplate *what = nullptr;
		const Object *builder = nullptr;
		const Base *base = nullptr;
		UnsignedInt options = 0;
		Coord3D center = {0.0f, 0.0f, 0.0f};
		Real least = 0.0f, most = 0.0f;
		Int attempt = 0, attempts = 4;
		Bool byNode = TRUE;
		Bool turned = FALSE;
		Real way = 0.0f;
		Coord3D at = {0.0f, 0.0f, 0.0f};
		Real angle = 0.0f;
		// one that unpacks (8BD240)
		const Object *unit = nullptr;
		std::vector<Coord3D> exits;							///< the ways out of its construction yards ...
		Real clear = 0.0f;									///< ... and how far off to keep
		std::set<std::pair<Int, Int> > kept;				///< the cells others are on their way to
		Real fromEnemy = 0.0f;								///< a refinery: not by a mine with an enemy that near
	};
	typedef std::vector<std::pair<std::pair<Int, Int>, Bool> > Cells;	///< a footprint's cells, and which of them something is in the way of
	Int place( Item &item );								///< (8D7390, 8D7820)
	Bool findSite( Site &s );								///< (8C2AD0)
	Bool findNodeSite( Site &s );							///< (8C2370)
	Bool findAnySite( Site &s, Bool byChance = FALSE );							///< (8C2F10)
	Bool fits( Site &s, Coord3D &at, Real &angle, Cells *cells ) const;	///< (89F360)
	Bool fitsUnpacked( Site &s, Coord3D &at, Real &angle, Cells *cells ) const;	///< (8BD240)
	Bool takesUnpacker( const RA3AI::TeamDef &team, const Object *unit ) const;
	Bool fitsNear( Site &s, Coord3D &at, Real &angle, Bool nudge ) const;	///< (8C2290)
	Bool nudged( Site &s, Coord3D &at, Real &angle, Cells &cells ) const;	///< (8C2140, 8C1F70)
	Real wayFor( Site &s ) const;							///< (8A00D0)
	Real facingAt( const Site &s, const Coord3D &at ) const;	///< (8A95E0)
	const Object *hostFor( const Site &s, const Base &b, Real way, Int k ) const;	///< (89F480)
	Bool onRefinerySite( const Site &s, const Coord3D &at, Real angle ) const;	///< (88BD30)
	std::vector<std::pair<Coord3D, Real> > refinerySites( const ThingTemplate *&refinery ) const;	///< (8B2330)
	const Object *nearestNode( const Coord3D &from ) const;	///< (89FF20)

	// the ore mines
	Int nodeState( const Object *node ) const;				///< (8956D0) 2: no refinery near it, 1: one is being built, 0: one
	Int harvestersAt( const Object *node, const Player **first ) const;	///< (8955F0, 895520)
	Bool nodeIsOpen( const Object *node ) const;
	Bool enemyNearNode( const Object *node, Real reach ) const;
	void updateRefineries();								///< (8A3FF0, 8A4790)

	RA3AIPlayer &m_ai;
	Player *player() const;
	const RA3AI::Personality &personality() const;
	const Player *owner() const { return player(); }

	Account m_accounts[RA3AI::ACCOUNT_COUNT];
	Int m_budgetApplied = -1;
	UnsignedInt m_cash = 0;									///< the money at the last look
	UnsignedInt m_paidSince = 0;							///< paid through notePaid since then

	std::vector<Producer> m_producers;
	std::map<const void *, Real> m_worth[RA3AI::B_COUNT];	///< what was worked out this second
	UnsignedInt m_worthTill = 0;
	Bool m_producersChanged = FALSE;
	std::vector<Real> m_stateScores;						///< by the personality's build states
	std::unordered_map<const ThingTemplate *, Bool> m_mayMake;	///< what the producer chosen for may make now (chooseFor alone; not saved)
	Real m_dice = 0.0f;
	std::vector<const ThingTemplate *> m_needed;

	std::map<const ThingTemplate *, Int> m_caps;			///< SpecificUnitCap, the first of its for the difficulty ...
	const RA3AI::Personality *m_capsOf = nullptr;			///< ... of this personality (looked up again after a load)
	Int m_ratings = 0;										///< Optimization_NumEfficiencyUpdates (0: not looked up)
	Real m_baseline = -1.0f;
	std::map<UnsignedInt, std::pair<const ThingTemplate *, Real> > m_efficiency;	///< by the name's hash, as the original's
	std::vector<const ThingTemplate *> m_toRate;
	UnsignedInt m_lastRated = 0;
	std::map<const ThingTemplate *, Int> m_kills, m_losses;
	std::set<const ThingTemplate *> m_built;
	Real m_destroyedWorth = 0.0f, m_lostWorth = 0.0f;

	std::vector<Item> m_items;								///< all there are
	std::vector<UnsignedInt> m_waiting;						///< (BM +1304) to be begun
	std::vector<UnsignedInt> m_begun;						///< (BM +1344) begun
	std::set<std::pair<ObjectID, Int> > m_yardTaken;		///< a yard's queue an item has
	UnsignedInt m_nextItem = 0;
	UnsignedInt m_openingNext = 0;							///< when the opening is looked at next

	Bool m_noIncome = FALSE;
	Bool m_noYard = FALSE;
	Real m_delay = 0.0f;									///< (BM +1404, seconds) between two buildings; reckoned at once after a load
	Int m_delayLeft = 0;

	std::vector<Base> m_bases;
	std::vector<ObjectID> m_known;							///< the buildings it has looked at
	std::vector<ObjectID> m_loneDefenses;					///< defenses no base has
	UnsignedInt m_nextBase = 0;								///< the next number
	UnsignedInt m_basesNext = 0;							///< when they are looked at next
	size_t m_scriptedDone = 0;
	Int m_cleanUp = 0;

	struct Unpacking										///< one told where to unpack
	{
		const ThingTemplate *building = nullptr;
		Coord3D at = {0.0f, 0.0f, 0.0f};
		Real angle = 0.0f;
		Int state = -1;										///< by which strategic state
		UnsignedInt toldAt = 0, lookedAt = 0;
	};
	struct Standing
	{
		UnsignedInt steps = 0;
		Coord3D at = {0.0f, 0.0f, 0.0f};
	};
	std::map<ObjectID, Standing> m_standing;				///< (not saved)
	UnsignedInt m_unpackStep = 0;							///< (not saved)
	std::map<ObjectID, Unpacking> m_unpacking;				///< (not saved: they are told again)
	UnsignedInt m_unpackNext = 0;							///< (not saved)

	std::vector<ObjectID> m_nodes;							///< every ore mine of the map
	Bool m_nodesFound = FALSE;
	std::map<ObjectID, ObjectID> m_refineries;				///< its refineries, each with its harvester (INVALID_ID: none)
	std::set<ObjectID> m_harvesters;						///< the harvesters it has looked at
	std::map<ObjectID, UnsignedInt> m_refineryDone;			///< when each had unpacked
	UnsignedInt m_refineryFrame = 0;						///< when the last refinery or harvester came
};
