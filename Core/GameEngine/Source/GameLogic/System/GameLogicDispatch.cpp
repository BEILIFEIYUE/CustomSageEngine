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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: GameLogicDispatch.cpp ////////////////////////////////////////////////////////////////////
// Author: Mike Booth, Colin Day
// Description: Message logic to drive the game play
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>

#include "Common/CRCDebug.h"
#include "Common/FramePacer.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingFactory.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Recorder.h"
#include "Common/BuildAssistant.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/StatsCollector.h"
#include "Common/Radar.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/RA3Commands.h"
//#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/RA3Formation.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/Weapon.h"

#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Mouse.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Shell.h"
#include "GameClient/Module/BeaconClientUpdate.h"
#include "GameClient/LookAtXlat.h"

#include "GameNetwork/NetworkInterface.h"




#define MAX_PATH_SUBJECTS 64
static Bool theBuildPlan = false;
static Object *thePlanSubject[ MAX_PATH_SUBJECTS ];
static int thePlanSubjectCount = 0;
//static WindowLayout *background = nullptr;

// ------------------------------------------------------------------------------------------------
/** OpenCNC (IDA round 14, 14.6.1): Red Alert 3's plain move of several units (the original's 532 order: 82B410 lays
	out an auto formation, 832C20, when the order has more than one participant and no places yet; RA3Formation::
	layoutMove). Each unit is sent to its place (one no cell took: the place itself). A kept order (RA3OrderChain) is laid
	out once, for all its participants alive then, and each later carrying out uses those places. FALSE (the group move
	as before): not Red Alert 3's, a unit in a container among them, fewer than two that move, GGC_RA3_AUTOFORM_OLD=1 */
