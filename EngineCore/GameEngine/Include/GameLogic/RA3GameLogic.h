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

// FILE: RA3GameLogic.h
// Desc: Red Alert 3's part of the game logic: its map start, its update order, its steps of a frame

#pragma once

#include <vector>
#include "GameLogic/GameLogicExtension.h"

#include <map>

class RA3PlayerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3GameLogic : public GameLogicExtension
{
public:
	RA3GameLogic();
	virtual ~RA3GameLogic() override;

	static RA3GameLogic *get() { return s_instance; }		///< nullptr: Generals

	/// CustomSageEngine (rules 4, E192 12-07, FIRE_ROUND: claude_docs/pkg_fireround_1207.md) Red Alert 3's update order is on: runUpdates
	/// runs the fire round after phase 2 (fireRound)
	Bool fireRoundRuns() const { return m_updateOrder; }
	/// (4EE210, 4DEBA0, E1) what a thing has become (a ReplaceSelf ability's, 7D8FA0); INVALID_ID: nothing
	void noteReplaced( ObjectID was, ObjectID now ) { m_replaced[was] = now; }
	ObjectID replacementOf( ObjectID was ) const
	{
		const std::map<ObjectID, ObjectID>::const_iterator it = m_replaced.find( was );
		return it != m_replaced.end() ? it->second : INVALID_ID;
	}
	Int phaseNow() const { return m_phaseNow; }		///< (4F81F0) the phase whose updates run now, the AIs' is 0; -1: none, the commands
	/// (FIRE_ROUND) an object whose AI update noted firing for this frame's round (RA3AIUpdateInterface::ra3RunFireRound)
	void fireQueuePush( ObjectID id ) { m_fireQueue.push_back( id ); }
	/// the objects' weapon sets run their weapons themselves, in phase 2 (RA3WeaponSetUpdate). CSE_RA3_WEAPONSET_UPDATE_OLD=1: not
	Bool weaponSetsRun() const;
	/// if it noted firing this frame; slotBySlot: RA3AIUpdateInterface::ra3RunFireRound
	void runFireRoundOf( Object *obj, Bool slotBySlot = FALSE );
	Bool firesThisRound( const Object *obj ) const;

	virtual void reset() override;
	virtual void resetObjects() override;
	virtual void clearUpdates() override;
	virtual Bool needTemplate( const AsciiString &name ) override;
	virtual void onObjectsLoaded() override;

	virtual void onGameRules( Bool nothingRegistered ) override;
	virtual Bool positionsBeforeSides() const override;
	virtual Int randomStartIndex( Int count ) const override;
	virtual Int pickStartPosition( const GameInfo &game, Int slot, Int places, const Real *distances ) const override;
	virtual void onStartDrawn( GameInfo *game ) override;
	virtual void beforeMapLoad( const AsciiString &mapName ) override;
	virtual void afterMapLoad( const AsciiString &mapName ) override;
	virtual void beforeMapObjects( Bool loadingSaveGame ) override;
	virtual Int getMapObjectPasses() const override;
	virtual void beginMapObjectPass( Int pass ) override;
	virtual MapObjectUse useMapObject( MapObject *mapObject, const ThingTemplate *tt, Int pass, Bool useTrees, Bool forceFluffToProp ) override;
	virtual void onMapObjectPlaced( Object *object, const MapObject *mapObject ) override;		///< (616390: alignToTerrain)
	virtual void onMapPropMade( Bool insteadOfObject ) override;
	virtual void onStartObjectMade( Object *obj, Player *owner ) override;
	virtual void onLoadedFromMap( Object *obj ) override;
	virtual void onStartObjectReady( Object *obj ) override;
	virtual Bool countsForVictory( const Player *player ) const override;
	virtual AsciiString getSlotPlayerName( const GameInfo &game, Int slot ) const override;
	virtual Bool savesSideRule() const override;
	virtual void xferSideRule( Xfer *xfer, Int version ) override;
	/// (6229B0) the players of a match are called as the map calls who starts there
	static Bool namesByStart();
	virtual void onSidesPrepared() override;
	virtual void onSlotSidesMade() override;
	virtual Bool ownsSlotTeams() const override;
	virtual void onMapObjectsMade() override;
	virtual void afterMapObjects( Bool loadingSaveGame ) override;
	virtual Bool placeStart( Int slotNum, Int startPos, Player *player, const PlayerTemplate *pt ) override;
	virtual Int randomFactionIndex( Int slot, Int count ) const override;
	virtual void placeWithoutGameInfo() override;
	virtual void onStartPlaced() override;

	virtual Bool ownsUpdateOrder() const override { return m_updateOrder; }
	virtual void registerUpdate( UpdateModulePtr u ) override;
	virtual void wakeUpdate( UpdateModulePtr u, UnsignedInt when, Bool registered ) override;
	virtual void removeUpdatesOf( Object *obj ) override;
	virtual Bool runFrame( GameLogic &logic ) override;

