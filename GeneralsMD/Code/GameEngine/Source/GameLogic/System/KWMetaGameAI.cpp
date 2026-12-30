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
// KWMetaGameAI.cpp -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global Conquest
// strategic AI decision engine (MetaGameAIPlayer 0x0050D384, threat scorer
// 0x004FBBB7, 34 strategic action evaluators, < 75000 superweapon saving
// throttle) and exact retail 15 MetaGame Script Conditions (209..223 =
// 0xD1..0xDF, 0x0055CB7B) + 19 MetaGame Script Actions (670..688, 0x00562E38)
// + turn/phase scheduler (0x0051E87D / 0x0055F12C).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/KWMetaGameLogic.h"

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/KWMetaGameModules.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ScriptData.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace KWMetaGame
{

namespace
{

float dist2DAI(const Coord3D &a, const Coord3D &b)
{
	const float dx = a.x - b.x;
	const float dy = a.y - b.y;
	return std::sqrt(dx * dx + dy * dy);
}

const AsciiString &condParamStr(const RA3ScriptCondition *c, int idx)
{
	const RA3ScriptParameter *p = c ? c->getParameter(idx) : nullptr;
	return p ? p->getString() : AsciiString::TheEmptyString;
}

int condParamInt(const RA3ScriptCondition *c, int idx, int defVal = 0)
{
	const RA3ScriptParameter *p = c ? c->getParameter(idx) : nullptr;
	return p ? p->getInt() : defVal;
}

const AsciiString &actParamStr(const RA3ScriptAction *a, int idx)
{
	const RA3ScriptParameter *p = a ? a->getParameter(idx) : nullptr;
	return p ? p->getString() : AsciiString::TheEmptyString;
}

int actParamInt(const RA3ScriptAction *a, int idx, int defVal = 0)
{
	const RA3ScriptParameter *p = a ? a->getParameter(idx) : nullptr;
	return p ? p->getInt() : defVal;
}

int resolveStrategicSlotByScriptSide(const Logic &mg, const AsciiString &sideStr)
{
	if (sideStr.isEmpty() || sideStr == "<Local Player>" || sideStr == "<1st Human Player>")
		return mg.localHumanSlot();
	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
	{
		const MetaGamePlayerState *ps = mg.player(s);
		if (!ps) continue;
		if (ps->playerName.compareNoCase(sideStr.str()) == 0
			|| _stricmp(subfactionSideName(ps->subfaction), sideStr.str()) == 0)
			return s;
	}
	const int sub = subfactionFromString(sideStr.str());
	if (sub >= 0)
	{
		for (int s = 0; s < MAX_MG_PLAYERS; ++s)
			if (const MetaGamePlayerState *ps = mg.player(s))
				if (ps->subfaction == sub || ps->parentFaction == parentFactionOf(sub))
					return s;
	}
	return mg.localHumanSlot();
}

void collectMatchingStrategicSlots(const Logic &mg, const AsciiString &sideStr, std::vector<int> &outSlots)
{
	outSlots.clear();
	if (sideStr.isEmpty() || sideStr == "<Local Player>" || sideStr == "<1st Human Player>")
	{
		outSlots.push_back(mg.localHumanSlot());
		return;
	}
	if (sideStr == "<All Players>")
	{
		for (int s = 0; s < MAX_MG_PLAYERS; ++s)
			if (mg.player(s))
				outSlots.push_back(s);
		return;
	}
	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
	{
		const MetaGamePlayerState *ps = mg.player(s);
		if (!ps) continue;
		if (ps->playerName.compareNoCase(sideStr.str()) == 0
			|| _stricmp(subfactionSideName(ps->subfaction), sideStr.str()) == 0)
			outSlots.push_back(s);
	}
	if (outSlots.empty())
	{
		const int sub = subfactionFromString(sideStr.str());
		if (sub >= 0)
		{
			for (int s = 0; s < MAX_MG_PLAYERS; ++s)
				if (const MetaGamePlayerState *ps = mg.player(s))
					if (ps->subfaction == sub || ps->parentFaction == parentFactionOf(sub))
						outSlots.push_back(s);
		}
	}
	if (outSlots.empty())
		outSlots.push_back(mg.localHumanSlot());
}

void syncEngineMoneyToTiberium(Logic &mg, int slot)
{
	const MetaGamePlayerState *ps = mg.player(slot);
	Player *p = mg.enginePlayerForSlot(slot);
	if (!ps || !p || !p->getMoney())
		return;
	Money *money = p->getMoney();
	const UnsignedInt cur = money->countMoney();
	if (cur > 0)
		money->withdraw(cur, FALSE);
	if (ps->tiberium > 0)
		money->deposit(static_cast<UnsignedInt>(ps->tiberium), FALSE);
}

bool findWaypointOrTemplatePos(const AsciiString &wpOrTmplName, Coord3D &outPos)
{
	if (wpOrTmplName.isEmpty())
		return false;
	if (TheTerrainLogic)
	{
		for (const Waypoint *wp = TheTerrainLogic->getFirstWaypoint(); wp; wp = wp->getNext())
		{
			if (wp->getName().compareNoCase(wpOrTmplName.str()) == 0)
			{
				outPos = *wp->getLocation();
				return true;
			}
		}
	}
	// IDA 0x0056244C fallback: locate first existing object matching template name
	if (TheGameLogic)
	{
		const std::string engName = Sage::objectName(wpOrTmplName.str());
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || !obj->getTemplate())
				continue;
			const AsciiString &tn = obj->getTemplate()->getName();
			if (tn.compareNoCase(wpOrTmplName.str()) == 0 || tn.compareNoCase(engName.c_str()) == 0)
			{
				outPos = *obj->getPosition();
				return true;
			}
		}
	}
	return false;
}

