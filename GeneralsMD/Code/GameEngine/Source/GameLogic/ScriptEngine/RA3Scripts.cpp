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
// RA3Scripts.cpp -- Red Alert 3 map chunk loaders, library map script merger,
// and symbolic WorldBuilder script condition/action engine (Phases T1-T3).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3Scripts.h"

#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/DataChunk.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/KindOf.h"
#include "Common/MapObject.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/ModelState.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3Tutorial.h"
#include "Common/Radar.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAudio.h"
#include "Common/SageObjectImport.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3Music.h"
#include "GameClient/RA3UIData.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RankInfo.h"
#include "GameLogic/ScriptConditions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/Squad.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace RA3Scripts
{

namespace
{

enum { AT_END_NDX = 0x00FFFFFF };

std::string toLowerStr(const char *s)
{
	std::string out = s ? s : "";
	for (char &c : out)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

/// Normalizes flag, timer, counter, and script names (lowercased, optional leading '/' global qualifier stripped)
std::string normalizeScriptKey(const char *s)
{
	std::string out = toLowerStr(s);
	while (!out.empty() && out.front() == '/')
		out.erase(out.begin());
	return out;
}

std::string normalizeScriptKey(const AsciiString &s)
{
	return normalizeScriptKey(s.str());
}

std::string normalizeLibraryVfsPath(const AsciiString &rawPath)
{
	std::string p = toLowerStr(rawPath.str());
	for (char &c : p)
		if (c == '/')
			c = '\\';
	while (!p.empty() && p.front() == '\\')
		p.erase(p.begin());
	return p;
}

struct LibraryListsBuffer
{
	std::vector<std::vector<AsciiString> > perSide;
};

struct KillRecordRule
{
	Int killerPlayerIndex = -1;
	Int victimPlayerIndex = -1;
	std::string killerTemplateNorm;
	std::string victimTemplateNorm;
	Int count = 0;
};

struct ActiveSeqRun
{
	Script *script = nullptr;
	Player *sidePlayer = nullptr;
	AsciiString unitName;
	ScriptAction *nextAction = nullptr;
	enum WaitKind
	{
		WAIT_NONE = 0,
		WAIT_EXIT_CONTAINER,
		WAIT_MOVE_FINISH,
		WAIT_WAYPOINT_PATH,
	};
	WaitKind waitKind = WAIT_NONE;
	Coord3D waitGoal = {0.0f, 0.0f, 0.0f};
	UnsignedInt waitStartedFrame = 0;
};

struct ActiveWaypointFollow
{
	Coord3D finalPos = {0.0f, 0.0f, 0.0f};
	UnsignedInt startedFrame = 0;
};

struct NamedShroudReveal
{
	Real x = 0.0f;
	Real y = 0.0f;
	Real radius = 0.0f;
	PlayerMaskType playerMask = 0;
};

struct MapScriptState
{
	// Map-load state (cleared on beginLogicalMapLoad)
	std::vector<NamedCamera> namedCameras;
	LibraryListsBuffer libraryLists;
	std::vector<IRegion2D> borders;
	Int activeBorder = 0;
	Bool hasRA3 = FALSE;
	unsigned librariesMerged = 0;
	unsigned libraryScriptsMerged = 0;
	unsigned libraryScriptsOverridden = 0;

	// Runtime script execution state (cleared on reset / onNewMap)
	Player *currentSidePlayer = nullptr;
	Bool cameraScrollLocked = FALSE;
	std::set<std::string> activeImpassableAreas;
	std::map<std::string, NamedShroudReveal> namedReveals;

	std::map<std::string, bool> flags;
	std::map<std::string, Int> counters;
	std::map<std::string, UnsignedInt> timers;			// normalized timer key -> expiration frame
	std::map<std::string, UnsignedInt> audioEndFrames;	// normalized audio event -> completion frame
	std::map<std::string, ObjectID> unitRefs;			// normalized ref name -> ObjectID
	std::map<std::string, std::set<std::string> > objectLists; // normalized _OBJECT LIST_* -> normalized template names

	std::set<std::pair<ObjectID, std::string> > unitWasInsideArea;
	std::set<std::pair<ObjectID, std::string> > unitExitedArea;

	std::map<std::pair<ObjectID, std::string>, ActiveWaypointFollow> activePaths;
	std::set<std::pair<ObjectID, std::string> > completedPaths;

	bool hasLastCam = false;
	Coord3D lastCamPos = {0.0f, 0.0f, 0.0f};
	Real lastCamAngle = 0.0f;
	Real lastCamHeight = 0.0f;
	Real lastCamZoom = 1.0f;
	Real cumScrollDist = 0.0f;
	Real cumRotateDeg = 0.0f;
	Real cumZoomDist = 0.0f;
	std::map<const Condition *, Real> condCamBaseline;

	std::map<Int, std::set<std::string> > triggeredPowers;
	std::map<std::pair<Int, ObjectID>, std::set<std::string> > triggeredPowersFromUnit;
	std::map<Int, std::set<std::string> > lostObjectTypes;
	std::vector<KillRecordRule> killRules;

	std::map<ObjectID, std::set<std::string> > customObjectStatuses;
	std::map<ObjectID, std::set<std::string> > customModelConditions;
	std::map<ObjectID, UnsignedInt> customModelConditionExpirations;
	std::map<ObjectID, unsigned> scriptOutlines;
	std::map<ObjectID, UnsignedInt> scriptFlashUntil;
	std::map<ObjectID, std::pair<Coord3D, UnsignedInt> > lastScriptMoveGoals;

	std::map<Int, std::set<std::string> > disallowedBuildings;
	std::map<Int, std::set<std::string> > disallowedUpgrades;
	std::map<Int, std::map<std::string, Int> > specialPowerAvail;
	std::map<Int, Int> maxPlayerPowerPoints;
	std::map<Int, Int> activeAIBeacons;

	std::set<Int> aiMakeBasePlayers;
	std::string coopOrder;
	Bool coopHasPos = FALSE;
	Coord3D coopOrderPos = {0.0f, 0.0f, 0.0f};
	ObjectID coopOrderTargetID = INVALID_ID;
	Bool coopHotSpotActive = FALSE;
	Coord3D coopHotSpotPos = {0.0f, 0.0f, 0.0f};
	UnsignedInt nextCoOpDispatchFrame = 0;
	UnsignedInt nextCoOpFallbackSpawnFrame = 0;
	const ThingTemplate *coopAllowedUnit = nullptr;
	std::map<ObjectID, AsciiString> activeTeamAttacks;
	UnsignedInt nextTeamAttackUpdateFrame = 0;

	std::string scriptResult;		// "victory" or "defeat"
	UnsignedInt pendingExitFrame = 0;
	Bool exitTriggered = FALSE;
	std::set<const Team *> populatedTeams;

	std::map<const Script *, UnsignedInt> nextEvalFrame;
	std::vector<ActiveSeqRun> activeSeqRuns;

	std::set<std::string> loggedUnknownConditions;
	std::set<std::string> loggedUnknownActions;
};

MapScriptState &state()
{
	static MapScriptState s;
	return s;
}

void clearRuntimeState(MapScriptState &st)
{
	st.activeBorder = 0;
	st.currentSidePlayer = nullptr;
	st.cameraScrollLocked = FALSE;
	st.activeImpassableAreas.clear();
	st.namedReveals.clear();
	st.flags.clear();
	st.counters.clear();
	st.timers.clear();
	st.audioEndFrames.clear();
	st.unitRefs.clear();
	st.objectLists.clear();
	st.unitWasInsideArea.clear();
	st.unitExitedArea.clear();
	st.activePaths.clear();
	st.completedPaths.clear();
	st.hasLastCam = false;
	st.cumScrollDist = 0.0f;
	st.cumRotateDeg = 0.0f;
	st.cumZoomDist = 0.0f;
	st.condCamBaseline.clear();
	st.triggeredPowers.clear();
	st.triggeredPowersFromUnit.clear();
	st.lostObjectTypes.clear();
	st.killRules.clear();
	st.customObjectStatuses.clear();
	st.customModelConditions.clear();
	st.customModelConditionExpirations.clear();
	st.scriptOutlines.clear();
	st.scriptFlashUntil.clear();
	st.lastScriptMoveGoals.clear();
	st.disallowedBuildings.clear();
	st.disallowedUpgrades.clear();
	st.specialPowerAvail.clear();
	st.maxPlayerPowerPoints.clear();
	st.activeAIBeacons.clear();
	st.aiMakeBasePlayers.clear();
	st.coopOrder.clear();
	st.coopHasPos = FALSE;
	st.coopOrderTargetID = INVALID_ID;
	st.coopHotSpotActive = FALSE;
	st.nextCoOpDispatchFrame = 0;
	st.nextCoOpFallbackSpawnFrame = 0;
	st.coopAllowedUnit = nullptr;
	st.activeTeamAttacks.clear();
	st.nextTeamAttackUpdateFrame = 0;
	st.scriptResult.clear();
	st.pendingExitFrame = 0;
	st.exitTriggered = FALSE;
	st.populatedTeams.clear();
	st.nextEvalFrame.clear();
	st.activeSeqRuns.clear();
	st.loggedUnknownConditions.clear();
	st.loggedUnknownActions.clear();
}

// ---------------------------------------------------------------------------
// Parameter & Comparison Helpers
// ---------------------------------------------------------------------------

const AsciiString &paramStr(const Condition *c, Int idx)
{
	Condition *nc = const_cast<Condition *>(c);
	const Parameter *p = (nc && idx >= 0 && idx < nc->getNumParameters()) ? nc->getParameter(idx) : nullptr;
	return p ? p->getString() : AsciiString::TheEmptyString;
}

Int paramInt(const Condition *c, Int idx, Int defVal = 0)
{
	Condition *nc = const_cast<Condition *>(c);
	const Parameter *p = (nc && idx >= 0 && idx < nc->getNumParameters()) ? nc->getParameter(idx) : nullptr;
	return p ? p->getInt() : defVal;
}

Real paramReal(const Condition *c, Int idx, Real defVal = 0.0f)
{
	Condition *nc = const_cast<Condition *>(c);
	const Parameter *p = (nc && idx >= 0 && idx < nc->getNumParameters()) ? nc->getParameter(idx) : nullptr;
	return p ? p->getReal() : defVal;
}

Bool compareInts(Int lhs, Int cmpType, Int rhs)
{
	switch (cmpType)
	{
		case Parameter::LESS_THAN:     return lhs < rhs;
		case Parameter::LESS_EQUAL:    return lhs <= rhs;
		case Parameter::EQUAL:         return lhs == rhs;
		case Parameter::GREATER_EQUAL: return lhs >= rhs;
		case Parameter::GREATER:       return lhs > rhs;
		case Parameter::NOT_EQUAL:     return lhs != rhs;
		default:                       return lhs == rhs;
	}
}

Real normalizeAngleRad(Real a)
{
	const Real twoPi = 6.28318530718f;
	const Real pi = 3.14159265359f;
	while (a > pi)
		a -= twoPi;
	while (a < -pi)
		a += twoPi;
	return a;
}

Coord3D effectiveObjectPosition(const Object *obj)
{
	if (!obj)
		return {0.0f, 0.0f, 0.0f};
	if (const Object *container = obj->getContainedBy())
		return *container->getPosition();
	return *obj->getPosition();
}

Bool isPointInsideTrigger(const Coord3D &pos, PolygonTrigger *trig)
{
	if (!trig)
		return FALSE;
	ICoord3D pt;
	pt.x = REAL_TO_INT_FLOOR(pos.x + 0.5f);
	pt.y = REAL_TO_INT_FLOOR(pos.y + 0.5f);
	pt.z = REAL_TO_INT_FLOOR(pos.z + 0.5f);
	return trig->pointInTrigger(pt);
}

PolygonTrigger *resolveTriggerArea(const AsciiString &areaName)
{
	if (areaName.isEmpty())
		return nullptr;
	if (PolygonTrigger *t = PolygonTrigger::getPolygonTriggerByName(areaName))
		return t;
	for (PolygonTrigger *p = PolygonTrigger::getFirstPolygonTrigger(); p; p = p->getNext())
		if (p->getTriggerName().compareNoCase(areaName.str()) == 0)
			return p;
	return nullptr;
}

// ---------------------------------------------------------------------------
// Player, Object, Team, Template, Upgrade & Tech Resolvers
// ---------------------------------------------------------------------------

Player *resolvePlayer(const AsciiString &rawName)
{
	if (!ThePlayerList)
		return nullptr;
	MapScriptState &st = state();
	if (rawName.isEmpty() || rawName.compareNoCase("<This Player>") == 0)
		return st.currentSidePlayer ? st.currentSidePlayer : ThePlayerList->getLocalPlayer();
	if (rawName.compareNoCase("<Local Player>") == 0 || rawName.compareNoCase("<1st Human Player>") == 0)
		return ThePlayerList->getLocalPlayer();
	if (rawName.compareNoCase("<This Player's Enemy>") == 0)
	{
		Player *me = st.currentSidePlayer ? st.currentSidePlayer : ThePlayerList->getLocalPlayer();
		if (me)
		{
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *other = ThePlayerList->getNthPlayer(i);
				if (other && other != me && other->getDefaultTeam() && me->getRelationship(other->getDefaultTeam()) == ENEMIES)
					return other;
			}
		}
		return ThePlayerList->getLocalPlayer();
	}

	if (TheNameKeyGenerator)
	{
		const NameKeyType key = TheNameKeyGenerator->nameToKey(rawName);
		if (Player *p = ThePlayerList->findPlayerWithNameKey(key))
			return p;
	}

	if (TheSidesList)
	{
		for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
		{
			SidesInfo *si = TheSidesList->getSideInfo(i);
			if (!si)
				continue;
			const AsciiString pn = si->getDict()->getAsciiString(TheKey_playerName);
			if (pn.compareNoCase(rawName.str()) == 0)
			{
				if (TheNameKeyGenerator)
					if (Player *p = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(pn)))
						return p;
				return ThePlayerList->getNthPlayer(i);
			}
		}
	}

	// Alias Player_1 <-> Player1 across official RA3 tutorial maps
	if (rawName.compareNoCase("Player_1") == 0 || rawName.compareNoCase("Player1") == 0)
	{
		const char *alt = (rawName.compareNoCase("Player_1") == 0) ? "Player1" : "Player_1";
		if (TheNameKeyGenerator)
			if (Player *p = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(AsciiString(alt))))
				return p;
		return ThePlayerList->getLocalPlayer();
	}

	if (TheScriptEngine)
		return TheScriptEngine->getPlayerFromAsciiString(rawName);
	return nullptr;
}

void resolveTargetPlayers(const AsciiString &rawName, std::vector<Player *> &out)
{
	out.clear();
	if (!ThePlayerList)
		return;
	if (rawName.compareNoCase("<All Players>") == 0)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (Player *p = ThePlayerList->getNthPlayer(i))
				out.push_back(p);
		return;
	}
	if (Player *p = resolvePlayer(rawName))
		out.push_back(p);
}

Object *findObjectByNameFallback(const char *wanted)
{
	if (!wanted || !*wanted || !TheGameLogic)
		return nullptr;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->isEffectivelyDead() && obj->getName().compareNoCase(wanted) == 0)
			return obj;
		if (ContainModuleInterface *cm = obj->getContain())
		{
			const ContainedItemsList *items = cm->getContainedItemsList();
			if (items)
			{
				for (Object *sub : *items)
					if (sub && !sub->isEffectivelyDead() && sub->getName().compareNoCase(wanted) == 0)
						return sub;
			}
		}
	}
	return nullptr;
}

Object *resolveUnit(const AsciiString &rawName)
{
	if (rawName.isEmpty() || !TheGameLogic)
		return nullptr;
	MapScriptState &st = state();

	auto tryLookup = [&](const char *str) -> Object *
	{
		if (!str || !*str)
			return nullptr;
		const std::string key = normalizeScriptKey(str);
		auto it = st.unitRefs.find(key);
		if (it != st.unitRefs.end())
		{
			Object *refObj = TheGameLogic->findObjectByID(it->second);
			if (refObj && !refObj->isEffectivelyDead())
				return refObj;
		}
		if (TheScriptEngine)
		{
			if (Object *named = TheScriptEngine->getUnitNamed(AsciiString(str)))
				if (!named->isEffectivelyDead())
					return named;
		}
		return findObjectByNameFallback(str);
	};

	if (Object *found = tryLookup(rawName.str()))
		return found;

	// Strip optional "Player_1/" or "<Side>/" prefix (e.g. "Player_1/UNIT - Initial Miner")
	const char *slash = strchr(rawName.str(), '/');
	if (slash && slash[1] != '\0')
		if (Object *found = tryLookup(slash + 1))
			return found;

	return nullptr;
}

Team *resolveTeam(const AsciiString &rawName)
{
	if (rawName.isEmpty() || !TheTeamFactory)
		return nullptr;
	if (Team *t = TheTeamFactory->findTeam(rawName))
		return t;

	// Alias Player_1/... <-> Player1/... and case-insensitive scan across all players' TeamPrototypes
	std::string low = toLowerStr(rawName.str());
	std::string altLow;
	if (low.compare(0, 9, "player_1/") == 0)
		altLow = "player1/" + low.substr(9);
	else if (low.compare(0, 8, "player1/") == 0)
		altLow = "player_1/" + low.substr(8);

	if (ThePlayerList)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (!p || !p->getPlayerTeams())
				continue;
			for (TeamPrototype *proto : *p->getPlayerTeams())
			{
				if (!proto)
					continue;
				const std::string pLow = toLowerStr(proto->getName().str());
				if (pLow == low || (!altLow.empty() && pLow == altLow))
					return TheTeamFactory->findTeam(proto->getName());
			}
		}
	}
	return nullptr;
}

const ThingTemplate *resolveThingTemplate(const char *rawName)
{
	if (!rawName || !*rawName || !TheThingFactory)
		return nullptr;
	if (const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(rawName), FALSE))
		return t;
	if (TheSageAssetManager)
	{
		if (const Sage::Asset *a = TheSageAssetManager->find("GameObject", rawName))
		{
			const std::string eng = Sage::objectName(a->instanceName());
			if (const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(eng.c_str()), FALSE))
				return t;
		}
	}
	const std::string pref = Sage::objectName(rawName);
	if (const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(pref.c_str()), FALSE))
		return t;
	for (const ThingTemplate *it = TheThingFactory->firstTemplate(); it; it = it->friend_getNextTemplate())
		if (it->getName().compareNoCase(rawName) == 0 || it->getName().compareNoCase(pref.c_str()) == 0)
			return it;
	return nullptr;
}

const UpgradeTemplate *resolveUpgradeTemplate(const char *rawName)
{
	if (!rawName || !*rawName || !TheUpgradeCenter)
		return nullptr;
	if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(AsciiString(rawName)))
		return u;
	if (TheSageAssetManager)
	{
		if (const Sage::Asset *a = TheSageAssetManager->find("UpgradeTemplate", rawName))
		{
			const std::string eng = Sage::definitionPrefix() + a->instanceName();
			if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(AsciiString(eng.c_str())))
				return u;
		}
	}
	const std::string pref = Sage::definitionPrefix() + rawName;
	if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(AsciiString(pref.c_str())))
		return u;
	for (const UpgradeTemplate *it = TheUpgradeCenter->firstUpgradeTemplate(); it; it = it->friend_getNext())
		if (it->getUpgradeName().compareNoCase(rawName) == 0 || it->getUpgradeName().compareNoCase(pref.c_str()) == 0)
			return it;
	return nullptr;
}

ScienceType resolvePlayerTech(const char *rawName)
{
	if (!rawName || !*rawName || !TheScienceStore)
		return SCIENCE_INVALID;
	// Note: getScienceFromInternalName hashes any arbitrary string into a NameKey, so we match against
	// the registered names in friend_getScienceNames() (typically "RA3_<PlayerTech>").
	const std::string pref = Sage::definitionPrefix() + rawName;
	std::string canonical;
	if (TheSageAssetManager)
		if (const Sage::Asset *a = TheSageAssetManager->find("PlayerTech", rawName))
			canonical = Sage::definitionPrefix() + a->instanceName();

	for (const AsciiString &full : TheScienceStore->friend_getScienceNames())
	{
		if (full.compareNoCase(pref.c_str()) == 0
		    || full.compareNoCase(rawName) == 0
		    || (!canonical.empty() && full.compareNoCase(canonical.c_str()) == 0))
			return TheScienceStore->getScienceFromInternalName(full);
	}
	return SCIENCE_INVALID;
}