	virtual Bool changeSelection( Player *player, const Object *obj, SelectionChange change ) override;
	virtual Bool ownsSelection( GameMessage::Type type ) const override;
	virtual Bool fillGroup( AIGroupPtr &group ) override;
	virtual Bool carriesKeptOrder() const override;
	virtual Bool takeMessage( GameMessage *msg, Player *player, AIGroupPtr &group ) override;
	virtual Bool beginMessage( GameMessage::Type type ) override;
	virtual void endMessage() override;
	virtual Bool executeMessage( GameMessage::Type type, GameMessage *msg, Player *player, AIGroupPtr &group ) override;
	virtual Bool moveGroup( const Coord3D &dest, AIGroupPtr &group ) override;
	virtual Bool forceAttackKeepsToPrimaryWeapon() const override;
	virtual Bool purchaseTech( GameMessage *msg, Player *player, Bool &purchased ) override;
	virtual Bool showsScoreScreen() const override { return FALSE; }		///< (R7.7) its own post-game screen, Data\Lua\main.lua

	virtual void onScriptsReset() override;
	virtual void setBreeze( BreezeInfo &breeze ) const override;
	virtual void onScriptsNewMap() override;
	virtual Bool runScripts() override;
	virtual Bool runSequentialScripts() override;
	virtual Object *selectedFor( Object *obj, std::vector<ObjectID> &taken ) const override;
	virtual void beginScriptedMoney() override;
	virtual void endScriptedMoney() override;
	virtual Bool placeMapArea( Region3D &extent, Bool all ) const override;
	virtual Int getStoredSupplies( const Object *obj ) const override;
	virtual Bool hasSupplies( const Object *obj ) const override;
	virtual Bool setStoredCash( Object *obj, Int cash ) override;
	virtual Bool takesSupplies( const Object *obj ) const override;
	virtual Bool adjustsOwnDestination( Object *obj, AIUpdateInterface *ai ) const override;
	virtual Real getScatterDistance( Real distance ) const override;
	virtual Bool cheers( Object *obj ) override;
	virtual void beginGuardReturn( AIUpdateInterface *ai ) override;
	virtual void endGuardReturn( AIUpdateInterface *ai ) override;
	virtual Bool ignoresDockItself() const override;
	virtual Bool dockBlocksAgain() const override;
	virtual Bool drivesOnInDock( const Object *dock ) const override;
	virtual void onAIReset() override;
	virtual Bool updatesPlayersBeforePaths() const override;
	virtual Bool chooseEnemy( const Object *me, Real range, PartitionFilter **filters, Object *&enemy ) const override;
	virtual Bool beforeObjectMade() override;
	virtual void onObjectMade( Object *obj, Bool rollSkipped ) override;
	virtual void onShotFired( Object *shooter, const Weapon *weapon ) override;
	virtual Real getSurfaceToDieAt( const Coord3D &pos, Real ground ) const override;
	virtual Bool sinksExperience( Object *projectile, const Object *launcher ) const override;
	virtual Bool drawsForOneValue() const override;
	/** CustomSageEngine (rules 4, E131 2026-12-01, SD-4 / R44A-3 of claude_docs/r44_result_A.md 2 (b), seed_1130.md 4.3): the original's
		draw for each object it makes (4DB930: Rand_rangeInt(1, 999) at the start of 79DCC0, in Object_create 4D8420 between the
		create modules' loop and the second one; its value goes to the object's looks; E2, t44s E3: 976 / 978 while the map
		loads, then one for each object made): newObject draws it after the onCreate loop. rollKeptID: the draw of an
		object the original makes where ours only keeps its ID (a spell book, made later; a bridge part's first copy);
		skipNextRoll(TRUE): the next newObject draws none (its draw came with its kept ID). CSE_RA3_OBJ_ROLL_OLD=1: none */
	static void rollKeptID();						///< (E131 SD-4) the draw of an object made later with an ID kept now
	void skipNextRoll( Bool skip ) { m_skipNextRoll = skip; }	///< ... that object draws none then
	static Bool objectRollOn();						///< CSE_RA3_OBJ_ROLL_OLD=1: no draw for an object

	virtual Bool keepsTreeDrawables() const override { return TRUE; }		///< (R10.3) its trees are drawn by its models
	virtual Bool waypointsHaveHeights() const override;	///< (866300, E1) CSE_RA3_WAYPOINT_HEIGHT_OLD=1: not
	virtual Bool hasOneWaterLevel() const override;		///< (85A780, E1) CSE_RA3_WATERLEVEL_ONE_OLD=1: not
	virtual Bool flattenGround( const Object *building ) override;			///< 85C020
	virtual Bool capsRoundGround() const override;			///< (85C020)
	virtual Bool buildsOnWater() const override { return TRUE; }			///< (R7.8 (2))
	virtual void revealWithoutGameInfo( const Player *observer ) override;

