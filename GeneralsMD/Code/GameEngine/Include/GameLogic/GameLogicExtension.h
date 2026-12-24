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

// FILE: GameLogicExtension.h
// Desc: what a game's own logic does beside Generals' GameLogic. The base is Generals' (nothing more); a later SAGE game's
//       is made by create().

#pragma once

#include <vector>

#include "Common/GameType.h"
#include "Common/Xfer.h"
#include "Common/MessageStream.h"
#include "GameLogic/AI.h"
#include "GameLogic/Module/UpdateModule.h"

class AIUpdateInterface;
class GameInfo;
class MapObject;
class Object;
class PartitionFilter;
class Player;
class PlayerTemplate;
class ThingTemplate;
class Weapon;
struct BreezeInfo;

//-------------------------------------------------------------------------------------------------
class GameLogicExtension
{
public:
	virtual ~GameLogicExtension() { }
	static GameLogicExtension *create();		///< the current game's
	static GameLogicExtension &current();		///< TheGameLogic's (Zero Hour's way when there is none)

	/// an object at a player's start: made, placed, built and in the pathfinder's map
	static Object *placeObjectAtPosition( Int slotNum, AsciiString objectTemplateName, Coord3D &pos, Player *pPlayer, const PlayerTemplate *pTemplate );

	// ---- GameLogic::reset
	virtual void reset() { }									///< first of all
	virtual void resetObjects() { }							///< the objects, the terrain, the AI and the scripts are reset
	virtual void clearUpdates() { }							///< no update module is registered any more
	virtual Bool needTemplate( const AsciiString &name ) { return FALSE; }	///< a saved game names it, it is not there: TRUE: it is now
	virtual void onObjectsLoaded() { }						///< a saved game's objects are there, with their teams: their updates are registered after it

	// ---- a new game (GameLogic::tryStartNewGame), in this order
	virtual void onGameRules( Bool nothingRegistered ) { }	///< the game's rules are fixed
	virtual Bool positionsBeforeSides() const { return FALSE; }				///< the random start positions are drawn first
	virtual Int randomStartIndex( Int count ) const;		///< a random slot's position, side or colour: 0 .. count - 1
	virtual void onStartDrawn( GameInfo *game ) { }			///< ... all drawn (with positionsBeforeSides)
	/// the name of a slot's player: its side's in TheSidesList (and "team" + it its default team's)
	virtual AsciiString getSlotPlayerName( const GameInfo &game, Int slot ) const;
	virtual void onSidesPrepared() { }						///< the map's own sides are put aside, the slots' are not added yet
	virtual void onSlotSidesMade() { }						///< ... added; the players and the teams are not made yet
	virtual Bool ownsSlotTeams() const { return FALSE; }	///< a computer player keeps the teams his side has, not those of his faction's skirmish side
	virtual void beforeMapLoad( const AsciiString &mapName ) { }
	virtual void afterMapLoad( const AsciiString &mapName ) { }
	virtual void beforeMapObjects( Bool loadingSaveGame ) { }
	virtual Int getMapObjectPasses() const { return 1; }
	virtual void beginMapObjectPass( Int pass ) { }
	enum MapObjectUse
	{
		MAP_OBJECT_BY_KIND,		///< Generals': a tree, a prop or an object by its KindOfs
		MAP_OBJECT_SKIPPED,		///< not (in this pass), or made already
		MAP_OBJECT_IS_OBJECT,	///< an object whatever its KindOfs
		MAP_OBJECT_IS_PROP		///< Generals', but a prop where that gives an object
	};
	virtual MapObjectUse useMapObject( MapObject *mapObject, const ThingTemplate *tt, Int pass, Bool useTrees, Bool forceFluffToProp ) { return MAP_OBJECT_BY_KIND; }
	virtual void onMapPropMade( Bool insteadOfObject ) { }
	virtual void onStartObjectMade( Object *obj, Player *owner ) { }		///< one of the map's or of a player's start: not placed yet
	virtual void onLoadedFromMap( Object *obj ) { }							///< ... placed; before its onBuildComplete
	virtual void onStartObjectReady( Object *obj ) { }						///< ... after its onBuildComplete
	virtual Bool countsForVictory( const Player *player ) const { return TRUE; }	///< FALSE: neither to be beaten nor one who can win
	virtual void onMapObjectsMade() { }
	virtual void afterMapObjects( Bool loadingSaveGame ) { }
	virtual void beforeStartingBuilding( Int slotNum, Player *player, const PlayerTemplate *pt, Coord3D &pos ) { }
	virtual void onStartingBuilding( Int slotNum, Object *building ) { }	///< before its construction completes
	virtual void placeWithoutGameInfo() { }									///< a game without start slots
	virtual void onStartPlaced() { }

	// ---- the update modules: a game with its own order keeps them itself
	virtual Bool ownsUpdateOrder() const { return FALSE; }
	virtual void registerUpdate( UpdateModulePtr u ) { }
	virtual void wakeUpdate( UpdateModulePtr u, UnsignedInt when, Bool registered ) { }
	virtual void removeUpdatesOf( Object *obj ) { }
	virtual void runUpdates( UnsignedInt now, UpdateModulePtr &current ) { }	///< current: the one that runs
	// ... else around Generals' heap
	virtual void beforeSleepyUpdates( UnsignedInt now ) { }
	virtual void noteSleepyUpdate( UpdateModulePtr u, UnsignedInt now ) { }
	virtual void afterSleepyUpdates( UnsignedInt now ) { }

	// ---- GameLogic::update, in this order
	virtual void afterCommands() { }
	virtual void beforeUpdates( UnsignedInt now ) { }
	virtual void afterUpdates() { }
	virtual void afterAI() { }
	virtual Bool checksDisabled( const Object *obj ) const { return FALSE; }	///< checkDisabledStatus though it is not disabled
	virtual void atFrameEnd() { }