Bool objectMatchesTypeOrList(const Object *obj, const AsciiString &typeOrList)
{
	if (!obj || !obj->getTemplate() || typeOrList.isEmpty())
		return FALSE;
	const std::string objNorm = RA3Tutorial::normalizeName(obj->getTemplate()->getName().str());
	if (typeOrList.startsWith("_OBJECT LIST_"))
	{
		const std::string listKey = toLowerStr(typeOrList.str());
		const MapScriptState &st = state();
		auto it = st.objectLists.find(listKey);
		if (it != st.objectLists.end())
		{
			if (it->second.count(objNorm) != 0)
				return TRUE;
			for (const std::string &entry : it->second)
				if (const ThingTemplate *tt = resolveThingTemplate(entry.c_str()))
					if (obj->getTemplate()->isEquivalentTo(tt))
						return TRUE;
		}
		return FALSE;
	}

	const std::string wantedNorm = RA3Tutorial::normalizeName(typeOrList.str());
	if (objNorm == wantedNorm)
		return TRUE;
	if (const ThingTemplate *wantedTmpl = resolveThingTemplate(typeOrList.str()))
		if (obj->getTemplate()->isEquivalentTo(wantedTmpl))
			return TRUE;
	return FALSE;
}

Bool isCompletedPlayerObject(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead())
		return FALSE;
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return FALSE;
	if (const Drawable *d = obj->getDrawable())
		if (d->getModelConditionFlags().test(MODELCONDITION_STRUCTURE_UNPACKING))
			return FALSE;
	return TRUE;
}

Bool unitHasRA3ObjectStatus(const Object *obj, const AsciiString &statusName);

Bool unitHasRA3ModelCondition(const Object *obj, const AsciiString &condName)
{
	if (!obj || obj->isEffectivelyDead() || condName.isEmpty())
		return FALSE;
	const std::string low = toLowerStr(condName.str());
	auto cmIt = state().customModelConditions.find(obj->getID());
	if (cmIt != state().customModelConditions.end() && cmIt->second.count(low) != 0)
		return TRUE;
	const int bit = ModelConditionFlags::getSingleBitFromName(condName.str());
	if (bit >= 0)
	{
		if (const Drawable *d = obj->getDrawable())
			if (d->getModelConditionFlags().test(static_cast<ModelConditionFlagType>(bit)))
				return TRUE;
	}
	if (condName.compareNoCase("DISGUISED") == 0)
	{
		if (obj->testStatus(OBJECT_STATUS_DISGUISED))
			return TRUE;
		if (const StealthUpdate *su = obj->getStealth())
			if (su->isDisguised())
				return TRUE;
	}
	if (condName.compareNoCase("STRUCTURE_UNPACKING") == 0)
	{
		if (obj->isKindOf(KINDOF_STRUCTURE) && obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			return TRUE;
	}
	if (condName.compareNoCase("BACKING_UP") == 0)
	{
		if (const AIUpdateInterface *ai = obj->getAI())
			if (!ai->isIdle() && state().customObjectStatuses[obj->getID()].count("next_move_is_reverse") != 0)
				return TRUE;
	}
	if (condName.compareNoCase("SHRINK_EFFECT") == 0)
	{
		if (unitHasRA3ObjectStatus(obj, condName))
			return TRUE;
	}
	return FALSE;
}

Bool unitHasRA3ObjectStatus(const Object *obj, const AsciiString &statusName)
{
	if (!obj || obj->isEffectivelyDead() || statusName.isEmpty())
		return FALSE;
	const std::string low = toLowerStr(statusName.str());
	const MapScriptState &st = state();
	auto csIt = st.customObjectStatuses.find(obj->getID());
	if (csIt != st.customObjectStatuses.end() && csIt->second.count(low) != 0)
		return TRUE;

	if (RA3WeaponStatuses::isOn(obj, statusName.str()))
		return TRUE;

	if (statusName.compareNoCase("CONTAINER_OCCUPIED") == 0)
	{
		const ContainModuleInterface *cm = obj->getContain();
		return cm && cm->getContainCount() > 0;
	}
	if (statusName.compareNoCase("NO_ATTACK") == 0)
		return obj->testStatus(OBJECT_STATUS_NO_ATTACK);
	if (statusName.compareNoCase("CANNOT_BE_SOLD") == 0)
		return obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSELLABLE);
	if (statusName.compareNoCase("UNSELECTABLE") == 0)
		return !obj->isSelectable() || obj->testStatus(OBJECT_STATUS_UNSELECTABLE);

	const int bit = ObjectStatusMaskType::getSingleBitFromName(statusName.str());
	if (bit >= 0 && obj->testStatus(static_cast<ObjectStatusTypes>(bit)))
		return TRUE;
	return FALSE;
}

Bool isUnitSelectedByLocalPlayer(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead())
		return FALSE;
	if (const Drawable *d = obj->getDrawable())
		if (d->isSelected())
			return TRUE;
	Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (local && TheAI)
	{
		AIGroupPtr grp = TheAI->createGroup();
		if (grp)
		{
			local->getCurrentSelectionAsAIGroup(grp);
			const Bool inGrp = grp->isMember(const_cast<Object *>(obj));
#if RETAIL_COMPATIBLE_AIGROUP
			TheAI->destroyGroup(grp);
#else
			grp->removeAll();
#endif
			if (inGrp)
				return TRUE;
		}
	}
	return FALSE;
}

void updateUnitAreaExitState(const Object *obj, const AsciiString &areaName, PolygonTrigger *trig)
{
	if (!obj || obj->isEffectivelyDead() || !trig)
		return;
	MapScriptState &st = state();
	const std::pair<ObjectID, std::string> key(obj->getID(), toLowerStr(areaName.str()));
	const Bool inside = isPointInsideTrigger(effectiveObjectPosition(obj), trig);
	if (inside)
	{
		st.unitWasInsideArea.insert(key);
		st.unitExitedArea.erase(key);
	}
	else if (st.unitWasInsideArea.count(key) != 0)
	{
		st.unitExitedArea.insert(key);
	}
}

Waypoint *findFinalWaypointOfPath(const AsciiString &pathLabel, const Coord3D *nearPos)
{
	if (!TheTerrainLogic || pathLabel.isEmpty())
		return nullptr;
	Coord3D ref = nearPos ? *nearPos : Coord3D{0.0f, 0.0f, 0.0f};
	Waypoint *first = TheTerrainLogic->getClosestWaypointOnPath(&ref, pathLabel);
	if (!first)
	{
		for (Waypoint *w = TheTerrainLogic->getFirstWaypoint(); w; w = w->getNext())
		{
			if (w->getPathLabel1().compareNoCase(pathLabel.str()) == 0
			    || w->getPathLabel2().compareNoCase(pathLabel.str()) == 0
			    || w->getPathLabel3().compareNoCase(pathLabel.str()) == 0)
			{
				first = w;
				break;
			}
		}
	}
	if (!first)
		return nullptr;
	Waypoint *cur = first;
	std::set<const Waypoint *> visited;
	while (cur && visited.insert(cur).second && cur->getNumLinks() > 0)
	{
		Waypoint *nxt = cur->getLink(0);
		if (!nxt || visited.count(nxt) != 0)
			break;
		cur = nxt;
	}
	return cur;
}

void updateCameraDistances()
{
	if (!TheTacticalView)
		return;
	MapScriptState &st = state();
	const Coord3D pos = TheTacticalView->getPosition();
	const Real angle = TheTacticalView->getAngle();
	const Real height = TheTacticalView->getCurrentHeightAboveGround();
	const Real zoom = TheTacticalView->getZoom();

	if (!st.hasLastCam)
	{
		st.hasLastCam = true;
		st.lastCamPos = pos;
		st.lastCamAngle = angle;
		st.lastCamHeight = height;
		st.lastCamZoom = zoom;
		return;
	}

	const bool userActive = !TheTacticalView->isDoingScriptedCamera() && !RA3Tutorial::isInputDisabled();
	if (userActive)
	{
		const Real dx = pos.x - st.lastCamPos.x;
		const Real dy = pos.y - st.lastCamPos.y;
		st.cumScrollDist += std::sqrt(dx * dx + dy * dy);

		const Real dAng = std::fabs(normalizeAngleRad(angle - st.lastCamAngle));
		st.cumRotateDeg += dAng * (180.0f / 3.14159265359f);

		const Real dHeight = std::fabs(height - st.lastCamHeight);
		const Real dZoomScaled = std::fabs(zoom - st.lastCamZoom) * 550.0f;
		st.cumZoomDist += (dHeight > dZoomScaled ? dHeight : dZoomScaled);
	}

	st.lastCamPos = pos;
	st.lastCamAngle = angle;
	st.lastCamHeight = height;
	st.lastCamZoom = zoom;
}

void updateTrackedPathsAndAreas()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic->getFrame();

	// Refresh any unit already tracked for NAMED_EXITED_AREA
	for (const auto &kv : st.unitWasInsideArea)
	{
		Object *obj = TheGameLogic->findObjectByID(kv.first);
		if (!obj || obj->isEffectivelyDead())
			continue;
		PolygonTrigger *trig = resolveTriggerArea(AsciiString(kv.second.c_str()));
		if (trig && !isPointInsideTrigger(effectiveObjectPosition(obj), trig))
			st.unitExitedArea.insert(kv);
	}

	// Check active waypoint-following units for NAMED_REACHED_WAYPOINTS_END
	for (auto it = st.activePaths.begin(); it != st.activePaths.end();)
	{
		Object *obj = TheGameLogic->findObjectByID(it->first.first);
		if (!obj || obj->isEffectivelyDead())
		{
			it = st.activePaths.erase(it);
			continue;
		}
		const Coord3D pos = effectiveObjectPosition(obj);
		const Real dx = pos.x - it->second.finalPos.x;
		const Real dy = pos.y - it->second.finalPos.y;
		const Real dist2 = dx * dx + dy * dy;
		const AIUpdateInterface *ai = obj->getAI();
		const bool idle = (ai == nullptr || ai->isIdle()) && (now > it->second.startedFrame + 2);
		if (dist2 <= 40.0f * 40.0f || (idle && dist2 <= 95.0f * 95.0f))
		{
			st.completedPaths.insert(it->first);
			it = st.activePaths.erase(it);
		}
		else
		{
			++it;
		}
	}

	// Enforce maxPlayerPowerPoints cap if set on any player
	if (ThePlayerList)
	{
		for (const auto &kv : st.maxPlayerPowerPoints)
		{
			Player *p = ThePlayerList->getNthPlayer(kv.first);
			if (p && p->getSciencePurchasePoints() > kv.second)
				p->addSciencePurchasePoints(kv.second - p->getSciencePurchasePoints());
		}
	}
}

// ---------------------------------------------------------------------------
// Phase T2: All 39 RA3 Symbolic Condition Evaluators
// ---------------------------------------------------------------------------

Bool evaluateRawRA3Condition(Condition *c)
{
	if (!c)
		return FALSE;
	MapScriptState &st = state();
	const AsciiString &sym = c->getRA3Name();
	if (sym.isEmpty())
		return TheScriptConditions ? TheScriptConditions->evaluateCondition(c) : FALSE;

	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	// 1. Logic, Flags, Timers, Counters & Media
	if (sym == "CONDITION_TRUE")
		return TRUE;
	if (sym == "CONDITION_FALSE")
		return FALSE;

	if (sym == "FLAG")
	{
		const std::string key = normalizeScriptKey(paramStr(c, 0));
		const bool want = (paramInt(c, 1, 1) != 0);
		auto it = st.flags.find(key);
		const bool cur = (it != st.flags.end()) ? it->second : false;
		return cur == want;
	}

	if (sym == "TIMER_EXPIRED")
	{
		const std::string key = normalizeScriptKey(paramStr(c, 0));
		auto it = st.timers.find(key);
		return (it != st.timers.end() && now >= it->second) ? TRUE : FALSE;
	}

	if (sym == "COUNTER")
	{
		const std::string key = normalizeScriptKey(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, Parameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		auto it = st.counters.find(key);
		const Int lhs = (it != st.counters.end()) ? it->second : 0;
		return compareInts(lhs, cmp, rhs);
	}

	if (sym == "HAS_FINISHED_AUDIO")
	{
		const std::string key = toLowerStr(paramStr(c, 0).str());
		auto it = st.audioEndFrames.find(key);
		return (it == st.audioEndFrames.end() || now >= it->second) ? TRUE : FALSE;
	}

	if (sym == "HAS_FINISHED_VIDEO")
	{
		const AsciiString &vid = paramStr(c, 0);
		if (RA3Tutorial::hasFinishedVideo(vid.str()))
			return TRUE;
		return (TheScriptEngine && TheScriptEngine->isVideoComplete(vid, FALSE)) ? TRUE : FALSE;
	}

	if (sym == "MISSION_HOT_SPOT_ACTIVE")
		return RA3Tutorial::isHotSpotActive(paramStr(c, 0).str()) ? TRUE : FALSE;

	if (sym == "UI_STATE_PROPOSITION_STATE")
		return RA3Tutorial::hasProposition(paramStr(c, 0).str()) ? TRUE : FALSE;

	if (sym == "PLAYER_TRIGGERED_SCRIPT_EVENT")
	{
		const AsciiString &ev = paramStr(c, 1);
		if (RA3Tutorial::hasTriggeredEvent(ev.str()))
			return TRUE;
		if (ev.compareNoCase("CONTROL_GROUP_CREATED") == 0)
		{
			if (Player *p = resolvePlayer(paramStr(c, 0)))
			{
				for (Int sq = 0; sq < NUM_HOTKEY_SQUADS; ++sq)
					if (Squad *s = p->getHotkeySquad(sq))
						if (s->getSizeOfGroup() > 0)
							return TRUE;
			}
		}
		return FALSE;
	}

	// 2. Camera Conditions
	if (sym == "CAMERA_ENTERED_AREA")
	{
		if (!TheTacticalView)
			return FALSE;
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 0));
		return trig ? isPointInsideTrigger(TheTacticalView->getPosition(), trig) : FALSE;
	}

	if (sym == "CAMERA_SCROLL_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumScrollDist).first;
		return (st.cumScrollDist - it->second) >= threshold;
	}

	if (sym == "CAMERA_ROTATE_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumRotateDeg).first;
		return (st.cumRotateDeg - it->second) >= threshold;
	}

	if (sym == "CAMERA_ZOOM_DISTANCE")
	{
		const Real threshold = paramReal(c, 0, 0.0f);
		if (RA3Tutorial::isInputDisabled() || (TheTacticalView && TheTacticalView->isDoingScriptedCamera()))
			return FALSE;
		auto it = st.condCamBaseline.find(c);
		if (it == st.condCamBaseline.end())
			it = st.condCamBaseline.emplace(c, st.cumZoomDist).first;
		return (st.cumZoomDist - it->second) >= threshold;
	}

	// 3. Named Unit & Trigger Area Conditions
	if (sym == "NAMED_DESTROYED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return (u == nullptr || u->isEffectivelyDead()) ? TRUE : FALSE;
	}

	if (sym == "NAMED_NOT_DESTROYED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return (u != nullptr && !u->isEffectivelyDead()) ? TRUE : FALSE;
	}

	if (sym == "NAMED_SELECTED")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return isUnitSelectedByLocalPlayer(u);
	}

	if (sym == "NAMED_INSIDE_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		return isPointInsideTrigger(effectiveObjectPosition(u), trig);
	}

	if (sym == "NAMED_OUTSIDE_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		return !isPointInsideTrigger(effectiveObjectPosition(u), trig);
	}

	if (sym == "NAMED_EXITED_AREA")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const AsciiString &areaName = paramStr(c, 1);
		PolygonTrigger *trig = resolveTriggerArea(areaName);
		if (!u || u->isEffectivelyDead() || !trig)
			return FALSE;
		updateUnitAreaExitState(u, areaName, trig);
		return st.unitExitedArea.count(std::make_pair(u->getID(), toLowerStr(areaName.str()))) != 0 ? TRUE : FALSE;
	}

	if (sym == "NAMED_REACHED_WAYPOINTS_END")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const AsciiString &pathName = paramStr(c, 1);
		if (!u || u->isEffectivelyDead() || pathName.isEmpty())
			return FALSE;
		const std::pair<ObjectID, std::string> key(u->getID(), toLowerStr(pathName.str()));
		if (st.completedPaths.count(key) != 0)
			return TRUE;
		if (Waypoint *endWp = findFinalWaypointOfPath(pathName, u->getPosition()))
		{
			const Coord3D pos = effectiveObjectPosition(u);
			const Real dx = pos.x - endWp->getLocation()->x;
			const Real dy = pos.y - endWp->getLocation()->y;
			if (dx * dx + dy * dy <= 40.0f * 40.0f)
			{
				st.completedPaths.insert(key);
				return TRUE;
			}
		}
		return FALSE;
	}

	if (sym == "UNIT_HEALTH")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, Parameter::EQUAL);
		const Int rhsPct = paramInt(c, 2, 100);
		if (!u || u->isEffectivelyDead() || !u->getBodyModule())
			return compareInts(0, cmp, rhsPct);
		const Real maxHp = u->getBodyModule()->getMaxHealth();
		const Real curHp = u->getBodyModule()->getHealth();
		const Int pct = (maxHp > 0.0f) ? static_cast<Int>(std::floor((curHp / maxHp) * 100.0f + 0.5f)) : 0;
		return compareInts(pct, cmp, rhsPct);
	}

	if (sym == "UNIT_USING_STANCE")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const Int wantStance = paramInt(c, 1, 0);
		if (!u || u->isEffectivelyDead())
			return FALSE;
		Int curStance = AIUpdateInterface::RA3_STANCE_GUARD;
		if (const RA3StancesBehavior *sb = RA3StancesBehavior::of(u))
			curStance = sb->currentStance();
		else if (const AIUpdateInterface *ai = u->getAI())
			curStance = ai->getRA3Stance();
		return curStance == wantStance;
	}

	if (sym == "UNIT_HAS_MODELCONDITION")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return unitHasRA3ModelCondition(u, paramStr(c, 1));
	}

	if (sym == "UNIT_HAS_OBJECT_STATUS")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		return unitHasRA3ObjectStatus(u, paramStr(c, 1));
	}

	if (sym == "UNIT_HAS_UPGRADE")
	{
		Object *u = resolveUnit(paramStr(c, 0));
		const UpgradeTemplate *upg = resolveUpgradeTemplate(paramStr(c, 1).str());
		if (!u || u->isEffectivelyDead() || !upg)
			return FALSE;
		if (u->hasUpgrade(upg))
			return TRUE;
		if (upg->getUpgradeType() == UPGRADE_TYPE_PLAYER && u->getControllingPlayer() && u->getControllingPlayer()->hasUpgradeComplete(upg))
			return TRUE;
		return FALSE;
	}

	if (sym == "BUILDING_GARRISONNED_BY_OBJECT_TYPE")
	{
		Object *bldg = resolveUnit(paramStr(c, 0));
		const AsciiString &objType = paramStr(c, 1);
		Player *player = resolvePlayer(paramStr(c, 2));
		if (!bldg || bldg->isEffectivelyDead() || !bldg->getContain())
			return FALSE;
		const ContainedItemsList *items = bldg->getContain()->getContainedItemsList();
		if (!items)
			return FALSE;
		for (Object *sub : *items)
		{
			if (!sub || sub->isEffectivelyDead())
				continue;
			if (player && sub->getControllingPlayer() != player)
				continue;
			if (objectMatchesTypeOrList(sub, objType))
				return TRUE;
		}
		return FALSE;
	}

	// 4. Team Conditions
	if (sym == "TEAM_DESTROYED")
	{
		Team *t = resolveTeam(paramStr(c, 0));
		if (!t || st.populatedTeams.count(t) == 0)
			return FALSE;
		for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			if (Object *m = it.cur())
				if (!m->isEffectivelyDead())
					return FALSE;
		return TRUE;
	}

	if (sym == "TEAM_HAS_UNITS")
	{
		Team *t = resolveTeam(paramStr(c, 0));
		if (!t)
			return FALSE;
		for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
			if (Object *m = it.cur())
				if (!m->isEffectivelyDead())
					return TRUE;
		return FALSE;
	}

	if (sym == "TEAM_COMPARE_NUM_MEMBERS")
	{
		Team *t = resolveTeam(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, Parameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		Int count = 0;
		if (t)
		{
			for (DLINK_ITERATOR<Object> it = t->iterate_TeamMemberList(); !it.done(); it.advance())
				if (Object *m = it.cur())
					if (!m->isEffectivelyDead())
						++count;
		}
		return compareInts(count, cmp, rhs);
	}

	// 5. Player Conditions
	if (sym == "SKIRMISH_PLAYER_FACTION")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const AsciiString &wantFac = paramStr(c, 1);
		if (!p || wantFac.isEmpty())
			return FALSE;
		const AsciiString side = p->getSide();
		if (side.compareNoCase(wantFac.str()) == 0)
			return TRUE;
		if (p->getPlayerTemplate() && p->getPlayerTemplate()->getSide().compareNoCase(wantFac.str()) == 0)
			return TRUE;
		return FALSE;
	}

	if (sym == "PLAYER_HAS_CREDITS")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, Parameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const Int lhs = (p && p->getMoney()) ? static_cast<Int>(p->getMoney()->countMoney()) : 0;
		return compareInts(lhs, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_PLAYER_TECH")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const ScienceType sci = resolvePlayerTech(paramStr(c, 1).str());
		return (p && sci != SCIENCE_INVALID && p->hasScience(sci)) ? TRUE : FALSE;
	}

	if (sym == "PLAYER_TRIGGERED_SPECIAL_POWER")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		if (!p)
			return FALSE;
		const std::string pwr = RA3Tutorial::normalizeName(paramStr(c, 1).str());
		auto it = st.triggeredPowers.find(p->getPlayerIndex());
		return (it != st.triggeredPowers.end() && it->second.count(pwr) != 0) ? TRUE : FALSE;
	}

	if (sym == "PLAYER_TRIGGERED_SPECIAL_POWER_FROM_NAMED")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const std::string pwr = RA3Tutorial::normalizeName(paramStr(c, 1).str());
		Object *u = resolveUnit(paramStr(c, 2));
		if (!p || !u)
			return FALSE;
		auto it = st.triggeredPowersFromUnit.find(std::make_pair(p->getPlayerIndex(), u->getID()));
		return (it != st.triggeredPowersFromUnit.end() && it->second.count(pwr) != 0) ? TRUE : FALSE;
	}

	if (sym == "PLAYER_LOST_OBJECT_TYPE")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const AsciiString &typeOrList = paramStr(c, 1);
		if (!p || typeOrList.isEmpty())
			return FALSE;
		auto it = st.lostObjectTypes.find(p->getPlayerIndex());
		if (it == st.lostObjectTypes.end())
			return FALSE;
		if (typeOrList.startsWith("_OBJECT LIST_"))
		{
			auto listIt = st.objectLists.find(toLowerStr(typeOrList.str()));
			if (listIt != st.objectLists.end())
				for (const std::string &entry : listIt->second)
					if (it->second.count(entry) != 0)
						return TRUE;
			return FALSE;
		}
		return it->second.count(RA3Tutorial::normalizeName(typeOrList.str())) != 0 ? TRUE : FALSE;
	}

	if (sym == "PLAYER_HAS_OBJECT_COMPARISON")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, Parameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &typeOrList = paramStr(c, 3);
		Int count = 0;
		if (p && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj) && objectMatchesTypeOrList(obj, typeOrList))
					++count;
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, Parameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &typeOrList = paramStr(c, 3);
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 4));
		Int count = 0;
		if (p && trig && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (obj->getControllingPlayer() == p && isCompletedPlayerObject(obj) && objectMatchesTypeOrList(obj, typeOrList)
				    && isPointInsideTrigger(effectiveObjectPosition(obj), trig))
					++count;
			}
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_NUMBER_OBJECTS_WITH_MODELCONDITION")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, Parameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &condStr = paramStr(c, 3);
		Int count = 0;
		if (p && TheGameLogic)
		{
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && unitHasRA3ModelCondition(obj, condStr))
					++count;
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "PLAYER_HAS_COMPARISON_UNIT_KIND")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		const Int cmp = paramInt(c, 1, Parameter::EQUAL);
		const Int rhs = paramInt(c, 2, 0);
		const AsciiString &kindStr = paramStr(c, 3);
		Int count = 0;
		if (p)
		{
			if (kindStr.compareNoCase("BEACON") == 0)
			{
				auto bIt = st.activeAIBeacons.find(p->getPlayerIndex());
				if (bIt != st.activeAIBeacons.end() && bIt->second > 0)
					count += bIt->second;
				if (TheGameLogic && TheSageAssetManager)
				{
					for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
						if (obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && obj->getTemplate()
						    && TheSageAssetManager->gameObjectKindOf(obj->getTemplate()->getName().str(), "BEACON"))
							++count;
				}
			}
			else if (TheGameLogic)
			{
				const int kBit = KindOfMaskType::getSingleBitFromName(kindStr.str());
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (obj->getControllingPlayer() != p || !isCompletedPlayerObject(obj))
						continue;
					if (kBit >= 0 && obj->isKindOf(static_cast<KindOfType>(kBit)))
						++count;
					else if (kBit < 0 && TheSageAssetManager && obj->getTemplate()
					         && TheSageAssetManager->gameObjectKindOf(obj->getTemplate()->getName().str(), kindStr.str()))
						++count;
				}
			}
		}
		return compareInts(count, cmp, rhs);
	}

	if (sym == "SKIRMISH_PLAYER_HAS_UNITS_IN_AREA")
	{
		Player *p = resolvePlayer(paramStr(c, 0));
		PolygonTrigger *trig = resolveTriggerArea(paramStr(c, 1));
		if (!p || !trig || !TheGameLogic)
			return FALSE;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p || obj->isEffectivelyDead())
				continue;
			if (obj->isKindOf(KINDOF_INERT) || obj->isKindOf(KINDOF_SHRUBBERY) || obj->getID() == p->getRA3SpellBook())
				continue;
			if (isPointInsideTrigger(effectiveObjectPosition(obj), trig))
				return TRUE;
		}
		return FALSE;
	}

	if (st.loggedUnknownConditions.insert(sym.str()).second)
	{
		fprintf(stderr, "[ra3scripts] WARNING: unknown RA3 condition '%s'\n", sym.str());
		fflush(stderr);
	}
	return FALSE;
}