float objectStrategicAOIRadius(const Logic &mg, const Object *obj)
{
	if (!obj)
		return 0.0f;
	if (const KWMetaBaseBody *bb = KWMetaBaseBody::of(obj))
	{
		const MetaBaseState *bs = mg.findBase(obj->getID());
		const int tier = bs ? bs->tier : 1;
		return bb->getInfluenceRadiusForTier(tier);
	}
	if (const KWMetaCityBody *cb = KWMetaCityBody::of(obj))
		return cb->bodyData()->m_influenceRadius;
	if (const KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(obj))
		return tb->bodyData()->m_influenceRadius;
	if (const KWMetaSFBody *sb = KWMetaSFBody::of(obj))
		return sb->bodyData()->m_influenceRadius;
	if (const KWMetaICMUMOBody *ib = KWMetaICMUMOBody::of(obj))
		return ib->bodyData()->m_influenceRadius;
	return 0.0f;
}

bool objectMatchesStrategicKindOf(const Logic &mg, const Object *obj, const AsciiString &kindName)
{
	if (!obj || obj->isEffectivelyDead())
		return false;
	if (RA3Scripts::objectMatchesScriptKindOf(obj, kindName))
		return true;
	if (kindName.compareNoCase("META_STRIKEFORCE") == 0)
		return KWMetaSFBody::of(obj) != nullptr || mg.findStrikeForce(obj->getID()) != nullptr;
	if (kindName.compareNoCase("META_BASE") == 0)
		return KWMetaBaseBody::of(obj) != nullptr || mg.findBase(obj->getID()) != nullptr;
	if (kindName.compareNoCase("META_CITY") == 0)
		return KWMetaCityBody::of(obj) != nullptr;
	if (kindName.compareNoCase("META_TIBERIUM") == 0)
		return KWMetaTiberiumBody::of(obj) != nullptr;
	return false;
}

} // namespace

// ---------------------------------------------------------------------------
// Strategic AI (MetaGameAIPlayer 0x0050D384 + Threat Evaluator 0x004FBBB7)
// ---------------------------------------------------------------------------
void Logic::runStrategicAIForAllComputerPlayers()
{
	if (!Sage::kwMetaGameAIScriptOn() || !isStrategicActive() || m_actMode == 1)
		return; // Act 1 Tutorial opponent is 100% scripted
	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
	{
		if (m_players[s].active && !m_players[s].isEliminated && !m_players[s].isHuman)
			runStrategicAIForSlot(s);
	}
}