	virtual void onPaused() override;
	virtual void onReplayEnd() override;		///< (R11.1) the gap log of the replay that ends
	virtual void xferCRC( Xfer *xfer ) override;
	virtual XferVersion getXferVersion( Xfer *xfer, XferVersion version ) const override;
	virtual void xferSaved( Xfer *xfer, XferVersion version ) override;
	virtual void onMoneyWithdraw( Int playerIndex, UnsignedInt amount ) override;
	virtual void onSetStartingCash( Int playerIndex, UnsignedInt amount ) override;
	virtual XferVersion getMoneyXferVersion( Xfer *xfer, XferVersion baseVersion ) const override;
	virtual void onTeamDestroyed( const Team &team ) override;
	virtual void registerCampaignSnapshot( GameState &state ) override;
	virtual void registerLogicSnapshots( GameState &state ) override;
	virtual Bool keepsFullPortableMapSubpath() const override { return TRUE; }
	virtual Bool usesExactTriggerEdges() const override;
	virtual Bool logsWaterAreas() const override;
	virtual void normalizeMapSideDict( Dict &d ) const override;
	virtual Bool describeObjectStateMachine( const Object *obj, char *buf, size_t cap ) const override;

private:
	/// CustomSageEngine (rules 4, round 25 C (a)) the phase arrays: append to array a (-1: the forever list), take out
	void forgetUpdateOrder();		///< nothing is in the phases' arrays any more
	void appendUpdate( UpdateModulePtr u, Int a );
	void removeUpdate( UpdateModulePtr u );

	// the frame's steps (runFrame)
	static UpdateSleepTime runUpdate( UpdateModulePtr u, UnsignedInt now, Int phase, size_t place, UpdateModulePtr &current );	///< 4F875C-4F8824
	void runUpdates( UnsignedInt now, UpdateModulePtr &current );
	void runSleepyUpdates( GameLogic &logic, UnsignedInt now );		///< CSE_RA3_UPDATE_ORDER_OLD=1, the older rules: by their wake frames
	void runScriptFrame();
	void runFirstPaths();
	void runDamageOverTime();
	void runKeptCrushes();
	void startObjectsFrame( UnsignedInt now );
	void startEachObject( UnsignedInt now );
	void fireRound();						///< CustomSageEngine (rules 4, E192 12-07, FIRE_ROUND) the fire round, after phase 2
	void reserveSpellBookIDs();

	// the commands that are for no unit (executeMessage)
	void select( GameMessage *msg, Player *player );
	void removeFromSelection( GameMessage *msg, Player *player );
public:
	/// (4F23E0's 525, 526, 528, 529, E1) what the order is for is gone, or was only remembered and is no enemy's: where they go instead; else nullptr
	static const Coord3D *goesThereInstead( GameMessage *msg, const Player *player );
	/// (the same, E1) it is gone and nobody saw it before: no order at all
	static Bool meansNothing( GameMessage *msg, const Player *player );
private:
	void surrender( Player *player, Bool toAnAlly );
	void placeSpellBook( Int slotNum, Player *player, const PlayerTemplate *pt, Coord3D &pos );
	void settleStartYard( Int slotNum, Object *yard );		///< before its construction completes

	static RA3GameLogic *s_instance;

	// CustomSageEngine (rules 4, IDA round 25 C (a), E1: 4F81F0 / 4EDEC0 / 4EE040): Red Alert 3's update order, four phase arrays
	// run in turn and a forever list, instead of the heap (runUpdates). Fixed for a game at its start
	Bool m_skipNextRoll = FALSE;	///< skipNextRoll: the next object made draws none
	Bool m_updateOrder = FALSE;
	Int m_phaseNow = -1;
	std::vector<UpdateModulePtr> m_phase[4];
	std::vector<UpdateModulePtr> m_forever;
	std::map<ObjectID, ObjectID> m_replaced;		///< (its +104) not saved
	std::vector<ObjectID> m_fireQueue;		///< (FIRE_ROUND) this frame's, filled in phase 0, emptied by the round (not saved: empty between frames)

	// the map's start
	ObjectID m_spellBookID[MAX_SLOTS];		///< (3): the ID kept for each slot's player's spell book (INVALID_ID: none)
	UnsignedInt m_idStart = 0, m_idBridges = 0, m_idWalls = 0, m_idBooks = 0, m_idMapObjects = 0;	///< the IDs at each step (the "[ra3ids]" line)
	Int m_sounds = 0, m_soundObjects = 0, m_props = 0, m_propsWereObjects = 0;							///< (the same line)
};