Bool evaluateRA3Condition(Condition *c)
{
	if (!c)
		return FALSE;
	if (!c->isRA3Enabled())
		return TRUE;
	Bool val = evaluateRawRA3Condition(c);
	if (c->isRA3Inverted())
		val = !val;
	return val;
}

Bool evaluateScriptOrConditions(Script *s)
{
	if (!s)
		return FALSE;
	OrCondition *orHead = s->getOrCondition();
	if (!orHead)
		return FALSE; // Empty IF list in SAGE/RA3 (e.g. Lib_End_Mission OVERRIDE ME placeholders) is FALSE

	for (OrCondition *orC = orHead; orC; orC = orC->getNextOrCondition())
	{
		Condition *andHead = orC->getFirstAndCondition();
		if (!andHead)
			continue; // An empty OrCondition clause has 0 conditions -> FALSE
		bool allTrue = true;
		bool anyEnabled = false;
		for (Condition *c = andHead; c; c = c->getNext())
		{
			if (!c->isRA3Enabled())
				continue;
			anyEnabled = true;
			if (!evaluateRA3Condition(c))
			{
				allTrue = false;
				break;
			}
		}
		if (anyEnabled && allTrue)
			return TRUE;
	}
	return FALSE;
}

// Forward declaration for Phase T3 action execution (returns wait kind if sequential script should pause on this action)
ActiveSeqRun::WaitKind executeSingleRA3Action(ScriptAction *a, Coord3D *outWaitGoal);

void executeActionChainImmediate(ScriptAction *head)
{
	for (ScriptAction *a = head; a; a = a->getNext())
	{
		if (!a->isRA3Enabled())
			continue;
		executeSingleRA3Action(a, nullptr);
	}
}

void advanceSequentialRun(ActiveSeqRun &run)
{
	Player *savedSidePlayer = state().currentSidePlayer;
	state().currentSidePlayer = run.sidePlayer;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	while (run.nextAction)
	{
		if (run.waitKind != ActiveSeqRun::WAIT_NONE)
		{
			Object *u = resolveUnit(run.unitName);
			bool doneWaiting = false;
			if (!u || u->isEffectivelyDead())
			{
				doneWaiting = true;
			}
			else if (run.waitKind == ActiveSeqRun::WAIT_EXIT_CONTAINER)
			{
				doneWaiting = (u->getContainedBy() == nullptr);
			}
			else if (run.waitKind == ActiveSeqRun::WAIT_MOVE_FINISH)
			{
				const Coord3D pos = effectiveObjectPosition(u);
				const Real dx = pos.x - run.waitGoal.x;
				const Real dy = pos.y - run.waitGoal.y;
				const AIUpdateInterface *ai = u->getAI();
				const bool idle = (ai == nullptr || ai->isIdle()) && (now > run.waitStartedFrame + 1);
				doneWaiting = (dx * dx + dy * dy <= 30.0f * 30.0f) || idle || (now > run.waitStartedFrame + 450);
			}
			else if (run.waitKind == ActiveSeqRun::WAIT_WAYPOINT_PATH)
			{
				const Coord3D pos = effectiveObjectPosition(u);
				const Real dx = pos.x - run.waitGoal.x;
				const Real dy = pos.y - run.waitGoal.y;
				const AIUpdateInterface *ai = u->getAI();
				const bool idle = (ai == nullptr || ai->isIdle()) && (now > run.waitStartedFrame + 2);
				doneWaiting = (dx * dx + dy * dy <= 35.0f * 35.0f) || idle || (now > run.waitStartedFrame + 900);
			}
			if (!doneWaiting)
				break;
			run.waitKind = ActiveSeqRun::WAIT_NONE;
		}

		ScriptAction *act = run.nextAction;
		run.nextAction = act->getNext();
		if (!act->isRA3Enabled())
			continue;
		Coord3D goal = {0.0f, 0.0f, 0.0f};
		const ActiveSeqRun::WaitKind wk = executeSingleRA3Action(act, &goal);
		if (wk != ActiveSeqRun::WAIT_NONE && run.nextAction != nullptr)
		{
			run.waitKind = wk;
			run.waitGoal = goal;
			run.waitStartedFrame = now;
			break;
		}
	}

	state().currentSidePlayer = savedSidePlayer;
}

void updateSequentialRuns()
{
	std::vector<ActiveSeqRun> &runs = state().activeSeqRuns;
	for (size_t i = 0; i < runs.size();)
	{
		advanceSequentialRun(runs[i]);
		if (runs[i].nextAction == nullptr && runs[i].waitKind == ActiveSeqRun::WAIT_NONE)
			runs.erase(runs.begin() + static_cast<ptrdiff_t>(i));
		else
			++i;
	}
}

void evaluateAndRunScriptList(Script *head)
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic->getFrame();

	for (Script *s = head; s; s = s->getNext())
	{
		if (!s->isActive() || s->isSubroutine())
			continue;

		if (s->getDelayEvalSeconds() > 0)
		{
			auto it = st.nextEvalFrame.find(s);
			if (it == st.nextEvalFrame.end())
			{
				const UnsignedInt target = now + static_cast<UnsignedInt>(s->getDelayEvalSeconds() * LOGICFRAMES_PER_SECOND);
				st.nextEvalFrame[s] = target;
				if (now < target)
					continue;
			}
			else if (now < it->second)
			{
				continue;
			}
			st.nextEvalFrame[s] = now + static_cast<UnsignedInt>(s->getDelayEvalSeconds() * LOGICFRAMES_PER_SECOND);
		}

		if (evaluateScriptOrConditions(s))
		{
			if (s->isOneShot())
				s->setActive(false);

			if (s->isRA3Sequential() && s->getRA3SequentialUnit().isNotEmpty() && s->getAction() != nullptr)
			{
				ActiveSeqRun run;
				run.script = s;
				run.sidePlayer = st.currentSidePlayer;
				run.unitName = s->getRA3SequentialUnit();
				run.nextAction = s->getAction();
				advanceSequentialRun(run);
				if (run.nextAction != nullptr || run.waitKind != ActiveSeqRun::WAIT_NONE)
					st.activeSeqRuns.push_back(run);
			}
			else
			{
				executeActionChainImmediate(s->getAction());
			}
		}
		else if (s->getFalseAction() != nullptr)
		{
			if (s->isOneShot())
				s->setActive(false);
			executeActionChainImmediate(s->getFalseAction());
		}
	}
}

void evaluateAndRunScriptGroupTree(ScriptGroup *grpHead)
{
	for (ScriptGroup *g = grpHead; g; g = g->getNext())
	{
		if (!g->isActive() || g->isSubroutine())
			continue;
		evaluateAndRunScriptList(g->getScript());
		if (g->getFirstChildGroup())
			evaluateAndRunScriptGroupTree(g->getFirstChildGroup());
	}
}

// ---------------------------------------------------------------------------
// Phase T3: All 134 Symbolic RA3 Script Actions & Helpers
// ---------------------------------------------------------------------------

const AsciiString &actStr(ScriptAction *a, Int idx)
{
	const Parameter *p = (a && idx >= 0 && idx < a->getNumParameters()) ? a->getParameter(idx) : nullptr;
	return p ? p->getString() : AsciiString::TheEmptyString;
}

Int actInt(ScriptAction *a, Int idx, Int defVal = 0)
{
	const Parameter *p = (a && idx >= 0 && idx < a->getNumParameters()) ? a->getParameter(idx) : nullptr;
	if (!p)
		return defVal;
	if (p->getInt() != 0 || p->getReal() == 0.0f)
		return p->getInt();
	return static_cast<Int>(p->getReal());
}

Real actReal(ScriptAction *a, Int idx, Real defVal = 0.0f)
{
	const Parameter *p = (a && idx >= 0 && idx < a->getNumParameters()) ? a->getParameter(idx) : nullptr;
	if (!p)
		return defVal;
	if (p->getReal() != 0.0f || p->getInt() == 0)
		return p->getReal();
	return static_cast<Real>(p->getInt());
}

Bool actBool(ScriptAction *a, Int idx, Bool defVal = FALSE)
{
	const Parameter *p = (a && idx >= 0 && idx < a->getNumParameters()) ? a->getParameter(idx) : nullptr;
	if (!p)
		return defVal;
	return (p->getInt() != 0 || p->getReal() != 0.0f) ? TRUE : FALSE;
}

void setScriptOrGroupEnabledRecursive(ScriptGroup *grpHead, const std::string &targetKey, bool enable)
{
	MapScriptState &st = state();
	for (ScriptGroup *g = grpHead; g; g = g->getNext())
	{
		if (normalizeScriptKey(g->getName()) == targetKey)
			g->setActive(enable);
		for (Script *s = g->getScript(); s; s = s->getNext())
		{
			if (normalizeScriptKey(s->getName()) == targetKey)
			{
				s->setActive(enable);
				if (enable)
					st.nextEvalFrame.erase(s);
			}
		}
		if (g->getFirstChildGroup())
			setScriptOrGroupEnabledRecursive(g->getFirstChildGroup(), targetKey, enable);
	}
}

void setScriptOrGroupEnabledAllSides(const AsciiString &rawName, bool enable)
{
	if (!TheSidesList || rawName.isEmpty())
		return;
	MapScriptState &st = state();
	const std::string targetKey = normalizeScriptKey(rawName);
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		SidesInfo *si = TheSidesList->getSideInfo(i);
		ScriptList *sl = si ? si->getScriptList() : nullptr;
		if (!sl)
			continue;
		for (Script *s = sl->getScript(); s; s = s->getNext())
		{
			if (normalizeScriptKey(s->getName()) == targetKey)
			{
				s->setActive(enable);
				if (enable)
					st.nextEvalFrame.erase(s);
			}
		}
		setScriptOrGroupEnabledRecursive(sl->getScriptGroup(), targetKey, enable);
	}
}

Relationship parseScriptRelation(const Parameter *p)
{
	if (!p)
		return NEUTRAL;
	const AsciiString &s = p->getString();
	if (s.isNotEmpty())
	{
		if (s.compareNoCase("Enemy") == 0 || s.compareNoCase("Enemies") == 0)
			return ENEMIES;
		if (s.compareNoCase("Friend") == 0 || s.compareNoCase("Allies") == 0 || s.compareNoCase("Ally") == 0)
			return ALLIES;
		if (s.compareNoCase("Neutral") == 0)
			return NEUTRAL;
	}
	switch (p->getInt())
	{
		case Parameter::REL_ENEMY:   return ENEMIES;
		case Parameter::REL_FRIEND:  return ALLIES;
		case Parameter::REL_NEUTRAL:
		default:                     return NEUTRAL;
	}
}

const SpecialPowerTemplate *resolveSpecialPowerTemplate(const char *rawName)
{
	if (!rawName || !*rawName || !TheSpecialPowerStore)
		return nullptr;
	if (const SpecialPowerTemplate *sp = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(rawName)))
		return sp;
	if (TheSageAssetManager)
	{
		if (const Sage::Asset *a = TheSageAssetManager->find("SpecialPowerTemplate", rawName))
		{
			const std::string eng = Sage::definitionPrefix() + a->instanceName();
			if (const SpecialPowerTemplate *sp = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(eng.c_str())))
				return sp;
		}
	}
	const std::string pref = Sage::definitionPrefix() + rawName;
	if (const SpecialPowerTemplate *sp = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(pref.c_str())))
		return sp;
	return nullptr;
}

void refreshObjectTeamAppearance(Object *obj)
{
	if (!obj)
		return;
	obj->updateUpgradeModules();
	if (Drawable *draw = obj->getDrawable())
	{
		if (TheGlobalData && TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			draw->setIndicatorColor(obj->getNightIndicatorColor());
		else
			draw->setIndicatorColor(obj->getIndicatorColor());
	}
}

void transferObjectTeamPreservingScriptMove(Object *u, Team *newTeam)
{
	if (!u || !newTeam)
		return;
	const MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const AIUpdateInterface *aiBefore = u->getAIUpdateInterface();
	const bool wasBusy = aiBefore && !aiBefore->isIdle();

	u->setTeam(newTeam);
	refreshObjectTeamAppearance(u);

	// Object::setTeam -> Object::onCapture calls aiIdle(CMD_FROM_AI) when transferring across non-allied players
	// (e.g. PlyrCivilian -> Player_1 right after MOVE_NAMED_UNIT_TO in Lesson 1 Donut Shop Peacekeeper 04..12 Exit).
	auto it = st.lastScriptMoveGoals.find(u->getID());
	if (it != st.lastScriptMoveGoals.end() && (wasBusy || it->second.second == now))
	{
		if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			if (ai->isIdle())
				ai->aiMoveToPosition(&it->second.first, CMD_FROM_SCRIPT);
	}
}

void applyPanelFlagToSingleObject(Object *obj, const AsciiString &flagName, Bool enable)
{
	if (!obj || obj->isEffectivelyDead())
		return;
	if (flagName.compareNoCase("Enabled") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_DISABLED, !enable);
	}
	else if (flagName.compareNoCase("Powered") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNPOWERED, !enable);
	}
	else if (flagName.compareNoCase("Indestructible") == 0)
	{
		if (BodyModuleInterface *body = obj->getBodyModule())
			body->setIndestructible(enable);
	}
	else if (flagName.compareNoCase("Unsellable") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNSELLABLE, enable);
	}
	else if (flagName.compareNoCase("Selectable") == 0)
	{
		if (obj->isSelectable() != enable)
			obj->setSelectable(enable);
		if (!enable && TheInGameUI && obj->getDrawable() && obj->getDrawable()->isSelected())
			TheInGameUI->deselectDrawable(obj->getDrawable());
	}
	else if (flagName.compareNoCase("AI Recruitable") == 0)
	{
		if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
			ai->setIsRecruitable(enable);
	}
	else if (flagName.compareNoCase("Player Targetable") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_TARGETABLE, enable);
	}
}