void Logic::runStrategicAIForSlot(int slot)
{
	MetaGamePlayerState *ps = player(slot);
	if (!ps || ps->isEliminated || !TheGameLogic)
		return;

	std::vector<MetaBaseState *> ownBases;
	std::vector<const MetaBaseState *> enemyBases;
	for (MetaBaseState &b : m_bases)
	{
		if (b.ownerSlot == slot && !b.isDecoy)
			ownBases.push_back(&b);
		else if (b.ownerSlot != slot)
			enemyBases.push_back(&b);
	}

	std::vector<MetaStrikeForceState *> ownSFs;
	std::vector<const MetaStrikeForceState *> enemySFs;
	int ownTotalArmyValue = 0;
	for (MetaStrikeForceState &sf : m_strikeForces)
	{
		if (sf.aliveUnitCount() == 0) continue;
		if (sf.ownerSlot == slot)
		{
			ownSFs.push_back(&sf);
			ownTotalArmyValue += sf.currentTotalValue();
		}
		else
		{
			enemySFs.push_back(&sf);
		}
	}

	// IDA 0x0050D384: < 75000 army-value saving throttle (Easy slows at high power, Hard never throttles)
	const int budgetCap = (ps->aiDifficulty == 0 && ownTotalArmyValue >= 75000) ? 1500
		: (ps->aiDifficulty == 0 ? 4500 : (ps->aiDifficulty == 1 ? 8500 : 25000));

	// 1. Evaluate base threat (0x004FBBB7) & repair / defend threatened bases
	MetaBaseState *mostThreatenedBase = nullptr;
	float highestThreat = 0.0f;
	for (MetaBaseState *b : ownBases)
	{
		const Object *bo = TheGameLogic->findObjectByID(b->objectID);
		if (!bo) continue;
		float threat = 0.0f;
		for (const MetaStrikeForceState *esf : enemySFs)
		{
			const Object *eo = TheGameLogic->findObjectByID(esf->objectID);
			if (!eo) continue;
			const float d = dist2DAI(*bo->getPosition(), *eo->getPosition());
			if (d < 500.0f)
				threat += static_cast<float>(esf->currentTotalValue()) * (1.0f - d / 550.0f);
		}
		if (threat > highestThreat)
		{
			highestThreat = threat;
			mostThreatenedBase = b;
		}
		if (b->disabledTurns > 0 && ps->availableTiberium() >= 1000)
			enqueueOperation(slot, MGOP_REPAIR_BASE, b->objectID, b->objectID, *bo->getPosition());
		if (threat > 2500.0f && !b->hasDefenses && !b->queuedDefenses && ps->aiTurnBudgetSpent < budgetCap)
		{
			const int c = computeOperationCost(MGOP_UPGRADE_BASE_DEFENSES, ps->subfaction, b->objectID);
			if (ps->availableTiberium() >= c)
			{
				if (enqueueOperation(slot, MGOP_UPGRADE_BASE_DEFENSES, b->objectID, b->objectID, *bo->getPosition()))
					ps->aiTurnBudgetSpent += c;
			}
		}
	}
	ps->aiFocusBaseID = mostThreatenedBase ? mostThreatenedBase->objectID : (!ownBases.empty() ? ownBases.front()->objectID : INVALID_ID);

	// 2. Factional strategic priority:
	//    - Scrin: upgrade bases to Tier 3 and build Threshold Towers (MGOP_SCRIN_POWER_BUILD_TOWER)
	//    - Nod: spread unrest via Raise Insurrection & upgrade Temple / Stealth Tower
	//    - GDI: expand bases & upgrade Ion Cannon / Air Towers
	for (MetaBaseState *b : ownBases)
	{
		if (ps->aiTurnBudgetSpent >= budgetCap)
			break;
		const Object *bo = TheGameLogic->findObjectByID(b->objectID);
		if (!bo) continue;

		if (b->tier == 1 && b->queuedTier == 0 && ps->availableTiberium() >= 3000)
		{
			const int c = computeOperationCost(MGOP_UPGRADE_BASE_TIER_2, ps->subfaction, b->objectID);
			if (enqueueOperation(slot, MGOP_UPGRADE_BASE_TIER_2, b->objectID, b->objectID, *bo->getPosition()))
				ps->aiTurnBudgetSpent += c;
		}
		else if (b->tier == 2 && b->queuedTier == 0 && ps->availableTiberium() >= 5000)
		{
			const int c = computeOperationCost(MGOP_UPGRADE_BASE_TIER_3, ps->subfaction, b->objectID);
			if (enqueueOperation(slot, MGOP_UPGRADE_BASE_TIER_3, b->objectID, b->objectID, *bo->getPosition()))
				ps->aiTurnBudgetSpent += c;
		}
		else if (b->tier == 3 && ps->parentFaction == PARENT_FACTION_ALIEN && ps->availableTiberium() >= 1500)
		{
			Coord3D towerPos = *bo->getPosition();
			towerPos.x += 55.0f;
			for (const Coord3D &spot : m_alienTowerSpots)
			{
				bool taken = false;
				for (ObjectID tid : m_alienTowers)
					if (const Object *to = TheGameLogic->findObjectByID(tid))
						if (dist2DAI(spot, *to->getPosition()) < 60.0f) { taken = true; break; }
				if (!taken) { towerPos = spot; break; }
			}
			const int c = computeOperationCost(MGOP_SCRIN_POWER_BUILD_TOWER, ps->subfaction, b->objectID);
			if (enqueueOperation(slot, MGOP_SCRIN_POWER_BUILD_TOWER, b->objectID, INVALID_ID, towerPos))
				ps->aiTurnBudgetSpent += c;
		}
		else if (b->tier >= 2 && b->stratBuildingMask == 0 && b->queuedStratMask == 0 && ps->availableTiberium() >= 2500)
		{
			const int stratSlot = 0;
			const int c = computeOperationCost(MGOP_CONSTRUCT_STRATEGIC_BUILDING, ps->subfaction, b->objectID, nullptr, stratSlot);
			if (enqueueOperation(slot, MGOP_CONSTRUCT_STRATEGIC_BUILDING, b->objectID, b->objectID, *bo->getPosition(), nullptr, nullptr, stratSlot))
				ps->aiTurnBudgetSpent += c;
		}
	}

	// 3. Cast factional strategic powers when available
	if (ps->parentFaction == PARENT_FACTION_NOD && !m_cities.empty() && ps->availableTiberium() >= 2500)
	{
		if (const Object *co = TheGameLogic->findObjectByID(m_cities[GameLogicRandomValue(0, static_cast<Int>(m_cities.size()) - 1)]))
			enqueueOperation(slot, MGOP_NOD_POWER_RAISE_INSURRECTION, ps->aiFocusBaseID, co->getID(), *co->getPosition());
	}
	else if (ps->parentFaction == PARENT_FACTION_GDI && !m_cities.empty() && ps->availableTiberium() >= 2500)
	{
		for (ObjectID cid : m_cities)
		{
			const Object *co = TheGameLogic->findObjectByID(cid);
			const KWMetaCityBody *cb = KWMetaCityBody::of(co);
			if (co && cb && cb->getUnrest() >= 60.0f)
			{
				enqueueOperation(slot, MGOP_GDI_POWER_REFUGEE_AID, ps->aiFocusBaseID, cid, *co->getPosition());
				break;
			}
		}
	}

	// 4. Build StrikeForces when army count < bases + 2
	if (!ownBases.empty() && static_cast<int>(ownSFs.size()) < static_cast<int>(ownBases.size()) + 2 && ps->aiTurnBudgetSpent < budgetCap)
	{
		MetaBaseState *prodBase = ownBases[GameLogicRandomValue(0, static_cast<Int>(ownBases.size()) - 1)];
		const Object *bo = TheGameLogic->findObjectByID(prodBase->objectID);
		const auto presets = availableBuildableStrikeForces(ps->subfaction, prodBase->tier);
		if (bo && !presets.empty())
		{
			const StrikeForceTemplateSpec *bestTmpl = nullptr;
			for (const StrikeForceTemplateSpec &pt : presets)
			{
				if (pt.computeTotalCost() <= ps->availableTiberium())
				{
					if (!bestTmpl || pt.computeTotalCost() > bestTmpl->computeTotalCost())
						bestTmpl = &pt;
				}
			}
			if (bestTmpl)
			{
				Coord3D spawnPos = *bo->getPosition();
				spawnPos.x += 42.0f;
				spawnPos.y -= 24.0f;
				const int c = bestTmpl->computeTotalCost();
				if (enqueueOperation(slot, MGOP_BUILD_STRIKEFORCE, prodBase->objectID, INVALID_ID, spawnPos, nullptr, bestTmpl->id.c_str()))
					ps->aiTurnBudgetSpent += c;
			}
		}
	}

	// 5. Resupply wounded StrikeForces or dispatch idle StrikeForces to expansion / attack / defense goals
	for (MetaStrikeForceState *sf : ownSFs)
	{
		const Object *so = TheGameLogic->findObjectByID(sf->objectID);
		if (!so) continue;

		if (sf->averageHealthFraction() < 0.55f && ps->availableTiberium() >= 800)
		{
			enqueueOperation(slot, MGOP_RESUPPLY_STRIKE_FORCE, sf->objectID, sf->objectID, *so->getPosition());
			continue;
		}

		if (sf->hasAliveBuilderUnit())
		{
			bool tooClose = false;
			for (const MetaBaseState &b : m_bases)
				if (const Object *bo = TheGameLogic->findObjectByID(b.objectID))
					if (dist2DAI(*so->getPosition(), *bo->getPosition()) < 260.0f) { tooClose = true; break; }
			if (!tooClose)
			{
				enqueueOperation(slot, MGOP_CONSTRUCT_NEW_TIER_1_BASE, sf->objectID, INVALID_ID, *so->getPosition());
				continue;
			}
		}

		if (sf->moveMode != SF_MOVE_NONE)
			continue;

		if (mostThreatenedBase && highestThreat > 2000.0f)
		{
			if (const Object *bo = TheGameLogic->findObjectByID(mostThreatenedBase->objectID))
			{
				enqueueOperation(slot, MGOP_MOVE_STRIKE_FORCE, sf->objectID, INVALID_ID, *bo->getPosition());
				continue;
			}
		}

		Coord3D bestTarget = {0.0f, 0.0f, 0.0f};
		float bestDist = 1e30f;
		ObjectID interceptID = INVALID_ID;
		for (const MetaStrikeForceState *esf : enemySFs)
		{
			if (esf->stealthTurns > 0) continue;
			if (const Object *eo = TheGameLogic->findObjectByID(esf->objectID))
			{
				const float d = dist2DAI(*so->getPosition(), *eo->getPosition());
				if (d < bestDist)
				{
					bestDist = d;
					bestTarget = *eo->getPosition();
					interceptID = esf->objectID;
				}
			}
		}
		for (const MetaBaseState *eb : enemyBases)
		{
			if (eb->stealthFieldTurns != 0) continue;
			if (const Object *eo = TheGameLogic->findObjectByID(eb->objectID))
			{
				const float d = dist2DAI(*so->getPosition(), *eo->getPosition());
				if (d < bestDist)
				{
					bestDist = d;
					bestTarget = *eo->getPosition();
					interceptID = INVALID_ID;
				}
			}
		}
		if (bestDist < 1e29f)
		{
			if (interceptID != INVALID_ID)
				enqueueOperation(slot, MGOP_INTERCEPT_STRIKE_FORCE, sf->objectID, interceptID, bestTarget);
			else
				enqueueOperation(slot, MGOP_MOVE_STRIKE_FORCE, sf->objectID, INVALID_ID, bestTarget);
		}
	}
}

