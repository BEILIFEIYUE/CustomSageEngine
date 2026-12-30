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
// RA3ScriptsMore.cpp -- the rest of Red Alert 3's script conditions and actions the official maps use, written after ra3_1.12.game (12-25):
// the players' money, techs and kills, the skirmish computers' settings, facing and guarding, the mission's end, and what the interface and
// the camera are told. Each says the address of the original's. RA3Scripts.cpp asks here when its own tables have no such name.
// Only for the maps of Red Alert 3 and Uprising: the other games and the switches below go on to the older branches in RA3Scripts.cpp.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageGame.h"

#include "RA3ScriptsMore.h"

#include "Common/AudioAffect.h"
#include "Common/DataChunk.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/LogicSwitch.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3Player.h"
#include "Common/RA3Tutorial.h"
#include "Common/GameUtility.h"
#include "Common/SageAssetManager.h"
#include "Common/Team.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3GateOpenAndCloseBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/KWMetaGameData.h"
#include "GameLogic/KWMetaGameLogic.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/NetworkInterface.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace RA3Scripts
{

namespace
{

// ---- the parameters

template <class Node> const AsciiString &text(const Node *n, Int i)
{
	const RA3ScriptParameter *p = n->getParameter(i);
	return p != nullptr ? p->getString() : AsciiString::TheEmptyString;
}

template <class Node> Int whole(const Node *n, Int i)
{
	const RA3ScriptParameter *p = n->getParameter(i);
	return p != nullptr ? p->getInt() : 0;
}

template <class Node> Real real(const Node *n, Int i)
{
	const RA3ScriptParameter *p = n->getParameter(i);
	return p != nullptr ? p->getReal() : 0.0f;
}

template <class Node> Bool yes(const Node *n, Int i) { return whole(n, i) != 0; }

const Waypoint *waypoint(const AsciiString &name) { return TheTerrainLogic->getWaypointByName(name); }		// 0x85F680

// ---- the switches; each set to 1: these go on to the older branches, as before 12-25

Bool isNew(const char *oldSwitch)
{
	return (Sage::isRedAlert3Family() || Sage::tiberiumCampaignMissionsOn()) && !(oldSwitch != nullptr && oldSwitch[0] == '1');
}

Bool always() { return TRUE; }
/// several players for one name in what follows: each of them counts, or has it done to him
Bool severalOn() { return isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_SEVERAL_OLD")); }
/// the script events by their numbers, WAYPOINT_MODE_ENTERED from an order and not from the key
Bool eventsOn() { return isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_EVENT_OLD")); }
Bool faceOn() { return isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_FACE_OLD")); }
Bool victoryOn() { return isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_VICTORY_OLD")); }
Bool beaconOn() { return RA3AI::coopPartnerOn() && isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_BEACON_OLD")); }
/// what is only seen or heard: behind buildings, the music's volume, the camera's lock and its turn
Bool looksOn() { return isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_LOOK_OLD")); }
/// LOCK_CAMERA; =1: nothing is done, as before
Bool lockCameraOn() { return isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_LOCK_CAMERA_OLD")); }
Bool computersOn() { return RA3AI::campaignSkirmishAINew(); }

// ---------------------------------------------------------------------------
// Conditions
// ---------------------------------------------------------------------------

/// 0x5872E0: the money of all of them together (what lies in stores too), against a number; an unknown comparison is false
Bool condCredits(const RA3ScriptCondition *c)
{
	Int all = 0;
	for (Player *p : Lent::players(text(c, 0)))
		all += static_cast<Int>(p->getMoney()->countMoney());
	const Int number = whole(c, 2);
	switch (whole(c, 1))
	{
		case RA3ScriptParameter::LESS_THAN: return all < number;
		case RA3ScriptParameter::LESS_EQUAL: return all <= number;
		case RA3ScriptParameter::EQUAL: return all == number;
		case RA3ScriptParameter::GREATER_EQUAL: return all >= number;
		case RA3ScriptParameter::GREATER: return all > number;
		case RA3ScriptParameter::NOT_EQUAL: return all != number;
	}
	return FALSE;
}

/// 0x58A670, 0x83C320: one of them has bought it
Bool condHasTech(const RA3ScriptCondition *c)
{
	const RA3PlayerTech *tech = Lent::tech(text(c, 1));
	if (tech == nullptr)
		return FALSE;
	for (Player *p : Lent::players(text(c, 0)))
		if (RA3Player::of(p)->hasRA3Tech(tech))
			return TRUE;
	return FALSE;
}

/// 0x587910, 0x83B0A0: one of them makes as much as he uses, and nothing holds his power down
Bool condHasPower(const RA3ScriptCondition *c)
{
	for (Player *p : Lent::players(text(c, 0)))
		if (p->getEnergy() != nullptr && p->getEnergy()->hasSufficientPower())
			return TRUE;
	return FALSE;
}

Bool condParityMoreOn()
{
	return TheGlobalData && TheGlobalData->m_ra3Only && (RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumCampaignMissionsOn())
		&& isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_COND_PARITY_OLD"));
}

Bool opParityMoreOn()
{
	return TheGlobalData && TheGlobalData->m_ra3Only && (RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumCampaignMissionsOn())
		&& isNew(GGC_LOGIC_ENV("GGC_RA3_SCRIPT_OP_PARITY_OLD"));
}

/// 0x588910: one of them plays that faction: the template itself is compared (his +36, +40)
Bool condFaction(const RA3ScriptCondition *c)
{
	const AsciiString &faction = text(c, 1);
	const char *wanted = faction.str();
	if (condParityMoreOn() && _strnicmp(wanted, "PlayerTemplate:", 15) == 0)
		wanted += 15;
	for (Player *p : Lent::players(text(c, 0)))
	{
		const RA3PlayerTechManager *own = RA3Player::techManagerOf(p);
		const RA3PlayerTemplate *plays = own != nullptr ? own->getPlayerTemplate() : nullptr;
		if ((plays != nullptr ? plays->getSide() : p->getSide()).compareNoCase(wanted) == 0)
			return TRUE;
		if (condParityMoreOn())
		{
			if (plays != nullptr && plays->getRawName().compareNoCase(wanted) == 0)
				return TRUE;
			if (p->getPlayerTemplate() != nullptr && p->getPlayerTemplate()->getName().compareNoCase(wanted) == 0)
				return TRUE;
		}
		if (Sage::kwMetaGameCoreOn() && KWMetaGame::TheKWMetaGameLogic().isStrategicActive())
		{
			const int wantedSub = KWMetaGame::subfactionFromString(wanted);
			const KWMetaGame::MetaGamePlayerState *mgp = KWMetaGame::TheKWMetaGameLogic().playerByEnginePlayer(p);
			if (mgp && wantedSub >= 0 && (mgp->subfaction == wantedSub || (wantedSub < 3 && mgp->parentFaction == KWMetaGame::parentFactionOf(wantedSub))))
				return TRUE;
		}
	}
	return FALSE;
}

/** 0x573930, 0x401FE0: a bit of the logic's +792 for each of the twelve pages the interface can be on (0xBDD588); a name that is none of them is
	* false. Here the interface tells RA3Tutorial by the names */
Bool condPage(const RA3ScriptCondition *c)
{
	static const char *const s_pages[] = { "CommandBarIsOpen", "StanceCommandBarIsOpen", "InRadarMode", "PlayerTechStoreIsOpen",
		"AdvancedCommandPanelIsOpen", "PlacingAStructure", "MainStructureBuildPageIsOpen", "OtherStructureBuildPageIsOpen",
		"InfantryBuildPageIsOpen", "VehicleBuildPageIsOpen", "AircraftBuildPageIsOpen", "WatercraftBuildPageIsOpen" };
	for (const char *page : s_pages)
		if (text(c, 0) == page)
			return RA3Tutorial::hasProposition(page);
	return FALSE;
}

/** 0x59AEB0, 0x598E80: whether the first of them has set off that event since the last pass of the scripts: 0 a unit of his was told to attack on
	* its way (0x6F0290, 0x76EDD0, 0x76EE90), 1 he gave an order in waypoint mode (0x4EC460), 2 he made a control group (0x845810) */
Bool condEvent(const RA3ScriptCondition *c)
{
	static const char *const s_events[] = { "ATTACK_MOVE_ISSUED", "WAYPOINT_MODE_ENTERED", "CONTROL_GROUP_CREATED" };
	Int event = whole(c, 1);
	for (Int i = 0; i < 3; ++i)		// (the maps have both; a test's parameter the name alone)
		if (text(c, 1) == s_events[i])
			event = i;
	const std::vector<Player *> players = Lent::players(text(c, 0));
	return !players.empty() && event >= 0 && event < 32 && (Lent::events(players.front()) & (1u << event)) != 0;
}

/// 0x593180, 0x6D47A0: open all the way; what is no gate is not open
Bool condGateOpen(const RA3ScriptCondition *c)
{
	const RA3GateOpenAndCloseBehavior *gate = RA3GateOpenAndCloseBehavior::of(Lent::unitOrRemains(text(c, 0)));
	return gate != nullptr && gate->isOpen();
}

// ---------------------------------------------------------------------------
// Actions: the units
// ---------------------------------------------------------------------------

/** 0x57D160 (0x572AF0, command 38) to a waypoint, 0x585180 (0x572A70, command 37) to a unit, which they go on facing where it goes: each of the team
	* that has an AI forgets the rest of its way (0x6D92D0), leaves its group (0x6DDED0), and turns */
void opTeamFace(const RA3ScriptAction *a, Bool toUnit)
{
	Team *team = Lent::team(text(a, 0));
	if (team == nullptr)
		return;
	Object *target = toUnit ? Lent::unit(text(a, 1)) : nullptr;
	const Waypoint *place = toUnit ? nullptr : waypoint(text(a, 1));
	if (target == nullptr && place == nullptr)
		return;
	std::vector<Object *> members;
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
		members.push_back(it.cur());
	for (Object *unit : members)
	{
		AIUpdateInterface *ai = unit != nullptr ? unit->getAIUpdateInterface() : nullptr;
		if (ai == nullptr)
			continue;
		Lent::leaveForOrder(unit);
		if (target != nullptr)
			ai->aiFaceObject(target, CMD_FROM_SCRIPT);
		else
			ai->aiFacePosition(place->getLocation(), CMD_FROM_SCRIPT);
	}
}

/// 0x58F030, 0x5728C0: command 32, from the area's middle (0x7223C0 with no place of its own); it stays in its group
void opGuardArea(const RA3ScriptAction *a)
{
	const PolygonTrigger *area = Lent::area(text(a, 1));
	Object *unit = Lent::unitOrRemains(text(a, 0));
	if (unit != nullptr && unit->getAIUpdateInterface() != nullptr && area != nullptr)
		unit->getAIUpdateInterface()->aiGuardArea(area, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
}

/// 0x5916F0 (0x7929C0), 0x591670 (0x792A10): one that is on its way, or there already, is left alone
void opGate(const RA3ScriptAction *a, Bool open)
{
	if (RA3GateOpenAndCloseBehavior *gate = RA3GateOpenAndCloseBehavior::of(Lent::unitOrRemains(text(a, 0))))
		open ? gate->open() : gate->close();
}

/// 0x591770, 0x84BD30: the gate counts the teams that want it open
void opTeamNeedsGate(const RA3ScriptAction *a)
{
	const Team *team = Lent::team(text(a, 0));
	const Object *gate = Lent::unitOrRemains(text(a, 1));
	if (team != nullptr && gate != nullptr)
		Lent::teamNeedsGate(team, gate, yes(a, 2));
}

// ---------------------------------------------------------------------------
// The players
// ---------------------------------------------------------------------------

/// 0x591A90: the money of all of them together; for nobody the counter is 0
void opMoneyToCounter(const RA3ScriptAction *a)
{
	Int all = 0;
	for (Player *p : Lent::players(text(a, 0)))
		all += static_cast<Int>(p->getMoney()->countMoney());
	Lent::setCounter(text(a, 1), all);
}

/// 0x591D60, 0x83F8F0: how many of the type, or of all the types of a list, one player killed, whosever they were; for nobody the counter stays
void opTypeKillsToCounter(const RA3ScriptAction *a)
{
	if (const Player *killer = Lent::player(text(a, 0)))
		Lent::setCounter(text(a, 2), Lent::kills(killer, text(a, 1)));
}

/// 0x583830, 0x84D4E0: each of them is out, with all he has
void opKillPlayers(const RA3ScriptAction *a)
{
	for (Player *p : Lent::players(text(a, 0)))
		p->killPlayer();
}

// ---- a computer player's settings

RA3AIPlayer *computerOf(const AsciiString &name) { return RA3AIPlayer::of(Lent::player(name)); }

/// 0x5861C0: each of them that is a computer thinks, or stands still (its +2228)
void opComputersRun(const RA3ScriptAction *a)
{
	for (Player *p : Lent::players(text(a, 0)))
		if (RA3AIPlayer *computer = RA3AIPlayer::of(p))
			computer->setSkirmishAIPaused(!yes(a, 1));
}

/// 0x583DF0, 0x8BDA10: all who are his enemies now, alike; less than 0 is 0, and 0 is none
void opAllEnemiesPriority(const RA3ScriptAction *a)
{
	if (RA3AIPlayer *computer = computerOf(text(a, 0)))
		computer->setAllEnemyPriorities(std::max(0, whole(a, 1)));
}

/// 0x583E50, 0x8AF990: he has no enemy to go for until a script names one
void opNoEnemyPriority(const RA3ScriptAction *a)
{
	if (RA3AIPlayer *computer = computerOf(text(a, 0)))
		computer->clearAllEnemyPriorities();
}

/// 0x583D80, 0x8AF9C0: that one leaves the computer's table, and from now on only the scripts change it
void opEnemyOut(const RA3ScriptAction *a)
{
	RA3AIPlayer *computer = computerOf(text(a, 0));
	const Player *enemy = Lent::player(text(a, 1));
	if (computer != nullptr && enemy != nullptr)
		computer->clearEnemyPriority(enemy->getPlayerIndex());
}

/// 0x583EA0, 0x402560, 0x8BDBC0: the table is made at once, by one of the five ways (0xBDE768), and kept by it again; another word changes nothing
void opEnemyScheme(const RA3ScriptAction *a)
{
	RA3AIPlayer *computer = computerOf(text(a, 0));
	const Int way = RA3AIPlayer::ra3EnemyModeOf(text(a, 1).str());
	if (computer != nullptr && way >= 0)
		computer->useAutomaticEnemyPriorityScheme(way);
}

/// 0x584050, 0x89D1B0, 0x89D100: what he builds is chosen against all who are his enemies now
void opBuildAgainstAll(const RA3ScriptAction *a)
{
	if (RA3AIPlayer *computer = computerOf(text(a, 0)))
		computer->considerAllEnemiesWhenBuilding();
}

/// 0x583F70, 0x890000: against that one too, if he is an enemy one can have (0x88FDE0: in the game, no onlooker, not the creeps); 0x583FE0, 0x8807C0:
/// no longer against him, whatever he is
void opBuildAgainst(const RA3ScriptAction *a, Bool him)
{
	RA3AIPlayer *computer = computerOf(text(a, 0));
	Player *enemy = Lent::player(text(a, 1));
	if (computer == nullptr || enemy == nullptr)
		return;
	const Player *own = computer->ownerPlayer();
	if (him && (enemy == own || !enemy->isPlayerActive() || enemy == ThePlayerList->getNeutralPlayer() || text(a, 1) == "PlyrCreeps"
		|| own->getRelationship(enemy->getDefaultTeam()) != ENEMIES))
		return;
	computer->setConsiderEnemyWhenBuilding(enemy->getPlayerIndex(), him);
}

/** 0x583A20, 0x880E40: a part of the computer on or off. The numbers the script engine gives: 0 the base builder (+1112), 1 the unit builder (+1236;
	* the builder of what units need, +1380, with it), 6 the unit upgrader (+1432), 7 the protocols (+1508), 8 the tactics (+1784). For 4, 5 and
	* 11, the builders of teams and walls and the economy, there is no such part: nothing (0x87F888) */
void opComputerPart(const RA3ScriptAction *a, Int part)
{
	if (RA3AIPlayer *computer = computerOf(text(a, 0)))
		computer->setManagerEnabled(part, yes(a, 1));
}

/// whoever sits at a machine of this game: a message a script sends goes out from each of them as his own (0x60C440: +16)
std::vector<Player *> playersAtMachines()
{
	std::vector<Player *> all;
	if (TheNetwork == nullptr)
	{
		if (Player *local = ThePlayerList->getLocalPlayer())
			all.push_back(local);
		return all;
	}
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (Player *p = ThePlayerList->getNthPlayer(i); p != nullptr && p->getPlayerType() == PLAYER_HUMAN)
			all.push_back(p);
	return all;
}

/** 0x586240, 0x592C90 (message 542, 0x4F23E0): a beacon at a waypoint or on a unit. The message is sent once for each player the script names, but
	* always as the sender's own, so the beacon is his who sits at the machine, whoever is named; the same beacon again changes nothing. He must
	* still play (in a campaign it is not asked). A place off the map is moved to its edge (0x85C400). His co-commander, an ally, gets the order:
	* 0 assault, 1 hold the place, 2 hold the thing; a word that is none of them is 0 (0x401D80). He himself hears of it and sees
	* it on the radar (tellOfBeacon). The thing the original puts there (0x8395D0, 0x839630) has no model and does nothing but follow the unit
	* (0x73B5E0): its place is the order's (RA3AIPlayer::getBeaconTarget) */
void opBeacon(const RA3ScriptAction *a, Bool onUnit)
{
	const AsciiString &word = text(a, 1);
	const Int kind = word == "HoldPosition" ? RA3AIPlayer::BEACON_HOLD_POSITION
		: word == "HoldObject" ? RA3AIPlayer::BEACON_HOLD_OBJECT : RA3AIPlayer::BEACON_ASSAULT;
	const Int order = kind == RA3AIPlayer::BEACON_HOLD_POSITION ? RA3AIPlayer::DIR_HOLD_POSITION
		: kind == RA3AIPlayer::BEACON_HOLD_OBJECT ? RA3AIPlayer::DIR_HOLD_OBJECT : RA3AIPlayer::DIR_ASSAULT;
	const Object *unit = onUnit ? Lent::unitOrRemains(text(a, 2)) : nullptr;
	const Waypoint *place = onUnit ? nullptr : waypoint(text(a, 2));
	if (onUnit ? unit == nullptr || unit->isEffectivelyDead() : place == nullptr)
		return;
	Coord3D at = onUnit ? *unit->getPosition() : *place->getLocation();
	if (!onUnit)
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		if (at.x <= map.lo.x || map.hi.x <= at.x || at.y <= map.lo.y || map.hi.y <= at.y)
			at = TheTerrainLogic->findClosestEdgePoint(&at);
	}
	if (Lent::players(text(a, 0)).empty())
		return;
	for (Player *p : playersAtMachines())
	{
		if (!TheGameLogic->isInSinglePlayerGame() && TheVictoryConditions->hasSinglePlayerBeenDefeated(p))
			continue;
		RA3AIPlayer *partner = coopPartnerOf(p);
		if (partner != nullptr && p->getRelationship(partner->ownerPlayer()->getDefaultTeam()) == ALLIES)
			partner->setStrategicDirective(order, kind, &at, unit != nullptr ? unit->getID() : INVALID_ID);
		Lent::noteBeacon(p);
		if (p == ThePlayerList->getLocalPlayer())
			tellOfBeacon(kind, at);
	}
}

// ---------------------------------------------------------------------------
// The mission's end and its list
// ---------------------------------------------------------------------------

/** 0x58D3E0: the victory is shown, and the game goes on behind it: the player's input is off and the computers use no more powers (0x584540: his
	* +2229; they fight on), EVA is quiet (0x529CF0), the mission counts as won (0x4DAE80) */
void opVictoryScreen(const RA3ScriptAction *)
{
	Lent::disableInput();
	if (TheEva != nullptr)
		TheEva->setEvaEnabled(FALSE);
	Lent::missionWon(0);
}

/// 0x58D360: the same without a word, and the script engine's +97624 is 1: at its next turn (0x5AF510) no script runs, the game ends
void opQuickVictory(const RA3ScriptAction *)
{
	Lent::disableInput();
	Lent::missionWon(1);
}

std::string objectiveIdMore(const RA3ScriptAction *a, Int i)
{
	const AsciiString &s = text(a, i);
	if (s.isNotEmpty())
		return s.str();
	if (Sage::tiberiumCampaignMissionsOn())
		return std::to_string(whole(a, i));
	return std::string();
}

const RA3Tutorial::Objective *objective(const std::string &id)		// 0x4DFC60
{
	for (const RA3Tutorial::Objective &one : RA3Tutorial::state().objectives)
		if (id == one.id)
			return &one;
	return nullptr;
}

/// 0x559E60: only a hidden one comes; 0x4DFB30: it is said when more than three frames have gone
void opShowObjective(const RA3ScriptAction *a)
{
	const RA3Tutorial::Objective *one = objective(objectiveIdMore(a, 0));
	if (one != nullptr && one->status == RA3Tutorial::OBJECTIVE_HIDDEN)
		RA3Tutorial::setObjectiveStatus(one->id.c_str(), RA3Tutorial::OBJECTIVE_ACTIVE, TheGameLogic->getFrame() > 3);
}

/// 0x559F60: one that is done is to be done again; nothing is said of that (0x4DFB30)
void opObjectiveAgain(const RA3ScriptAction *a)
{
	const RA3Tutorial::Objective *one = objective(objectiveIdMore(a, 0));
	if (one != nullptr && one->status == RA3Tutorial::OBJECTIVE_COMPLETED)
		RA3Tutorial::setObjectiveStatus(one->id.c_str(), RA3Tutorial::OBJECTIVE_ACTIVE, false);
}

// ---------------------------------------------------------------------------
// The interface, the camera, the music: the script engine calls what listens to it (0xCDD268), a slot for each of these
// ---------------------------------------------------------------------------

/// slots +14, +58 and +5C (0x576DD0, 0x5774D0, 0x57E110): all the listeners of the program have the empty function there (0xC7D550, 0xC7EEE8,
/// 0xC7F938, 0xC824E8, 0xC82658 and fourteen more): the pads of the consoles
void opNoPad(const RA3ScriptAction *) {}

/// 0x57E260, slot +8 (0xA9EE70): a type there is not is no button
void opDisableBuildButton(const RA3ScriptAction *a)
{
	if (Lent::type(text(a, 0)) != nullptr)
		RA3Tutorial::setDisableBuildButton(text(a, 0).str(), yes(a, 1) != FALSE);
}

/// 0x57E130, slot +64 (0xA9F180)
void opFlashPowerButton(const RA3ScriptAction *a)
{
	if (Lent::power(text(a, 0)) != nullptr)
		RA3Tutorial::setFlashPowerButton(text(a, 0).str(), yes(a, 1) != FALSE);
}

/// 0x556A50, 0x5B9C80: the view's own mark; what scrolls it goes on and has no effect (0x5EC230)
void opLockScroll(const RA3ScriptAction *a) { Lent::lockCameraScroll(yes(a, 0)); }

/// 0x556A10: the player can neither scroll nor turn, tilt or zoom (View::isUserCameraLocked)
void opLockCamera(const RA3ScriptAction *a) { Lent::lockCamera(yes(a, 0)); }

/// 0x590B20: for each of them who sits here: the camera hangs on the unit, comes at once if it is to, and only follows farther away than so much
void opPlayerCameraTether(const RA3ScriptAction *a)
{
	const Player *watched = opParityMoreOn() ? rts::getObservedOrLocalPlayer() : nullptr;
	for (const Player *p : Lent::players(text(a, 0)))
	{
		const Bool here = opParityMoreOn() ? (p == watched) : p->isLocalPlayer();
		const Object *unit = here ? Lent::unitOrRemains(text(a, 1)) : nullptr;
		if (unit == nullptr || TheTacticalView == nullptr)
			continue;
		TheTacticalView->setCameraLock(unit->getID());
		if (yes(a, 2))
			TheTacticalView->snapToCameraLock();
		TheTacticalView->setSnapMode(View::LOCK_TETHER, real(a, 3));
	}
}

/// 0x58E4E0, 0x5B96B0: whole milliseconds, what is over is dropped. (A sixth value, how much higher it looks by then, 0x5E5910, is not ours: 0 in
/// the one map that has it)
void opLookToward(const RA3ScriptAction *a)
{
	const Object *unit = Lent::unitOrRemains(text(a, 0));
	if (unit != nullptr && TheTacticalView != nullptr)
		TheTacticalView->rotateCameraTowardObject(unit->getID(), static_cast<Int>(real(a, 1) * 1000.0f), static_cast<Int>(real(a, 2) * 1000.0f),
			real(a, 3) * 1000.0f, real(a, 4) * 1000.0f);
}

/// 0x556660 with 1, the music: in hundredths, from none to all
void opMusicVolume(const RA3ScriptAction *a)
{
	if (TheAudio != nullptr)
		TheAudio->setVolume(std::max(0.0f, std::min(1.0f, real(a, 0) * 0.01f)), AudioAffect_Music);
}

// ---------------------------------------------------------------------------
// The tables: a name, its function, and whether it is on
// ---------------------------------------------------------------------------

struct More
{
	void (*act)(const RA3ScriptAction *a);
	Bool (*on)();
};

const std::unordered_map<std::string, More> &actions()
{
	static const std::unordered_map<std::string, More> s_actions = {
		{ "TEAM_FACE_WAYPOINT", { [](const RA3ScriptAction *a) { opTeamFace(a, FALSE); }, always } },
		{ "TEAM_FACE_NAMED", { [](const RA3ScriptAction *a) { opTeamFace(a, TRUE); }, faceOn } },
		{ "UNIT_GUARD_AREA", { opGuardArea, always } },
		{ "SET_PLAYER_MONEY_TO_COUNTER", { opMoneyToCounter, severalOn } },
		{ "SET_PLAYER_KILLS_OF_TYPE_TO_COUNTER", { opTypeKillsToCounter, always } },
		{ "PLAYER_KILL", { opKillPlayers, severalOn } },
		{ "PLAYER_TOGGLE_SKIRMISH_AI", { opComputersRun, severalOn } },
		{ "SKIRMISH_AI_SET_ALL_ENEMY_PLAYERS_PRIORITIES", { opAllEnemiesPriority, computersOn } },
		{ "SKIRMISH_AI_CLEAR_ALL_ENEMY_PLAYERS_PRIORITIES", { opNoEnemyPriority, computersOn } },
		{ "SKIRMISH_AI_CLEAR_ENEMY_PLAYER_PRIORITY", { opEnemyOut, computersOn } },
		{ "SKIRMISH_AI_USE_AUTOMATIC_ENEMY_PLAYER_PRIORITY_SCHEME", { opEnemyScheme, []() -> Bool { return RA3AI::enemyPrioNew(); } } },
		{ "SKIRMISH_AI_CONSIDER_ALL_ENEMIES_WHEN_BUILDING", { opBuildAgainstAll, computersOn } },
		{ "SKIRMISH_AI_REBUILD_SYSTEM_SCAN", { [](const RA3ScriptAction *a) {		// 0x584130, 0x8C3590, 0x8B17E0 (there the old list is emptied first)
			if (RA3AIPlayer *computer = computerOf(text(a, 0))) computer->scanRebuildSystem(); }, computersOn } },
		{ "PLAYER_AI_CHANGEBASEBUILDER", { [](const RA3ScriptAction *a) { opComputerPart(a, RA3AIPlayer::MGR_BASE_BUILDER); }, computersOn } },
		{ "PLAYER_AI_CHANGEUNITBUILDER", { [](const RA3ScriptAction *a) { opComputerPart(a, RA3AIPlayer::MGR_UNIT_BUILDER); }, computersOn } },
		{ "PLAYER_AI_CHANGEUNITUPGRADER", { [](const RA3ScriptAction *a) { opComputerPart(a, RA3AIPlayer::MGR_UNIT_UPGRADER); }, computersOn } },
		{ "PLAYER_AI_CHANGESCIENCEUPGRADER", { [](const RA3ScriptAction *a) { opComputerPart(a, RA3AIPlayer::MGR_SCIENCE_UPGRADER); }, computersOn } },
		{ "PLAYER_AI_CHANGETACTICAL", { [](const RA3ScriptAction *a) { opComputerPart(a, RA3AIPlayer::MGR_TACTICAL); }, computersOn } },
		{ "PLAYER_AI_CHANGEWALLBUILDER", { [](const RA3ScriptAction *) {}, computersOn } },		// 5: there is no such part
		{ "SKIRMISH_AI_CONSIDER_ENEMY_WHEN_BUILDING", { [](const RA3ScriptAction *a) { opBuildAgainst(a, TRUE); }, computersOn } },
		{ "SKIRMISH_AI_DONT_CONSIDER_ENEMY_WHEN_BUILDING", { [](const RA3ScriptAction *a) { opBuildAgainst(a, FALSE); }, computersOn } },
		{ "GATE_OPEN", { [](const RA3ScriptAction *a) { opGate(a, TRUE); }, always } },
		{ "GATE_CLOSE", { [](const RA3ScriptAction *a) { opGate(a, FALSE); }, always } },
		{ "TEAM_NEEDS_OPEN_GATE", { opTeamNeedsGate, always } },
		{ "PLACE_AI_BEACON_LOCATION", { [](const RA3ScriptAction *a) { opBeacon(a, FALSE); }, beaconOn } },
		{ "PLACE_AI_BEACON_OBJECT", { [](const RA3ScriptAction *a) { opBeacon(a, TRUE); }, beaconOn } },
		{ "VICTORY_SCREEN", { opVictoryScreen, victoryOn } },
		{ "QUICKVICTORY", { opQuickVictory, victoryOn } },
		{ "SHOW_MISSION_OBJECTIVE", { opShowObjective, always } },
		{ "MARK_MISSION_OBJECTIVE_NOT_COMPLETED", { opObjectiveAgain, always } },
		{ "FLASH_JOYPAD_COMMANDBAR_BUTTON", { opNoPad, always } },
		{ "DISABLE_JOYPAD_COMMANDBAR_BUTTON", { opNoPad, always } },
		{ "FLASH_JOYPAD_HUD_FIXED_ELEMENT", { opNoPad, always } },
		{ "DISABLE_UI_BUILD_BUTTON", { opDisableBuildButton, always } },
		{ "FLASH_UI_PLAYER_POWER_BUTTON", { opFlashPowerButton, always } },
		{ "HIDE_UI", { [](const RA3ScriptAction *) { RA3Tutorial::setUIHidden(true); }, always } },		// 0x5773A0, slot +4C (0xAB5460)
		{ "SHOW_UI", { [](const RA3ScriptAction *) { RA3Tutorial::setUIHidden(false); }, always } },		// 0x577A20, slot +8C (0xAB54F0)
		{ "ENABLE_COUNTDOWN_TIMER_DISPLAY", { [](const RA3ScriptAction *) {		// 0x5770E0, slot +30 (0xA850A0)
			RA3Tutorial::setCountdownTimerDisplayEnabled(true); }, always } },
		{ "DISABLE_COUNTDOWN_TIMER_DISPLAY", { [](const RA3ScriptAction *) {		// 0x576D10, slot +C (0xA85090)
			RA3Tutorial::setCountdownTimerDisplayEnabled(false); }, always } },
		{ "OPTIONS_SET_OCCLUSION_MODE", { [](const RA3ScriptAction *a) {		// 0x556810: the display's +312, which 0x5C1F50 asks
			TheGameLogic->setShowBehindBuildingMarkers(yes(a, 0)); }, looksOn } },
		{ "LOCK_CAMERA_SCROLL", { opLockScroll, looksOn } },
		{ "LOCK_CAMERA", { opLockCamera, lockCameraOn } },
		{ "PLAYER_CAMERA_TETHER_NAMED", { opPlayerCameraTether, severalOn } },
		{ "CAMERA_LOOK_TOWARD_OBJECT", { opLookToward, looksOn } },
		{ "MUSIC_SET_VOLUME", { opMusicVolume, looksOn } },
		{ "PATH_MUSIC_ENABLE_DYNAMIC_SYSTEM", { [](const RA3ScriptAction *) {		// 0x56EA10, 0x9168C0, 0x502810: no name is the first set of the
			RA3AudioSettings4::enableDefaultDynamicSystem(); }, always } },			// category STANDARD (0), and there is one, Standard_Full
	};
	return s_actions;
}

struct MoreCondition
{
	Bool (*ask)(const RA3ScriptCondition *c);
	Bool (*on)();
};

const std::unordered_map<std::string, MoreCondition> &conditions()
{
	static const std::unordered_map<std::string, MoreCondition> s_conditions = {
		{ "PLAYER_HAS_CREDITS", { condCredits, severalOn } },
		{ "PLAYER_HAS_PLAYER_TECH", { condHasTech, severalOn } },
		{ "PLAYER_HAS_POWER", { condHasPower, severalOn } },
		{ "SKIRMISH_PLAYER_FACTION", { condFaction, severalOn } },
		{ "GATE_IS_OPEN", { condGateOpen, always } },
		{ "UI_STATE_PROPOSITION_STATE", { condPage, always } },
		{ "PLAYER_TRIGGERED_SCRIPT_EVENT", { condEvent, eventsOn } },
	};
	return s_conditions;
}

/// these are SAGE 2.0's; GGC_RA3_SCRIPT_OPS_OLD=1, GGC_RA3_CAMPAIGN_SCRIPTS_P5_OLD=1: none of them
Bool moreOn() { return (Sage::isRedAlert3Family() || Sage::tiberiumCampaignMissionsOn()) && Lent::checked() && campaignScriptsP5On(); }

}	// namespace

Bool runMoreAction(const RA3ScriptAction *a)
{
	const auto it = actions().find(a->getRA3Name().str());
	if (it == actions().end() || !moreOn() || !it->second.on())
		return FALSE;
	it->second.act(a);
	return TRUE;
}

void tellOfBeacon(Int kind, const Coord3D &at)
{
	if (!moreOn() || !beaconOn())
		return;
	if (RA3Eva::get() != nullptr)
	{
		AsciiString event;
		event.format("AIBeaconPlaced%d", kind);
		RA3Eva::get()->playRA3Misc(event.str(), &at);
	}
	Lent::markRadar(at, 0);
}

Bool askMoreCondition(const RA3ScriptCondition *c, Bool &answer)
{
	const auto it = conditions().find(c->getRA3Name().str());
	if (it == conditions().end() || !moreOn() || !it->second.on())
		return FALSE;
	answer = it->second.ask(c);
	return TRUE;
}

// ---------------------------------------------------------------------------
// The library maps
// ---------------------------------------------------------------------------

namespace
{

/// a list's scripts, or groups, in the order they are walked in: its own, then each group's with what is in it (0x5AF510, 0x5ADD30)
void walk(RA3Script *first, RA3ScriptGroup *groups, std::vector<RA3Script *> &scripts, std::vector<RA3ScriptGroup *> &all)
{
	for (; first != nullptr; first = first->getNext())
		scripts.push_back(first);
	for (; groups != nullptr; groups = groups->getNext())
	{
		all.push_back(groups);
		walk(groups->getScript(), groups->getFirstChildGroup(), scripts, all);
	}
}

template <class T> void numberTwinsOf(const std::vector<T *> &all)
{
	std::set<std::string> taken;
	for (T *one : all)
	{
		AsciiString name = one->getName();
		for (Int n = 1; taken.count(name.str()) != 0; ++n)
			name.format("%s %d", one->getName().str(), n);
		taken.insert(name.str());
		one->m_name = name;
	}
}

/// what a library map is read for; a list for each of its players
struct LibraryFile
{
	std::vector<std::vector<AsciiString> > libraries;
	std::vector<std::unique_ptr<RA3ScriptList> > scripts;
};

/// 0x862DB0: the paths of the libraries of one player
Bool readPaths(DataChunkInput &file, DataChunkInfo *, void *userData)
{
	std::vector<AsciiString> paths;
	for (Int left = file.readInt(); left > 0; --left)
		paths.push_back(file.readAsciiString());
	static_cast<LibraryFile *>(userData)->libraries.push_back(paths);
	return TRUE;
}

Bool readPathLists(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	file.registerParser("LibraryMaps", info->label, readPaths);
	return file.parse(userData);
}

Bool readScriptLists(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	return RA3ScriptList::ParsePlayerScriptsList(file, info, &static_cast<LibraryFile *>(userData)->scripts);
}

/// takes a chain of scripts, or of groups, apart, and puts together again what `keeps` says
template <class T, class Keeps> void sift(std::unique_ptr<T> &chain, Keeps keeps)
{
	std::unique_ptr<T> rest = std::move(chain);
	std::unique_ptr<T> *end = &chain;
	while (rest)
	{
		std::unique_ptr<T> one = std::move(rest);
		rest = std::move(one->m_next);
		if (!keeps(*one))
			continue;
		*end = std::move(one);
		end = &(*end)->m_next;
	}
}

template <class T> void putBehind(std::unique_ptr<T> &chain, std::unique_ptr<T> more)
{
	std::unique_ptr<T> *end = &chain;
	while (*end)
		end = &(*end)->m_next;
	*end = std::move(more);
}

}	// namespace

void MapLibraries::numberTwins(RA3ScriptList &list)
{
	std::vector<RA3Script *> scripts;
	std::vector<RA3ScriptGroup *> groups;
	walk(list.getScript(), list.getScriptGroup(), scripts, groups);
	std::stable_sort(scripts.begin(), scripts.end(), [](const RA3Script *l, const RA3Script *r) { return l->m_number < r->m_number; });	// as they were read
	numberTwinsOf(scripts);
	numberTwinsOf(groups);
}

/** 0x867B40: a library is a map with two players, and what is taken is the second one's: his scripts and the libraries he has. (Its teams, but for the
	* one of every player, would go to the map's player too, 0x867FA0: no library of the game has one, and they are not read here) */
const MapLibraries::Library &MapLibraries::read(const AsciiString &path)
{
	std::string file = path.str();
	for (char &c : file)
		c = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	file.erase(0, file.find_first_not_of('\\'));
	const auto has = m_read.find(file);
	if (has != m_read.end())
		return has->second;
	Library &library = m_read[file];
	CachedFileInputStream stream;
	if (file.empty() || !stream.open(AsciiString(file.c_str())))
	{
		fprintf(stderr, "[ra3scripts] library map not found: %s\n", file.c_str());
		return library;
	}
	LibraryFile contents;
	try
	{
		DataChunkInput chunks(&stream);
		if (chunks.isValidFileType())
		{
			chunks.registerParser("LibraryMapLists", AsciiString::TheEmptyString, readPathLists);
			chunks.registerParser("PlayerScriptsList", AsciiString::TheEmptyString, readScriptLists);
			chunks.parse(&contents);
		}
	}
	catch (...)
	{
		stream.close();
		fprintf(stderr, "[ra3scripts] library map cannot be read: %s\n", file.c_str());
		return library;
	}
	stream.close();
	library.scripts = contents.scripts.size() > 1 ? std::move(contents.scripts[1]) : std::make_unique<RA3ScriptList>();
	numberTwins(*library.scripts);
	if (contents.libraries.size() > 1)
		library.libraries = contents.libraries[1];
	return library;
}

/** 0x5AEC90 (0x5A1E60, 0x5AED00, 0x5A1F00, 0x595E90): one list over another. All of the upper one comes first, then the lower one's scripts and groups.
	* Only the uppermost script of a name runs or is found, whatever group it is in: the others go here. So with a group: a lower one never runs by
	* itself, with nothing that is in it (0x5ADD30), but what only it has can still be called or switched. The names as they are written. order: the
	* names in the order the scripts are made ready in (0x5A1AB0): new ones in front, one the lower list had stays at its place */
void MapLibraries::layOver(RA3ScriptList &top, RA3ScriptList &under, std::vector<std::string> &order)
{
	std::vector<RA3Script *> scripts;
	std::vector<RA3ScriptGroup *> groups;
	walk(top.getScript(), top.getScriptGroup(), scripts, groups);
	std::set<std::string> scriptNames, groupNames;
	for (const RA3Script *s : scripts)
		scriptNames.insert(s->getName().str());
	for (const RA3ScriptGroup *g : groups)
		groupNames.insert(g->getName().str());
	const std::set<std::string> had(order.begin(), order.end());
	std::vector<std::string> front;
	for (const RA3Script *s : scripts)
		if (had.count(s->getName().str()) == 0)
			front.push_back(s->getName().str());
	order.insert(order.begin(), front.begin(), front.end());

	const auto keepsScript = [this, &scriptNames](const RA3Script &s)
	{
		if (scriptNames.count(s.getName().str()) == 0)
			return true;
		++m_overridden;
		return false;
	};
	struct Groups
	{
		const std::set<std::string> &names;
		const decltype(keepsScript) &keeps;
		bool operator()(RA3ScriptGroup &g) const
		{
			g.m_overridden = g.m_overridden || names.count(g.getName().str()) != 0;
			sift(g.m_script, keeps);
			sift(g.m_firstChild, *this);
			return g.getScript() != nullptr || g.getFirstChildGroup() != nullptr;		// (an empty one does nothing)
		}
	};
	sift(under.m_script, keepsScript);
	sift(under.m_group, Groups{ groupNames, keepsScript });
	putBehind(top.m_script, std::move(under.m_script));
	putBehind(top.m_group, std::move(under.m_group));
}

/// 0x867FA0: from the last library to the first, each over what there is, but its own libraries before it; none twice
void MapLibraries::gather(const std::vector<AsciiString> &paths, std::vector<std::string> &seen, RA3ScriptList &under, std::vector<std::string> &order)
{
	for (size_t i = paths.size(); i-- > 0;)
	{
		if (std::find(seen.begin(), seen.end(), paths[i].str()) != seen.end())
			continue;
		seen.push_back(paths[i].str());
		const Library &library = read(paths[i]);
		if (!library.scripts)
			continue;
		gather(library.libraries, seen, under, order);
		std::unique_ptr<RA3ScriptList> one = library.scripts->copy();
		layOver(*one, under, order);
		under.m_script = std::move(one->m_script);
		under.m_group = std::move(one->m_group);
		++m_merged;
	}
}

void MapLibraries::putSideUnder(RA3ScriptList &own, RA3ScriptList &side)
{
	std::vector<RA3Script *> all;
	std::vector<RA3ScriptGroup *> groups;
	walk(side.getScript(), side.getScriptGroup(), all, groups);
	std::stable_sort(all.begin(), all.end(), [](const RA3Script *l, const RA3Script *r) { return l->m_number > r->m_number; });	// as they are made ready
	std::vector<std::string> order;
	for (const RA3Script *s : all)
		order.push_back(s->getName().str());
	layOver(own, side, order);
	std::map<std::string, UnsignedInt> places;
	for (size_t i = 0; i < order.size(); ++i)
		places.emplace(order[i], static_cast<UnsignedInt>(order.size() - i));
	all.clear();
	groups.clear();
	walk(own.getScript(), own.getScriptGroup(), all, groups);
	for (RA3Script *s : all)
		s->m_number = places[s->getName().str()];
}

void MapLibraries::putUnder(RA3ScriptList &own, const std::vector<AsciiString> &paths)
{
	RA3ScriptList under;
	std::vector<std::string> seen, order;
	gather(paths, seen, under, order);
	std::vector<RA3Script *> all;
	std::vector<RA3ScriptGroup *> groups;
	walk(own.getScript(), own.getScriptGroup(), all, groups);
	const size_t his = all.size();
	layOver(own, under, order);
	all.clear();
	walk(own.getScript(), own.getScriptGroup(), all, groups);
	std::map<std::string, UnsignedInt> places;
	for (size_t i = 0; i < order.size(); ++i)
		places.emplace(order[i], static_cast<UnsignedInt>(order.size() - i));
	for (RA3Script *s : all)
		s->m_number = places[s->getName().str()];		// (prepareScripts begins with the highest)
	m_scripts += static_cast<unsigned>(all.size() - his);
}

} // namespace RA3Scripts