void applyStatusChangeToObject(Object *obj, const AsciiString &statusName, Bool on)
{
	if (!obj || obj->isEffectivelyDead() || statusName.isEmpty())
		return;
	MapScriptState &st = state();
	const std::string low = toLowerStr(statusName.str());
	if (on)
		st.customObjectStatuses[obj->getID()].insert(low);
	else
		st.customObjectStatuses[obj->getID()].erase(low);

	RA3WeaponStatuses::set(obj, statusName.str(), on != FALSE);

	if (statusName.compareNoCase("CANNOT_BE_SOLD") == 0)
	{
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNSELLABLE, on);
	}
	else if (statusName.compareNoCase("NO_ATTACK") == 0)
	{
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_ATTACK), on);
	}
	else if (statusName.compareNoCase("UNSELECTABLE") == 0)
	{
		obj->setSelectable(!on);
	}
	else if (statusName.compareNoCase("NEXT_MOVE_IS_REVERSE") == 0)
	{
		if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
			ai->setRA3ReverseMove(on);
	}
	else
	{
		const int bit = ObjectStatusMaskType::getSingleBitFromName(statusName.str());
		if (bit >= 0)
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(static_cast<ObjectStatusTypes>(bit)), on);
	}
}

void applyModelConditionToObject(Object *obj, const AsciiString &condName, Real durationSec, Bool setOn)
{
	if (!obj || obj->isEffectivelyDead() || condName.isEmpty())
		return;
	MapScriptState &st = state();
	const std::string low = toLowerStr(condName.str());
	const int bit = ModelConditionFlags::getSingleBitFromName(condName.str());
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	if (setOn)
	{
		st.customModelConditions[obj->getID()].insert(low);
		if (durationSec > 0.0f)
		{
			const UnsignedInt expFrame = now + static_cast<UnsignedInt>(std::ceil(durationSec * LOGICFRAMES_PER_SECOND));
			st.customModelConditionExpirations[obj->getID()] = expFrame;
			if (bit >= 0)
				RA3WeaponStatuses::setTimedCondition(obj, static_cast<ModelConditionFlagType>(bit), expFrame);
		}
		else if (bit >= 0)
		{
			obj->setModelConditionState(static_cast<ModelConditionFlagType>(bit));
		}
	}
	else
	{
		st.customModelConditions[obj->getID()].erase(low);
		if (bit >= 0)
			obj->clearModelConditionState(static_cast<ModelConditionFlagType>(bit));
	}
}

void updateExpiredCustomModelConditions()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	if (st.customModelConditionExpirations.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto it = st.customModelConditionExpirations.begin(); it != st.customModelConditionExpirations.end();)
	{
		if (now >= it->second)
		{
			st.customModelConditions.erase(it->first);
			it = st.customModelConditionExpirations.erase(it);
		}
		else
		{
			++it;
		}
	}
}

void updateScriptFlashes()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic->getFrame();
	const bool pulseFrame = (now % LOGICFRAMES_PER_SECOND) == 0;

	for (auto it = st.scriptFlashUntil.begin(); it != st.scriptFlashUntil.end();)
	{
		if (now >= it->second)
		{
			it = st.scriptFlashUntil.erase(it);
		}
		else
		{
			if (pulseFrame)
				if (Object *o = TheGameLogic->findObjectByID(it->first))
					if (!o->isEffectivelyDead())
						if (Drawable *d = o->getDrawable())
							d->flashAsSelected();
			++it;
		}
	}

	if (pulseFrame)
	{
		for (const auto &kv : st.scriptOutlines)
		{
			if (kv.second != 0 && st.scriptFlashUntil.count(kv.first) == 0)
				if (Object *o = TheGameLogic->findObjectByID(kv.first))
					if (!o->isEffectivelyDead())
						if (Drawable *d = o->getDrawable())
							d->flashAsSelected();
		}
	}
}

void applyReverseMoveIfArmed(Object *u)
{
	if (!u)
		return;
	const MapScriptState &st = state();
	auto it = st.customObjectStatuses.find(u->getID());
	if (it != st.customObjectStatuses.end() && it->second.count("next_move_is_reverse") != 0)
		if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			ai->setRA3ReverseMove(TRUE);
}

void instantContainObject(Object *passenger, Object *container)
{
	if (!passenger || passenger->isEffectivelyDead() || !container || container->isEffectivelyDead())
		return;
	ContainModuleInterface *cm = container->getContain();
	if (!cm)
		return;
	if (Object *prev = passenger->getContainedBy())
	{
		if (prev == container)
			return;
		if (ContainModuleInterface *prevCm = prev->getContain())
			prevCm->removeFromContain(passenger, TRUE);
	}
	if (AIUpdateInterface *ai = passenger->getAIUpdateInterface())
		ai->aiIdle(CMD_FROM_SCRIPT);
	passenger->setPosition(container->getPosition());
	cm->addToContain(passenger);
}

void contextSensitiveAttackUnit(Object *attacker, Object *target)
{
	if (!attacker || attacker->isEffectivelyDead() || !target || target->isEffectivelyDead())
		return;
	AIUpdateInterface *ai = attacker->getAIUpdateInterface();
	if (!ai)
		return;
	// Engineers / infiltrators / garrisonable buildings enter when appropriate; combat units attack
	ContainModuleInterface *tcm = target->getContain();
	if (attacker->isKindOf(KINDOF_INFANTRY) && tcm
	    && (tcm->isRA3EngineerContain() || tcm->isGarrisonable())
	    && tcm->isValidContainerFor(attacker, TRUE)
	    && attacker->getRelationship(target) != ENEMIES)
	{
		ai->aiEnter(target, CMD_FROM_SCRIPT);
		return;
	}
	if (attacker->getTemplate())
	{
		const std::string norm = RA3Tutorial::normalizeName(attacker->getTemplate()->getName().str());
		if (norm.find("engineer") != std::string::npos && target->isKindOf(KINDOF_STRUCTURE))
		{
			ai->aiEnter(target, CMD_FROM_SCRIPT);
			return;
		}
	}
	ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

void executeCommandButtonOnUnit(Object *u, const AsciiString &cmdName, Object *targetObj)
{
	if (!u || u->isEffectivelyDead() || cmdName.isEmpty())
		return;
	RA3UIData::Command rc;
	if (RA3UIData::command(cmdName.str(), rc))
	{
		if (rc.type == "EVACUATE")
		{
			if (ContainModuleInterface *cm = u->getContain())
				cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
			else if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
			return;
		}
		if (rc.type == "SPECIAL_POWER" && !rc.power.empty())
		{
			if (const SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(rc.power.c_str()))
			{
				if (SpecialPowerModuleInterface *spm = u->getSpecialPowerModule(sp))
				{
					spm->setReadyFrame(0);
					if (targetObj)
						spm->doSpecialPowerAtObject(targetObj, 0);
					else if (rc.targetType == 0 || rc.targetType == 1)
						spm->doSpecialPowerAtLocation(u->getPosition(), u->getOrientation(), 0);
					else
						spm->doSpecialPower(0);
					return;
				}
			}
		}
		if (rc.type == "UNIT_BUILD" && !rc.object.empty())
		{
			const ThingTemplate *tt = resolveThingTemplate(rc.object.c_str());
			ProductionUpdateInterface *pu = u->getProductionUpdateInterface();
			if (tt && pu)
			{
				if (Player *owner = u->getControllingPlayer())
				{
					const Int cost = tt->calcCostToBuild(owner);
					if (static_cast<Int>(owner->getMoney()->countMoney()) < cost)
						owner->getMoney()->deposit(static_cast<UnsignedInt>(cost), FALSE);
				}
				pu->queueCreateUnit(tt, pu->requestUniqueUnitID());
				return;
			}
		}
		if ((rc.type == "OBJECT_UPGRADE" || rc.type == "PLAYER_UPGRADE") && !rc.upgrade.empty())
		{
			if (const UpgradeTemplate *ut = resolveUpgradeTemplate(rc.upgrade.c_str()))
			{
				if (ProductionUpdateInterface *pu = u->getProductionUpdateInterface())
					pu->queueUpgrade(ut);
				else
					u->giveUpgrade(ut);
				return;
			}
		}
	}
	// Fallback name matching if LogicCommand metadata wasn't found
	const std::string low = toLowerStr(cmdName.str());
	if (low.find("evacuate") != std::string::npos)
	{
		if (ContainModuleInterface *cm = u->getContain())
			cm->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
	}
}

void setStanceOnObject(Object *u, Int stance)
{
	if (!u || u->isEffectivelyDead())
		return;
	if (RA3StancesBehavior *sb = RA3StancesBehavior::of(u))
	{
		if (sb->setStance(stance))
			return;
	}
	if (AIUpdateInterface *ai = u->getAIUpdateInterface())
		ai->ra3OrderStance(stance);
}

RadarEventType mapRA3RadarEventType(Int ra3Ev)
{
	switch (ra3Ev)
	{
		case 0:  return RADAR_EVENT_INFORMATION;
		case 1:  return RADAR_EVENT_CONSTRUCTION;
		case 2:  return RADAR_EVENT_UPGRADE;
		case 3:  return RADAR_EVENT_UNDER_ATTACK;
		case 4:  return RADAR_EVENT_INFILTRATION;
		case 5:  return RADAR_EVENT_BEACON_PULSE;
		default: return RADAR_EVENT_INFORMATION;
	}
}

Bool isCoOpCombatUnit(const Object *obj)
{
	if (!obj || obj->isEffectivelyDead() || !obj->getTemplate())
		return FALSE;
	if (obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_HARVESTER) || obj->isKindOf(KINDOF_IGNORES_SELECT_ALL))
		return FALSE;
	if (obj->getContainedBy() != nullptr || !obj->getAIUpdateInterface())
		return FALSE;
	const std::string norm = RA3Tutorial::normalizeName(obj->getTemplate()->getName().str());
	if (norm.find("miner") != std::string::npos || norm.find("mcv") != std::string::npos
	    || norm.find("spellbook") != std::string::npos || norm.find("engineer") != std::string::npos)
		return FALSE;
	return TRUE;
}

Player *findCoOpAllyAIPlayer()
{
	if (!ThePlayerList)
		return nullptr;
	Player *local = ThePlayerList->getLocalPlayer();
	MapScriptState &st = state();
	for (Int pIdx : st.aiMakeBasePlayers)
	{
		Player *p = ThePlayerList->getNthPlayer(pIdx);
		if (p && p != local && p->getPlayerType() == PLAYER_COMPUTER)
		{
			if (!local || !p->getDefaultTeam() || local->getRelationship(p->getDefaultTeam()) == ALLIES)
				return p;
		}
	}
	if (Player *p2 = resolvePlayer(AsciiString("Player_2")))
		if (p2 != local && p2->getPlayerType() == PLAYER_COMPUTER)
			return p2;
	return nullptr;
}

Object *findNearestEnemyNearPosition(Player *allyAI, const Coord3D &center, Real maxRadius, Bool preferStructures)
{
	if (!allyAI || !TheGameLogic)
		return nullptr;
	Object *best = nullptr;
	Real bestScore = maxRadius * maxRadius;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_INERT))
			continue;
		if (allyAI->getRelationship(obj->getTeam()) != ENEMIES)
			continue;
		if (!obj->getBodyModule() || obj->getBodyModule()->isIndestructible())
			continue;
		const Coord3D *p = obj->getPosition();
		const Real dx = p->x - center.x;
		const Real dy = p->y - center.y;
		Real d2 = dx * dx + dy * dy;
		if (d2 > maxRadius * maxRadius)
			continue;
		if (preferStructures && obj->isKindOf(KINDOF_STRUCTURE))
			d2 *= 0.25f;
		if (d2 < bestScore)
		{
			bestScore = d2;
			best = obj;
		}
	}
	return best;
}

Bool buildingHasCommandForUnit(Object *builder, const ThingTemplate *unitTmpl)
{
	if (!builder || !unitTmpl)
		return FALSE;
	if (TheControlBar)
	{
		if (const CommandSet *cs = TheControlBar->findCommandSet(builder->getCommandSetString()))
		{
			for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *cb = cs->getCommandButton(i);
				if (cb && (cb->getCommandType() == GUI_COMMAND_UNIT_BUILD || cb->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT)
				    && cb->getThingTemplate() && cb->getThingTemplate()->isEquivalentTo(unitTmpl))
					return TRUE;
			}
		}
	}
	const std::string bNorm = RA3Tutorial::normalizeName(builder->getTemplate()->getName().str());
	if (unitTmpl->isKindOf(KINDOF_AIRCRAFT))
		return (builder->isKindOf(KINDOF_FS_AIRFIELD) || bNorm.find("airfield") != std::string::npos) ? TRUE : FALSE;
	if (unitTmpl->isKindOf(KINDOF_VEHICLE))
		return (builder->isKindOf(KINDOF_FS_WARFACTORY) || bNorm.find("warfactory") != std::string::npos) ? TRUE : FALSE;
	if (unitTmpl->isKindOf(KINDOF_INFANTRY))
		return (builder->isKindOf(KINDOF_FS_BARRACKS) || bNorm.find("barracks") != std::string::npos) ? TRUE : FALSE;
	return FALSE;
}

void queueCoOpAIProductionForNewlyAllowedUnit(Player *aiPlayer, const ThingTemplate *unitTmpl)
{
	if (!aiPlayer || !unitTmpl || !TheGameLogic || unitTmpl->isKindOf(KINDOF_STRUCTURE))
		return;
	const std::string norm = RA3Tutorial::normalizeName(unitTmpl->getName().str());
	if (norm.find("miner") != std::string::npos || norm.find("mcv") != std::string::npos
	    || norm.find("engineer") != std::string::npos)
		return;

	MapScriptState &st = state();
	st.coopAllowedUnit = unitTmpl;
	aiPlayer->setCanBuildUnits(TRUE);

	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != aiPlayer || !obj->isKindOf(KINDOF_STRUCTURE))
			continue;
		ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();
		if (!pu || !buildingHasCommandForUnit(obj, unitTmpl))
			continue;
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_DISABLED, FALSE);
		obj->setScriptStatus(OBJECT_STATUS_SCRIPT_UNPOWERED, FALSE);
		// Ensure Co-Commander has credits to build the scripted strike force
		if (aiPlayer->getMoney()->countMoney() < 25000)
			aiPlayer->getMoney()->deposit(25000, FALSE);
		Int queuedAny = 0;
		while (pu->getProductionCount() < 4)
		{
			if (!pu->queueCreateUnit(unitTmpl, pu->requestUniqueUnitID()))
				break;
			++queuedAny;
		}
		if (queuedAny == 0 && pu->getProductionCount() == 0 && TheThingFactory)
		{
			const UnsignedInt now = TheGameLogic->getFrame();
			if (now >= st.nextCoOpFallbackSpawnFrame && aiPlayer->getDefaultTeam())
			{
				st.nextCoOpFallbackSpawnFrame = now + 45;
				if (Object *spawned = TheThingFactory->newObject(unitTmpl, aiPlayer->getDefaultTeam()))
				{
					if (Object::ra3PurchasePriceOn())
						spawned->setRA3PurchasePrice((Real)unitTmpl->calcCostToBuild(aiPlayer));
					Coord3D spawnPos = *obj->getPosition();
					const Real ang = obj->getOrientation();
					spawnPos.x += 75.0f * Cos(ang);
					spawnPos.y += 75.0f * Sin(ang);
					if (TheTerrainLogic)
						spawnPos.z = TheTerrainLogic->getGroundHeight(spawnPos.x, spawnPos.y);
					spawned->setPosition(&spawnPos);
					spawned->setOrientation(ang);
					aiPlayer->onUnitCreated(obj, spawned);
				}
			}
		}
		break;
	}
}