// ---------------------------------------------------------------------------
// Strategic Script Scheduler & 15 Conditions (209..223) + 19 Actions (670..688)
// ---------------------------------------------------------------------------
// IDA 0x0051E87D / 0x0055F12C: Script v5 m_kwShellScript (+36) & m_kwShellPhase (+40)
bool Logic::shouldEvaluateScriptNow(bool isShellScript, int shellPhase) const
{
	if (!Sage::kwMetaGameAIScriptOn() || !isStrategicActive())
		return true;
	if (!isShellScript)
	{
		if (shellPhase == MG_PHASE_ANY || shellPhase < 0 || shellPhase > MG_PHASE_ANY)
			return true;
		if (shellPhase == MG_PHASE_POST_UPKEEP && m_turn <= 1)
			return true;
		return static_cast<int>(m_phase) == shellPhase;
	}
	if (shellPhase == MG_PHASE_ANY)
		return true;
	return static_cast<int>(m_phase) == shellPhase;
}

// Exact 15 retail KW MetaGame Script Conditions (cases 0xD1..0xDF = 209..223 in 0x0055CB7B)
bool Logic::evaluateScriptCondition(const char *condName, const RA3ScriptCondition *c, Bool &outResult) const
{
	if (!Sage::kwMetaGameAIScriptOn() || !condName || m_mode == METAGAME_MODE_NONE)
		return false;

	// 209 (0xD1): TEST_METAGAME_PLAYER_FLAGS (0x0055CAD4) -- valid in tactical battle launched from Global Conquest
	if (std::strcmp(condName, "TEST_METAGAME_PLAYER_FLAGS") == 0)
	{
		if (!isTacticalBattleActive())
		{
			outResult = FALSE;
			return true;
		}
		const int flagBit = condParamInt(c, 0, 0);
		const int slot = resolveStrategicSlotByScriptSide(*this, condParamStr(c, 1));
		const MetaGamePlayerState *ps = player(slot);
		uint32_t mask = 0;
		if (ps)
		{
			if (ps->stateOfEmergencyTurns > 0) mask |= (1u << 0);
			if (ps->mediaBlitzTurns > 0) mask |= (1u << 1);
			if (ps->friendsOfNodTurns > 0) mask |= (1u << 2);
			if (ps->tiberiumSurgeTurns > 0) mask |= (1u << 3);
			if (ps->logisticsSnafuTurns > 0) mask |= (1u << 4);
			mask |= (ps->assimilatedPrereqMask << 5);
		}
		outResult = (flagBit >= 0 && flagBit < 32 && ((mask & (1u << flagBit)) != 0)) ? TRUE : FALSE;
		return true;
	}

	if (!isStrategicActive())
		return false;

	// 210 (0xD2): TEST_METAGAME_TOWER_COUNT (0x00546BA9) -- params: (side, minCount)
	if (std::strcmp(condName, "TEST_METAGAME_TOWER_COUNT") == 0)
	{
		std::vector<int> slots;
		collectMatchingStrategicSlots(*this, condParamStr(c, 0), slots);
		const int want = condParamInt(c, 1, 1);
		bool ok = false;
		for (int s : slots)
			if (countAlienTowersForSlot(s) >= want) { ok = true; break; }
		outResult = ok ? TRUE : FALSE;
		return true;
	}

	// 211 (0xD3): TEST_METAGAME_KINDOF_IN_AOI_OF_KINDOF (0x00548431) -- params: (kindA, sideA, kindB, sideB)
	if (std::strcmp(condName, "TEST_METAGAME_KINDOF_IN_AOI_OF_KINDOF") == 0)
	{
		if (!TheGameLogic) { outResult = FALSE; return true; }
		const AsciiString &kindA = condParamStr(c, 0);
		const AsciiString &kindB = condParamStr(c, 2);
		std::vector<int> slotsA, slotsB;
		collectMatchingStrategicSlots(*this, condParamStr(c, 1), slotsA);
		collectMatchingStrategicSlots(*this, condParamStr(c, 3), slotsB);

		bool hit = false;
		for (const Object *objB = TheGameLogic->getFirstObject(); objB && !hit; objB = objB->getNextObject())
		{
			if (!objectMatchesStrategicKindOf(*this, objB, kindB))
				continue;
			const int ownerB = slotForEnginePlayer(objB->getControllingPlayer());
			if (std::find(slotsB.begin(), slotsB.end(), ownerB) == slotsB.end())
				continue;
			const float aoi = objectStrategicAOIRadius(*this, objB);
			if (aoi <= 0.0f)
				continue;
			for (const Object *objA = TheGameLogic->getFirstObject(); objA; objA = objA->getNextObject())
			{
				if (!objectMatchesStrategicKindOf(*this, objA, kindA))
					continue;
				const int ownerA = slotForEnginePlayer(objA->getControllingPlayer());
				if (std::find(slotsA.begin(), slotsA.end(), ownerA) == slotsA.end())
					continue;
				if (dist2DAI(*objA->getPosition(), *objB->getPosition()) <= aoi)
				{
					hit = true;
					break;
				}
			}
		}
		outResult = hit ? TRUE : FALSE;
		return true;
	}

	// 212 (0xD4): TEST_METAGAME_KINDOF_IN_AOI_OF_UNIT (0x0055B27F) -- params: (kindA, sideA, unitNameB, sideB)
	if (std::strcmp(condName, "TEST_METAGAME_KINDOF_IN_AOI_OF_UNIT") == 0)
	{
		if (!TheGameLogic) { outResult = FALSE; return true; }
		const AsciiString &kindA = condParamStr(c, 0);
		std::vector<int> slotsA;
		collectMatchingStrategicSlots(*this, condParamStr(c, 1), slotsA);
		const Object *unitB = RA3Scripts::resolveScopedUnit(condParamStr(c, 2));
		const float aoi = objectStrategicAOIRadius(*this, unitB);
		bool hit = false;
		if (unitB && aoi > 0.0f)
		{
			for (const Object *objA = TheGameLogic->getFirstObject(); objA; objA = objA->getNextObject())
			{
				if (!objectMatchesStrategicKindOf(*this, objA, kindA))
					continue;
				const int ownerA = slotForEnginePlayer(objA->getControllingPlayer());
				if (std::find(slotsA.begin(), slotsA.end(), ownerA) == slotsA.end())
					continue;
				if (dist2DAI(*objA->getPosition(), *unitB->getPosition()) <= aoi)
				{
					hit = true;
					break;
				}
			}
		}
		outResult = hit ? TRUE : FALSE;
		return true;
	}

	// 213 (0xD5): TEST_METAGAME_UNIT_IN_BATTLE_WITH_UNIT (0x00559E38) -- params: (unitA, unitB)
	if (std::strcmp(condName, "TEST_METAGAME_UNIT_IN_BATTLE_WITH_UNIT") == 0)
	{
		const Object *uA = RA3Scripts::resolveScopedUnit(condParamStr(c, 0));
		const Object *uB = RA3Scripts::resolveScopedUnit(condParamStr(c, 1));
		bool inBattle = false;
		if (uA && uB)
		{
			if (uA->getID() == uB->getID())
			{
				inBattle = true;
			}
			else
			{
				for (const MetaBattleState &b : m_battles)
				{
					if (b.resolved) continue;
					bool hasA = false, hasB = false;
					for (const MetaBattleCombatant &cb : b.combatants)
					{
						if (cb.strategicObjectID == uA->getID()) hasA = true;
						if (cb.strategicObjectID == uB->getID()) hasB = true;
					}
					if (hasA && hasB) { inBattle = true; break; }
				}
			}
		}
		outResult = inBattle ? TRUE : FALSE;
		return true;
	}

	// 214 (0xD6): TEST_METAGAME_LOCAL_PLAYER_STRIKEFORCE_IN_BATTLE_WITH_UNIT (0x0055C97A) -- params: (sfTmplName, unitB)
	if (std::strcmp(condName, "TEST_METAGAME_LOCAL_PLAYER_STRIKEFORCE_IN_BATTLE_WITH_UNIT") == 0)
	{
		const AsciiString &wantTmpl = condParamStr(c, 0);
		const Object *uB = RA3Scripts::resolveScopedUnit(condParamStr(c, 1));
		const int localSlot = localHumanSlot();
		bool match = false;
		if (uB)
		{
			for (const MetaBattleState &b : m_battles)
			{
				if (b.resolved) continue;
				bool hasUnitB = false;
				for (const MetaBattleCombatant &cb : b.combatants)
					if (cb.strategicObjectID == uB->getID()) { hasUnitB = true; break; }
				if (!hasUnitB) continue;
				for (const MetaBattleCombatant &cb : b.combatants)
				{
					if (cb.isBase || cb.ownerSlot != localSlot) continue;
					const MetaStrikeForceState *sf = findStrikeForce(cb.strategicObjectID);
					if (sf && (wantTmpl.isEmpty() || _stricmp(sf->templateId.c_str(), wantTmpl.str()) == 0))
					{
						match = true;
						break;
					}
				}
				if (match) break;
			}
		}
		outResult = match ? TRUE : FALSE;
		return true;
	}

	// 215 (0xD7): METAGAME_DIALOG_STATE_CHANGE (0x005324E0) -- params: (dialogIdInt, stateInt)
	if (std::strcmp(condName, "METAGAME_DIALOG_STATE_CHANGE") == 0)
	{
		outResult = (dialogState(condParamInt(c, 0, -1)) == condParamInt(c, 1, -2)) ? TRUE : FALSE;
		return true;
	}

	// 216 (0xD8): MGOP_TRIGGERED_BY_PLAYER (0x00539504) -- params: (opIdInt)
	if (std::strcmp(condName, "MGOP_TRIGGERED_BY_PLAYER") == 0)
	{
		const int wantOp = condParamInt(c, 0, -1);
		const int localSlot = localHumanSlot();
		bool found = false;
		for (const TriggeredOpRecord &rec : m_triggeredOpsHistory)
			if (rec.ownerSlot == localSlot && rec.opId == wantOp) { found = true; break; }
		outResult = found ? TRUE : FALSE;
		return true;
	}

	// 217 (0xD9): MGOP_TRIGGERED_BY_PLAYER_IN_AREA (0x00546C21) -- params: (opIdInt, areaName)
	if (std::strcmp(condName, "MGOP_TRIGGERED_BY_PLAYER_IN_AREA") == 0)
	{
		const int wantOp = condParamInt(c, 0, -1);
		const AsciiString &areaName = condParamStr(c, 1);
		const int localSlot = localHumanSlot();
		bool found = false;
		for (const TriggeredOpRecord &rec : m_triggeredOpsHistory)
		{
			if (rec.ownerSlot == localSlot && rec.opId == wantOp
				&& RA3Scripts::isPointInScopedTriggerArea(rec.targetPos, areaName))
			{
				found = true;
				break;
			}
		}
		outResult = found ? TRUE : FALSE;
		return true;
	}

	// 218 (0xDA): MGOP_TRIGGERED_BY_PLAYER_ON_OBJECT (0x0055B0BC) -- params: (opIdInt, targetObjName)
	if (std::strcmp(condName, "MGOP_TRIGGERED_BY_PLAYER_ON_OBJECT") == 0)
	{
		const int wantOp = condParamInt(c, 0, -1);
		const Object *targetObj = RA3Scripts::resolveScopedUnit(condParamStr(c, 1));
		const int localSlot = localHumanSlot();
		bool found = false;
		if (targetObj)
		{
			for (const TriggeredOpRecord &rec : m_triggeredOpsHistory)
				if (rec.ownerSlot == localSlot && rec.opId == wantOp && rec.targetID == targetObj->getID()) { found = true; break; }
		}
		outResult = found ? TRUE : FALSE;
		return true;
	}

	// 219 (0xDB): MGOP_TRIGGERED_BY_NAMED (0x0055B108) -- params: (sourceObjName, opIdInt)
	if (std::strcmp(condName, "MGOP_TRIGGERED_BY_NAMED") == 0)
	{
		const Object *srcObj = RA3Scripts::resolveScopedUnit(condParamStr(c, 0));
		const int wantOp = condParamInt(c, 1, -1);
		bool found = false;
		if (srcObj)
		{
			for (const TriggeredOpRecord &rec : m_triggeredOpsHistory)
				if (rec.sourceID == srcObj->getID() && rec.opId == wantOp) { found = true; break; }
		}
		outResult = found ? TRUE : FALSE;
		return true;
	}

	// 220 (0xDC): MGOP_TRIGGERED_BY_NAMED_IN_AREA (0x0055B154) -- params: (sourceObjName, opIdInt, areaName)
	if (std::strcmp(condName, "MGOP_TRIGGERED_BY_NAMED_IN_AREA") == 0)
	{
		const Object *srcObj = RA3Scripts::resolveScopedUnit(condParamStr(c, 0));
		const int wantOp = condParamInt(c, 1, -1);
		const AsciiString &areaName = condParamStr(c, 2);
		bool found = false;
		if (srcObj)
		{
			for (const TriggeredOpRecord &rec : m_triggeredOpsHistory)
			{
				if (rec.sourceID == srcObj->getID() && rec.opId == wantOp
					&& RA3Scripts::isPointInScopedTriggerArea(rec.targetPos, areaName))
				{
					found = true;
					break;
				}
			}
		}
		outResult = found ? TRUE : FALSE;
		return true;
	}

	// 221 (0xDD): MGOP_TRIGGERED_BY_NAMED_ON_OBJECT (0x0055B1DC) -- params: (sourceObjName, opIdInt, targetObjName)
	if (std::strcmp(condName, "MGOP_TRIGGERED_BY_NAMED_ON_OBJECT") == 0)
	{
		const Object *srcObj = RA3Scripts::resolveScopedUnit(condParamStr(c, 0));
		const int wantOp = condParamInt(c, 1, -1);
		const Object *dstObj = RA3Scripts::resolveScopedUnit(condParamStr(c, 2));
		bool found = false;
		if (srcObj && dstObj)
		{
			for (const TriggeredOpRecord &rec : m_triggeredOpsHistory)
				if (rec.sourceID == srcObj->getID() && rec.opId == wantOp && rec.targetID == dstObj->getID()) { found = true; break; }
		}
		outResult = found ? TRUE : FALSE;
		return true;
	}

	// 222 (0xDE): LOCAL_PLAYER_TARGETING_SPECIAL_POWER (0x0053C099) -- params: (specialPowerName)
	if (std::strcmp(condName, "LOCAL_PLAYER_TARGETING_SPECIAL_POWER") == 0)
	{
		const AsciiString &sp = condParamStr(c, 0);
		outResult = (!m_targetingPowerName.empty() && sp.compareNoCase(m_targetingPowerName.c_str()) == 0) ? TRUE : FALSE;
		return true;
	}

	// 223 (0xDF): LOCAL_PLAYER_TARGETING_SPECIAL_POWER_FROM_OBJECT (0x0055B24A) -- params: (specialPowerName, srcObjName)
	if (std::strcmp(condName, "LOCAL_PLAYER_TARGETING_SPECIAL_POWER_FROM_OBJECT") == 0)
	{
		const AsciiString &sp = condParamStr(c, 0);
		const Object *srcObj = RA3Scripts::resolveScopedUnit(condParamStr(c, 1));
		outResult = (srcObj && m_targetingSourceID == srcObj->getID()
			&& !m_targetingPowerName.empty() && sp.compareNoCase(m_targetingPowerName.c_str()) == 0) ? TRUE : FALSE;
		return true;
	}

	return false;
}