	// ---- the players' commands (GameLogic::logicMessageDispatcher), in this order
	virtual Bool fillGroup( AIGroupPtr &group ) { return FALSE; }			///< TRUE: with the ones a kept order is for, not the selection
	virtual Bool carriesKeptOrder() const { return FALSE; }					///< the message is an order kept from earlier
	virtual Bool takeMessage( GameMessage *msg, Player *player, AIGroupPtr &group ) { return FALSE; }	///< TRUE: kept, nothing done now
	virtual Bool beginMessage( GameMessage::Type type ) { return FALSE; }	///< TRUE: endMessage is called after it
	virtual void endMessage() { }
	class MessageScope
	{
	public:
		MessageScope( GameLogicExtension *extension, GameMessage::Type type ) : m_extension( extension->beginMessage( type ) ? extension : nullptr ) { }
		~MessageScope() { if (m_extension) m_extension->endMessage(); }
		MessageScope( const MessageScope & ) = delete;
		MessageScope &operator=( const MessageScope & ) = delete;
	private:
		GameLogicExtension *const m_extension;
	};
	virtual Bool executeMessage( GameMessage::Type type, GameMessage *msg, Player *player, AIGroupPtr &group ) { return FALSE; }	///< TRUE: done or refused
	virtual Bool moveGroup( const Coord3D &dest, AIGroupPtr &group ) { return FALSE; }	///< a plain move; TRUE: it has sent them
	virtual Bool forceAttackKeepsToPrimaryWeapon() const { return TRUE; }	///< a busy group's forced attack on the ground
	/// what is selected when obj is named (nullptr: nothing); taken: the ones of the same message, for its own use
	virtual Object *selectedFor( Object *obj, std::vector<ObjectID> &taken ) const { return obj; }
	virtual Bool purchaseTech( GameMessage *msg, Player *player, Bool &purchased ) { return FALSE; }	///< TRUE: answered, not a science
	virtual Bool showsScoreScreen() const { return TRUE; }

	// ---- the scripts, the AI and the objects
	virtual void onScriptsReset() { }
	virtual void setBreeze( BreezeInfo &breeze ) const { }		///< the wind a map starts with
	virtual void onScriptsNewMap() { }
	virtual Bool runScripts() { return FALSE; }		///< TRUE: it has run the map's scripts, not Generals'
	virtual Bool runSequentialScripts() { return FALSE; }		///< ... and the sequential ones, after the teams' updates
	virtual void beginScriptedMoney() { }
	virtual void endScriptedMoney() { }
	/// the area that is played in now (all: that holds every one of the map's) when it need not begin at the origin; FALSE: it is as it was
	virtual Bool placeMapArea( Region3D &extent, Bool all ) const { return FALSE; }
	virtual Int getStoredSupplies( const Object *obj ) const { return -1; }		///< boxes in a store that is no supply warehouse; -1: none
	virtual Bool hasSupplies( const Object *obj ) const { return FALSE; }		///< ... has it any left
	virtual Bool setStoredCash( Object *obj, Int cash ) { return FALSE; }		///< TRUE: it is such a store
	virtual Bool takesSupplies( const Object *obj ) const { return FALSE; }		///< a dock for supplies that is no supply center
	virtual Bool adjustsOwnDestination( Object *obj, AIUpdateInterface *ai ) const { return FALSE; }		///< a group's move leaves the place to the unit
	virtual Real getScatterDistance( Real distance ) const { return distance; }
	virtual Bool cheers( Object *obj ) { return FALSE; }		///< TRUE: it does so in its own way
	virtual void beginGuardReturn( AIUpdateInterface *ai ) { }
	virtual void endGuardReturn( AIUpdateInterface *ai ) { }
	virtual Bool ignoresDockItself() const { return FALSE; }		///< the moves inside a dock go through it
	virtual Bool drivesOnInDock( const Object *dock ) const { return FALSE; }		///< from the entry to the dock at once
	virtual void onAIReset() { }
	virtual Bool updatesPlayersBeforePaths() const { return FALSE; }
	virtual Bool chooseEnemy( const Object *me, Real range, PartitionFilter **filters, Object *&enemy ) const { return FALSE; }		///< TRUE: enemy, not the closest
	virtual Bool beforeObjectMade() { return FALSE; }		///< (ThingFactory::newObject) handed to onObjectMade
	virtual void onObjectMade( Object *obj, Bool before ) { }		///< its create modules have run, it is in no manager yet
	virtual void onShotFired( Object *shooter, const Weapon *weapon ) { }
	virtual Real getSurfaceToDieAt( const Coord3D &pos, Real ground ) const { return ground; }		///< (HeightDieUpdate)
	virtual Bool sinksExperience( Object *projectile, const Object *launcher ) const { return FALSE; }		///< TRUE: what projectile earns goes to launcher
	virtual Bool drawsForOneValue() const { return TRUE; }		///< a random number between a and a is a draw
	class ScriptedMoneyScope
	{
	public:
		ScriptedMoneyScope() { GameLogicExtension::current().beginScriptedMoney(); }
		~ScriptedMoneyScope() { GameLogicExtension::current().endScriptedMoney(); }
		ScriptedMoneyScope( const ScriptedMoneyScope & ) = delete;
		ScriptedMoneyScope &operator=( const ScriptedMoneyScope & ) = delete;
	};

	virtual void onPaused() { }
	virtual void onReplayEnd() { }
	virtual void xferCRC( Xfer *xfer ) { }
	virtual XferVersion getXferVersion( Xfer *xfer, XferVersion version ) const { return version; }
	virtual void xferSaved( Xfer *xfer, XferVersion version ) { }									///< versions 12 and up, at the end
};