void dispatchCoOpAIUnitsNow(Bool forceReissue)
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	Player *allyAI = findCoOpAllyAIPlayer();
	if (!allyAI)
		return;

	// Check if a tutorial hotspot is active and grab its linked world coordinate
	if (!st.coopHotSpotActive && RA3Tutorial::isActive())
	{
		for (const RA3Tutorial::HotSpot &hs : RA3Tutorial::state().hotSpots)
		{
			if (hs.active && hs.hasPos)
			{
				st.coopHotSpotActive = TRUE;
				st.coopHotSpotPos = hs.pos;
				forceReissue = TRUE;
				break;
			}
		}
	}

	// Keep Co-Commander strike force topped up during active assault / hotspot objectives
	if (st.coopAllowedUnit && (st.coopHotSpotActive || st.coopOrder == "assault"))
	{
		Int haveOrQueued = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != allyAI)
				continue;
			if (obj->getTemplate() && obj->getTemplate()->isEquivalentTo(st.coopAllowedUnit))
				++haveOrQueued;
			if (ProductionUpdateInterface *pu = obj->getProductionUpdateInterface())
				haveOrQueued += static_cast<Int>(pu->countUnitTypeInQueue(st.coopAllowedUnit));
		}
		if (haveOrQueued < 4)
			queueCoOpAIProductionForNewlyAllowedUnit(allyAI, st.coopAllowedUnit);
	}

	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != allyAI || !isCoOpCombatUnit(obj))
			continue;
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!ai)
			continue;

		const Coord3D *goalPos = nullptr;
		if (st.coopHotSpotActive && obj->isKindOf(KINDOF_AIRCRAFT))
			goalPos = &st.coopHotSpotPos;
		else if ((st.coopOrder == "holdPosition" || st.coopOrder == "assault" || st.coopOrder == "holdObject") && st.coopHasPos)
			goalPos = &st.coopOrderPos;
		else if (st.coopHotSpotActive)
			goalPos = &st.coopHotSpotPos;

		Bool driftedFromOrder = FALSE;
		if (goalPos && (!ai->getGoalObject() || ai->getGoalObject()->isEffectivelyDead()))
		{
			const Real dx = obj->getPosition()->x - goalPos->x;
			const Real dy = obj->getPosition()->y - goalPos->y;
			if (dx * dx + dy * dy > 320.0f * 320.0f)
				driftedFromOrder = TRUE;
		}
		if (!forceReissue && !ai->isIdle() && !driftedFromOrder)
			continue;

		if (st.coopHotSpotActive && obj->isKindOf(KINDOF_AIRCRAFT))
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopHotSpotPos, 750.0f, TRUE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else
				ai->aiAttackMoveToPosition(&st.coopHotSpotPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			continue;
		}

		if (st.coopOrder == "holdObject")
		{
			Object *target = (st.coopOrderTargetID != INVALID_ID) ? TheGameLogic->findObjectByID(st.coopOrderTargetID) : nullptr;
			if (target && !target->isEffectivelyDead())
				ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else if (st.coopHasPos)
				ai->aiAttackMoveToPosition(&st.coopOrderPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		else if ((st.coopOrder == "holdPosition" || st.coopOrder == "assault") && st.coopHasPos)
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopOrderPos, 800.0f, FALSE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			else
				ai->aiAttackMoveToPosition(&st.coopOrderPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		else if (st.coopHotSpotActive)
		{
			if (Object *enemy = findNearestEnemyNearPosition(allyAI, st.coopHotSpotPos, 750.0f, TRUE))
				ai->aiAttackObject(enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
	}
}

Object *pickClosestAliveTeamMember(const Object *attacker, Team *targetTeam)
{
	if (!attacker || !targetTeam)
		return nullptr;
	Object *best = nullptr;
	Real bestD2 = 1.0e30f;
	const Coord3D *ap = attacker->getPosition();
	for (DLINK_ITERATOR<Object> iter = targetTeam->iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		Object *m = iter.cur();
		if (!m || m->isEffectivelyDead())
			continue;
		const Coord3D *mp = m->getPosition();
		const Real dx = mp->x - ap->x;
		const Real dy = mp->y - ap->y;
		const Real d2 = dx * dx + dy * dy;
		if (d2 < bestD2)
		{
			bestD2 = d2;
			best = m;
		}
	}
	return best;
}

void issueScriptAttackOnTeam(Object *attacker, const AsciiString &targetTeamName)
{
	if (!attacker || attacker->isEffectivelyDead() || targetTeamName.isEmpty())
		return;
	Team *targetTeam = resolveTeam(targetTeamName);
	if (!targetTeam)
		return;
	state().activeTeamAttacks[attacker->getID()] = targetTeamName;
	if (Object *victim = pickClosestAliveTeamMember(attacker, targetTeam))
		if (AIUpdateInterface *ai = attacker->getAIUpdateInterface())
			ai->aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
}

void updateActiveTeamAttacks()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	if (st.activeTeamAttacks.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < st.nextTeamAttackUpdateFrame)
		return;
	st.nextTeamAttackUpdateFrame = now + 8;

	for (auto it = st.activeTeamAttacks.begin(); it != st.activeTeamAttacks.end();)
	{
		Object *attacker = TheGameLogic->findObjectByID(it->first);
		Team *targetTeam = attacker && !attacker->isEffectivelyDead() ? resolveTeam(it->second) : nullptr;
		Object *victim = targetTeam ? pickClosestAliveTeamMember(attacker, targetTeam) : nullptr;
		if (!attacker || attacker->isEffectivelyDead() || !targetTeam || !victim)
		{
			it = st.activeTeamAttacks.erase(it);
			continue;
		}
		if (AIUpdateInterface *ai = attacker->getAIUpdateInterface())
		{
			Object *curGoal = ai->getGoalObject();
			if (!curGoal || curGoal->isEffectivelyDead() || curGoal->getTeam() != targetTeam || ai->isIdle())
				ai->aiAttackObject(victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		++it;
	}
}

void updateCoOpAI()
{
	if (!TheGameLogic)
		return;
	MapScriptState &st = state();
	if (st.aiMakeBasePlayers.empty() && st.coopOrder.empty() && !st.coopHotSpotActive)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < st.nextCoOpDispatchFrame)
		return;
	st.nextCoOpDispatchFrame = now + LOGICFRAMES_PER_SECOND;
	dispatchCoOpAIUnitsNow(FALSE);
}

ActiveSeqRun::WaitKind executeSingleRA3Action(ScriptAction *a, Coord3D *outWaitGoal)
{
	if (!a)
		return ActiveSeqRun::WAIT_NONE;
	const AsciiString &sym = a->getRA3Name();
	if (sym.isEmpty())
		return ActiveSeqRun::WAIT_NONE;

	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;

	// --- 1. Flow, Flags, Timers, Counters, Enable/Disable, Victory/Defeat (14) ---

	if (sym == "NO_OP")
		return ActiveSeqRun::WAIT_NONE;

	if (sym == "SET_FLAG")
	{
		st.flags[normalizeScriptKey(actStr(a, 0))] = (actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_TIMER")
	{
		const Int frames = std::max(0, actInt(a, 1, 0));
		st.timers[normalizeScriptKey(actStr(a, 0))] = now + static_cast<UnsignedInt>(frames);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MILLISECOND_TIMER")
	{
		const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
		const UnsignedInt frames = static_cast<UnsignedInt>(std::ceil(sec * LOGICFRAMES_PER_SECOND));
		st.timers[normalizeScriptKey(actStr(a, 0))] = now + frames;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_COUNTER")
	{
		st.counters[normalizeScriptKey(actStr(a, 0))] = actInt(a, 1, 0);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "COUNTER_MATH_COUNTER")
	{
		const std::string dstKey = normalizeScriptKey(actStr(a, 0));
		const Int op = actInt(a, 1, 0);
		const std::string srcKey = normalizeScriptKey(actStr(a, 2));
		const Int srcVal = st.counters[srcKey];
		Int &dstVal = st.counters[dstKey];
		switch (op)
		{
			case 0: dstVal += srcVal; break;
			case 1: dstVal -= srcVal; break;
			case 2: dstVal *= srcVal; break;
			case 3: if (srcVal != 0) dstVal /= srcVal; break;
			case 4: dstVal = srcVal; break;
			default: dstVal += srcVal; break;
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "REGISTER_OBJECT_VS_OBJECT_KILL_RECORDING")
	{
		KillRecordRule rule;
		rule.killerTemplateNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		if (Player *kp = resolvePlayer(actStr(a, 1)))
			rule.killerPlayerIndex = kp->getPlayerIndex();
		rule.victimTemplateNorm = RA3Tutorial::normalizeName(actStr(a, 2).str());
		if (Player *vp = resolvePlayer(actStr(a, 3)))
			rule.victimPlayerIndex = vp->getPlayerIndex();
		for (const KillRecordRule &existing : st.killRules)
		{
			if (existing.killerPlayerIndex == rule.killerPlayerIndex
			    && existing.victimPlayerIndex == rule.victimPlayerIndex
			    && existing.killerTemplateNorm == rule.killerTemplateNorm
			    && existing.victimTemplateNorm == rule.victimTemplateNorm)
				return ActiveSeqRun::WAIT_NONE;
		}
		st.killRules.push_back(rule);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "STORE_OBJECT_KILL_COUNT_TO_COUNTER")
	{
		const std::string kNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		Player *kp = resolvePlayer(actStr(a, 1));
		const std::string vNorm = RA3Tutorial::normalizeName(actStr(a, 2).str());
		Player *vp = resolvePlayer(actStr(a, 3));
		const std::string cKey = normalizeScriptKey(actStr(a, 4));
		const Int kIdx = kp ? kp->getPlayerIndex() : -1;
		const Int vIdx = vp ? vp->getPlayerIndex() : -1;
		Int total = 0;
		for (const KillRecordRule &r : st.killRules)
		{
			if (r.killerPlayerIndex == kIdx && r.victimPlayerIndex == vIdx
			    && r.killerTemplateNorm == kNorm && r.victimTemplateNorm == vNorm)
				total += r.count;
		}
		st.counters[cKey] = total;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ENABLE_SCRIPT")
	{
		setScriptOrGroupEnabledAllSides(actStr(a, 0), true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_SCRIPT")
	{
		setScriptOrGroupEnabledAllSides(actStr(a, 0), false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "VICTORY_SCREEN")
	{
		st.scriptResult = "victory";
		if (RA3Tutorial::isActive() && RA3Tutorial::state().lesson >= 1)
			RA3Tutorial::setLessonCompleted(RA3Tutorial::state().lesson, true, false);
		if (st.pendingExitFrame == 0)
			st.pendingExitFrame = now + 50; // ~3.3s fallback in case QUICKVICTORY does not follow
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "QUICKVICTORY")
	{
		st.scriptResult = "victory";
		if (RA3Tutorial::isActive() && RA3Tutorial::state().lesson >= 1)
			RA3Tutorial::setLessonCompleted(RA3Tutorial::state().lesson, true, false);
		st.pendingExitFrame = now + 1;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DEFEAT")
	{
		st.scriptResult = "defeat";
		if (st.pendingExitFrame == 0)
			st.pendingExitFrame = now + 45;
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 2. Tutorial & Mission HUD Actions (22) ---

	if (sym == "DISPLAY_TUTORIAL_TEXT")
	{
		RA3Tutorial::showTutorialText(actStr(a, 0).str());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HIDE_TUTORIAL_TEXT")
	{
		RA3Tutorial::hideTutorialText();
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_SHOW_INFOBOX")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		RA3Tutorial::showInfoBox(unitName.str(), u ? u->getID() : INVALID_ID,
		                         u ? u->getPosition() : nullptr,
		                         actStr(a, 1).str(), actReal(a, 2, 0.0f), actStr(a, 3).str());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_REMOVE_INFOBOX")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		RA3Tutorial::removeInfoBox(unitName.str(), u ? u->getID() : INVALID_ID);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_MOUSE_HUD_FIXED_ELEMENT")
	{
		RA3Tutorial::setFlashHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_MOUSE_HUD_FIXED_ELEMENT")
	{
		RA3Tutorial::setDisableHudElement(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_BUILD_BUTTON")
	{
		RA3Tutorial::setFlashBuildButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_UI_BUILD_BUTTON")
	{
		RA3Tutorial::setDisableBuildButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_UNIT_ABILITY_BUTTON")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		const char *slash = strchr(unitName.str(), '/');
		const char *cleanName = (slash && slash[1] != '\0') ? (slash + 1) : unitName.str();
		RA3Tutorial::setFlashAbilityButton(cleanName, u ? u->getID() : INVALID_ID, actStr(a, 1).str(), actBool(a, 2) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_UI_UNIT_ABILITY_BUTTON")
	{
		const AsciiString &unitName = actStr(a, 0);
		Object *u = resolveUnit(unitName);
		const char *slash = strchr(unitName.str(), '/');
		const char *cleanName = (slash && slash[1] != '\0') ? (slash + 1) : unitName.str();
		RA3Tutorial::setDisableAbilityButton(cleanName, u ? u->getID() : INVALID_ID, actStr(a, 1).str(), actBool(a, 2) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FLASH_UI_PLAYER_POWER_BUTTON")
	{
		RA3Tutorial::setFlashPowerButton(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HIDE_UI")
	{
		RA3Tutorial::setUIHidden(true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SHOW_UI")
	{
		RA3Tutorial::setUIHidden(false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_COOP_AI_COMMAND_UI_ENABLED")
	{
		RA3Tutorial::setCoopAIEnabled(actBool(a, 0) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MISSION_OBJECTIVE_STATUS")
	{
		const Int stCode = std::max(0, std::min(3, actInt(a, 1, 0)));
		RA3Tutorial::setObjectiveStatus(actStr(a, 0).str(), static_cast<RA3Tutorial::ObjectiveStatus>(stCode), true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_OBJECTIVE_TO_OBJECT")
	{
		const AsciiString &objId = actStr(a, 0);
		if (!actBool(a, 2, TRUE))
		{
			RA3Tutorial::unlinkObjective(objId.str());
		}
		else
		{
			Object *u = resolveUnit(actStr(a, 1));
			if (u)
				RA3Tutorial::linkObjectiveObject(objId.str(), u->getID());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_OBJECTIVE_TO_WAYPOINT")
	{
		const AsciiString &objId = actStr(a, 0);
		if (!actBool(a, 2, TRUE))
		{
			RA3Tutorial::unlinkObjective(objId.str());
		}
		else if (TheTerrainLogic)
		{
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
				RA3Tutorial::linkObjectivePosition(objId.str(), *wp->getLocation());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LINK_MISSION_HOT_SPOT_TO_WAYPOINT")
	{
		if (actBool(a, 2, TRUE) && TheTerrainLogic)
		{
			if (Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 1)))
				RA3Tutorial::linkHotSpotPosition(actStr(a, 0).str(), *wp->getLocation());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_MISSION_HOT_SPOT_VISIBILITY")
	{
		RA3Tutorial::setHotSpotVisible(actStr(a, 0).str(), actBool(a, 1) != FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "RADAR_CREATE_EVENT")
	{
		if (TheRadar && a->getNumParameters() >= 1 && a->getParameter(0))
		{
			Coord3D loc = {0.0f, 0.0f, 0.0f};
			a->getParameter(0)->getCoord3D(&loc);
			TheRadar->createEvent(&loc, mapRA3RadarEventType(actInt(a, 1, 0)));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "OBJECT_CREATE_RADAR_EVENT")
	{
		if (TheRadar)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
				TheRadar->createEvent(u->getPosition(), mapRA3RadarEventType(actInt(a, 1, 0)));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLACE_AI_BEACON_LOCATION")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
		if (p)
			st.activeAIBeacons[p->getPlayerIndex()] = 1;
		if (wp && TheRadar)
			TheRadar->createEvent(wp->getLocation(), RADAR_EVENT_BEACON_PULSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 3. Camera, Border, Shroud, Fade, Letterbox, Input & Impassable Areas (19) ---

	if (sym == "MOVE_CAMERA_TO")
	{
		if (TheTacticalView)
		{
			const AsciiString &targetName = actStr(a, 0);
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
			const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
			const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
			const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
			if (const NamedCamera *nc = findNamedCamera(targetName))
			{
				if (ms <= 50)
				{
					TheTacticalView->lookAt(&nc->lookAt);
					TheTacticalView->setAngle(nc->yaw2);
					if (nc->zoom > 0.0f)
						TheTacticalView->setZoom(nc->zoom);
				}
				else
				{
					TheTacticalView->moveCameraTo(&nc->lookAt, ms, shutterMs, FALSE, easeInMs, easeOutMs);
					Coord3D lookDirPt;
					lookDirPt.x = nc->lookAt.x - std::sin(nc->yaw2) * 100000.0f;
					lookDirPt.y = nc->lookAt.y + std::cos(nc->yaw2) * 100000.0f;
					lookDirPt.z = 0.0f;
					TheTacticalView->cameraModLookToward(&lookDirPt);
					if (nc->zoom > 0.0f)
						TheTacticalView->zoomCamera(nc->zoom, ms, easeInMs, easeOutMs);
				}
			}
			else if (TheTerrainLogic)
			{
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(targetName))
				{
					if (ms <= 50)
						TheTacticalView->lookAt(wp->getLocation());
					else
						TheTacticalView->moveCameraTo(wp->getLocation(), ms, shutterMs, FALSE, easeInMs, easeOutMs);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_CAMERA_TO_NAMED")
	{
		if (TheTacticalView)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Coord3D loc = effectiveObjectPosition(u);
				const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
				const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
				const Int shutterMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
				const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
				const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
				if (ms <= 50)
					TheTacticalView->lookAt(&loc);
				else
					TheTacticalView->moveCameraTo(&loc, ms, shutterMs, FALSE, easeInMs, easeOutMs);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "RESET_CAMERA")
	{
		if (TheTacticalView)
		{
			const AsciiString &targetName = actStr(a, 0);
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
			const Real easeInMs = std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f;
			const Real easeOutMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
			const Coord3D *loc = nullptr;
			const NamedCamera *nc = findNamedCamera(targetName);
			if (nc)
				loc = &nc->lookAt;
			else if (TheTerrainLogic)
				if (Waypoint *wp = TheTerrainLogic->getWaypointByName(targetName))
					loc = wp->getLocation();
			if (loc)
			{
				if (ms <= 50)
				{
					TheTacticalView->lookAt(loc);
					if (nc)
						TheTacticalView->setAngle(nc->yaw2);
					else
						TheTacticalView->setAngleToDefault();
					if (nc && nc->zoom > 0.0f)
						TheTacticalView->setZoom(nc->zoom);
					else
						TheTacticalView->setZoomToDefault();
				}
				else
				{
					TheTacticalView->resetCamera(loc, ms, easeInMs, easeOutMs);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ZOOM_CAMERA")
	{
		if (TheTacticalView)
		{
			const Real zoom = actReal(a, 0, 1.0f);
			const Real sec = std::max(0.0f, actReal(a, 1, 0.0f));
			const Int ms = static_cast<Int>(std::round(sec * 1000.0f));
			const Real easeInMs = std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f;
			const Real easeOutMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
			if (ms <= 50)
				TheTacticalView->setZoom(zoom);
			else
				TheTacticalView->zoomCamera(zoom, ms, easeInMs, easeOutMs);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LOOK_TOWARD_OBJECT")
	{
		if (TheTacticalView)
		{
			if (Object *u = resolveUnit(actStr(a, 0)))
			{
				const Int ms = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 1, 0.0f)) * 1000.0f));
				const Int holdMs = static_cast<Int>(std::round(std::max(0.0f, actReal(a, 2, 0.0f)) * 1000.0f));
				const Real easeInMs = std::max(0.0f, actReal(a, 3, 0.0f)) * 1000.0f;
				const Real easeOutMs = std::max(0.0f, actReal(a, 4, 0.0f)) * 1000.0f;
				TheTacticalView->rotateCameraTowardObject(u->getID(), ms, holdMs, easeInMs, easeOutMs);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "LOCK_CAMERA_SCROLL")
	{
		st.cameraScrollLocked = actBool(a, 0);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LETTERBOX_BEGIN")
	{
		RA3Tutorial::setLetterbox(true, false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LETTERBOX_BEGIN_WITH_RADAR")
	{
		RA3Tutorial::setLetterbox(true, true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "CAMERA_LETTERBOX_END")
	{
		RA3Tutorial::setLetterbox(false, false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FADE_OUT_TO_BLACK")
	{
		RA3Tutorial::fadeToBlack(actReal(a, 0, 1.0f));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "FADE_IN_FROM_BLACK")
	{
		RA3Tutorial::fadeInFromBlack(actReal(a, 0, 1.0f));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DISABLE_INPUT")
	{
		RA3Tutorial::setInputDisabled(true);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ENABLE_INPUT")
	{
		RA3Tutorial::setInputDisabled(false);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "HUMAN_IMPASSABLE_AREA")
	{
		const AsciiString &area = actStr(a, 0);
		if (area.isNotEmpty())
		{
			if (actBool(a, 1))
				st.activeImpassableAreas.insert(area.str());
			else
				st.activeImpassableAreas.erase(area.str());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_SWITCH_BORDER")
	{
		switchMapBorder(actInt(a, 0, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_ALL_PERM")
	{
		if (ThePartitionManager)
		{
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 0), targets);
			for (Player *p : targets)
				ThePartitionManager->revealMapForPlayerPermanently(p->getPlayerIndex());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_ALL_UNDO_PERM")
	{
		if (ThePartitionManager)
		{
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 0), targets);
			for (Player *p : targets)
				ThePartitionManager->undoRevealMapForPlayerPermanently(p->getPlayerIndex());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_REVEAL_PERMANENTLY_AT_WAYPOINT")
	{
		if (ThePartitionManager && TheTerrainLogic)
		{
			Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 0));
			const Real radius = actReal(a, 1, 200.0f);
			std::vector<Player *> targets;
			resolveTargetPlayers(actStr(a, 2), targets);
			PlayerMaskType mask = 0;
			for (Player *p : targets)
				mask |= p->getPlayerMask();
			if (wp && mask != 0 && radius > 0.0f)
			{
				const std::string key = toLowerStr(actStr(a, 3).str());
				auto prev = st.namedReveals.find(key);
				if (prev != st.namedReveals.end())
				{
					ThePartitionManager->undoShroudReveal(prev->second.x, prev->second.y, prev->second.radius, prev->second.playerMask);
					st.namedReveals.erase(prev);
				}
				NamedShroudReveal rev;
				rev.x = wp->getLocation()->x;
				rev.y = wp->getLocation()->y;
				rev.radius = radius;
				rev.playerMask = mask;
				ThePartitionManager->doShroudReveal(rev.x, rev.y, rev.radius, rev.playerMask);
				if (!key.empty())
					st.namedReveals[key] = rev;
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MAP_UNDO_REVEAL_PERMANENTLY_AT_WAYPOINT")
	{
		if (ThePartitionManager)
		{
			const std::string key = toLowerStr(actStr(a, 0).str());
			auto it = st.namedReveals.find(key);
			if (it != st.namedReveals.end())
			{
				ThePartitionManager->undoShroudReveal(it->second.x, it->second.y, it->second.radius, it->second.playerMask);
				st.namedReveals.erase(it);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 4. Units, Teams, Combat, Movement, Garrison, Abilities, Statuses, Panel Flags & Outlines (53) ---

	if (sym == "CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT_WITH_ORIENTATION")
	{
		if (TheThingFactory && TheTerrainLogic)
		{
			const ThingTemplate *tmpl = resolveThingTemplate(actStr(a, 0).str());
			Team *team = resolveTeam(actStr(a, 1));
			if (!team && ThePlayerList && ThePlayerList->getLocalPlayer())
				team = ThePlayerList->getLocalPlayer()->getDefaultTeam();
			Waypoint *wp = TheTerrainLogic->getWaypointByName(actStr(a, 2));
			const Real angle = actReal(a, 3, 0.0f);
			if (tmpl && team && wp)
			{
				Object *obj = TheThingFactory->newObject(tmpl, team);
				if (obj)
				{
					if (Object::ra3PurchasePriceOn() && obj->getControllingPlayer())
						obj->setRA3PurchasePrice((Real)tmpl->calcCostToBuild(obj->getControllingPlayer()));
					Coord3D pos = *wp->getLocation();
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					obj->setPosition(&pos);
					obj->setOrientation(angle);
					obj->setProducer(nullptr);
					if (Player *owner = obj->getControllingPlayer())
					{
						if (obj->isKindOf(KINDOF_STRUCTURE))
						{
							owner->onStructureCreated(nullptr, obj);
							owner->onStructureConstructionComplete(nullptr, obj, FALSE);
						}
						else
						{
							owner->onUnitCreated(nullptr, obj);
						}
					}
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SET_REF_TO_NEREST_TEAM_OF_TYPE_OWNED_BY_PLAYER")
	{
		const AsciiString &typeOrList = actStr(a, 0);
		Player *owner = resolvePlayer(actStr(a, 1));
		Team *nearTeam = resolveTeam(actStr(a, 2));
		const AsciiString &refName = actStr(a, 3);
		if (owner && refName.isNotEmpty() && TheGameLogic)
		{
			bool hasAnchor = false;
			Coord3D anchor = {0.0f, 0.0f, 0.0f};
			if (nearTeam)
			{
				Int n = 0;
				for (DLINK_ITERATOR<Object> iter = nearTeam->iterate_TeamMemberList(); !iter.done(); iter.advance())
				{
					Object *m = iter.cur();
					if (m && !m->isEffectivelyDead())
					{
						anchor.x += m->getPosition()->x;
						anchor.y += m->getPosition()->y;
						++n;
					}
				}
				if (n > 0)
				{
					anchor.x /= static_cast<Real>(n);
					anchor.y /= static_cast<Real>(n);
					hasAnchor = true;
				}
			}

			Object *best = nullptr;
			Real bestD2 = 1e30f;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != owner)
					continue;
				if (!objectMatchesTypeOrList(obj, typeOrList))
					continue;
				if (!hasAnchor)
				{
					best = obj;
					break;
				}
				const Real dx = obj->getPosition()->x - anchor.x;
				const Real dy = obj->getPosition()->y - anchor.y;
				const Real d2 = dx * dx + dy * dy;
				if (d2 < bestD2)
				{
					bestD2 = d2;
					best = obj;
				}
			}
			if (best)
			{
				st.unitRefs[normalizeScriptKey(refName)] = best->getID();
				if (best->getName().isEmpty() && TheScriptEngine)
					TheScriptEngine->transferObjectName(refName, best);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SELECT_OBJECT")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		Object *u = resolveUnit(actStr(a, 1));
		if (u && !u->isEffectivelyDead())
		{
			if (!p || p->isLocalPlayer())
			{
				if (TheInGameUI)
				{
					TheInGameUI->deselectAllDrawables();
					if (Drawable *d = u->getDrawable())
						TheInGameUI->selectDrawable(d);
				}
			}
			if (p && TheAI)
			{
				AIGroupPtr grp = TheAI->createGroup();
				if (grp)
				{
					grp->add(u);
#if RETAIL_COMPATIBLE_AIGROUP
					p->setCurrentlySelectedAIGroup(grp);
					TheAI->destroyGroup(grp);
#else
					p->setCurrentlySelectedAIGroup(grp.Peek());
#endif
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "DESELECT")
	{
		if (TheInGameUI)
			TheInGameUI->deselectAllDrawables();
		if (ThePlayerList && TheAI)
		{
			if (Player *local = ThePlayerList->getLocalPlayer())
			{
				AIGroupPtr empty = TheAI->createGroup();
				if (empty)
				{
#if RETAIL_COMPATIBLE_AIGROUP
					local->setCurrentlySelectedAIGroup(empty);
					TheAI->destroyGroup(empty);
#else
					local->setCurrentlySelectedAIGroup(empty.Peek());
#endif
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_DELETE")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (Object *container = u->getContainedBy())
				if (ContainModuleInterface *cm = container->getContain())
					cm->removeFromContain(u, TRUE);
			TheGameLogic->destroyObject(u);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_DELETE")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
			{
				if (Object *container = m->getContainedBy())
					if (ContainModuleInterface *cm = container->getContain())
						cm->removeFromContain(m, TRUE);
				TheGameLogic->destroyObject(m);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_KILL")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (BodyModuleInterface *body = u->getBodyModule())
				body->setIndestructible(FALSE);
			u->kill();
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_TELEPORT_TO_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			if (Object *container = u->getContainedBy())
				if (ContainModuleInterface *cm = container->getContain())
					cm->removeFromContain(u, TRUE);
			Coord3D pos = *wp->getLocation();
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiIdle(CMD_FROM_SCRIPT);
			u->setPosition(&pos);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_HEALTH")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (BodyModuleInterface *body = u->getBodyModule())
			{
				const Real pct = std::max(0.0f, std::min(100.0f, actReal(a, 1, 100.0f)));
				const Real desired = std::max(1.0f, body->getMaxHealth() * (pct / 100.0f));
				body->internalChangeHealth(desired - body->getHealth());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_TEAM")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Team *t = resolveTeam(actStr(a, 1));
		if (u && t)
			transferObjectTeamPreservingScriptMove(u, t);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_TRANSFER_OWNERSHIP_PLAYER")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Player *p = resolvePlayer(actStr(a, 1));
		if (u && p && p->getDefaultTeam())
			transferObjectTeamPreservingScriptMove(u, p->getDefaultTeam());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_TRANSFER_TO_PLAYER")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Player *p = resolvePlayer(actStr(a, 1));
		if (t && p && p->getDefaultTeam())
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				transferObjectTeamPreservingScriptMove(m, p->getDefaultTeam());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_TRANSFER_OWNERSHIP_PLAYER")
	{
		Player *srcPlayer = resolvePlayer(actStr(a, 0));
		Player *dstPlayer = resolvePlayer(actStr(a, 1));
		if (srcPlayer && dstPlayer && srcPlayer != dstPlayer)
		{
			// Preserve per-player RA3SpellBook while transferring units and buildings
			const ObjectID srcSpellBook = srcPlayer->getRA3SpellBook();
			if (dstPlayer->getDefaultTeam() && TheGameLogic)
			{
				std::vector<Object *> toTransfer;
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getID() == srcSpellBook)
						continue;
					if (obj->getControllingPlayer() == srcPlayer)
						toTransfer.push_back(obj);
				}
				for (Object *obj : toTransfer)
				{
					if (TheInGameUI && obj->getDrawable() && obj->getDrawable()->isSelected() && !dstPlayer->isLocalPlayer())
						TheInGameUI->deselectDrawable(obj->getDrawable());
					obj->setTeam(dstPlayer->getDefaultTeam());
					refreshObjectTeamAppearance(obj);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_NAMED_UNIT_TO")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
			{
				applyReverseMoveIfArmed(u);
				st.lastScriptMoveGoals[u->getID()] = std::make_pair(*wp->getLocation(), now);
				ai->aiMoveToPosition(wp->getLocation(), CMD_FROM_SCRIPT);
				if (outWaitGoal)
				{
					*outWaitGoal = *wp->getLocation();
					return ActiveSeqRun::WAIT_MOVE_FINISH;
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVE_TEAM_TO")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (t && wp)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
			{
				if (Object *m = iter.cur())
				{
					st.activeTeamAttacks.erase(m->getID());
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
					{
						applyReverseMoveIfArmed(m);
						st.lastScriptMoveGoals[m->getID()] = std::make_pair(*wp->getLocation(), now);
						ai->aiMoveToPosition(wp->getLocation(), CMD_FROM_SCRIPT);
					}
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ATTACK_MOVE_TEAM_TO")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (t && wp)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiAttackMoveToPosition(wp->getLocation(), NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ATTACK_MOVE_TEAM_TO_NAMED_OBJECT")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			const Coord3D dst = effectiveObjectPosition(target);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiAttackMoveToPosition(&dst, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FOLLOW_WAYPOINTS" || sym == "NAMED_FOLLOW_WAYPOINTS_EXACT" || sym == "NAMED_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		const AsciiString &pathLabel = actStr(a, 1);
		if (u && pathLabel.isNotEmpty() && TheTerrainLogic)
		{
			Waypoint *startWp = nullptr;
			if (sym == "NAMED_FOLLOW_WAYPOINTS_STARTING_AT_WAYPOINT")
				startWp = TheTerrainLogic->getWaypointByName(actStr(a, 2));
			if (!startWp)
				startWp = TheTerrainLogic->getClosestWaypointOnPath(u->getPosition(), pathLabel);
			if (!startWp)
			{
				for (Waypoint *w = TheTerrainLogic->getFirstWaypoint(); w; w = w->getNext())
				{
					if (w->getPathLabel1().compareNoCase(pathLabel.str()) == 0
					    || w->getPathLabel2().compareNoCase(pathLabel.str()) == 0
					    || w->getPathLabel3().compareNoCase(pathLabel.str()) == 0)
					{
						startWp = w;
						break;
					}
				}
			}
			if (startWp)
			{
				Waypoint *endWp = startWp;
				std::set<const Waypoint *> visited;
				while (endWp && visited.insert(endWp).second && endWp->getNumLinks() > 0)
				{
					Waypoint *nxt = endWp->getLink(0);
					if (!nxt || visited.count(nxt) != 0)
						break;
					endWp = nxt;
				}
				if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				{
					applyReverseMoveIfArmed(u);
					if (sym == "NAMED_FOLLOW_WAYPOINTS")
						ai->aiFollowWaypointPath(startWp, CMD_FROM_SCRIPT);
					else
						ai->aiFollowWaypointPathExact(startWp, CMD_FROM_SCRIPT);

					const std::pair<ObjectID, std::string> pKey(u->getID(), toLowerStr(pathLabel.str()));
					st.completedPaths.erase(pKey);
					ActiveWaypointFollow fw;
					fw.finalPos = *endWp->getLocation();
					fw.startedFrame = now;
					st.activePaths[pKey] = fw;

					if (outWaitGoal)
					{
						*outWaitGoal = *endWp->getLocation();
						return ActiveSeqRun::WAIT_WAYPOINT_PATH;
					}
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FOLLOW_WAYPOINTS")
	{
		Team *t = resolveTeam(actStr(a, 0));
		const AsciiString &pathLabel = actStr(a, 1);
		const Bool asTeam = actBool(a, 2, FALSE);
		if (t && pathLabel.isNotEmpty() && TheTerrainLogic)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
			{
				Object *m = iter.cur();
				AIUpdateInterface *ai = m ? m->getAIUpdateInterface() : nullptr;
				if (!ai)
					continue;
				Waypoint *wp = TheTerrainLogic->getClosestWaypointOnPath(m->getPosition(), pathLabel);
				if (!wp)
					wp = findFinalWaypointOfPath(pathLabel, m->getPosition());
				if (wp)
				{
					if (asTeam)
						ai->aiFollowWaypointPathAsTeam(wp, CMD_FROM_SCRIPT);
					else
						ai->aiFollowWaypointPath(wp, CMD_FROM_SCRIPT);
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_STOP")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiIdle(CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_STOP")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
				{
					st.activeTeamAttacks.erase(m->getID());
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiIdle(CMD_FROM_SCRIPT);
				}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FACE_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
		{
			const Coord3D dst = effectiveObjectPosition(target);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiFacePosition(&dst, CMD_FROM_SCRIPT);
			else
				u->setOrientation(std::atan2(dst.y - u->getPosition()->y, dst.x - u->getPosition()->x));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FACE_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			st.activeTeamAttacks.erase(u->getID());
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiFacePosition(wp->getLocation(), CMD_FROM_SCRIPT);
			else
				u->setOrientation(std::atan2(wp->getLocation()->y - u->getPosition()->y, wp->getLocation()->x - u->getPosition()->x));
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FACE_NAMED")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			const Coord3D dst = effectiveObjectPosition(target);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiFacePosition(&dst, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FACE_WAYPOINT")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (t && wp)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiFacePosition(wp->getLocation(), CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_ATTACK_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_ATTACK_TEAM")
	{
		issueScriptAttackOnTeam(resolveUnit(actStr(a, 0)), actStr(a, 1));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FORCE_ATTACK_NAMED")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (u && target)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiForceAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FORCE_ATTACK_WAYPOINT")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 1)) : nullptr;
		if (u && wp)
		{
			Coord3D loc = *wp->getLocation();
			loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiAttackPosition(&loc, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_ATTACK_NAMED")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_ATTACK_TEAM")
	{
		Team *t = resolveTeam(actStr(a, 0));
		const AsciiString &targetTeamName = actStr(a, 1);
		if (t && targetTeamName.isNotEmpty())
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					issueScriptAttackOnTeam(m, targetTeamName);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CONTEXT_SENSITIVE_ATTACK")
	{
		contextSensitiveAttackUnit(resolveUnit(actStr(a, 0)), resolveUnit(actStr(a, 1)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_CONTEXT_SENSITIVE_ATTACK")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *target = resolveUnit(actStr(a, 1));
		if (t && target)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				contextSensitiveAttackUnit(iter.cur(), target);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_GARRISON_SPECIFIC_BUILDING")
	{
		Object *u = resolveUnit(actStr(a, 0));
		Object *bldg = resolveUnit(actStr(a, 1));
		if (u && bldg)
			if (AIUpdateInterface *ai = u->getAIUpdateInterface())
				ai->aiEnter(bldg, CMD_FROM_SCRIPT);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_GARRISON_SPECIFIC_BUILDING_INSTANTLY")
	{
		instantContainObject(resolveUnit(actStr(a, 0)), resolveUnit(actStr(a, 1)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_GARRISON_SPECIFIC_BUILDING")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *bldg = resolveUnit(actStr(a, 1));
		if (t && bldg)
		{
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					if (AIUpdateInterface *ai = m->getAIUpdateInterface())
						ai->aiEnter(bldg, CMD_FROM_SCRIPT);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_GARRISON_SPECIFIC_BUILDING_INSTANTLY")
	{
		Team *t = resolveTeam(actStr(a, 0));
		Object *container = resolveUnit(actStr(a, 1));
		if (t && container)
		{
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				instantContainObject(m, container);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_EXIT_BUILDING")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			if (Object *container = u->getContainedBy())
			{
				// Exit synchronously so same-frame MOVE_NAMED_UNIT_TO orders are not overwritten on the next logic frame
				// by AIExitState -> GarrisonContain::exitObjectViaDoor's 1-step door exit path.
				if (ExitInterface *exitIface = container->getObjectExitInterface())
				{
					const ExitDoorType door = exitIface->reserveDoorForExit(u->getTemplate(), u);
					if (door != DOOR_NONE_AVAILABLE)
						exitIface->exitObjectViaDoor(u, door);
					else if (ContainModuleInterface *cm = container->getContain())
						cm->removeFromContain(u, TRUE);
				}
				else if (ContainModuleInterface *cm = container->getContain())
				{
					cm->removeFromContain(u, TRUE);
				}
				if (u->getContainedBy() != nullptr)
				{
					if (AIUpdateInterface *ai = u->getAIUpdateInterface())
						ai->aiExit(container, CMD_FROM_SCRIPT);
					if (u->getContainedBy() != nullptr && outWaitGoal)
						return ActiveSeqRun::WAIT_EXIT_CONTAINER;
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_USE_COMMANDBUTTON_ABILITY")
	{
		executeCommandButtonOnUnit(resolveUnit(actStr(a, 0)), actStr(a, 1), nullptr);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_USE_COMMANDBUTTON_ABILITY_ON_NAMED")
	{
		executeCommandButtonOnUnit(resolveUnit(actStr(a, 0)), actStr(a, 1), resolveUnit(actStr(a, 2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_USE_COMMANDBUTTON_ABILITY")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const AsciiString &cmd = actStr(a, 1);
			std::vector<Object *> members;
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				if (Object *m = iter.cur())
					members.push_back(m);
			for (Object *m : members)
				executeCommandButtonOnUnit(m, cmd, nullptr);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_STANCE")
	{
		setStanceOnObject(resolveUnit(actStr(a, 0)), actInt(a, 1, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_SET_STANCE")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const Int stance = actInt(a, 1, 0);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				setStanceOnObject(iter.cur(), stance);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_RECEIVE_UPGRADE")
	{
		// Parameter order verified in tutorial maps: p0 = UpgradeTemplate, p1 = UnitName
		const UpgradeTemplate *ut = resolveUpgradeTemplate(actStr(a, 0).str());
		Object *u = resolveUnit(actStr(a, 1));
		if (!ut && !u)
		{
			ut = resolveUpgradeTemplate(actStr(a, 1).str());
			u = resolveUnit(actStr(a, 0));
		}
		if (ut && u)
			u->giveUpgrade(ut);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CHANGE_OBJECT_STATUS")
	{
		applyStatusChangeToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actBool(a, 2));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_CHANGE_OBJECT_STATUS")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const AsciiString &statusName = actStr(a, 1);
			const Bool on = actBool(a, 2);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				applyStatusChangeToObject(iter.cur(), statusName, on);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_SET_MODELCONDITION_GENERIC")
	{
		applyModelConditionToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actReal(a, 2, 0.0f), TRUE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_CLEAR_MODELCONDITION")
	{
		applyModelConditionToObject(resolveUnit(actStr(a, 0)), actStr(a, 1), 0.0f, FALSE);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "UNIT_AFFECT_OBJECT_PANEL_FLAGS")
	{
		applyPanelFlagToSingleObject(resolveUnit(actStr(a, 0)), actStr(a, 1), actBool(a, 2));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_AFFECT_OBJECT_PANEL_FLAGS")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const AsciiString &flagName = actStr(a, 1);
			const Bool enable = actBool(a, 2);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
				applyPanelFlagToSingleObject(iter.cur(), flagName, enable);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_FLASH")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			const Int sec = actInt(a, 1, 0);
			if (sec > 0)
			{
				st.scriptFlashUntil[u->getID()] = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
				if (Drawable *d = u->getDrawable())
					d->flashAsSelected();
			}
			else
			{
				st.scriptFlashUntil.erase(u->getID());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_FLASH")
	{
		if (Team *t = resolveTeam(actStr(a, 0)))
		{
			const Int sec = actInt(a, 1, 0);
			for (DLINK_ITERATOR<Object> iter = t->iterate_TeamMemberList(); !iter.done(); iter.advance())
			{
				if (Object *m = iter.cur())
				{
					if (sec > 0)
					{
						st.scriptFlashUntil[m->getID()] = now + static_cast<UnsignedInt>(sec * LOGICFRAMES_PER_SECOND);
						if (Drawable *d = m->getDrawable())
							d->flashAsSelected();
					}
					else
					{
						st.scriptFlashUntil.erase(m->getID());
					}
				}
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "NAMED_OUTLINE")
	{
		if (Object *u = resolveUnit(actStr(a, 0)))
		{
			const AsciiString &mode = actStr(a, 1);
			// Match RA3Render::OutlineBits (0x40 = OUTLINE_SELECTED, 0x80 = OUTLINE_HOVER, 0xC0 = OUTLINE_ATTACK)
			unsigned mark = 0;
			if (mode.compareNoCase("HOVER_ATTACK") == 0 || mode.compareNoCase("ATTACK") == 0)
				mark = 0xC0u;
			else if (mode.compareNoCase("SELECTED") == 0)
				mark = 0x40u;
			else if (mode.compareNoCase("HOVER_SELECT") == 0 || mode.compareNoCase("HOVER") == 0)
				mark = 0x80u;
			if (mark != 0)
			{
				st.scriptOutlines[u->getID()] = mark;
				if (Drawable *d = u->getDrawable())
					d->flashAsSelected();
			}
			else
			{
				st.scriptOutlines.erase(u->getID());
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 5. Tech/Build/Upgrade/Power Restrictions, Money, Diplomacy & Co-Op AI (20) ---

	if (sym == "OBJECTLIST_ADDOBJECTTYPE")
	{
		const std::string objNorm = RA3Tutorial::normalizeName(actStr(a, 0).str());
		const std::string listKey = toLowerStr(actStr(a, 1).str());
		if (!objNorm.empty() && !listKey.empty())
			st.objectLists[listKey].insert(objNorm);
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ALLOW_DISALLOW_ONE_BUILDING")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const AsciiString &typeOrList = actStr(a, 1);
		const Bool allow = actBool(a, 2);

		std::vector<std::string> targets;
		if (typeOrList.startsWith("_OBJECT LIST_"))
		{
			auto lIt = st.objectLists.find(toLowerStr(typeOrList.str()));
			if (lIt != st.objectLists.end())
				targets.assign(lIt->second.begin(), lIt->second.end());
		}
		else if (typeOrList.isNotEmpty())
		{
			targets.push_back(RA3Tutorial::normalizeName(typeOrList.str()));
		}

		for (Player *p : players)
		{
			std::set<std::string> &dis = st.disallowedBuildings[p->getPlayerIndex()];
			for (const std::string &tNorm : targets)
			{
				if (allow)
					dis.erase(tNorm);
				else
					dis.insert(tNorm);
			}
			if (allow && p->getPlayerType() == PLAYER_COMPUTER && targets.size() == 1)
			{
				if (const ThingTemplate *tt = resolveThingTemplate(typeOrList.str()))
					queueCoOpAIProductionForNewlyAllowedUnit(p, tt);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "ALLOW_DISALLOW_ONE_UPGRADE")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const std::string upgNorm = RA3Tutorial::normalizeName(actStr(a, 1).str());
		const Bool allow = actBool(a, 2);
		if (!upgNorm.empty())
		{
			for (Player *p : players)
			{
				if (allow)
					st.disallowedUpgrades[p->getPlayerIndex()].erase(upgNorm);
				else
					st.disallowedUpgrades[p->getPlayerIndex()].insert(upgNorm);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_MONEY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int targetMoney = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			const Int cur = static_cast<Int>(p->getMoney()->countMoney());
			if (targetMoney > cur)
				p->getMoney()->deposit(static_cast<UnsignedInt>(targetMoney - cur), FALSE);
			else if (targetMoney < cur)
				p->getMoney()->withdraw(static_cast<UnsignedInt>(cur - targetMoney), FALSE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_GIVE_MONEY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int delta = actInt(a, 1, 0);
		for (Player *p : players)
		{
			if (delta > 0)
				p->getMoney()->deposit(static_cast<UnsignedInt>(delta), FALSE);
			else if (delta < 0)
				p->getMoney()->withdraw(static_cast<UnsignedInt>(-delta), FALSE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_RELATES_PLAYER")
	{
		Player *pA = resolvePlayer(actStr(a, 0));
		Player *pB = resolvePlayer(actStr(a, 1));
		if (pA && pB && a->getNumParameters() >= 3)
			pA->setPlayerRelationship(pB, parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_OVERRIDE_RELATION_TO_TEAM")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		Team *t = resolveTeam(actStr(a, 1));
		if (p && t && a->getNumParameters() >= 3)
			p->setTeamRelationship(t, parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "TEAM_SET_OVERRIDE_RELATION_TO_TEAM")
	{
		Team *tA = resolveTeam(actStr(a, 0));
		Team *tB = resolveTeam(actStr(a, 1));
		if (tA && tB && a->getNumParameters() >= 3)
			tA->setOverrideTeamRelationship(tB->getID(), parseScriptRelation(a->getParameter(2)));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_LOCK_PLAYER_TECH")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const ScienceType sci = resolvePlayerTech(actStr(a, 1).str());
		const Bool lock = actBool(a, 2);
		if (sci != SCIENCE_INVALID)
		{
			for (Player *p : players)
				p->setScienceAvailability(sci, lock ? SCIENCE_DISABLED : SCIENCE_AVAILABLE);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_MAX_PLAYER_POWER_POINTS")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int maxPts = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			st.maxPlayerPowerPoints[p->getPlayerIndex()] = maxPts;
			if (p->getSciencePurchasePoints() > maxPts)
				p->addSciencePurchasePoints(maxPts - p->getSciencePurchasePoints());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SET_PLAYER_POWER_POINTS")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const Int pts = std::max(0, actInt(a, 1, 0));
		for (Player *p : players)
		{
			Int capped = pts;
			auto mIt = st.maxPlayerPowerPoints.find(p->getPlayerIndex());
			if (mIt != st.maxPlayerPowerPoints.end() && mIt->second >= 0 && capped > mIt->second)
				capped = mIt->second;
			if (capped > 0 && TheRankInfoStore && TheGameLogic)
			{
				const Int maxRanks = TheRankInfoStore->getRankLevelCount();
				if (TheGameLogic->getRankLevelLimit() < maxRanks)
					TheGameLogic->setRankLevelLimit(maxRanks);
				const Int wantRank = std::min(maxRanks, 1 + capped);
				if (p->getRankLevel() < wantRank)
					p->setRankLevel(wantRank);
			}
			p->addSciencePurchasePoints(capped - p->getSciencePurchasePoints());
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_GRANT_SPECIAL_POWER")
	{
		const SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 0).str());
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 1), players);
		if (sp)
		{
			for (Player *p : players)
			{
				if (sp->getRequiredScience() != SCIENCE_INVALID)
					p->grantScience(sp->getRequiredScience());
				st.specialPowerAvail[p->getPlayerIndex()][RA3Tutorial::normalizeName(sp->getName().str())] = POWER_AVAIL_AVAILABLE;
				if (Object *book = TheGameLogic ? TheGameLogic->findObjectByID(p->getRA3SpellBook()) : nullptr)
					if (SpecialPowerModuleInterface *spm = book->getSpecialPowerModule(sp))
						spm->setReadyFrame(0);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_SPECIAL_POWER_AVAILABILITY")
	{
		std::vector<Player *> players;
		resolveTargetPlayers(actStr(a, 0), players);
		const std::string normPower = RA3Tutorial::normalizeName(actStr(a, 1).str());
		const AsciiString &availStr = actStr(a, 2);
		Int code = POWER_AVAIL_AVAILABLE;
		if (availStr.compareNoCase("Hidden") == 0)
			code = POWER_AVAIL_HIDDEN;
		else if (availStr.compareNoCase("Disabled") == 0)
			code = POWER_AVAIL_DISABLED;
		for (Player *p : players)
			st.specialPowerAvail[p->getPlayerIndex()][normPower] = code;
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PLAYER_FIRE_SPECIAL_POWER_AT_WAYPOINT")
	{
		Player *p = resolvePlayer(actStr(a, 0));
		const SpecialPowerTemplate *sp = resolveSpecialPowerTemplate(actStr(a, 1).str());
		Waypoint *wp = TheTerrainLogic ? TheTerrainLogic->getWaypointByName(actStr(a, 2)) : nullptr;
		if (p && sp && wp && TheGameLogic)
		{
			if (sp->getRequiredScience() != SCIENCE_INVALID && !p->hasScience(sp->getRequiredScience()))
				p->grantScience(sp->getRequiredScience());
			Object *source = TheGameLogic->findObjectByID(p->getRA3SpellBook());
			SpecialPowerModuleInterface *spm = source ? source->getSpecialPowerModule(sp) : nullptr;
			if (!spm)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				{
					if (!obj || obj->isEffectivelyDead() || obj->getControllingPlayer() != p)
						continue;
					if ((spm = obj->getSpecialPowerModule(sp)) != nullptr)
						break;
				}
			}
			if (spm)
			{
				Coord3D loc = *wp->getLocation();
				loc.z = TheTerrainLogic->getGroundHeight(loc.x, loc.y);
				spm->setReadyFrame(0);
				spm->doSpecialPowerAtLocation(&loc, 0.0f, 0);
			}
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_MAKE_BASE")
	{
		if (Player *p = resolvePlayer(actStr(a, 0)))
			st.aiMakeBasePlayers.insert(p->getPlayerIndex());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "SKIRMISH_AI_SET_FAVORED_ENEMY" || sym == "SKIRMISH_AI_USE_REBUILD_SYSTEM"
	    || sym == "SKIRMISH_AI_USE_REPAIRS" || sym == "UNIT_AI_TRANSFER_ALL")
	{
		return ActiveSeqRun::WAIT_NONE;
	}

	// --- 6. Audio, Music & Video (6) ---

	if (sym == "PLAY_SOUND_EFFECT")
	{
		const AsciiString &evName = actStr(a, 0);
		notifyAudioPlayed(evName);
		if (TheAudio && evName.isNotEmpty())
		{
			AudioEventRTS ev(evName);
			ev.setIsLogicalAudio(TRUE);
			if (ThePlayerList && ThePlayerList->getLocalPlayer())
				ev.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
			TheAudio->addAudioEvent(&ev);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "AUDIO_MAKE_SOUND_IMMUNE_TO_FADE")
	{
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "EVA_SET_ENABLED_DISABLED")
	{
		if (TheEva)
			TheEva->setEvaEnabled(actBool(a, 0));
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "PATH_MUSIC_PLAY_EVENT")
	{
		const AsciiString &ev = actStr(a, 0);
		if (ev.isNotEmpty())
			RA3Music::event(ev.str());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MUSIC_PLAY_TRACK_FINITE_TIMES")
	{
		const AsciiString &track = actStr(a, 0);
		if (TheAudio && track.isNotEmpty())
		{
			AudioEventRTS ev(track);
			TheAudio->addAudioEvent(&ev);
		}
		return ActiveSeqRun::WAIT_NONE;
	}

	if (sym == "MOVIE_PLAY_RADAR")
	{
		RA3Tutorial::playRadarMovie(actStr(a, 0).str());
		return ActiveSeqRun::WAIT_NONE;
	}

	if (st.loggedUnknownActions.insert(sym.str()).second)
	{
		fprintf(stderr, "[ra3scripts] unimplemented RA3 action: %s\n", sym.str());
		fflush(stderr);
	}
	return ActiveSeqRun::WAIT_NONE;
}

// ---------------------------------------------------------------------------
// Phase T1 Chunk & Library Parsers
// ---------------------------------------------------------------------------

Bool ParseSingleLibraryMapsSubChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	LibraryListsBuffer *buf = static_cast<LibraryListsBuffer *>(userData);
	std::vector<AsciiString> list;
	if (info->version >= 1 && !file.atEndOfChunk())
	{
		const Int count = file.readInt();
		for (Int i = 0; i < count && !file.atEndOfChunk(); ++i)
		{
			AsciiString path = file.readAsciiString();
			if (path.isNotEmpty())
				list.push_back(path);
		}
	}
	if (buf)
		buf->perSide.push_back(list);
	return TRUE;
}

void collectGroupScriptNames(ScriptGroup *grp, std::set<std::string> &names, Bool *foundRA3 = nullptr)
{
	for (ScriptGroup *g = grp; g; g = g->getNext())
	{
		for (Script *s = g->getScript(); s; s = s->getNext())
		{
			names.insert(toLowerStr(s->getName().str()));
			if (foundRA3)
			{
				for (OrCondition *orC = s->getOrCondition(); orC && !*foundRA3; orC = orC->getNextOrCondition())
					for (Condition *c = orC->getFirstAndCondition(); c; c = c->getNext())
						if (c->getRA3Name().isNotEmpty())
						{
							*foundRA3 = TRUE;
							break;
						}
				for (ScriptAction *a = s->getAction(); a && !*foundRA3; a = a->getNext())
					if (a->getRA3Name().isNotEmpty())
						*foundRA3 = TRUE;
			}
		}
		if (g->getFirstChildGroup())
			collectGroupScriptNames(g->getFirstChildGroup(), names, foundRA3);
	}
}

void collectListScriptNames(ScriptList *sl, std::set<std::string> &names, Bool *foundRA3 = nullptr)
{
	if (!sl)
		return;
	for (Script *s = sl->getScript(); s; s = s->getNext())
	{
		names.insert(toLowerStr(s->getName().str()));
		if (foundRA3)
		{
			for (OrCondition *orC = s->getOrCondition(); orC && !*foundRA3; orC = orC->getNextOrCondition())
				for (Condition *c = orC->getFirstAndCondition(); c; c = c->getNext())
					if (c->getRA3Name().isNotEmpty())
					{
						*foundRA3 = TRUE;
						break;
					}
			for (ScriptAction *a = s->getAction(); a && !*foundRA3; a = a->getNext())
				if (a->getRA3Name().isNotEmpty())
					*foundRA3 = TRUE;
		}
	}
	collectGroupScriptNames(sl->getScriptGroup(), names, foundRA3);
}

ScriptGroup *cloneGroupFiltered(ScriptGroup *src, std::set<std::string> &existingNames,
                                const AsciiString &newPlayerName, unsigned &mergedCount, unsigned &overriddenCount)
{
	if (!src)
		return nullptr;
	ScriptGroup *dst = newInstance(ScriptGroup)();
	dst->setName(src->getName());
	dst->setActive(src->isActive());
	dst->setSubroutine(src->isSubroutine());

	for (Script *s = src->getScript(); s; s = s->getNext())
	{
		const std::string key = toLowerStr(s->getName().str());
		if (existingNames.count(key) != 0)
		{
			++overriddenCount;
			continue;
		}
		existingNames.insert(key);
		Script *copy = s->duplicateAndQualify(AsciiString::TheEmptyString, AsciiString("Player"), newPlayerName);
		dst->addScript(copy, AT_END_NDX);
		++mergedCount;
	}

	for (ScriptGroup *child = src->getFirstChildGroup(); child; child = child->getNext())
	{
		ScriptGroup *childCopy = cloneGroupFiltered(child, existingNames, newPlayerName, mergedCount, overriddenCount);
		if (childCopy && (childCopy->getScript() != nullptr || childCopy->getFirstChildGroup() != nullptr))
			dst->addChildGroup(childCopy);
		else
			deleteInstance(childCopy);
	}
	return dst;
}

Bool ParseNestedLibraryMapListsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	file.registerParser("LibraryMaps", info->label, ParseSingleLibraryMapsSubChunk);
	return file.parse(userData);
}

void mergeLibraryIntoSide(Int sideIndex, const AsciiString &rawLibPath, std::set<std::string> &visitedLibs,
                          std::set<std::string> &existingNames)
{
	const std::string vfsPath = normalizeLibraryVfsPath(rawLibPath);
	if (vfsPath.empty() || !visitedLibs.insert(vfsPath).second)
		return;

	CachedFileInputStream libStream;
	if (!libStream.open(AsciiString(vfsPath.c_str())))
	{
		fprintf(stderr, "[ra3scripts] library map not found in VFS: %s\n", vfsPath.c_str());
		return;
	}

	LibraryListsBuffer nestedLibs;
	ScriptList *libScripts[MAX_PLAYER_COUNT] = {nullptr};
	Int libListCount = 0;

	try
	{
		DataChunkInput libFile(&libStream);
		if (libFile.isValidFileType())
		{
			libFile.registerParser("LibraryMapLists", AsciiString::TheEmptyString, ParseNestedLibraryMapListsChunk);
			libFile.registerParser("PlayerScriptsList", AsciiString::TheEmptyString, ScriptList::ParseScriptsDataChunk);
			if (libFile.parse(&nestedLibs))
				libListCount = ScriptList::getReadScripts(libScripts);
		}
		libStream.close();
	}
	catch (...)
	{
		libStream.close();
		for (Int k = 0; k < MAX_PLAYER_COUNT; ++k)
			deleteInstance(libScripts[k]);
		fprintf(stderr, "[ra3scripts] exception while reading library map: %s\n", vfsPath.c_str());
		return;
	}

	for (const std::vector<AsciiString> &sideLibs : nestedLibs.perSide)
		for (const AsciiString &nestedPath : sideLibs)
			mergeLibraryIntoSide(sideIndex, nestedPath, visitedLibs, existingNames);

	SidesInfo *sideInfo = TheSidesList->getSideInfo(sideIndex);
	if (!sideInfo)
	{
		for (Int k = 0; k < libListCount; ++k)
			deleteInstance(libScripts[k]);
		return;
	}
	ScriptList *dstList = sideInfo->getScriptList();
	if (!dstList)
	{
		dstList = newInstance(ScriptList)();
		sideInfo->setScriptList(dstList);
	}
	const AsciiString sidePlayerName = sideInfo->getDict()->getAsciiString(TheKey_playerName);

	MapScriptState &st = state();
	++st.librariesMerged;

	for (Int k = 0; k < libListCount; ++k)
	{
		ScriptList *srcList = libScripts[k];
		if (!srcList)
			continue;
		for (Script *s = srcList->getScript(); s; s = s->getNext())
		{
			const std::string key = toLowerStr(s->getName().str());
			if (existingNames.count(key) != 0)
			{
				++st.libraryScriptsOverridden;
				continue;
			}
			existingNames.insert(key);
			Script *copy = s->duplicateAndQualify(AsciiString::TheEmptyString, AsciiString("Player"), sidePlayerName);
			dstList->addScript(copy, AT_END_NDX);
			++st.libraryScriptsMerged;
		}
		for (ScriptGroup *g = srcList->getScriptGroup(); g; g = g->getNext())
		{
			ScriptGroup *gCopy = cloneGroupFiltered(g, existingNames, sidePlayerName,
			                                        st.libraryScriptsMerged, st.libraryScriptsOverridden);
			if (gCopy && (gCopy->getScript() != nullptr || gCopy->getFirstChildGroup() != nullptr))
				dstList->addGroup(gCopy, AT_END_NDX);
			else
				deleteInstance(gCopy);
		}
		deleteInstance(srcList);
		libScripts[k] = nullptr;
	}
}

void scanScriptAssets(Script *s, std::set<std::string> &objs, std::set<std::string> &upgrades)
{
	for (; s; s = s->getNext())
	{
		for (OrCondition *orC = s->getOrCondition(); orC; orC = orC->getNextOrCondition())
			for (Condition *c = orC->getFirstAndCondition(); c; c = c->getNext())
				for (Int i = 0; i < c->getNumParameters(); ++i)
					if (Parameter *p = c->getParameter(i))
					{
						const Int pt = static_cast<Int>(p->getParameterType());
						if ((pt == Parameter::OBJECT_TYPE || pt == 61) && p->getString().isNotEmpty()
						    && !p->getString().startsWith("_OBJECT LIST_"))
							objs.insert(p->getString().str());
						else if (pt == Parameter::UPGRADE && p->getString().isNotEmpty())
							upgrades.insert(p->getString().str());
					}
		for (ScriptAction *actHead : {s->getAction(), s->getFalseAction()})
			for (ScriptAction *a = actHead; a; a = a->getNext())
				for (Int i = 0; i < a->getNumParameters(); ++i)
					if (Parameter *p = a->getParameter(i))
					{
						const Int pt = static_cast<Int>(p->getParameterType());
						if ((pt == Parameter::OBJECT_TYPE || pt == 61) && p->getString().isNotEmpty()
						    && !p->getString().startsWith("_OBJECT LIST_"))
							objs.insert(p->getString().str());
						else if (pt == Parameter::UPGRADE && p->getString().isNotEmpty())
							upgrades.insert(p->getString().str());
					}
	}
}

void scanGroupAssets(ScriptGroup *g, std::set<std::string> &objs, std::set<std::string> &upgrades)
{
	for (; g; g = g->getNext())
	{
		scanScriptAssets(g->getScript(), objs, upgrades);
		if (g->getFirstChildGroup())
			scanGroupAssets(g->getFirstChildGroup(), objs, upgrades);
	}
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void reset()
{
	clearRuntimeState(state());
}

void beginLogicalMapLoad()
{
	MapScriptState &st = state();
	st.namedCameras.clear();
	st.libraryLists.perSide.clear();
	st.borders.clear();
	st.hasRA3 = FALSE;
	st.librariesMerged = 0;
	st.libraryScriptsMerged = 0;
	st.libraryScriptsOverridden = 0;
	clearRuntimeState(st);
}

void finishLogicalMapLoad()
{
	if (!TheSidesList)
		return;
	MapScriptState &st = state();
	const Int numSides = TheSidesList->getNumSides();
	for (Int i = 0; i < numSides; ++i)
	{
		std::set<std::string> existingNames;
		Bool foundRA3 = FALSE;
		collectListScriptNames(TheSidesList->getSideInfo(i)->getScriptList(), existingNames, &foundRA3);
		if (foundRA3)
			st.hasRA3 = TRUE;
		if (i < static_cast<Int>(st.libraryLists.perSide.size()) && !st.libraryLists.perSide[i].empty())
		{
			std::set<std::string> visitedLibs;
			for (const AsciiString &libPath : st.libraryLists.perSide[i])
				mergeLibraryIntoSide(i, libPath, visitedLibs, existingNames);
			collectListScriptNames(TheSidesList->getSideInfo(i)->getScriptList(), existingNames, &foundRA3);
			if (foundRA3)
				st.hasRA3 = TRUE;
		}
	}
	TheSidesList->validateSides();
	if (TheGlobalData && TheGlobalData->m_ra3Only && (st.hasRA3 || !st.namedCameras.empty()))
		reportLoadedScripts();
}

Bool ParseTopLevelPlayerScriptsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	if (!ScriptList::ParseScriptsDataChunk(file, info, userData))
		return FALSE;
	ScriptList *scripts[MAX_PLAYER_COUNT] = {nullptr};
	const Int count = ScriptList::getReadScripts(scripts);
	if (TheSidesList)
	{
		for (Int i = 0; i < count; ++i)
		{
			if (i < TheSidesList->getNumSides())
			{
				deleteInstance(TheSidesList->getSideInfo(i)->getScriptList());
				TheSidesList->getSideInfo(i)->setScriptList(scripts[i]);
				scripts[i] = nullptr;
			}
			else
			{
				deleteInstance(scripts[i]);
				scripts[i] = nullptr;
			}
		}
		TheSidesList->validateSides();
	}
	else
	{
		for (Int i = 0; i < count; ++i)
			deleteInstance(scripts[i]);
	}
	return TRUE;
}

Bool ParseLibraryMapListsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	state().libraryLists.perSide.clear();
	file.registerParser("LibraryMaps", info->label, ParseSingleLibraryMapsSubChunk);
	return file.parse(&state().libraryLists);
}

Bool ParseMissionObjectivesChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	if (info->version < 3)
		return TRUE;
	const Int count = file.readInt();
	if (count > 0 && TheGlobalData && TheGlobalData->m_ra3Only && !RA3Tutorial::isActive())
	{
		const std::string curMap = toLowerStr(TheGlobalData->m_mapName.str());
		int matched = 0;
		for (const RA3Tutorial::Lesson &l : RA3Tutorial::lessons(false))
		{
			const std::string lm = toLowerStr(l.map.c_str());
			if (!lm.empty() && curMap.find(lm) != std::string::npos)
			{
				matched = l.index;
				break;
			}
		}
		RA3Tutorial::setActive(true, matched);
	}
	for (Int i = 0; i < count && !file.atEndOfChunk(); ++i)
	{
		const AsciiString id = file.readAsciiString();
		const AsciiString titleKey = file.readAsciiString();
		const AsciiString descKey = file.readAsciiString();
		const Bool isBonus = (file.readByte() != 0);
		const Int category = file.readInt();
		const char *catName = "Attack";
		switch (category)
		{
			case 0: catName = "Attack"; break;
			case 1: catName = "Defend"; break;
			case 2: catName = "Capture"; break;
			case 3: catName = "Build"; break;
			case 4: catName = "Move"; break;
			default: catName = "Attack"; break;
		}
		if (TheGlobalData && TheGlobalData->m_ra3Only)
			RA3Tutorial::defineObjective(id.str(), titleKey.str(), descKey.str(), catName, isBonus != FALSE);
	}
	return TRUE;
}

Bool ParseMissionHotSpotsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	if (info->version < 1)
		return TRUE;
	const Int count = file.readInt();
	for (Int i = 0; i < count && !file.atEndOfChunk(); ++i)
	{
		const AsciiString id = file.readAsciiString();
		const AsciiString titleKey = file.readAsciiString();
		const AsciiString descKey = file.readAsciiString();
		if (TheGlobalData && TheGlobalData->m_ra3Only)
			RA3Tutorial::defineHotSpot(id.str(), titleKey.str(), descKey.str());
	}
	return TRUE;
}

Bool ParseNamedCamerasChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	if (info->version < 2)
		return TRUE;
	MapScriptState &st = state();
	const Int count = file.readInt();
	for (Int i = 0; i < count && !file.atEndOfChunk(); ++i)
	{
		NamedCamera cam;
		cam.lookAt.x = file.readReal();
		cam.lookAt.y = file.readReal();
		cam.lookAt.z = file.readReal();
		cam.name = file.readAsciiString();
		cam.zoom = file.readReal();
		cam.pitch = file.readReal();
		cam.yaw1 = file.readReal();
		cam.yaw2 = file.readReal();
		cam.fovRadians = file.readReal();
		cam.height = file.readReal();
		st.namedCameras.push_back(cam);
	}
	return TRUE;
}

Bool ParseBuildListsChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	(void)userData;
	if (info->version < 1)
		return TRUE;
	const Int numSides = file.readInt();
	for (Int i = 0; i < numSides && !file.atEndOfChunk(); ++i)
	{
		/* AsciiString playerTemplate = */ file.readAsciiString();
		const Int numBuildings = file.readInt();
		if (numBuildings > 0)
			break;
	}
	return TRUE;
}

void setMapBorders(const std::vector<IRegion2D> &borders)
{
	state().borders = borders;
	state().activeBorder = 0;
}

void switchMapBorder(Int borderIndex)
{
	MapScriptState &st = state();
	if (borderIndex < 0 || borderIndex >= static_cast<Int>(st.borders.size()))
		return;
	const IRegion2D &b = st.borders[borderIndex];
	if (b.hi.x <= b.lo.x || b.hi.y <= b.lo.y)
		return;
	st.activeBorder = borderIndex;
	if (TheTacticalView)
		TheTacticalView->forceCameraAreaConstraintRecalc();
}

Int activeMapBorderIndex()
{
	return state().activeBorder;
}

Bool activeMapBorderWorldRegion(Region3D &out)
{
	const MapScriptState &st = state();
	if (st.activeBorder <= 0 || st.activeBorder >= static_cast<Int>(st.borders.size()))
		return FALSE;
	const IRegion2D &b = st.borders[st.activeBorder];
	if (b.hi.x <= b.lo.x || b.hi.y <= b.lo.y)
		return FALSE;
	out.lo.x = static_cast<Real>(b.lo.x * MAP_XY_FACTOR);
	out.lo.y = static_cast<Real>(b.lo.y * MAP_XY_FACTOR);
	out.lo.z = 0.0f;
	out.hi.x = static_cast<Real>(b.hi.x * MAP_XY_FACTOR);
	out.hi.y = static_cast<Real>(b.hi.y * MAP_XY_FACTOR);
	out.hi.z = 0.0f;
	return TRUE;
}

const NamedCamera *findNamedCamera(const AsciiString &name)
{
	if (name.isEmpty())
		return nullptr;
	const std::vector<NamedCamera> &cams = state().namedCameras;
	for (const NamedCamera &c : cams)
		if (c.name == name)
			return &c;
	for (const NamedCamera &c : cams)
		if (c.name.compareNoCase(name.str()) == 0)
			return &c;
	return nullptr;
}

Bool isPositionHumanImpassable(const Coord3D &pos)
{
	const MapScriptState &st = state();
	if (st.activeImpassableAreas.empty())
		return FALSE;
	for (const std::string &areaName : st.activeImpassableAreas)
	{
		PolygonTrigger *trig = resolveTriggerArea(AsciiString(areaName.c_str()));
		if (trig && isPointInsideTrigger(pos, trig))
			return TRUE;
	}
	return FALSE;
}

Bool isCameraScrollLocked()
{
	return state().cameraScrollLocked;
}

unsigned scriptOutlineOf(const Object *obj)
{
	if (!obj)
		return 0;
	const MapScriptState &st = state();
	auto it = st.scriptOutlines.find(obj->getID());
	return (it != st.scriptOutlines.end()) ? it->second : 0;
}

Bool isBuildingAllowedForPlayer(const Player *player, const ThingTemplate *tmpl)
{
	if (!player || !tmpl)
		return TRUE;
	const MapScriptState &st = state();
	auto it = st.disallowedBuildings.find(player->getPlayerIndex());
	if (it == st.disallowedBuildings.end() || it->second.empty())
		return TRUE;
	const std::string norm = RA3Tutorial::normalizeName(tmpl->getName().str());
	return it->second.count(norm) == 0 ? TRUE : FALSE;
}

Bool isUpgradeAllowedForPlayer(const Player *player, const UpgradeTemplate *upg)
{
	if (!player || !upg)
		return TRUE;
	const MapScriptState &st = state();
	auto it = st.disallowedUpgrades.find(player->getPlayerIndex());
	if (it == st.disallowedUpgrades.end() || it->second.empty())
		return TRUE;
	const std::string norm = RA3Tutorial::normalizeName(upg->getUpgradeName().str());
	return it->second.count(norm) == 0 ? TRUE : FALSE;
}

Int specialPowerAvailabilityForPlayer(const Player *player, const char *powerName)
{
	if (!player || !powerName || !*powerName)
		return POWER_AVAIL_AVAILABLE;
	const MapScriptState &st = state();
	auto it = st.specialPowerAvail.find(player->getPlayerIndex());
	if (it == st.specialPowerAvail.end())
		return POWER_AVAIL_AVAILABLE;
	const std::string norm = RA3Tutorial::normalizeName(powerName);
	auto pIt = it->second.find(norm);
	return (pIt != it->second.end()) ? pIt->second : static_cast<Int>(POWER_AVAIL_AVAILABLE);
}

void collectReferencedAssets(std::vector<AsciiString> &outObjects, std::vector<AsciiString> &outUpgrades)
{
	outObjects.clear();
	outUpgrades.clear();
	if (!TheSidesList)
		return;
	std::set<std::string> objs, upgrades;
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		ScriptList *sl = TheSidesList->getSideInfo(i)->getScriptList();
		if (!sl)
			continue;
		scanScriptAssets(sl->getScript(), objs, upgrades);
		scanGroupAssets(sl->getScriptGroup(), objs, upgrades);
	}
	for (const std::string &s : objs)
		outObjects.push_back(AsciiString(s.c_str()));
	for (const std::string &s : upgrades)
		outUpgrades.push_back(AsciiString(s.c_str()));
}

Bool hasRA3Scripts()
{
	return state().hasRA3;
}

const char *scriptVictoryResult()
{
	const std::string &res = state().scriptResult;
	return res.empty() ? nullptr : res.c_str();
}

void onNewMap()
{
	clearRuntimeState(state());
}

void update()
{
	if (!TheSidesList || !ThePlayerList || !TheGameLogic)
		return;
	MapScriptState &st = state();
	if (!st.hasRA3)
		return;

	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (!obj->isEffectivelyDead() && obj->getTeam())
			st.populatedTeams.insert(obj->getTeam());

	updateExpiredCustomModelConditions();
	updateScriptFlashes();
	updateCameraDistances();
	updateTrackedPathsAndAreas();
	updateSequentialRuns();
	updateActiveTeamAttacks();
	updateCoOpAI();

	const Int numSides = TheSidesList->getNumSides();
	for (Int i = 0; i < numSides; ++i)
	{
		SidesInfo *si = TheSidesList->getSideInfo(i);
		if (!si || !si->getScriptList())
			continue;
		const AsciiString sidePlayerName = si->getDict()->getAsciiString(TheKey_playerName);
		Player *sidePlayer = nullptr;
		if (sidePlayerName.isNotEmpty() && TheNameKeyGenerator)
			sidePlayer = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(sidePlayerName));
		if (!sidePlayer && i < ThePlayerList->getPlayerCount())
			sidePlayer = ThePlayerList->getNthPlayer(i);

		st.currentSidePlayer = sidePlayer;
		ScriptList *sl = si->getScriptList();
		evaluateAndRunScriptList(sl->getScript());
		evaluateAndRunScriptGroupTree(sl->getScriptGroup());
	}
	st.currentSidePlayer = nullptr;

	if (!st.exitTriggered && st.pendingExitFrame > 0 && TheGameLogic->getFrame() >= st.pendingExitFrame)
	{
		st.exitTriggered = TRUE;
		TheGameLogic->exitGame();
	}
}

void notifySpecialPowerTriggered(Player *player, const AsciiString &powerName, ObjectID sourceID)
{
	if (!player || powerName.isEmpty())
		return;
	MapScriptState &st = state();
	const std::string norm = RA3Tutorial::normalizeName(powerName.str());
	const Int pIdx = player->getPlayerIndex();
	st.triggeredPowers[pIdx].insert(norm);
	if (sourceID != INVALID_ID)
		st.triggeredPowersFromUnit[std::make_pair(pIdx, sourceID)].insert(norm);
}

void notifyObjectKilled(Object *victim, Object *killer)
{
	if (!victim || !victim->getTemplate())
		return;
	MapScriptState &st = state();
	const std::string vicNorm = RA3Tutorial::normalizeName(victim->getTemplate()->getName().str());
	const Int vicOwner = victim->getControllingPlayer() ? victim->getControllingPlayer()->getPlayerIndex() : -1;
	if (vicOwner >= 0)
		st.lostObjectTypes[vicOwner].insert(vicNorm);

	if (killer && killer->getTemplate())
	{
		const std::string kilNorm = RA3Tutorial::normalizeName(killer->getTemplate()->getName().str());
		const Int kilOwner = killer->getControllingPlayer() ? killer->getControllingPlayer()->getPlayerIndex() : -1;
		for (KillRecordRule &r : st.killRules)
		{
			if ((r.killerPlayerIndex < 0 || r.killerPlayerIndex == kilOwner)
			    && (r.victimPlayerIndex < 0 || r.victimPlayerIndex == vicOwner)
			    && (r.killerTemplateNorm.empty() || r.killerTemplateNorm == kilNorm)
			    && (r.victimTemplateNorm.empty() || r.victimTemplateNorm == vicNorm))
			{
				++r.count;
			}
		}
	}
}

void notifyObjectReplaced(Object *oldObj, Object *newObj)
{
	if (!oldObj || !newObj)
		return;
	MapScriptState &st = state();
	const ObjectID oldID = oldObj->getID();
	const ObjectID newID = newObj->getID();

	for (auto &kv : st.unitRefs)
		if (kv.second == oldID)
			kv.second = newID;

	if (oldObj->getName().isNotEmpty())
		st.unitRefs[normalizeScriptKey(oldObj->getName())] = newID;

	// Migrate triggeredPowersFromUnit entries so PLAYER_TRIGGERED_SPECIAL_POWER_FROM_NAMED matches post-replaceSelf unit
	std::vector<std::pair<std::pair<Int, ObjectID>, std::set<std::string> > > migrated;
	for (const auto &kv : st.triggeredPowersFromUnit)
		if (kv.first.second == oldID)
			migrated.emplace_back(std::make_pair(kv.first.first, newID), kv.second);
	for (const auto &m : migrated)
		st.triggeredPowersFromUnit[m.first].insert(m.second.begin(), m.second.end());

	auto outIt = st.scriptOutlines.find(oldID);
	if (outIt != st.scriptOutlines.end())
	{
		st.scriptOutlines[newID] = outIt->second;
		st.scriptOutlines.erase(outIt);
	}
	auto flashIt = st.scriptFlashUntil.find(oldID);
	if (flashIt != st.scriptFlashUntil.end())
	{
		st.scriptFlashUntil[newID] = flashIt->second;
		st.scriptFlashUntil.erase(flashIt);
	}
	auto moveIt = st.lastScriptMoveGoals.find(oldID);
	if (moveIt != st.lastScriptMoveGoals.end())
	{
		st.lastScriptMoveGoals[newID] = moveIt->second;
		st.lastScriptMoveGoals.erase(moveIt);
	}
}

void notifyAudioPlayed(const AsciiString &eventName)
{
	if (eventName.isEmpty() || !TheGameLogic)
		return;
	MapScriptState &st = state();
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt durFrames = 30; // 2.0s fallback if asset has no audio samples
	static const bool fastAudio = getenv("RA3_TUTORIAL_FAST_AUDIO") && getenv("RA3_TUTORIAL_FAST_AUDIO")[0] == '1';
	if (TheSageAssetManager)
	{
		const Sage::Asset *a = TheSageAssetManager->find("DialogEvent", eventName.str());
		if (!a)
			a = TheSageAssetManager->find("AudioEvent", eventName.str());
		if (!a)
			a = TheSageAssetManager->find("Multisound", eventName.str());
		if (a)
		{
			const unsigned ms = Sage::audioEventDurationMs(*a);
			if (ms > 0)
				durFrames = static_cast<UnsignedInt>((ms * LOGICFRAMES_PER_SECOND + 999u) / 1000u) + 2u;
		}
	}
	if (fastAudio && durFrames > 45u)
	{
		durFrames = 45u;
	}
	st.audioEndFrames[toLowerStr(eventName.str())] = now + durFrames;

	if (TheGameText)
	{
		std::string upperEv = eventName.str();
		for (char &ch : upperEv)
			ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
		const std::string subKey = "DIALOGEVENT:" + upperEv;
		Bool exists = FALSE;
		const UnicodeString subText = TheGameText->fetch(subKey.c_str(), &exists);
		if (exists && !subText.isEmpty())
		{
			const UnsignedInt holdFrames = std::min<UnsignedInt>(durFrames + LOGICFRAMES_PER_SECOND, 20u * LOGICFRAMES_PER_SECOND);
			RA3Tutorial::showSubtitle(subKey.c_str(), holdFrames);
		}
	}
}

void notifyCoOpAIOrder(const AsciiString &order, ObjectID targetID, const Coord3D *targetPos)
{
	MapScriptState &st = state();
	if (!st.hasRA3)
		return;

	Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Int localIdx = local ? local->getPlayerIndex() : 0;

	if (order.isEmpty() || order.compareNoCase("normal") == 0)
	{
		st.activeAIBeacons[localIdx] = 0;
		st.coopOrder = "normal";
		st.coopHasPos = FALSE;
		st.coopOrderTargetID = INVALID_ID;
		return;
	}

	st.activeAIBeacons[localIdx] = 1;
	st.coopOrder = order.str();
	st.coopOrderTargetID = targetID;
	if (targetPos)
	{
		st.coopHasPos = TRUE;
		st.coopOrderPos = *targetPos;
		if (TheTerrainLogic)
			st.coopOrderPos.z = TheTerrainLogic->getGroundHeight(st.coopOrderPos.x, st.coopOrderPos.y);
	}
	else if (targetID != INVALID_ID && TheGameLogic)
	{
		if (Object *tObj = TheGameLogic->findObjectByID(targetID))
		{
			st.coopHasPos = TRUE;
			st.coopOrderPos = *tObj->getPosition();
		}
	}

	dispatchCoOpAIUnitsNow(TRUE);
}

void notifyHotSpotActivated(const AsciiString &id)
{
	MapScriptState &st = state();
	if (!st.hasRA3 || id.isEmpty())
		return;
	for (const RA3Tutorial::HotSpot &hs : RA3Tutorial::state().hotSpots)
	{
		if (_stricmp(hs.id.c_str(), id.str()) == 0)
		{
			if (hs.hasPos)
			{
				st.coopHotSpotActive = TRUE;
				st.coopHotSpotPos = hs.pos;
			}
			else if (hs.objectId != INVALID_ID && TheGameLogic)
			{
				if (Object *o = TheGameLogic->findObjectByID(hs.objectId))
				{
					st.coopHotSpotActive = TRUE;
					st.coopHotSpotPos = *o->getPosition();
				}
			}
			break;
		}
	}
	st.nextCoOpDispatchFrame = 0;
}

namespace
{
void countGroupStats(ScriptGroup *g, unsigned &groups, unsigned &nestedGroups, unsigned &scripts,
                     unsigned &conds, unsigned &acts, bool nested)
{
	for (; g; g = g->getNext())
	{
		if (nested)
			++nestedGroups;
		else
			++groups;
		for (Script *s = g->getScript(); s; s = s->getNext())
		{
			++scripts;
			for (OrCondition *orC = s->getOrCondition(); orC; orC = orC->getNextOrCondition())
				for (Condition *c = orC->getFirstAndCondition(); c; c = c->getNext())
					++conds;
			for (ScriptAction *a = s->getAction(); a; a = a->getNext())
				++acts;
			for (ScriptAction *a = s->getFalseAction(); a; a = a->getNext())
				++acts;
		}
		if (g->getFirstChildGroup())
			countGroupStats(g->getFirstChildGroup(), groups, nestedGroups, scripts, conds, acts, true);
	}
}
} // namespace

void reportLoadedScripts()
{
	if (!TheSidesList)
		return;
	unsigned groups = 0, nestedGroups = 0, scripts = 0, conds = 0, acts = 0, triggers = 0;
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		ScriptList *sl = TheSidesList->getSideInfo(i)->getScriptList();
		if (!sl)
			continue;
		for (Script *s = sl->getScript(); s; s = s->getNext())
		{
			++scripts;
			for (OrCondition *orC = s->getOrCondition(); orC; orC = orC->getNextOrCondition())
				for (Condition *c = orC->getFirstAndCondition(); c; c = c->getNext())
					++conds;
			for (ScriptAction *a = s->getAction(); a; a = a->getNext())
				++acts;
			for (ScriptAction *a = s->getFalseAction(); a; a = a->getNext())
				++acts;
		}
		countGroupStats(sl->getScriptGroup(), groups, nestedGroups, scripts, conds, acts, false);
	}
	for (PolygonTrigger *p = PolygonTrigger::getFirstPolygonTrigger(); p; p = p->getNext())
		if (!p->isWaterArea())
			++triggers;
	const MapScriptState &st = state();
	fprintf(stderr, "[ra3scripts] loaded: %d sides, %u groups (%u nested), %u scripts (%u from %u libraries, %u overridden), "
	        "%u conditions, %u actions, %u trigger areas, %u named cameras, %u borders\n",
	        (int)TheSidesList->getNumSides(), groups, nestedGroups, scripts, st.libraryScriptsMerged, st.librariesMerged,
	        st.libraryScriptsOverridden, conds, acts, triggers, (unsigned)st.namedCameras.size(), (unsigned)st.borders.size());
	fflush(stderr);
}

} // namespace RA3Scripts