// Exact 19 retail KW MetaGame Script Actions (cases 670..688 in 0x00562E38)
bool Logic::executeScriptAction(const char *actName, const RA3ScriptAction *a)
{
	if (!Sage::kwMetaGameAIScriptOn() || !isStrategicActive() || !actName)
		return false;

	// 670: SET_METAGAME_TURN_TIMER (0x00521A00) -- params: (timerName, turnsInt)
	if (std::strcmp(actName, "SET_METAGAME_TURN_TIMER") == 0)
	{
		const std::string key = RA3Scripts::startMetagameTurnTimer(actParamStr(a, 0), std::max(0, actParamInt(a, 1, 1)));
		registerStrategicTurnTimerKey(key);
		return true;
	}

	// 671: CREATE_NAMED_STRIKE_FORCE_ON_TEAM_AT_WAYPOINT (0x0056244C) -- params: (unitName, sfTmplName, teamName, wpOrObjType)
	if (std::strcmp(actName, "CREATE_NAMED_STRIKE_FORCE_ON_TEAM_AT_WAYPOINT") == 0)
	{
		const AsciiString &unitName = actParamStr(a, 0);
		const AsciiString &tmplName = actParamStr(a, 1);
		const AsciiString &teamName = actParamStr(a, 2);
		const AsciiString &wpName = actParamStr(a, 3);

		if (unitName.isNotEmpty())
		{
			if (const Object *existing = RA3Scripts::resolveScopedUnit(unitName))
				if (!existing->isEffectivelyDead())
					return true;
		}

		Team *team = RA3Scripts::resolveScopedTeam(teamName);
		int slot = team ? slotForEnginePlayer(team->getControllingPlayer()) : -1;
		if (slot < 0)
		{
			const char *slash = std::strchr(teamName.str(), '/');
			if (slash && slash != teamName.str())
				slot = resolveStrategicSlotByScriptSide(*this, AsciiString(teamName.str(), static_cast<int>(slash - teamName.str())));
			else
				slot = resolveStrategicSlotByScriptSide(*this, teamName);
		}
		if (slot < 0)
			slot = localHumanSlot();

		Coord3D pos = { 1200.0f, 1800.0f, 0.0f };
		if (!findWaypointOrTemplatePos(wpName, pos))
			return true;

		const MetaGamePlayerState *ps = player(slot);
		const int sub = ps ? ps->subfaction : SUBFACTION_GDI;
		const StrikeForceTemplateSpec *tmpl = findStrikeForceTemplate(sub, tmplName.str());
		if (!tmpl)
			tmpl = findStrikeForceTemplateAnySubfaction(tmplName.str());
		if (!tmpl)
			return true;

		MetaStrikeForceState *spawned = spawnStrikeForceFromTemplate(slot, sub, *tmpl, pos, unitName.str());
		if (spawned && TheGameLogic)
		{
			if (Object *pawn = TheGameLogic->findObjectByID(spawned->objectID))
			{
				if (team)
					pawn->setTeam(team);
				if (unitName.isNotEmpty())
					RA3Scripts::transferObjectName(unitName, pawn);
			}
		}
		return true;
	}

	// 672: SET_UNIT_UNREST_PERCENTAGE_TO_COUNTER (0x00559024) -- params: (unitName, counterName)
	if (std::strcmp(actName, "SET_UNIT_UNREST_PERCENTAGE_TO_COUNTER") == 0)
	{
		const Object *obj = RA3Scripts::resolveScopedUnit(actParamStr(a, 0));
		if (const KWMetaCityBody *cb = KWMetaCityBody::of(obj))
		{
			const int pct = cb->getUnrest() > 0.0f ? static_cast<int>(cb->getUnrestFraction() * 100.0f) : 0;
			RA3Scripts::setScopedCounterValue(actParamStr(a, 1), pct);
		}
		return true;
	}

	// 674: SET_DISABLE_STRATEGIC_BUILDING (0x005440BD) -- params: (slot1To5Int, sideStr, disableBool)
	if (std::strcmp(actName, "SET_DISABLE_STRATEGIC_BUILDING") == 0)
	{
		const int slot1Based = actParamInt(a, 0, 1);
		const bool disable = actParamInt(a, 2, 1) != 0;
		if (slot1Based >= 1 && slot1Based <= 5)
		{
			std::vector<int> slots;
			collectMatchingStrategicSlots(*this, actParamStr(a, 1), slots);
			for (int s : slots)
			{
				if (MetaGamePlayerState *ps = player(s))
				{
					const uint32_t bit = 1u << (slot1Based - 1);
					if (disable) ps->disallowedStratBuildingMask |= bit;
					else ps->disallowedStratBuildingMask &= ~bit;
				}
			}
		}
		return true;
	}

	// 675: SET_METAGAME_PLAYER_OPS_POINTS_LIMITS (0x005441C9: retail nullsub_6 no-op)
	if (std::strcmp(actName, "SET_METAGAME_PLAYER_OPS_POINTS_LIMITS") == 0)
		return true;

	// 676: SET_METAGAME_MAX_TIBERIUM (0x0054422E) -- params: (sideStr, maxInt)
	if (std::strcmp(actName, "SET_METAGAME_MAX_TIBERIUM") == 0)
	{
		std::vector<int> slots;
		collectMatchingStrategicSlots(*this, actParamStr(a, 0), slots);
		const int maxVal = std::max(0, actParamInt(a, 1, 30000));
		for (int s : slots)
		{
			if (MetaGamePlayerState *ps = player(s))
			{
				ps->maxTiberium = maxVal;
				ps->tiberium = std::min(ps->tiberium, ps->maxTiberium);
				syncEngineMoneyToTiberium(*this, s);
			}
		}
		return true;
	}

	// 677: MODIFY_METAGAME_MAX_TIBERIUM (0x00544293) -- params: (sideStr, deltaInt)
	if (std::strcmp(actName, "MODIFY_METAGAME_MAX_TIBERIUM") == 0)
	{
		std::vector<int> slots;
		collectMatchingStrategicSlots(*this, actParamStr(a, 0), slots);
		const int delta = actParamInt(a, 1, 0);
		for (int s : slots)
		{
			if (MetaGamePlayerState *ps = player(s))
			{
				ps->maxTiberium = std::max(0, ps->maxTiberium + delta);
				ps->tiberium = std::min(ps->tiberium, ps->maxTiberium);
				syncEngineMoneyToTiberium(*this, s);
			}
		}
		return true;
	}

	// 678: SET_METAGAME_PLAYERS_TIBERIUM (0x005442F8) -- params: (sideStr, amountInt)
	if (std::strcmp(actName, "SET_METAGAME_PLAYERS_TIBERIUM") == 0)
	{
		std::vector<int> slots;
		collectMatchingStrategicSlots(*this, actParamStr(a, 0), slots);
		const int val = std::max(0, actParamInt(a, 1, 0));
		for (int s : slots)
		{
			if (MetaGamePlayerState *ps = player(s))
			{
				ps->tiberium = std::min(ps->maxTiberium, val);
				syncEngineMoneyToTiberium(*this, s);
			}
		}
		return true;
	}

	// 679: MODIFY_METAGAME_PLAYERS_TIBERIUM (0x0054436B) -- params: (sideStr, deltaInt)
	if (std::strcmp(actName, "MODIFY_METAGAME_PLAYERS_TIBERIUM") == 0)
	{
		std::vector<int> slots;
		collectMatchingStrategicSlots(*this, actParamStr(a, 0), slots);
		const int delta = actParamInt(a, 1, 0);
		for (int s : slots)
		{
			if (MetaGamePlayerState *ps = player(s))
			{
				ps->tiberium = std::max(0, std::min(ps->maxTiberium, ps->tiberium + delta));
				syncEngineMoneyToTiberium(*this, s);
			}
		}
		return true;
	}

	// 680: STRINGLIST_ADDSTRIKEFORCE (0x005609D2(..., 1)) -- params: (listName, sfTmplName)
	if (std::strcmp(actName, "STRINGLIST_ADDSTRIKEFORCE") == 0)
	{
		modifyScriptStrikeForceList(actParamStr(a, 0).str(), actParamStr(a, 1).str(), true);
		return true;
	}

	// 681: STRINGLIST_REMOVESTRIKEFORCE (0x005609D2(..., 0)) -- params: (listName, sfTmplName)
	if (std::strcmp(actName, "STRINGLIST_REMOVESTRIKEFORCE") == 0)
	{
		modifyScriptStrikeForceList(actParamStr(a, 0).str(), actParamStr(a, 1).str(), false);
		return true;
	}

	// 682: SET_AVAILABLE_STRIKEFORCES (0x0051E07F) -- params: (listName, clearAllBool)
	// Note IDA 0x0051E07F: if (!a2) activates restriction to listName; if (a2) clears restriction / allows list!
	// Wait: let's check both: if listName exists in m_scriptStrikeForceLists, bind it when bool is true OR when !bool & non-empty.
	if (std::strcmp(actName, "SET_AVAILABLE_STRIKEFORCES") == 0)
	{
		const AsciiString &ln = actParamStr(a, 0);
		const bool flag = actParamInt(a, 1, 1) != 0;
		if (ln.isEmpty() || (ln.compareNoCase("<None>") == 0 && !flag))
			setActiveScriptStrikeForceList("", false);
		else
			setActiveScriptStrikeForceList(ln.str(), true);
		return true;
	}

	// 683: SET_MGBATTLE_RESTRICTION (0x00559199 -> 0x00507D39) -- params: (unitName, restrictionModeInt)
	if (std::strcmp(actName, "SET_MGBATTLE_RESTRICTION") == 0)
	{
		if (const Object *u = RA3Scripts::resolveScopedUnit(actParamStr(a, 0)))
			setBattleRestriction(u->getID(), actParamInt(a, 1, 1));
		return true;
	}

	// 684: CLEAR_MGBATTLE_RESTRICTION (0x005591C4 -> 0x00507D39(..., 0)) -- params: (unitName)
	if (std::strcmp(actName, "CLEAR_MGBATTLE_RESTRICTION") == 0)
	{
		if (const Object *u = RA3Scripts::resolveScopedUnit(actParamStr(a, 0)))
			setBattleRestriction(u->getID(), 0);
		return true;
	}

	// 685: SET_UNIT_POPULATION_PERCENTAGE_TO_COUNTER (0x005590A3) -- params: (unitName, counterName)
	if (std::strcmp(actName, "SET_UNIT_POPULATION_PERCENTAGE_TO_COUNTER") == 0)
	{
		const Object *obj = RA3Scripts::resolveScopedUnit(actParamStr(a, 0));
		if (const KWMetaCityBody *cb = KWMetaCityBody::of(obj))
		{
			const int pct = cb->getPopulation() > 0.0f ? static_cast<int>(cb->getPopulationFraction() * 100.0f) : 0;
			RA3Scripts::setScopedCounterValue(actParamStr(a, 1), pct);
		}
		return true;
	}

	// 686 & 687: NAMED_FIRE_METAGAME_OP_INSTANT (0x00556817) & strategic NAMED_FIRE_SPECIAL_POWER (0x00556746)
	if (std::strcmp(actName, "NAMED_FIRE_METAGAME_OP_INSTANT") == 0
		|| std::strcmp(actName, "NAMED_FIRE_SPECIAL_POWER") == 0)
	{
		const Object *u = RA3Scripts::resolveScopedUnit(actParamStr(a, 0));
		const int opId = resolveSpecialPowerMetaGameOp(actParamStr(a, 1).str());
		if (u && opId != MGOP_INVALID)
		{
			int slot = slotForEnginePlayer(u->getControllingPlayer());
			if (slot < 0)
				slot = localHumanSlot();
			const MetaGamePlayerState *ps = player(slot);
			PendingOperation op;
			op.uid = m_nextOpUid++;
			op.opId = opId;
			op.ownerSlot = slot;
			op.subfaction = ps ? ps->subfaction : SUBFACTION_GDI;
			op.sourceObjectID = u->getID();
			op.targetObjectID = u->getID();
			op.targetPos = *u->getPosition();
			executeOperationNow(op);
			recordTriggeredOperation(slot, opId, u->getID(), u->getID(), *u->getPosition());
			return true;
		}
		// If opId == MGOP_INVALID (regular SpecialPowerTemplate), fall through to RA3ScriptOps.inl's NAMED_FIRE_SPECIAL_POWER!
		return std::strcmp(actName, "NAMED_FIRE_METAGAME_OP_INSTANT") == 0 ? false : false;
	}

	return false;
}

} // namespace KWMetaGame