// ------------------------------------------------------------------------------------------------
static Bool ra3AutoFormationMove( GameLogic *logic, const Coord3D &dest, Bool reverse, AIGroupPtr &group )
{
	if (!group || !RA3Formation::on())
		return FALSE;
	auto mover = [logic](ObjectID id, Bool &contained) -> Object * {
		Object *obj = logic->findObjectByID(id);
		if (!obj || obj->isEffectivelyDead())
			return nullptr;
		if (obj->getContainedBy())
			contained = TRUE;
		return obj->getAI() && !obj->isKindOf(KINDOF_IMMOBILE) && !obj->getContainedBy() ? obj : nullptr;
	};
	Bool contained = FALSE;
	std::vector<Object *> movers;
	const VecObjectID &ids = group->getAllIDs();
	for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
		if (Object *obj = mover(*it, contained))
			movers.push_back(obj);
	if (contained || movers.empty())
		return FALSE;
	const std::vector<ObjectID> *participants = nullptr;
	std::map<ObjectID, Coord3D> *kept = nullptr;
	Bool *laidOut = nullptr;
	const Bool fromChain = RA3OrderChain::carryingOrder(participants, kept, laidOut);
	std::map<ObjectID, Coord3D> now;
	std::map<ObjectID, Coord3D> &places = fromChain ? *kept : now;
	// (rules 4, M3 commit D; round 21 B 21.5.4) each member's AI+324, its slot's row priority, kept with the order as the
	// places are (the original: on the group order, 54E780)
	std::map<ObjectID, Int> nowPrio;
	std::map<ObjectID, Int> *keptPrio = fromChain ? RA3OrderChain::carryingFormationPriorities() : nullptr;
	std::map<ObjectID, Int> &prios = keptPrio ? *keptPrio : nowPrio;
	if (!fromChain || !*laidOut)
	{
		std::vector<Object *> all;
		if (fromChain)
		{
			Bool ignored = FALSE;
			for (ObjectID id : *participants)
				if (Object *obj = mover(id, ignored))
					all.push_back(obj);
			*laidOut = TRUE;
		}
		else
			all = movers;
		std::vector<Coord3D> out;
		std::vector<Int> prio;
		if (RA3Formation::layoutMove(all, dest, reverse, out, &prio))
			for (size_t i = 0; i < all.size(); ++i)
			{
				places[all[i]->getID()] = out[i];
				prios[all[i]->getID()] = prio[i];
			}
	}
	if (places.empty())
		return FALSE;
	for (Object *obj : movers)
	{
		std::map<ObjectID, Coord3D>::const_iterator p = places.find(obj->getID());
		Coord3D at = p != places.end() ? p->second : dest;
		obj->getAI()->aiMoveToPosition(&at, CMD_FROM_PLAYER);
		// (rules 4, M3 commit D; IDA round 20 A 20.2.1, round 21 B 21.5.4) AI+324, the formation slot priority: 54E780 gives
		// each member its slot's value (rows + 1 - r) as the layout is made; ours after the move is issued (issuing it ends
		// the old move, 6D9320, which clears it; 82AD10 keeps it round a re-issued move). A member without a slot: 0
		std::map<ObjectID, Int>::const_iterator q = prios.find(obj->getID());
		RA3Push::setFormationPriority(obj, q != prios.end() ? q->second : 0);
	}
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** Issue the movement command to the object */
// ------------------------------------------------------------------------------------------------
static void doMoveTo( Object *obj, const Coord3D *pos )
{
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	DEBUG_ASSERTCRASH(ai, ("Attempted doMoveTo() on an Object with no AI"));
	if (ai)
	{
		if (theBuildPlan)
		{
			int i;

			// if this object isn't in the buildPlan set, add it
			for( i=0; i<thePlanSubjectCount; i++ )
				if (thePlanSubject[i] == obj)
					break;

			if (i == thePlanSubjectCount)
				thePlanSubject[ thePlanSubjectCount++ ] = obj;

			ai->queueWaypoint( pos );
		}
		else
		{
			ai->clearWaypointQueue();
			obj->leaveGroup();
			obj->releaseWeaponLock(LOCKED_TEMPORARILY);	// release any temporary locks.
			ai->aiMoveToPosition( pos, CMD_FROM_PLAYER );
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static void doSetRallyPoint( Object *obj, const Coord3D& pos )
{
	Bool isLocalPlayer = obj->isLocallyControlled();

	//
	// we must be able to find a path from the object to the point they have chosen, cause setting
	// a rally point at a invalid location would suck.  To be super nice, we have to make sure
	// that every type of object that can be created from the thing setting the rally point
	// can actually find a path from the thing to the point
	//

	// to see the never-finished code to check all locomotor sets, see past revs of GUICommandTranslator.cpp -MDC

	//
	// for now, just use the basic human locomotor ... and enable the above code when Steven
	// tells me how to get the locomotor sets based on a thing template (CBD)
	//
	NameKeyType key = NAMEKEY( "BasicHumanLocomotor" );
	LocomotorSet locomotorSet;
	// OpenCNC (R10.11): Red Alert 3's data has no BasicHumanLocomotor (the user's issue 14: a Locomotor made of none
	// crashed the game at every rally point); without it the point is set wherever it is put (Zero Hour's has it: as
	// before)
	const LocomotorTemplate *human = TheLocomotorStore->findLocomotorTemplate( key );
	if( human )
		locomotorSet.addLocomotor( human );
	if( human && TheAI->pathfinder()->gzNotedQuick( "GameLogicDispatch rally point", locomotorSet, obj->getPosition(), &pos ) == FALSE )
	{

		// user feedback
		if( isLocalPlayer )
		{

			// display error message to user
			TheInGameUI->message( TheGameText->fetch( "GUI:RallyPointNoPath" ) );

			// play the no can do sound
			static AudioEventRTS rallyNotSet("UnableToSetRallyPoint");
			rallyNotSet.setPosition(&pos);
			rallyNotSet.setPlayerIndex(obj->getControllingPlayer()->getPlayerIndex());
			TheAudio->addAudioEvent(&rallyNotSet);

		}

		return;

	}

	// feedback to the player
	if( isLocalPlayer )
	{

		// print a message to the user
		UnicodeString info;
		info.format( TheGameText->fetch( "GUI:RallyPointSet" ),
								 obj->getTemplate()->getDisplayName().str() );
		TheInGameUI->message( info );

		// play a sound for setting the rally point
		static AudioEventRTS rallyPointSet("RallyPointSet");
		rallyPointSet.setPosition(&pos);
		rallyPointSet.setPlayerIndex(obj->getControllingPlayer()->getPlayerIndex());
		TheAudio->addAudioEvent(&rallyPointSet);

		// mark the UI as dirty so that we re-evaluate the selection and show the rally point
		Drawable *draw = obj->getDrawable();
		if( draw && draw->isSelected() )
			TheControlBar->markUIDirty();

	}

	// if this object has a ProductionExitUpdate interface, we are setting a rally point
	ExitInterface *exitInterface = obj->getObjectExitInterface();
	if( exitInterface )
	{
		// set the rally point
		exitInterface->setRallyPoint( &pos );

	}

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static Player *getMessagePlayer(GameMessage *msg)
{
	return ThePlayerList->getNthPlayer( msg->getPlayerIndex() );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static Object * getSingleObjectFromSelection(const AIGroup *currentlySelectedGroup)
{
	if( currentlySelectedGroup && !currentlySelectedGroup->isEmpty() )
	{
		const VecObjectID& selectedObjects = currentlySelectedGroup->getAllIDs();
		DEBUG_ASSERTCRASH(selectedObjects.size() == 1, ("Trying to get single object from multiple selection!"));
		VecObjectID::const_iterator it = selectedObjects.begin();
		return TheGameLogic->findObjectByID(*it);
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GameLogic::closeWindows()
{
	HideDiplomacy();
	ResetDiplomacy();
	HideInGameChat();
	ResetInGameChat();
	TheControlBar->hidePurchaseScience();
	TheControlBar->hideSpecialPowerShortcut();
	HideQuitMenu();

	// hide the options menu
	NameKeyType buttonID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonBack" );
	GameWindow *button = TheWindowManager->winGetWindowFromId( nullptr, buttonID );
	GameWindow *window = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey("OptionsMenu.wnd:OptionsMenuParent") );
	if(window)
		TheWindowManager->winSendSystemMsg( window, GBM_SELECTED,
																			(WindowMsgData)button, buttonID );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GameLogic::clearGameData( Bool showScoreScreen )
{
	if( !isInGame() )
	{
		DEBUG_CRASH(("We tried to clear the game data when we weren't in a game"));
		return;
	}

	setClearingGameData( TRUE );

//	m_background = TheWindowManager->winCreateLayout("Menus/BlankWindow.wnd");
//	DEBUG_ASSERTCRASH(m_background,("We Couldn't Load Menus/BlankWindow.wnd"));
//	m_background->hide(FALSE);
//	m_background->bringForward();
	// reset the game engine to accept data for a new game
	if(TheStatsCollector)
		TheStatsCollector->writeFileEnd();

	TheScriptActions->closeWindows(FALSE); // Close victory or defeat windows.

	Bool shellGame = FALSE;
	// (OpenCNC, R7.7: Red Alert 3 mode shows its own post-game screen, Data\Lua\main.lua)
	if ((!isInShellGame() || !isInGame()) && showScoreScreen && !TheGlobalData->m_headless && !TheGlobalData->m_ra3Only)
	{
		shellGame = TRUE;
		TheTransitionHandler->setGroup("FadeWholeScreen");
		TheShell->push("Menus/ScoreScreen.wnd");
		TheShell->showShell(FALSE); // by passing in false, we don't want to run the Init on the shell screen we just pushed on
		TheTransitionHandler->reverse("FadeWholeScreen");

		void FixupScoreScreenMovieWindow();
		FixupScoreScreenMovieWindow();

		destroyQuitMenu();
	}

	TheGameEngine->reset();
	setGameMode(GAME_NONE);
//	m_background->bringForward();
//	if(shellGame)


	if (TheGlobalData->m_initialFile.isEmpty() == FALSE || m_quitToDesktopAfterMatch)
	{
		TheGameEngine->setQuitting(TRUE);
		m_quitToDesktopAfterMatch = FALSE;
	}

	HideControlBar();
	closeWindows();

	TheMouse->setVisibility(TRUE);

	if(m_background)
	{
		m_background->destroyWindows();
		deleteInstance(m_background);
		m_background = nullptr;
	}

	setClearingGameData( FALSE );

}

// ------------------------------------------------------------------------------------------------
/** Prepare for a new game */
// ------------------------------------------------------------------------------------------------
void GameLogic::prepareNewGame( GameMode gameMode, GameDifficulty diff, Int rankPoints )
{
	//Kris: Commented this out, but leaving it around incase it bites us later. I cleaned up the
	//      nomenclature. Look for setLoadingMap() and setLoadingSave()
	//setGameLoading(TRUE);

	TheScriptEngine->setGlobalDifficulty(diff);

	if(!m_background)
	{
		m_background = TheWindowManager->winCreateLayout("Menus/BlankWindow.wnd");
		DEBUG_ASSERTCRASH(m_background,("We Couldn't Load Menus/BlankWindow.wnd"));
		m_background->hide(FALSE);
		m_background->bringForward();
	}
	m_background->getFirstWindow()->winClearStatus(WIN_STATUS_IMAGE);
	setGameMode( gameMode );
	if (!TheGlobalData->m_pendingFile.isEmpty())
	{
		TheWritableGlobalData->m_mapName = TheGlobalData->m_pendingFile;
		TheWritableGlobalData->m_pendingFile.clear();
	}

	m_rankPointsToAddAtGameStart = rankPoints;
	DEBUG_LOG(("GameLogic::prepareNewGame() - m_rankPointsToAddAtGameStart = %d", m_rankPointsToAddAtGameStart));

	// If we're about to start a game, hide the shell.
	if(!isInShellGame())
		TheShell->hideShell();

	m_startNewGame = FALSE;

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (S-B step 2 = SM-04 W-3a): a player's unit order, one of the original's 787500 commands (filtered by
  * AIUpdateInterface::ra3DupDrops): the order chain's kinds but an ability (RA3OrderChain; MSG_RA3_POWER not), and
  * waypoints, guard, stop, evacuate, repair / heal (GameClient/RA3Plan's list). STAND-IN: the others (a stance, an
  * ability, exit, scatter, Generals' own) not filtered, their way in the original not read */
//-------------------------------------------------------------------------------------------------
static Bool ra3DupOrderMessage( GameMessage::Type t )
{
	switch (t)
	{
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_RA3_MOVE_FACING:
		case GameMessage::MSG_DO_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_ADD_WAYPOINT:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
		case GameMessage::MSG_ENTER:
		case GameMessage::MSG_DOCK:
		case GameMessage::MSG_GET_REPAIRED:
		case GameMessage::MSG_GET_HEALED:
		case GameMessage::MSG_DO_GUARD_POSITION:
		case GameMessage::MSG_DO_GUARD_OBJECT:
		case GameMessage::MSG_EVACUATE:
		case GameMessage::MSG_DO_STOP:
			return TRUE;
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/** This message handles dispatches object command messages to the
  * appropriate objects.
	* @todo Rename this to "CommandProcessor", or similar. */
//-------------------------------------------------------------------------------------------------
void GameLogic::logicMessageDispatcher( GameMessage *msg, void *userData )
{
#ifdef RTS_DEBUG
	DEBUG_ASSERTCRASH(msg != nullptr && msg != (GameMessage*)0xdeadbeef, ("bad msg"));
#endif

	Player *msgPlayer = getMessagePlayer(msg);
	if (msgPlayer == nullptr)
	{
		DEBUG_CRASH(("logicMessageDispatcher: Processing message from unknown player (player index '%d')", msg->getPlayerIndex()));
		return;
	}

	// OpenCNC (R10.1): GGC_MSG_LOG=1: the players' commands as the logic gets them (not the frame ticks), in the log
	static const Bool s_logMessages = getenv("GGC_MSG_LOG") != nullptr;
	if (s_logMessages && msg->getType() != GameMessage::MSG_FRAME_TICK && msg->getType() != GameMessage::MSG_LOGIC_CRC)
		fprintf(stderr, "[msg] frame %u player %d %s (%d arguments)\n", getFrame(), msgPlayer->getPlayerIndex(),
		        msg->getCommandAsString(), (Int)msg->getArgumentCount());

	AIGroupPtr currentlySelectedGroup = nullptr;

	if (isInGame())
	{
		if (msg->getType() >= GameMessage::MSG_BEGIN_NETWORK_MESSAGES && msg->getType() <= GameMessage::MSG_END_NETWORK_MESSAGES)
		{
			if (msg->getType() != GameMessage::MSG_LOGIC_CRC && msg->getType() != GameMessage::MSG_SET_REPLAY_CAMERA)
			{
				currentlySelectedGroup = TheAI->createGroup(); // can't do this outside a game - it'll cause sync errors galore.
				{
					// OpenCNC: with GGC_AIGROUP_TRACE=1 (AI::createGroup) also print the message
					static const Bool s_trace = getenv("GGC_AIGROUP_TRACE") != nullptr;
					if (s_trace)
					{
						printf("aigroup %u for message %d from player %d, frame %u\n",
							currentlySelectedGroup->getID(), (Int)msg->getType(), msg->getPlayerIndex(), getFrame());
						fflush(stdout);
					}
				}
				CRCGEN_LOG(( "Creating AIGroup %d in GameLogic::logicMessageDispatcher()", currentlySelectedGroup?currentlySelectedGroup->getID():0 ));
				// OpenCNC (S3-1): a kept order of Red Alert 3's order chain is for the objects it was kept for, not the selection
				if (RA3OrderChain::carrying())
#if RETAIL_COMPATIBLE_AIGROUP
					RA3OrderChain::fillGroup(currentlySelectedGroup);
#else
					RA3OrderChain::fillGroup(currentlySelectedGroup.Peek());
#endif
				else
#if RETAIL_COMPATIBLE_AIGROUP
				msgPlayer->getCurrentSelectionAsAIGroup(currentlySelectedGroup);
#else
				msgPlayer->getCurrentSelectionAsAIGroup(currentlySelectedGroup.Peek());
#endif

				// We can't issue commands to groups that contain units that don't belong to the issuing player, so pretend like
				// there's nothing selected. Also, if currentlySelectedGroup is empty, go ahead and delete it, so that we can skip
				// any processing on it.
				if (currentlySelectedGroup->isEmpty())
				{
#if RETAIL_COMPATIBLE_AIGROUP
					TheAI->destroyGroup(currentlySelectedGroup);
#endif
					currentlySelectedGroup = nullptr;
				}

				// If there are any units that the player doesn't own, then remove them from the "currentlySelectedGroup"
				if (currentlySelectedGroup)
					if (currentlySelectedGroup->removeAnyObjectsNotOwnedByPlayer(msgPlayer))
						currentlySelectedGroup = nullptr;

				if(TheStatsCollector && !RA3OrderChain::carrying())
					TheStatsCollector->collectMsgStats(msg);
			}
		}
	}

#ifdef DEBUG_LOGGING
	AsciiString commandName;

	commandName = msg->getCommandAsString();
	if (msg->getType() < GameMessage::MSG_BEGIN_NETWORK_MESSAGES || msg->getType() > GameMessage::MSG_END_NETWORK_MESSAGES)
	{
		commandName.concat(" (NON-LOGIC-MESSAGE!!!)");
	}
	else if (msg->getType() == GameMessage::MSG_BEGIN_NETWORK_MESSAGES)
	{
		commandName = " (CRC message!)";
	}
#if 0
	if (commandName.isNotEmpty() /*&& msg->getType() != GameMessage::MSG_FRAME_TICK*/)
	{
		DEBUG_LOG(("Frame %d: GameLogic::logicMessageDispatcher() saw a %s from player %d (%ls)", getFrame(), commandName.str(),
			msgPlayer->getPlayerIndex(), msgPlayer->getPlayerDisplayName().str()));
	}
#endif
#endif // DEBUG_LOGGING

	// process the message
	GameMessage::Type msgType = msg->getType();
	// OpenCNC (S3-1): Red Alert 3's order chain takes the order mode message, and the unit orders of a player in queue or
	// planning mode (they are kept, and carried out later through here: GameLogic/RA3OrderChain.h)
	if (!RA3OrderChain::carrying())
	{
#if RETAIL_COMPATIBLE_AIGROUP
		AIGroup *groupForChain = currentlySelectedGroup;
#else
		AIGroup *groupForChain = currentlySelectedGroup.Peek();
#endif
		if (RA3OrderChain::takeMessage(msg, msgPlayer, groupForChain))
			msgType = GameMessage::MSG_INVALID;	// (no case below: nothing carried out now)
	}
	// OpenCNC (S-B step 2): a player's unit order goes through the repeated-command filter (the original's 787500 -> 6EFC50)
	RA3AIUpdateInterface::Ra3DupOrderScope ra3DupScope( ra3DupOrderMessage( msgType ) );
	switch( msgType )
	{
		case GameMessage::MSG_NEW_GAME:
		{
			onNewGame(msg);
			break;
		}
		case GameMessage::MSG_CLEAR_GAME_DATA:
		{
			onClearGameData(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_META_BEGIN_PATH_BUILD:
		{
			onBeginPathBuild(msg);
			break;
		}
		case GameMessage::MSG_META_END_PATH_BUILD:
		{
			onEndPathBuild(msg);
			break;
		}
		case GameMessage::MSG_SET_RALLY_POINT:
		{
			onSetRallyPoint(msg);
			break;
		}
		case GameMessage::MSG_DO_WEAPON:
		{
			onDoWeapon(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_COMBATDROP_AT_OBJECT:
		{
			onCombatdropAtObject(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_COMBATDROP_AT_LOCATION:
		{
			onCombatdropAtLocation(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_WEAPON_AT_OBJECT:
		{
			onDoWeaponAtObject(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_SWITCH_WEAPONS:
		{
			onDoSwitchWeapons(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_SET_MINE_CLEARING_DETAIL:
		{
			onSetMineClearingDetail(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_ENABLE_RETALIATION_MODE:
		{
			onEnableRetaliationMode(msg);
			break;
		}
		// OpenCNC (Red Alert 3, R7.5): Red Alert 3's commands
		case GameMessage::MSG_RA3_CONSTRUCT:
		case GameMessage::MSG_RA3_CANCEL_CONSTRUCT:
		case GameMessage::MSG_RA3_PLACE:
		case GameMessage::MSG_RA3_PLACE_LINE:
		case GameMessage::MSG_RA3_HOLD:
		case GameMessage::MSG_RA3_PRODUCE:
		case GameMessage::MSG_RA3_CANCEL_PRODUCE:
		case GameMessage::MSG_RA3_RESEARCH:
		case GameMessage::MSG_RA3_CANCEL_RESEARCH:
		case GameMessage::MSG_RA3_SELL:
		case GameMessage::MSG_RA3_REPAIR:
		case GameMessage::MSG_RA3_STANCE:
		case GameMessage::MSG_RA3_POWER:
		case GameMessage::MSG_RA3_RALLY:
		{
			RA3Commands::execute(msg, msgPlayer);
			break;
		}
		// OpenCNC (Red Alert 3, R11.3): the reverse move order: what is selected moves there, as MSG_DO_MOVETO; the ones whose
		// locomotor can (CanReverseMove) drive backwards all the way
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		{
			Coord3D dest = msg->getArgument( 0 )->location;
			if (TheGlobalData && TheGlobalData->m_ra3Only && msgPlayer->getPlayerType() == PLAYER_HUMAN
			    && RA3Scripts::isPositionHumanImpassable(dest))
				break;
			if( currentlySelectedGroup )
			{
				currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
				// (IDA round 14, 14.6.1) several: Red Alert 3's auto formation, facing away from the place
				if (!ra3AutoFormationMove( this, dest, TRUE, currentlySelectedGroup ))
					currentlySelectedGroup->groupMoveToPosition( &dest, false, CMD_FROM_PLAYER );
				RA3Commands::startReverseMoves( currentlySelectedGroup->getAllIDs() );
			}
			break;
		}
		case GameMessage::MSG_DO_WEAPON_AT_LOCATION:
		{
			onDoWeaponAtLocation(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_SPECIAL_POWER:
		{
			onDoSpecialPower(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION:
		{
			onDoSpecialPowerAtLocation(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT:
		{
			onDoSpecialPowerAtObject(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_ATTACKMOVETO:
		{
			if (TheGlobalData && TheGlobalData->m_ra3Only && msgPlayer->getPlayerType() == PLAYER_HUMAN
			    && msg->getArgumentCount() > 0 && RA3Scripts::isPositionHumanImpassable(msg->getArgument(0)->location))
				break;
			onDoAttackmoveto(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_FORCEMOVETO:
		{
			if (TheGlobalData && TheGlobalData->m_ra3Only && msgPlayer->getPlayerType() == PLAYER_HUMAN
			    && msg->getArgumentCount() > 0 && RA3Scripts::isPositionHumanImpassable(msg->getArgument(0)->location))
				break;
			onDoForcemoveto(msg, currentlySelectedGroup);
			break;
		}
		// MSG_DO_SALVAGE is intentionally set up to mimic the moveto.
		case GameMessage::MSG_DO_SALVAGE:
		case GameMessage::MSG_DO_MOVETO:
		{
			if (TheGlobalData && TheGlobalData->m_ra3Only && msgPlayer->getPlayerType() == PLAYER_HUMAN
			    && msg->getArgumentCount() > 0 && RA3Scripts::isPositionHumanImpassable(msg->getArgument(0)->location))
				break;
			onDoMoveto(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_ADD_WAYPOINT:
		{
			if (TheGlobalData && TheGlobalData->m_ra3Only && msgPlayer->getPlayerType() == PLAYER_HUMAN
			    && msg->getArgumentCount() > 0 && RA3Scripts::isPositionHumanImpassable(msg->getArgument(0)->location))
				break;
			onAddWaypoint(msg, currentlySelectedGroup);
			break;
		}
		// OpenCNC (Red Alert 3, S3): a move dragged to face (the original's command 2C): as MSG_DO_MOVETO, then each unit
		// turns to the angle once there (AIUpdateInterface::setRA3FinalFacing). A unit whose locomotor can drive backwards
		// (CanReverseMove) and whose way there is more than 90 degrees from the facing drives there backwards, so it gets
		// there facing about the right way (test8 f6574: the original's Hammer backs east, its gun to the west, then
		// drives on at once; the rule is a guess from the video, to ask the original). GGC_RA3_FACING_REVERSE_OLD=1: no
		// backing. The original also lays the group out across the facing; not yet (the group keeps its formation)
		case GameMessage::MSG_RA3_MOVE_FACING:
		{
			if (TheGlobalData && TheGlobalData->m_ra3Only && msgPlayer->getPlayerType() == PLAYER_HUMAN
			    && msg->getArgumentCount() > 0 && RA3Scripts::isPositionHumanImpassable(msg->getArgument(0)->location))
				break;
			// (IDA round 13, 13.3.2) Red Alert 3's formation: each unit to its own place (GameLogic/RA3Formation.h);
			// GGC_RA3_FORMATION_OLD=1: a group move, as before
			Bool formed = FALSE;
			if( currentlySelectedGroup && RA3Formation::on() )
			{
				std::vector<Object *> objs;
				const VecObjectID &ids = currentlySelectedGroup->getAllIDs();
				for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
					if (Object *obj = findObjectByID(*it))
						if (obj->getAI())
							objs.push_back(obj);
				std::vector<Coord3D> places;
				std::vector<Int> prios;	// (rules 4, M3 commit D) AI+324 per member (round 21 B 21.5.4)
				const Int formation = msg->getArgumentCount() > 3 ? msg->getArgument( 3 )->integer : -1;
				if (!objs.empty() && RA3Formation::layout(objs, msg->getArgument( 0 )->location, msg->getArgument( 1 )->real, formation, places, &prios))
				{
					currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);
					for (size_t i = 0; i < objs.size(); ++i)
					{
						objs[i]->getAI()->aiMoveToPosition(&places[i], CMD_FROM_PLAYER);
						RA3Push::setFormationPriority(objs[i], i < prios.size() ? prios[i] : 0);	// (M3 commit D: after the move, as above)
					}
					formed = TRUE;
				}
			}
			if (!formed)
				onDoMoveto(msg, currentlySelectedGroup);
			if( currentlySelectedGroup && msg->getArgumentCount() > 1 )
			{
				// (IDA round 13, 13.1 / 13.3) the original's 556: position, angle, formation, flagA, flagB. It drives
				// backwards only when flagB says so (and it can: Locomotor CanReverseMove, RA3Commands::startReverseMoves);
				// the final facing is not a wish to reverse. GGC_RA3_FACING_REVERSE_OLD=2: as from 2026-10-31 to 11-01,
				// backwards also when the goal is behind the final facing (our guess from test8's video)
				const char *reverseEnv = GGC_LOGIC_ENV("GGC_RA3_FACING_REVERSE_OLD");
				static const Int reverseOld = reverseEnv ? atoi(reverseEnv) : 0;
				const Coord3D dest = msg->getArgument( 0 )->location;
				const Real angle = msg->getArgument( 1 )->real;
				const Bool flagB = msg->getArgumentCount() > 2 && msg->getArgument( 2 )->boolean;
				std::vector<ObjectID> backing;
				const VecObjectID &ids = currentlySelectedGroup->getAllIDs();
				for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
					if (Object *obj = findObjectByID(*it))
						if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
						{
							ai->setRA3FinalFacing(angle);
							const Real dx = dest.x - obj->getPosition()->x, dy = dest.y - obj->getPosition()->y;
							const Bool guessed = reverseOld == 2 && dx * Cos(angle) + dy * Sin(angle) < 0;
							if (flagB || guessed)
								backing.push_back(*it);
						}
				RA3Commands::startReverseMoves( backing );
			}
			break;
		}
		case GameMessage::MSG_DO_GUARD_POSITION:
		{
			onDoGuardPosition(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_GUARD_OBJECT:
		{
			onDoGuardObject(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_STOP:
		{
			onDoStop(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_SCATTER:
		{
			onDoScatter(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_CREATE_FORMATION:
		{
			onCreateFormation(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_CLEAR_INGAME_POPUP_MESSAGE:
		{
			onClearIngamePopupMessage(msg);
			break;
		}
		case GameMessage::MSG_DO_CHEER:
		{
			onDoCheer(msg, currentlySelectedGroup);
			break;
		}

#if defined(RTS_DEBUG) || defined (_ALLOW_DEBUG_CHEATS_IN_RELEASE)

		case GameMessage::MSG_DEBUG_KILL_SELECTION:
		{
			onDebugKillSelection(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DEBUG_HURT_OBJECT:
		{
			onDebugHurtObject(msg);
			break;
		}
		case GameMessage::MSG_DEBUG_KILL_OBJECT:
		{
			onDebugKillObject(msg);
			break;
		}
#endif

		case GameMessage::MSG_ENTER:
		{
			onEnter(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_EXIT:
		{
			onExit(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_EVACUATE:
		{
			onEvacuate(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_EXECUTE_RAILED_TRANSPORT:
		{
			onExecuteRailedTransport(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_INTERNET_HACK:
		{
			onInternetHack(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_GET_REPAIRED:
		{
			onGetRepaired(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DOCK:
		{
			onDock(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_GET_HEALED:
		{
			onGetHealed(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_REPAIR:
		{
			onDoRepair(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_RESUME_CONSTRUCTION:
		{
			onResumeConstruction(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION:
		{
			onDoSpecialPowerOverrideDestination(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		{
			onDoAttackObject(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		{
			onDoForceAttackObject(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
		{
			onDoForceAttackGround(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_QUEUE_UPGRADE:
		{
			onQueueUpgrade(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_CANCEL_UPGRADE:
		{
			onCancelUpgrade(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_QUEUE_UNIT_CREATE:
		{
			onQueueUnitCreate(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_CANCEL_UNIT_CREATE:
		{
			onCancelUnitCreate(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DOZER_CONSTRUCT:
		case GameMessage::MSG_DOZER_CONSTRUCT_LINE:
		{
			onDozerConstruct(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_DOZER_CANCEL_CONSTRUCT:
		{
			onDozerCancelConstruct(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_SELL:
		{
			onSell(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_TOGGLE_OVERCHARGE:
		{
			onToggleOvercharge(msg, currentlySelectedGroup);
			break;
		}

#ifdef ALLOW_SURRENDER
		case GameMessage::MSG_DO_SURRENDER:
		{
			onDoSurrender(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_PICK_UP_PRISONER:
		{
			onPickUpPrisoner(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_RETURN_TO_PRISON:
		{
			onReturnToPrison(msg, currentlySelectedGroup);
			break;
		}
#endif

		// No sound does exactly the same logical processing as the usual message. Just double them up.
		case GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND:
		case GameMessage::MSG_CREATE_SELECTED_GROUP:
		{
			onCreateSelectedGroup(msg);
			break;
		}
		case GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP:
		{
			onRemoveFromSelectedGroup(msg);
			break;
		}
		case GameMessage::MSG_DESTROY_SELECTED_GROUP:
		{
			onDestroySelectedGroup(msg);
			break;
		}
		case GameMessage::MSG_SELECTED_GROUP_COMMAND:
		{
			break;
		}
		case GameMessage::MSG_PLACE_BEACON:
		{
			onPlaceBeacon(msg);
			break;
		}
		case GameMessage::MSG_REMOVE_BEACON:
		{
			onRemoveBeacon(msg);
			break;
		}
		case GameMessage::MSG_SET_BEACON_TEXT:
		{
			onSetBeaconText(msg, currentlySelectedGroup);
			break;
		}
		case GameMessage::MSG_SELF_DESTRUCT:
		{
			onSelfDestruct(msg);
			break;
		}
		case GameMessage::MSG_SET_REPLAY_CAMERA:
		{
			onSetReplayCamera(msg);
			break;
		}
		case GameMessage::MSG_CREATE_TEAM0:
		case GameMessage::MSG_CREATE_TEAM1:
		case GameMessage::MSG_CREATE_TEAM2:
		case GameMessage::MSG_CREATE_TEAM3:
		case GameMessage::MSG_CREATE_TEAM4:
		case GameMessage::MSG_CREATE_TEAM5:
		case GameMessage::MSG_CREATE_TEAM6:
		case GameMessage::MSG_CREATE_TEAM7:
		case GameMessage::MSG_CREATE_TEAM8:
		case GameMessage::MSG_CREATE_TEAM9:
		{
			onCreateTeam(msg);
			break;
		}
		case GameMessage::MSG_SELECT_TEAM0:
		case GameMessage::MSG_SELECT_TEAM1:
		case GameMessage::MSG_SELECT_TEAM2:
		case GameMessage::MSG_SELECT_TEAM3:
		case GameMessage::MSG_SELECT_TEAM4:
		case GameMessage::MSG_SELECT_TEAM5:
		case GameMessage::MSG_SELECT_TEAM6:
		case GameMessage::MSG_SELECT_TEAM7:
		case GameMessage::MSG_SELECT_TEAM8:
		case GameMessage::MSG_SELECT_TEAM9:
		{
			onSelectTeam(msg);
			break;
		}
		case GameMessage::MSG_ADD_TEAM0:
		case GameMessage::MSG_ADD_TEAM1:
		case GameMessage::MSG_ADD_TEAM2:
		case GameMessage::MSG_ADD_TEAM3:
		case GameMessage::MSG_ADD_TEAM4:
		case GameMessage::MSG_ADD_TEAM5:
		case GameMessage::MSG_ADD_TEAM6:
		case GameMessage::MSG_ADD_TEAM7:
		case GameMessage::MSG_ADD_TEAM8:
		case GameMessage::MSG_ADD_TEAM9:
		{
			onAddTeam(msg);
			break;
		}
		case GameMessage::MSG_LOGIC_CRC:
		{
			onLogicCrc(msg);
			break;
		}
		case GameMessage::MSG_PURCHASE_SCIENCE:
		{
			onPurchaseScience(msg);
			break;
		}
	}

#if RETAIL_COMPATIBLE_AIGROUP
	// TheSuperHackers @bugfix xezon/Caball009 14/05/2026 This fix avoids crashing when players are selected during Replay playback.
	// The current AI group may have been destroyed, and its memory deallocated, in which case it shouldn't be used.
	if (currentlySelectedGroup && !TheAI->doesGroupExist(currentlySelectedGroup))
		return;
#endif

	/**/ /// @todo: multiplayer semantics
	if (currentlySelectedGroup && !RA3OrderChain::carrying() && TheRecorder->isPlaybackMode() && TheGlobalData->m_useCameraInReplay && TheControlBar->getObserverLookAtPlayer() == msgPlayer /*&& !TheRecorder->isMultiplayer()*/)
	{
		const VecObjectID& selectedObjects = currentlySelectedGroup->getAllIDs();
		TheInGameUI->deselectAllDrawables();
		for (VecObjectID::const_iterator it = selectedObjects.begin(); it != selectedObjects.end(); ++it)
		{
			const Object *obj = findObjectByID(*it);
			if (obj)
			{
				Drawable *draw = obj->getDrawable();
				if (draw)
					TheInGameUI->selectDrawable(draw);
			}
		}
	}
	/**/

	if( currentlySelectedGroup != nullptr )
	{
#if RETAIL_COMPATIBLE_AIGROUP
		TheAI->destroyGroup(currentlySelectedGroup);
#else
		currentlySelectedGroup->removeAll();
#endif
	}

}

bool GameLogic::onNewGame(MAYBE_UNUSED GameMessage *msg)
{
#if !RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @fix stephanmeesters 11/03/2026
	// Make sure we're ready to start a new game. This prevents an issue where an infinite disconnect screen
	// can be force-triggered in an online match by using cheats.
	if ( isInGame() || isClearingGameData() || isLoadingMap() )
	{
		DEBUG_CRASH( ("Called MSG_NEW_GAME while game is not ready (inGame=%d, clearingData=%d, loadingMap=%d)",
			isInGame(), isClearingGameData(), isLoadingMap()) );

		return false;
	}
#endif

	//DEBUG_ASSERTCRASH(msg->getArgumentCount() == 1 || msg->getArgumentCount() == 2, ("%d arguments to MSG_NEW_GAME", msg->getArgumentCount()));
	GameMode gameMode = (GameMode)msg->getArgument( 0 )->integer;
	Int rankPoints = 0;
	GameDifficulty diff = DIFFICULTY_NORMAL;
	if ( msg->getArgumentCount() >= 2 )
		diff = (GameDifficulty)msg->getArgument( 1 )->integer;
	if ( msg->getArgumentCount() >= 3 )
		rankPoints = msg->getArgument( 2 )->integer;

	if ( msg->getArgumentCount() >= 4 )
	{
		Int maxFPS = msg->getArgument( 3 )->integer;
		if (maxFPS < 1 || maxFPS > 1000)
			maxFPS = TheGlobalData->m_framesPerSecondLimit;
		DEBUG_LOG(("Setting max FPS limit to %d FPS", maxFPS));
		TheFramePacer->setFramesPerSecondLimit(maxFPS);
		TheWritableGlobalData->m_useFpsLimit = true;
	}

	// prepare for new game
	prepareNewGame( gameMode, diff, rankPoints );

	// start new game
	startNewGame( FALSE );

	return true;
}

bool GameLogic::onClearGameData(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
#if defined(RTS_DEBUG)
	if (TheDisplay && TheGlobalData->m_dumpAssetUsage)
		TheDisplay->dumpAssetUsage(TheGlobalData->m_mapName.str());
#endif

	if (currentlySelectedGroup)
	{
#if RETAIL_COMPATIBLE_AIGROUP
		TheAI->destroyGroup(currentlySelectedGroup);
#else
		currentlySelectedGroup->removeAll();
#endif
	}
	currentlySelectedGroup = nullptr;
	clearGameData();

	return true;
}

bool GameLogic::onBeginPathBuild(MAYBE_UNUSED GameMessage *msg)
{
	DEBUG_LOG(("META: begin path build"));
	DEBUG_ASSERTCRASH(!theBuildPlan, ("mismatched theBuildPlan"));

	if (theBuildPlan == false)
	{
		theBuildPlan = true;
		thePlanSubjectCount = 0;
	}

	return true;
}

bool GameLogic::onEndPathBuild(MAYBE_UNUSED GameMessage *msg)
{
	DEBUG_LOG(("META: end path build"));
	DEBUG_ASSERTCRASH(theBuildPlan, ("mismatched theBuildPlan"));

	// tell everyone who participated in the plan to move
	for( int i=0; i<thePlanSubjectCount; i++ )
	{
		AIUpdateInterface *ai = thePlanSubject[i]->getAIUpdateInterface();
		if (ai)
			ai->executeWaypointQueue();
	}

	theBuildPlan = false;
	thePlanSubjectCount = 0;

	return true;
}

bool GameLogic::onSetRallyPoint(MAYBE_UNUSED GameMessage *msg)
{
	Object *obj = findObjectByID( msg->getArgument( 0 )->objectID );
	Coord3D dest = msg->getArgument( 1 )->location;

	if (!obj)
		return false;

#if !RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @fix stephanmeesters 11/03/2026 Validate the owner of the source object
	Player *msgPlayer = getMessagePlayer(msg);
	if ( obj->getControllingPlayer() != msgPlayer )
	{
		DEBUG_CRASH( ("MSG_SET_RALLY_POINT: Player '%ls' attempted to set the rally point of object '%s' owned by player '%ls'.",
			msgPlayer->getPlayerDisplayName().str(),
			obj->getTemplate()->getName().str(),
			obj->getControllingPlayer()->getPlayerDisplayName().str()) );
		return false;
	}
#endif

	doSetRallyPoint( obj, dest );

	return true;
}

bool GameLogic::onDoWeapon(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	WeaponSlotType weaponSlot = (WeaponSlotType)msg->getArgument( 0 )->integer;
	Int maxShotsToFire = msg->getArgument( 1 )->integer;

	// lock it just till the weapon is empty or the attack is "done"
	if( currentlySelectedGroup && currentlySelectedGroup->setWeaponLockForGroup( weaponSlot, LOCKED_TEMPORARILY ))
	{
		currentlySelectedGroup->groupAttackPosition( nullptr, maxShotsToFire, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onCombatdropAtObject(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *targetObject = findObjectByID( msg->getArgument( 0 )->objectID );

	// issue command for either single object or for selected group
	if( currentlySelectedGroup && targetObject )
		currentlySelectedGroup->groupCombatDrop( targetObject,
																							*targetObject->getPosition(),
																							CMD_FROM_PLAYER );

	/*
	if( sourceObject && targetObject )
	{
		AIUpdateInterface* sourceAI = sourceObject->getAIUpdateInterface();
		if (sourceAI)
		{
			sourceAI->aiCombatDrop( targetObject, *targetObject->getPosition(), CMD_FROM_PLAYER );
		}
	}
	*/

	return true;
}

bool GameLogic::onCombatdropAtLocation(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Coord3D targetLoc = msg->getArgument( 0 )->location;

	if( currentlySelectedGroup )
		currentlySelectedGroup->groupCombatDrop( nullptr, targetLoc, CMD_FROM_PLAYER );

	/*
	if( sourceObject )
	{
		AIUpdateInterface* sourceAI = sourceObject->getAIUpdateInterface();
		if (sourceAI)
		{
			sourceAI->aiCombatDrop( nullptr, targetLoc, CMD_FROM_PLAYER );
		}
	}
	*/

	return true;
}

bool GameLogic::onDoWeaponAtObject(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	// Lock the weapon choice to the right weapon, then give an attack command

	WeaponSlotType weaponSlot = (WeaponSlotType)msg->getArgument( 0 )->integer;
	Object *targetObject = findObjectByID( msg->getArgument( 1 )->objectID );
	Int maxShotsToFire = msg->getArgument( 2 )->integer;

	// sanity
	if( targetObject == nullptr )
		return false;

	// issue command for either single object or for selected group
	if( currentlySelectedGroup )
	{
			// lock it just till the weapon is empty or the attack is "done"
		if (currentlySelectedGroup->setWeaponLockForGroup( weaponSlot, LOCKED_TEMPORARILY ))
			currentlySelectedGroup->groupAttackObject( targetObject, maxShotsToFire, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onDoSwitchWeapons(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	// use the selected group
	WeaponSlotType weaponSlot = (WeaponSlotType)msg->getArgument( 0 )->integer;
	// lock until un-switched, or switched to something else.
	if( currentlySelectedGroup )
		currentlySelectedGroup->setWeaponLockForGroup( weaponSlot, LOCKED_PERMANENTLY );

	return true;
}

bool GameLogic::onSetMineClearingDetail(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	if( currentlySelectedGroup )
	{
		currentlySelectedGroup->setMineClearingDetail(true);
	}

	return true;
}

bool GameLogic::onEnableRetaliationMode(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);

#if RETAIL_COMPATIBLE_CRC
	(void)msgPlayer;
	//Logically turns on or off retaliation mode for a specified player.
	const Int playerIndex = msg->getArgument( 0 )->integer;
	const Bool enableRetaliation = msg->getArgument( 1 )->boolean;

	Player *player = ThePlayerList->getNthPlayer( playerIndex );
	if( player )
	{
		DEBUG_ASSERTCRASH(player == msgPlayer,
			("Retaliation mode of player '%ls' was illegally set by player '%ls'. Before: '%d', after: '%d'.",
				player->getPlayerDisplayName().str(), msgPlayer->getPlayerDisplayName().str(),
				player->isLogicalRetaliationModeEnabled(), enableRetaliation) );

		player->setLogicalRetaliationModeEnabled( enableRetaliation );
	}
#else
	// TheSuperHackers @fix stephanmeesters 08/03/2026 Ensure that players can only set their own retaliation mode.
	const Bool enableRetaliation = msg->getArgument( 0 )->boolean;
	msgPlayer->setLogicalRetaliationModeEnabled( enableRetaliation );
#endif

	return true;
}

bool GameLogic::onDoWeaponAtLocation(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	WeaponSlotType weaponSlot = (WeaponSlotType)msg->getArgument( 0 )->integer;
	Coord3D targetLoc = msg->getArgument( 1 )->location;
	Int maxShotsToFire = msg->getArgument( 2 )->integer;

	// issue command for either single object or for selected group
	if( currentlySelectedGroup )
	{
			// lock it just till the weapon is empty or the attack is "done"
		if (currentlySelectedGroup->setWeaponLockForGroup( weaponSlot, LOCKED_TEMPORARILY ))
			currentlySelectedGroup->groupAttackPosition( &targetLoc, maxShotsToFire, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onDoSpecialPower(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	// first argument is the special power ID
	UnsignedInt specialPowerID = msg->getArgument( 0 )->integer;

	// Command button options -- special power may care about variance options
	UnsignedInt options = msg->getArgument( 1 )->integer;

	// check for possible specific source, ignoring selection.
	ObjectID sourceID = msg->getArgument(2)->objectID;
	Object* source = findObjectByID(sourceID);
	if (source != nullptr)
	{
#if !RETAIL_COMPATIBLE_CRC
		// TheSuperHackers @fix stephanmeesters 01/03/2026 Validate the origin of the source object
		Player *msgPlayer = getMessagePlayer(msg);
		if ( source->getControllingPlayer() != msgPlayer )
		{
			DEBUG_CRASH( ("MSG_DO_SPECIAL_POWER: Player '%ls' attempted to control the object '%s' owned by player '%ls'.",
					msgPlayer->getPlayerDisplayName().str(),
					source->getTemplate()->getName().str(),
					source->getControllingPlayer()->getPlayerDisplayName().str()) );
			return false;
		}
#endif

		AIGroupPtr theGroup = TheAI->createGroup();
		theGroup->add(source);
		theGroup->groupDoSpecialPower( specialPowerID, options );
#if RETAIL_COMPATIBLE_AIGROUP
		TheAI->destroyGroup(theGroup);
#else
		theGroup->removeAll();
#endif
	}
	else
	{
		//Use the selected group!
		if( currentlySelectedGroup )
		{
			currentlySelectedGroup->groupDoSpecialPower( specialPowerID, options );
		}
	}

	return true;
}

bool GameLogic::onDoSpecialPowerAtLocation(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	const Bool hasAngle = msg->getArgumentCount() >= 6;
	Int argumentIndex = 0;

	// first argument is the special power ID
	UnsignedInt specialPowerID = msg->getArgument( argumentIndex++ )->integer;

	// Location argument 2 is destination
	Coord3D targetCoord = msg->getArgument( argumentIndex++ )->location;

	// Angle argument 3 is the orientation of the special power (if applicable)
	Real angle = hasAngle ? msg->getArgument( argumentIndex++ )->real : INVALID_ANGLE;

	// Object in way -- if applicable (some specials care, others don't)
	ObjectID objectID = msg->getArgument( argumentIndex++ )->objectID;
	Object *objectInWay = findObjectByID( objectID );

	// Command button options -- special power may care about variance options
	UnsignedInt options = msg->getArgument( argumentIndex++ )->integer;

	// check for possible specific source, ignoring selection.
	ObjectID sourceID = msg->getArgument( argumentIndex++ )->objectID;
	Object* source = findObjectByID( sourceID );
	if (source != nullptr)
	{
#if !RETAIL_COMPATIBLE_CRC
		// TheSuperHackers @fix stephanmeesters 01/03/2026 Validate the origin of the source object
		Player *msgPlayer = getMessagePlayer(msg);
		if ( source->getControllingPlayer() != msgPlayer )
		{
			DEBUG_CRASH( ("MSG_DO_SPECIAL_POWER_AT_LOCATION: Player '%ls' attempted to control the object '%s' owned by player '%ls'.",
					msgPlayer->getPlayerDisplayName().str(),
					source->getTemplate()->getName().str(),
					source->getControllingPlayer()->getPlayerDisplayName().str()) );
			return false;
		}
#endif

		AIGroupPtr theGroup = TheAI->createGroup();
		theGroup->add(source);
		theGroup->groupDoSpecialPowerAtLocation( specialPowerID, &targetCoord, angle, objectInWay, options );
#if RETAIL_COMPATIBLE_AIGROUP
		TheAI->destroyGroup(theGroup);
#else
		theGroup->removeAll();
#endif
	}
	else
	{
		//Use the selected group!
		if( currentlySelectedGroup )
		{
			currentlySelectedGroup->groupDoSpecialPowerAtLocation( specialPowerID, &targetCoord, angle, objectInWay, options );
		}
	}

	return true;
}

bool GameLogic::onDoSpecialPowerAtObject(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{

	// first argument is the special power ID
	UnsignedInt specialPowerID = msg->getArgument( 0 )->integer;

	// argument 2 is target object
	ObjectID targetID = msg->getArgument(1)->objectID;
	Object *target = findObjectByID( targetID );
	if( !target )
	{
		return false;
	}

	// Command button options -- special power may care about variance options
	UnsignedInt options = msg->getArgument( 2 )->integer;

	// check for possible specific source, ignoring selection.
	ObjectID sourceID = msg->getArgument(3)->objectID;
	Object* source = findObjectByID(sourceID);
	if (source != nullptr)
	{
#if !RETAIL_COMPATIBLE_CRC
		// TheSuperHackers @fix stephanmeesters 01/03/2026 Validate the origin of the source object
		Player *msgPlayer = getMessagePlayer(msg);
		if ( source->getControllingPlayer() != msgPlayer )
		{
			DEBUG_CRASH( ("MSG_DO_SPECIAL_POWER_AT_OBJECT: Player '%ls' attempted to control the object '%s' owned by player '%ls'.",
					msgPlayer->getPlayerDisplayName().str(),
					source->getTemplate()->getName().str(),
					source->getControllingPlayer()->getPlayerDisplayName().str()) );
			return false;
		}
#endif

		AIGroupPtr theGroup = TheAI->createGroup();
		theGroup->add(source);
		theGroup->groupDoSpecialPowerAtObject( specialPowerID, target, options );
#if RETAIL_COMPATIBLE_AIGROUP
		TheAI->destroyGroup(theGroup);
#else
		theGroup->removeAll();
#endif
	}
	else
	{
		if( currentlySelectedGroup )
		{
			currentlySelectedGroup->groupDoSpecialPowerAtObject( specialPowerID, target, options );
		}
	}
	return true;
}

bool GameLogic::onDoAttackmoveto(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Coord3D dest = msg->getArgument( 0 )->location;

	if (currentlySelectedGroup)
	{
		currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
		currentlySelectedGroup->groupAttackMoveToPosition( &dest, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onDoForcemoveto(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Coord3D dest = msg->getArgument( 0 )->location;

	if (currentlySelectedGroup)
	{
		currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
		currentlySelectedGroup->groupMoveToPosition( &dest, false, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onDoMoveto(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Coord3D dest = msg->getArgument( 0 )->location;

	if( currentlySelectedGroup )
	{
		//DEBUG_LOG(("GameLogicDispatch - got a MSG_DO_MOVETO command"));
		currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
		// OpenCNC (IDA round 14, 14.6.1): several units of Red Alert 3's: its auto formation
		if (msg->getType() != GameMessage::MSG_DO_MOVETO || !ra3AutoFormationMove( this, dest, FALSE, currentlySelectedGroup ))
		currentlySelectedGroup->groupMoveToPosition( &dest, false, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onAddWaypoint(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Coord3D dest = msg->getArgument( 0 )->location;

	if( currentlySelectedGroup )
	{
		//DEBUG_LOG(("GameLogicDispatch - got a MSG_DO_MOVETO command"));
		currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
		currentlySelectedGroup->groupMoveToPosition( &dest, true, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onDoGuardPosition(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Coord3D loc = msg->getArgument( 0 )->location;
	GuardMode gm = (GuardMode)msg->getArgument( 1 )->integer;
	if (currentlySelectedGroup)
	{
		currentlySelectedGroup->groupGuardPosition(&loc, gm, CMD_FROM_PLAYER);
	}

	return true;
}

bool GameLogic::onDoGuardObject(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object* obj = findObjectByID( msg->getArgument( 0 )->objectID );
	if (!obj)
		return false;

	GuardMode gm = (GuardMode)msg->getArgument( 1 )->integer;
	if (currentlySelectedGroup)
	{
		currentlySelectedGroup->groupGuardObject(obj, gm, CMD_FROM_PLAYER);
	}

	return true;
}

bool GameLogic::onDoStop(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	if (currentlySelectedGroup)
	{
		currentlySelectedGroup->groupIdle(CMD_FROM_PLAYER);
	}

	return true;
}

bool GameLogic::onDoScatter(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	if (currentlySelectedGroup)
	{
		currentlySelectedGroup->groupScatter(CMD_FROM_PLAYER);
	}

	return true;
}

bool GameLogic::onCreateFormation(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	if (currentlySelectedGroup)
	{
		currentlySelectedGroup->groupCreateFormation(CMD_FROM_PLAYER);
	}

	return true;
}

bool GameLogic::onClearIngamePopupMessage(MAYBE_UNUSED GameMessage *msg)
{
	if( TheInGameUI )
	{
		TheInGameUI->clearPopupMessageData();
	}

	return true;
}

bool GameLogic::onDoCheer(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	//All selected units play cheer animation.
	if( currentlySelectedGroup )
	{
		currentlySelectedGroup->groupCheer( CMD_FROM_PLAYER );
	}

	return true;
}

#if defined(RTS_DEBUG) || defined (_ALLOW_DEBUG_CHEATS_IN_RELEASE)

bool GameLogic::onDebugKillSelection(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	//All selected units die
	if( currentlySelectedGroup )
	{
		const VecObjectID& selectedObjects = currentlySelectedGroup->getAllIDs();
		for (VecObjectID::const_iterator it = selectedObjects.begin(); it != selectedObjects.end(); ++it)
		{
			Object *obj = findObjectByID(*it);
			if (obj)
			{
				obj->kill();
			}
		}
	}

	return true;
}

bool GameLogic::onDebugHurtObject(MAYBE_UNUSED GameMessage *msg)
{
	Object* objToHurt = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
	if (objToHurt)
	{
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = DEATH_NORMAL;
		damageInfo.in.m_sourceID = INVALID_ID;
		damageInfo.in.m_amount = objToHurt->getBodyModule()->getMaxHealth() / 10.0f;
		objToHurt->attemptDamage( &damageInfo );
	}

	return true;
}

bool GameLogic::onDebugKillObject(MAYBE_UNUSED GameMessage *msg)
{
	Object* objToHurt = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
	if (objToHurt)
	{
		objToHurt->kill();
	}

	return true;
}

#endif

bool GameLogic::onEnter(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *enter = findObjectByID( msg->getArgument( 1 )->objectID );

	// sanity
	if( enter == nullptr )
		return false;

	if( currentlySelectedGroup )
	{
		currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
		currentlySelectedGroup->groupEnter( enter, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onExit(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Player *msgPlayer = getMessagePlayer(msg);
	Object *objectWantingToExit = findObjectByID( msg->getArgument( 0 )->objectID );
#if RETAIL_COMPATIBLE_AIGROUP
	Object *objectContainingExiter = getSingleObjectFromSelection(currentlySelectedGroup);
#else
	Object *objectContainingExiter = getSingleObjectFromSelection(currentlySelectedGroup.Peek());
#endif

	// sanity
	if( objectWantingToExit == nullptr )
		return false;

	if( objectContainingExiter == nullptr )
		return false;

	// sanity, the player must actually control this object
	if( objectWantingToExit->getControllingPlayer() != msgPlayer )
		return false;

	objectWantingToExit->releaseWeaponLock(LOCKED_TEMPORARILY);	// release any temporary locks.

	// exit whatever objectWantingToExit is INSIDE of
	AIUpdateInterface *ai = objectWantingToExit->getAIUpdateInterface();
	if( ai )
		ai->aiExit( objectContainingExiter, CMD_FROM_PLAYER );
	// Just like Enter, Exit needs to know the thing to exit.  This can no longer be assumed because of the Tunnel system.
	// If you do not specify the thing to Exit, it will Exit the thing it thinks it is in.  For a tunnel network,
	// that will be the specific Tunnel it entered.  (Scripts can talk directly to the guy to say Get Out Regardless)

	return true;
}

bool GameLogic::onEvacuate(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	// issue command for either single object or for selected group
	//	AIGroup *group = TheAI->findGroup( *selectedGroupID );
	if( currentlySelectedGroup )
	{
		//Coord3D pos;
		//Bool hasArgs = FALSE;
		//hasArgs = (msg->getArgumentCount() > 0);

		//if (hasArgs)
		//	pos = msg->getArgument(0)->location;

		currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.

		// evacuate message is for the selected group
		//if (hasArgs)
		//	currentlySelectedGroup->groupMoveToAndEvacuate( &pos, CMD_FROM_PLAYER );
		//else
		currentlySelectedGroup->groupEvacuate( CMD_FROM_PLAYER );

		// no, this is bad, don't do here, do when POSTING message
		//			pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_EVACUATE );
	}

	return true;
}

bool GameLogic::onExecuteRailedTransport(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	// issue command to currently selected objects
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupExecuteRailedTransport( CMD_FROM_PLAYER );

	return true;
}

bool GameLogic::onInternetHack(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
//			ObjectID sourceID = msg->getArgument( 0 )->objectID;
	if( currentlySelectedGroup )
	{
		currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
		currentlySelectedGroup->groupHackInternet( CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onGetRepaired(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *repairDepot = findObjectByID( msg->getArgument( 0 )->objectID );

	// sanity
	if( repairDepot == nullptr )
		return false;

	// tell the currently selected group to go get repaired
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupGetRepaired( repairDepot, CMD_FROM_PLAYER );

	return true;
}

bool GameLogic::onDock(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *dockBuilding = findObjectByID( msg->getArgument( 0 )->objectID );

	// sanity
	if( dockBuilding == nullptr )
		return false;

	// tell the currently selected group to go get repaired
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupDock( dockBuilding, CMD_FROM_PLAYER );

	return true;
}

bool GameLogic::onGetHealed(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *healDest = findObjectByID( msg->getArgument( 0 )->objectID );

	// sanity
	if( healDest == nullptr )
		return false;

	// tell the currently selected group to enter the building for healing
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupGetHealed( healDest, CMD_FROM_PLAYER );

	return true;
}

bool GameLogic::onDoRepair(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *repairTarget = findObjectByID( msg->getArgument( 0 )->objectID );

	// sanity
	if( repairTarget == nullptr )
		return false;

	//
	// tell the currently selected group of objects to go repair the target object, note
	// that only one of them will actually go ahead and do the repair
	//
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupRepair( repairTarget, CMD_FROM_PLAYER );

	return true;
}

bool GameLogic::onResumeConstruction(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *constructTarget = findObjectByID( msg->getArgument( 0 )->objectID );

	// sanity
	if( constructTarget == nullptr )
		return false;

	//
	// tell the currently selected group of objects to resume construction on
	// the target object, note that only one of them will go off and resume construction
	// on the target
	//
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupResumeConstruction( constructTarget, CMD_FROM_PLAYER );

	// no, this is bad, don't do here, do when POSTING message
	//		pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), msg->getType() );

	return true;
}

bool GameLogic::onDoSpecialPowerOverrideDestination(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{

	const Coord3D *loc = &msg->getArgument( 0 )->location;
	SpecialPowerType spType = (SpecialPowerType)msg->getArgument( 1 )->integer;

	ObjectID sourceID = msg->getArgument(2)->objectID;
	Object* source = findObjectByID(sourceID);

	if (source != nullptr)
	{
#if !RETAIL_COMPATIBLE_CRC
		// TheSuperHackers @fix stephanmeesters 01/03/2026 Validate the origin of the source object
		Player *msgPlayer = getMessagePlayer(msg);
		if ( source->getControllingPlayer() != msgPlayer )
		{
			DEBUG_CRASH( ("MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION: Player '%ls' attempted to control the object '%s' owned by player '%ls'.",
					msgPlayer->getPlayerDisplayName().str(),
					source->getTemplate()->getName().str(),
					source->getControllingPlayer()->getPlayerDisplayName().str()) );
			return false;
		}
#endif

		AIGroupPtr theGroup = TheAI->createGroup();
		theGroup->add(source);
		theGroup->groupOverrideSpecialPowerDestination( spType, loc, CMD_FROM_PLAYER );
#if RETAIL_COMPATIBLE_AIGROUP
		TheAI->destroyGroup(theGroup);
#else
		theGroup->removeAll();
#endif
	}
	else
	{
		if( currentlySelectedGroup )
		{
			currentlySelectedGroup->groupOverrideSpecialPowerDestination( spType, loc, CMD_FROM_PLAYER );
		}
	}

	return true;
}

bool GameLogic::onDoAttackObject(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *enemy = findObjectByID( msg->getArgument( 0 )->objectID );

	// Check enemy, as it is possible that he died this frame.
	if (enemy)
	{
		if (currentlySelectedGroup)
		{
			currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
			currentlySelectedGroup->groupAttackObject( enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
		}
	}

	return true;
}

bool GameLogic::onDoForceAttackObject(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *enemy = findObjectByID( msg->getArgument( 0 )->objectID );

	// Check enemy, as it is possible that he died this frame.
	if (enemy)
	{
		if (currentlySelectedGroup)
		{
			currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
			currentlySelectedGroup->groupForceAttackObject( enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
		}
	}

	return true;
}

bool GameLogic::onDoForceAttackGround(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	const Coord3D *pos = &msg->getArgument( 0 )->location;

	if (currentlySelectedGroup)
	{
		/////////////////////////////////////////////////////////////////////
		//Lorenzen sez: unclear, yet how to solve this for all cases
		//Kris: This code was added to allow the toxin tractor to force attack
		//      while contaminating. When this change was made, it was causing
		//      rangers and scud launchers to reset to primary weapon mode whenever
		//      force attacking while not idle. I fixed this by enforcing the
		//      temporary and permanent modes that are already set when attempting
		//      the new lock. In this case, the temp lock attempt will fail whenever
		//      a permanent lock is in effect, thus fixing the ranger and scud and
		//      allowing the tox tractor to work as well.
		const char *banzaiOverrideOld = GGC_LOGIC_ENV("GGC_RA3_BANZAI_GROUND_OVERRIDE_OLD");
		const Bool ra3NoPrimaryGroundLock = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(banzaiOverrideOld != nullptr && banzaiOverrideOld[0] == '1');
		Bool forceAttackRequiresPrimaryWeapon = !ra3NoPrimaryGroundLock && !currentlySelectedGroup->isIdle();
		if ( forceAttackRequiresPrimaryWeapon )
		{
			currentlySelectedGroup->setWeaponLockForGroup( PRIMARY_WEAPON, LOCKED_TEMPORARILY );
			currentlySelectedGroup->groupAttackPosition( pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
			currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);
		}
		else
		///////////////////////////////////////////////////////////////////
		{
			currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);
			currentlySelectedGroup->groupAttackPosition( pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
		}
	}

	return true;
}

bool GameLogic::onQueueUpgrade(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	const UpgradeTemplate *upgradeT = TheUpgradeCenter->findUpgradeByKey( (NameKeyType)(msg->getArgument( 1 )->integer) );
	if (!upgradeT)	// sanity
		return false;

	if (currentlySelectedGroup)
		currentlySelectedGroup->queueUpgrade( upgradeT );

	return true;
}

bool GameLogic::onCancelUpgrade(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Player *msgPlayer = getMessagePlayer(msg);

#if RETAIL_COMPATIBLE_AIGROUP
	Object *producer = getSingleObjectFromSelection(currentlySelectedGroup);
#else
	Object *producer = getSingleObjectFromSelection(currentlySelectedGroup.Peek());
#endif
	const UpgradeTemplate *upgradeT = TheUpgradeCenter->findUpgradeByKey( (NameKeyType)(msg->getArgument( 0 )->integer) );

	// sanity
	if( producer == nullptr || upgradeT == nullptr )
		return false;

	// the player must actually control the producer object
	if( producer->getControllingPlayer() != msgPlayer )
		return false;

	// producer must have a production update
	ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
	if( pu == nullptr )
		return false;

	// cancel the upgrade
	pu->cancelUpgrade( upgradeT );

	return true;
}

bool GameLogic::onQueueUnitCreate(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
#if RETAIL_COMPATIBLE_AIGROUP
	Object *producer = getSingleObjectFromSelection(currentlySelectedGroup);
#else
	Object *producer = getSingleObjectFromSelection(currentlySelectedGroup.Peek());
#endif
	const ThingTemplate *whatToCreate;
	ProductionID productionID;

	// get data from the message
	whatToCreate = TheThingFactory->findByTemplateID( msg->getArgument( 0 )->integer );
	productionID = (ProductionID)msg->getArgument( 1 )->integer;

	// sanity
	if ( producer == nullptr || whatToCreate == nullptr )
		return false;

	// get the production interface for the producer
	ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
	if( pu == nullptr )
	{
		DEBUG_CRASH( ("MSG_QUEUE_UNIT_CREATE: Producer '%s' doesn't have a unit production interface",
													producer->getTemplate()->getName().str()) );
		return false;
	}

	// queue the build
	pu->queueCreateUnit( whatToCreate, productionID );

	return true;
}

bool GameLogic::onCancelUnitCreate(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Player *msgPlayer = getMessagePlayer(msg);

#if RETAIL_COMPATIBLE_AIGROUP
	Object *producer = getSingleObjectFromSelection(currentlySelectedGroup);
#else
	Object *producer = getSingleObjectFromSelection(currentlySelectedGroup.Peek());
#endif
	ProductionID productionID = (ProductionID)msg->getArgument( 0 )->integer;

	// sanity
	if( producer == nullptr )
		return false;

	// sanity, the player must control the producer
	if( producer->getControllingPlayer() != msgPlayer )
		return false;

	// get the unit production interface
	ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
	if( pu == nullptr )
		return false;

	// cancel the production
	pu->cancelUnitCreate( productionID );

	return true;
}

bool GameLogic::onDozerConstruct(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	const ThingTemplate *place;
	Coord3D loc;
	Real angle;

	// get player, what to place, and location
#if RETAIL_COMPATIBLE_AIGROUP
	Object *constructorObject = getSingleObjectFromSelection(currentlySelectedGroup);
#else
	Object *constructorObject = getSingleObjectFromSelection(currentlySelectedGroup.Peek());
#endif
	place = TheThingFactory->findByTemplateID( msg->getArgument( 0 )->integer );
	loc = msg->getArgument( 1 )->location;
	angle = msg->getArgument( 2 )->real;

	if( place == nullptr || constructorObject == nullptr )
		return false;  //These are not crashes, as the object may have died before this message came in

	if( msg->getType() == GameMessage::MSG_DOZER_CONSTRUCT )
	{
		TheBuildAssistant->buildObjectNow( constructorObject, place, &loc, angle,
																				constructorObject->getControllingPlayer() );
	}
	else
	{
		Coord3D locEnd;

		// get the end of the line location in the world
		locEnd = msg->getArgument( 3 )->location;

		// place the line of structures, the end location being present will make it happen
		TheBuildAssistant->buildObjectLineNow( constructorObject, place, &loc, &locEnd, angle,
																						constructorObject->getControllingPlayer() );
	}

	// place the sound for putting a building down

	static AudioEventRTS placeBuilding("PlaceBuilding");
	placeBuilding.setObjectID(constructorObject->getID());
	TheAudio->addAudioEvent( &placeBuilding );

	// no, this is bad, don't do here, do when POSTING message
	//		pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), msg->getType() );

	return true;
}

bool GameLogic::onDozerCancelConstruct(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Player *msgPlayer = getMessagePlayer(msg);

	// get the building to cancel construction on
#if RETAIL_COMPATIBLE_AIGROUP
	Object *building = getSingleObjectFromSelection(currentlySelectedGroup);
#else
	Object *building = getSingleObjectFromSelection(currentlySelectedGroup.Peek());
#endif
	if( building == nullptr )
		return false;

	// the player sending this message must actually control this building
	if( building->getControllingPlayer() != msgPlayer )
		return false;

	// Check to make sure it is actually under construction
	if( !building->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) )
		return false;

	// OK, refund the money to the player, unless it is a rebuilding Hole.
	if( !building->testStatus(OBJECT_STATUS_RECONSTRUCTING))
	{
		Money *money = msgPlayer->getMoney();
		UnsignedInt amount = building->getTemplate()->calcCostToBuild( msgPlayer );
		money->deposit( amount, TRUE, FALSE );
	}

	//
	// Destroy the building ... killing the
	// building will automatically cause the dozer also cancel its own building
	// behavior and it will go on its merry way doing other assigned tasks
	//
	building->kill();

	return true;
}

bool GameLogic::onSell(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	// use the selected group
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupSell( CMD_FROM_PLAYER );

	return true;
}

bool GameLogic::onToggleOvercharge(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	// use the selected group
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupToggleOvercharge( CMD_FROM_PLAYER );

	return true;
}

#ifdef ALLOW_SURRENDER

bool GameLogic::onDoSurrender(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	//All selected units surrender
	if( currentlySelectedGroup )
	{
		Object* objWeSurrenderedTo = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
		Bool surrender = msg->getArgument( 1 )->boolean;
		currentlySelectedGroup->groupSurrender( objWeSurrenderedTo, surrender, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onPickUpPrisoner(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	Object *prisoner = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

	if( prisoner )
	{
		// use selected group
		if( currentlySelectedGroup )
			currentlySelectedGroup->groupPickUpPrisoner( prisoner, CMD_FROM_PLAYER );
	}

	return true;
}

bool GameLogic::onReturnToPrison(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	// use selected group
	if( currentlySelectedGroup )
		currentlySelectedGroup->groupReturnToPrison( nullptr, CMD_FROM_PLAYER );

	return true;
}

#endif

bool GameLogic::onCreateSelectedGroup(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);
	Bool createNewGroup = msg->getArgument( 0 )->boolean;
	Bool firstObject = TRUE;
	std::vector<ObjectID> squads;	///< (1.3.4) the squads selected by this message

	for (Int i = 1; i < msg->getArgumentCount(); ++i) {
		Object *obj = findObjectByID( msg->getArgument( i )->objectID );
		if (!obj) {
			continue;
		}

		// OpenCNC (multi-game 1.3.4): a Command & Conquer 3 squad's member is selected as its squad, each squad once
		// (an order to a member alone would take it out of its squad's formation). The interface sends the squads; this
		// is for whatever else names a member (a script, a scenario's messages). Only these games' squads have the
		// modules: nothing else changes.
		if (TheGlobalData->m_ra3Only)
		{
			if (Object *squad = CC3HordeMemberUpdate::squadOf(obj))
				obj = squad;
			if (CC3HordeContain::of(obj))
			{
				if (std::find(squads.begin(), squads.end(), obj->getID()) != squads.end())
					continue;
				squads.push_back(obj->getID());
			}
		}

		selectObject(obj, createNewGroup && firstObject, msgPlayer->getPlayerMask());
		firstObject = FALSE;
	}

	return true;
}

bool GameLogic::onRemoveFromSelectedGroup(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);

	for (Int i = 0; i < msg->getArgumentCount(); ++i) {
		ObjectID objID = msg->getArgument(i)->objectID;
		Object *objToRemove = findObjectByID(objID);
		if (!objToRemove) {
			continue;
		}

		// OpenCNC (multi-game 1.3.4): a squad's member: its squad
		if (TheGlobalData->m_ra3Only)
			if (Object *squad = CC3HordeMemberUpdate::squadOf(objToRemove))
				objToRemove = squad;

		deselectObject(objToRemove, msgPlayer->getPlayerMask());
	}

	return true;
}

bool GameLogic::onDestroySelectedGroup(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);
	msgPlayer->setCurrentlySelectedAIGroup(nullptr);

	return true;
}

bool GameLogic::onPlaceBeacon(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);

	if (msgPlayer->getPlayerTemplate() == nullptr)
		return false;

	Coord3D pos = msg->getArgument( 0 )->location;
	Region3D r;
	TheTerrainLogic->getExtent(&r);
	if (!r.containsWithin(pos.asCoord2D()))
		pos = TheTerrainLogic->findClosestEdgePoint(&pos);
	const ThingTemplate *thing = TheThingFactory->findTemplate( msgPlayer->getPlayerTemplate()->getBeaconTemplate() );

	if (thing && !TheVictoryConditions->hasSinglePlayerBeenDefeated(msgPlayer))
	{
		// how many does this player have active?
		Int count;
		msgPlayer->countObjectsByThingTemplate( 1, &thing, false, &count );
		DEBUG_LOG(("Player already has %d beacons active", count));
		if (count >= TheMultiplayerSettings->getMaxBeaconsPerPlayer())
		{
			if (msgPlayer == ThePlayerList->getLocalPlayer())
			{
				// tell the user
				TheInGameUI->message( TheGameText->fetch("GUI:TooManyBeacons") );

				// play a sound
				static AudioEventRTS aSound("BeaconPlacementFailed");
				aSound.setPosition(&pos);
				aSound.setPlayerIndex(msgPlayer->getPlayerIndex());
				TheAudio->addAudioEvent(&aSound);
			}

			return false;
		}
		Object *object = TheThingFactory->newObject( thing, msgPlayer->getDefaultTeam() );
		object->setPosition( &pos );
		object->setProducer(nullptr);

		if (msgPlayer->getRelationship( ThePlayerList->getLocalPlayer()->getDefaultTeam() ) == ALLIES || ThePlayerList->getLocalPlayer()->isPlayerObserver())
		{
			// tell the user
			UnicodeString s;
			s.format(TheGameText->fetch("GUI:BeaconPlaced"), msgPlayer->getPlayerDisplayName().str());
			TheInGameUI->message( s );

			// play a sound
			static AudioEventRTS aSound("BeaconPlaced");
			aSound.setPlayerIndex(msgPlayer->getPlayerIndex());
			aSound.setPosition(&pos);
			TheAudio->addAudioEvent(&aSound);

			// beacons are a rare event; play a nifty radar event thingy
			TheRadar->createEvent( object->getPosition(), RADAR_EVENT_INFORMATION );

			if (ThePlayerList->getLocalPlayer()->getRelationship(msgPlayer->getDefaultTeam()) == ALLIES)
				TheEva->setShouldPlay(EVA_BeaconDetected);

			TheControlBar->markUIDirty(); // check if we should grey out the button
		}
		else
		{

			Int updateCount = 0;
			static NameKeyType nameKeyClientUpdate = NAMEKEY("BeaconClientUpdate");
			ClientUpdateModule ** clientModules = object->getDrawable()->getClientUpdateModules();
			if (clientModules)
			{
				while (*clientModules)
				{
					if ((*clientModules)->getModuleNameKey() == nameKeyClientUpdate)
					{
						(*(BeaconClientUpdate **)clientModules)->hideBeacon();
						++updateCount;
					}

					++clientModules;
				}
			}
			DEBUG_ASSERTCRASH(updateCount == 1, ("Saw %d update modules for the beacon!", updateCount));

		}
	}
	else
	{
		// tell the user
		TheInGameUI->message( TheGameText->fetch("GUI:BeaconPlacementFailed") );

		// play a sound
		static AudioEventRTS aSound("BeaconPlacementFailed");
		aSound.setPosition(&pos);
		aSound.setPlayerIndex(msgPlayer->getPlayerIndex());
		TheAudio->addAudioEvent(&aSound);
	}

	return true;
}

bool GameLogic::onRemoveBeacon(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);
	AIGroupPtr allSelectedObjects = TheAI->createGroup();
#if RETAIL_COMPATIBLE_AIGROUP
	msgPlayer->getCurrentSelectionAsAIGroup(allSelectedObjects); // need to act on all objects, so we can hide teammates' beacons.
#else
	msgPlayer->getCurrentSelectionAsAIGroup(allSelectedObjects.Peek()); // need to act on all objects, so we can hide teammates' beacons.
#endif
	if( allSelectedObjects )
	{
		const VecObjectID& selectedObjects = allSelectedObjects->getAllIDs();
		for (VecObjectID::const_iterator it = selectedObjects.begin(); it != selectedObjects.end(); ++it)
		{
			Object *beacon = findObjectByID(*it);
			if (beacon)
			{
				// TheSuperHackers @bugfix Prevent runtime crashing when a beacon is no longer associated with an initialized player.
				const PlayerTemplate *playerTemplate = beacon->getControllingPlayer()->getPlayerTemplate();
				if (!playerTemplate)
					continue;

				const ThingTemplate *thing = TheThingFactory->findTemplate( playerTemplate->getBeaconTemplate() );
				if (thing && thing->isEquivalentTo(beacon->getTemplate()))
				{
					if (beacon->getControllingPlayer() == msgPlayer)
					{
						destroyObject(beacon); // the owner is telling it to go away.  such is life.

						TheControlBar->markUIDirty(); // check if we should un-grey out the button
					}
					else if (msgPlayer == ThePlayerList->getLocalPlayer())
					{
						Drawable *beaconDrawable = beacon->getDrawable();
						if (beaconDrawable)
						{

							static NameKeyType nameKeyClientUpdate = NAMEKEY("BeaconClientUpdate");
							ClientUpdateModule ** clientModules = beaconDrawable->getClientUpdateModules();
							if (clientModules)
							{
								while (*clientModules)
								{
									if ((*clientModules)->getModuleNameKey() == nameKeyClientUpdate)
										(*(BeaconClientUpdate **)clientModules)->hideBeacon();

									++clientModules;
								}
							}
						}
					}
				}
			}
		}
#if RETAIL_COMPATIBLE_AIGROUP
		if (allSelectedObjects->isEmpty())
		{
			TheAI->destroyGroup(allSelectedObjects);
			allSelectedObjects = nullptr;
		}
#endif
	}

	return true;
}

bool GameLogic::onSetBeaconText(MAYBE_UNUSED GameMessage *msg, AIGroupPtr &currentlySelectedGroup)
{
	if( currentlySelectedGroup )
	{
		const VecObjectID& selectedObjects = currentlySelectedGroup->getAllIDs();
		for (VecObjectID::const_iterator it = selectedObjects.begin(); it != selectedObjects.end(); ++it)
		{
			Object *beacon = findObjectByID(*it);
			if (beacon)
			{
				Drawable *beaconDrawable = beacon->getDrawable();
				if (beaconDrawable)
				{
					UnicodeString s;
					for( int i=0; i<msg->getArgumentCount(); i++ )
					{
						s.concat( msg->getArgument(i)->wChar );
					}

					if (s.isEmpty())
						beaconDrawable->clearCaptionText();
					else
						beaconDrawable->setCaptionText(s);
				}
			}
		}
	}

	return true;
}

bool GameLogic::onSelfDestruct(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);

	if (msg->getArgument(0)->boolean)
	{
		// transfer control to any living ally
		Int i=0;
		for (; i<ThePlayerList->getPlayerCount(); ++i)
		{
			if (i != msgPlayer->getPlayerIndex())
			{
				Player *otherPlayer = ThePlayerList->getNthPlayer(i);
				if (msgPlayer->getRelationship(otherPlayer->getDefaultTeam()) == ALLIES &&
					otherPlayer->getRelationship(msgPlayer->getDefaultTeam()) == ALLIES)
				{
					if (TheVictoryConditions->hasSinglePlayerBeenDefeated(otherPlayer))
						continue;

					// a living ally!  hooray!
					otherPlayer->transferAssetsFromThat(msgPlayer);
					msgPlayer->killPlayer(); // just to be safe (and to kill beacons etc that don't transfer)
					break;
				}
			}
		}
		if (i == ThePlayerList->getPlayerCount())
		{
			// didn't find any allies.  die, loner!
			msgPlayer->killPlayer();
		}
	}
	else
	{
		msgPlayer->killPlayer();
	}

	// There is no reason to do any notification here, it now takes place in the victory conditions.
	// bonehead.

	return true;
}

bool GameLogic::onSetReplayCamera(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);

	if (TheRecorder->isPlaybackMode() && TheGlobalData->m_useCameraInReplay && TheControlBar->getObserverLookAtPlayer() == msgPlayer)
	{
		if (TheTacticalView->isCameraMovementFinished())
		{
			const Coord3D pos = msg->getArgument( 0 )->location;
			const Real angle = msg->getArgument( 1 )->real;
			const Real pitch = msg->getArgument( 2 )->real;
			const Real zoom = msg->getArgument( 3 )->real;
			const Mouse::MouseCursor mouseCursor = static_cast<Mouse::MouseCursor>(msg->getArgument( 4 )->integer);
			const ICoord2D mousePos = msg->getArgument( 5 )->pixel;

			// TheSuperHackers @info Definitely call in user mode to ensure the camera operates with auto-zoom
			// over terrain elevations, because the Replay Camera does not store the absolute camera location,
			// but key parameters relative to the terrain height at the camera pivot.
			TheTacticalView->userSetPosition(pos);
			TheTacticalView->userSetAngle(angle);
			TheTacticalView->userSetPitch(pitch);
			TheTacticalView->userSetZoom(zoom);

			// TheSuperHackers @fix Make sure there is no scrolling ever.
			const Coord2D scroll = {0, 0};
			TheTacticalView->userScrollBy(&scroll);

			if (msg->getArgumentCount() >= 8)
			{
				// TheSuperHackers @feature Override all the settings above with real camera position and view direction.
				// This ensures that the camera looks EXACTLY like it was at the time of recording, no matter how the
				// View is configured or tweaked. Note that the above settings are still required to set regardless, because
				// when the replay camera is exited, then the pivot position and angles will be needed to build the camera
				// where it was left off.
				const Coord3D camPos = msg->getArgument( 6 )->location;
				const Coord3D camDir = msg->getArgument( 7 )->location;

				TheTacticalView->setUserControlled(false);
				TheTacticalView->set3DCameraLookAt(camPos, camDir, 0.0f);
			}

			// TheSuperHackers @fix Lock the new location to avoid user input from changing the camera in this frame.
			TheTacticalView->lockUserControlUntilFrame( getFrame() + 1 );

			if (!TheLookAtTranslator->hasMouseMovedRecently())
			{
				TheMouse->setCursor( mouseCursor );
				TheMouse->setPosition( mousePos.x, mousePos.y );
				TheLookAtTranslator->setCurrentPos( mousePos );
			}
		}
	}

	return true;
}

bool GameLogic::onCreateTeam(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);
	msgPlayer->processCreateTeamGameMessage(msg->getType() - GameMessage::MSG_CREATE_TEAM0, msg);

	return true;
}

bool GameLogic::onSelectTeam(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);
	msgPlayer->processSelectTeamGameMessage(msg->getType() - GameMessage::MSG_SELECT_TEAM0);

	return true;
}

bool GameLogic::onAddTeam(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);
	msgPlayer->processAddTeamGameMessage(msg->getType() - GameMessage::MSG_ADD_TEAM0);

	return true;
}

bool GameLogic::onLogicCrc(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);
	if (TheNetwork)
	{
		if (msgPlayer->getPlayerType() != PLAYER_HUMAN)
		{
			return false;
		}

		const Int slotIndex = ThePlayerList->getSlotIndex(msgPlayer->getPlayerIndex());
		if (slotIndex < 0 || !TheNetwork->isPlayerConnected(slotIndex))
		{
			return false;
		}

		if (msgPlayer->isLocalPlayer())
		{
#if defined(RTS_DEBUG)
			// don't even put this in release, cause someone might hack it.
			if (!TheDebugIgnoreSyncErrors)
			{
#endif
				m_shouldValidateCRCs = TRUE;
#if defined(RTS_DEBUG)
			}
#endif
		}

		UnsignedInt newCRC = msg->getArgument(0)->integer;
		//DEBUG_LOG(("Received CRC of %8.8X from %ls on frame %d", newCRC,
			//msgPlayer->getPlayerDisplayName().str(), m_frame));
		m_cachedCRCs[msgPlayer->getPlayerIndex()] = newCRC;
	}
	else if (TheRecorder && TheRecorder->isPlaybackMode())
	{
		UnsignedInt newCRC = msg->getArgument(0)->integer;
		//DEBUG_LOG(("Saw CRC of %X from player %d.  Our CRC is %X.  Arg count is %d",
			//newCRC, msgPlayer->getPlayerIndex(), getCRC(), msg->getArgumentCount()));

		TheRecorder->handleCRCMessage(newCRC, msgPlayer->getPlayerIndex(), (msg->getArgument(1)->boolean));
	}

	return true;
}

bool GameLogic::onPurchaseScience(MAYBE_UNUSED GameMessage *msg)
{
	Player *msgPlayer = getMessagePlayer(msg);
	if (!msgPlayer)
		return false;

	if (TheGlobalData && TheGlobalData->m_ra3Only)
	{
		const NameKeyType techKey = static_cast<NameKeyType>(msg->getArgument(0)->integer);
		const RA3PlayerTech *tech = (techKey != NAMEKEY_INVALID && TheRA3PlayerTechStore)
			? TheRA3PlayerTechStore->findPlayerTechByKey(techKey)
			: nullptr;
		if (!tech || !msgPlayer->getRA3PlayerTechManager())
			return false;
		msgPlayer->getRA3PlayerTechManager()->purchaseTech(tech);
		return true;
	}

	ScienceType science = (ScienceType)msg->getArgument( 0 )->integer;

	// sanity
	if( science == SCIENCE_INVALID )
		return false;

	msgPlayer->attemptToPurchaseScience(science);

	return true;
}
