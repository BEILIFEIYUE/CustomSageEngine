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
// KWMetaGameOperations.cpp -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global
// Conquest strategic bases, StrikeForce roster/movement, and 93-operation
// queue & execution engine (0x00514060 / 0x0050857C / 0x0050E53A).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/KWMetaGameLogic.h"

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/KWMetaGameModules.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace KWMetaGame
{

namespace
{

std::string lowerAsciiOp(const std::string &s)
{
	std::string out = s;
	for (char &c : out)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

bool isBuilderUnitName(const std::string &rawName)
{
	const std::string low = lowerAsciiOp(rawName);
	return low.find("mcv") != std::string::npos
		|| low.find("explorer") != std::string::npos
		|| low.find("emissary") != std::string::npos
		|| low.find("droneship") != std::string::npos
		|| low.find("minidroneship") != std::string::npos
		|| low.find("surveyor") != std::string::npos;
}

bool isAircraftUnitName(const std::string &rawName, int subfaction)
{
	if (const StrikeForceBuildTemplateSpec *bt = buildTemplateForSubfaction(subfaction))
		for (const StrikeForceChoiceUnit &cu : bt->aircraft)
			if (_stricmp(cu.objectName.c_str(), rawName.c_str()) == 0)
				return true;
	const std::string low = lowerAsciiOp(rawName);
	return low.find("orca") != std::string::npos
		|| low.find("firehawk") != std::string::npos
		|| low.find("hammerhead") != std::string::npos
		|| low.find("venom") != std::string::npos
		|| low.find("vertigo") != std::string::npos
		|| low.find("stormrider") != std::string::npos
		|| low.find("devastator") != std::string::npos
		|| low.find("pac") != std::string::npos;
}

int unitBuildCostFromTemplate(const std::string &rawName, int subfaction, int &outPop)
{
	outPop = 1;
	if (const StrikeForceBuildTemplateSpec *bt = buildTemplateForSubfaction(subfaction))
	{
		const std::vector<StrikeForceChoiceUnit> *cats[4] = { &bt->support, &bt->infantry, &bt->vehicles, &bt->aircraft };
		for (const auto *vec : cats)
			for (const StrikeForceChoiceUnit &cu : *vec)
				if (_stricmp(cu.objectName.c_str(), rawName.c_str()) == 0)
				{
					outPop = std::max(1, cu.popCount);
					return std::max(50, cu.cost);
				}
	}
	SageAssetManager *mgr = SageAssetManager::mapManager() ? SageAssetManager::mapManager() : TheSageAssetManager;
	if (mgr)
	{
		if (const Sage::Asset *go = mgr->find("GameObject", rawName.c_str()))
			if (go->data && go->size > 0)
				return std::max(50, static_cast<int>(Sage::TokenObject::root(*go).getNumber("BuildCost", 300.0f)));
	}
	return 300;
}

float dist2DOp(const Coord3D &a, const Coord3D &b)
{
	const float dx = a.x - b.x;
	const float dy = a.y - b.y;
	return std::sqrt(dx * dx + dy * dy);
}

} // namespace

// ---------------------------------------------------------------------------
// MetaStrikeForceState metrics
// ---------------------------------------------------------------------------
int MetaStrikeForceState::aliveUnitCount() const
{
	int count = 0;
	for (const MetaStrikeForceUnitEntry &u : units)
		if (u.healthFraction > 0.001f)
			++count;
	return count;
}

float MetaStrikeForceState::averageHealthFraction() const
{
	if (units.empty())
		return 0.0f;
	float sum = 0.0f;
	int count = 0;
	for (const MetaStrikeForceUnitEntry &u : units)
	{
		if (u.healthFraction > 0.001f)
		{
			sum += u.healthFraction;
			++count;
		}
	}
	return count > 0 ? (sum / static_cast<float>(count)) : 0.0f;
}

int MetaStrikeForceState::currentTotalValue() const
{
	float sum = 0.0f;
	for (const MetaStrikeForceUnitEntry &u : units)
		if (u.healthFraction > 0.001f)
			sum += static_cast<float>(u.maxCost) * u.healthFraction;
	return static_cast<int>(std::round(sum));
}

int MetaStrikeForceState::maxTotalValue() const
{
	int sum = 0;
	for (const MetaStrikeForceUnitEntry &u : units)
		sum += u.maxCost;
	return sum;
}

bool MetaStrikeForceState::hasAliveBuilderUnit() const
{
	for (const MetaStrikeForceUnitEntry &u : units)
		if (u.healthFraction > 0.001f && u.isBuilder)
			return true;
	return false;
}

// ---------------------------------------------------------------------------
// Base & StrikeForce Registry Operations
// ---------------------------------------------------------------------------
MetaBaseState *Logic::findBase(ObjectID id)
{
	for (MetaBaseState &b : m_bases)
		if (b.objectID == id)
			return &b;
	return nullptr;
}

const MetaBaseState *Logic::findBase(ObjectID id) const
{
	for (const MetaBaseState &b : m_bases)
		if (b.objectID == id)
			return &b;
	return nullptr;
}

MetaBaseState *Logic::registerBaseObject(Object *obj, int ownerSlot, int subfaction, int initialTier)
{
	if (!obj)
		return nullptr;
	if (MetaBaseState *existing = findBase(obj->getID()))
		return existing;

	MetaBaseState b;
	b.objectID = obj->getID();
	b.ownerSlot = ownerSlot;
	b.subfaction = subfaction;
	b.customName = obj->getName().str();

	const KWMetaBaseBody *bb = KWMetaBaseBody::of(obj);
	const KWMetaBaseBodyModuleData *bd = bb ? bb->bodyData() : nullptr;
	b.tier = initialTier > 0 ? std::min(3, initialTier) : (bd ? std::max(1, std::min(3, bd->m_startingTier)) : 1);
	b.hasPower = bd && bd->m_startWithPowerPlants != FALSE;
	b.hasDefenses = bd && bd->m_startWithDefenses != FALSE;
	if (bd && bd->m_startWithStratBuilding >= 1 && bd->m_startWithStratBuilding <= 5)
		b.stratBuildingMask |= (1u << (bd->m_startWithStratBuilding - 1));

	if (const MetaBaseTemplateMeta *meta = metaBaseMetaForSubfaction(subfaction))
	{
		for (int s = 0; s < 5; ++s)
			b.stratBuildingObjects[s] = meta->upgradeBaseStratObject[s];
		b.tacticalStructures = meta->tierBaseObjects[b.tier - 1];
		if (b.tacticalStructures.empty())
			b.tacticalStructures = meta->startingBaseObjects;
		if (b.hasPower)
			b.tacticalStructures.insert(b.tacticalStructures.end(), meta->upgradeBasePowerObjects.begin(), meta->upgradeBasePowerObjects.end());
		if (b.hasDefenses)
			b.tacticalStructures.insert(b.tacticalStructures.end(), meta->tierBaseDefenseObjects[b.tier - 1].begin(), meta->tierBaseDefenseObjects[b.tier - 1].end());
	}

	syncBaseVisualConditions(b);
	m_bases.push_back(std::move(b));
	return &m_bases.back();
}

void Logic::syncBaseVisualConditions(MetaBaseState &base)
{
	if (!TheGameLogic)
		return;
	Object *obj = TheGameLogic->findObjectByID(base.objectID);
	if (!obj)
		return;

	ModelConditionFlags clearMask;
	clearMask.set(MODELCONDITION_BASE_TIER_1);
	clearMask.set(MODELCONDITION_BASE_TIER_2);
	clearMask.set(MODELCONDITION_BASE_TIER_3);
	clearMask.set(MODELCONDITION_BASE_POWER);
	clearMask.set(MODELCONDITION_BASE_DEFENSES);
	clearMask.set(MODELCONDITION_BASE_STRATEGIC_BUILDING_1);
	clearMask.set(MODELCONDITION_BASE_STRATEGIC_BUILDING_2);
	clearMask.set(MODELCONDITION_BASE_STRATEGIC_BUILDING_3);
	clearMask.set(MODELCONDITION_BASE_STRATEGIC_BUILDING_4);
	clearMask.set(MODELCONDITION_BASE_STRATEGIC_BUILDING_5);

	ModelConditionFlags setMask;
	if (base.tier <= 1) setMask.set(MODELCONDITION_BASE_TIER_1);
	else if (base.tier == 2) setMask.set(MODELCONDITION_BASE_TIER_2);
	else setMask.set(MODELCONDITION_BASE_TIER_3);

	if (base.hasPower) setMask.set(MODELCONDITION_BASE_POWER);
	if (base.hasDefenses) setMask.set(MODELCONDITION_BASE_DEFENSES);
	static const ModelConditionFlagType kStratConds[5] = {
		MODELCONDITION_BASE_STRATEGIC_BUILDING_1,
		MODELCONDITION_BASE_STRATEGIC_BUILDING_2,
		MODELCONDITION_BASE_STRATEGIC_BUILDING_3,
		MODELCONDITION_BASE_STRATEGIC_BUILDING_4,
		MODELCONDITION_BASE_STRATEGIC_BUILDING_5
	};
	for (int s = 0; s < 5; ++s)
		if ((base.stratBuildingMask & (1u << s)) != 0)
			setMask.set(kStratConds[s]);

	obj->clearAndSetModelConditionFlags(clearMask, setMask);
}

Object *Logic::createStrategicBaseAt(int ownerSlot, int subfaction, const Coord3D &pos, int initialTier, const char *customName)
{
	const char *baseRaw = subfactionBaseObjectName(subfaction);
	Object *obj = spawnMapPawn(baseRaw, ownerSlot, pos, 0.0f);
	if (!obj)
		return nullptr;
	if (customName && *customName)
		obj->setName(AsciiString(customName));
	MetaBaseState *st = registerBaseObject(obj, ownerSlot, subfaction, std::max(1, initialTier));
	if (st && customName && *customName)
		st->customName = customName;
	recalculateAOIAndAuras();
	updateAlienTowerControl();
	return obj;
}

bool Logic::decommissionBase(ObjectID baseId, bool grantRefund)
{
	MetaBaseState *b = findBase(baseId);
	if (!b)
		return false;
	const int slot = b->ownerSlot;
	const int tier = b->tier;
	const bool decoy = b->isDecoy;
	ObjectID oid = b->objectID;
	m_bases.erase(std::remove_if(m_bases.begin(), m_bases.end(), [&](const MetaBaseState &x) { return x.objectID == baseId; }), m_bases.end());
	destroyMapPawn(oid);

	if (grantRefund && !decoy)
	{
		if (MetaGamePlayerState *ps = player(slot))
		{
			const int refund = (2000 * tier) / 4;
			ps->tiberium = std::min(ps->maxTiberium, ps->tiberium + refund);
		}
	}
	recalculateAOIAndAuras();
	return true;
}

MetaStrikeForceState *Logic::findStrikeForce(ObjectID id)
{
	for (MetaStrikeForceState &sf : m_strikeForces)
		if (sf.objectID == id)
			return &sf;
	return nullptr;
}

const MetaStrikeForceState *Logic::findStrikeForce(ObjectID id) const
{
	for (const MetaStrikeForceState &sf : m_strikeForces)
		if (sf.objectID == id)
			return &sf;
	return nullptr;
}

MetaStrikeForceState *Logic::spawnStrikeForceFromTemplate(int ownerSlot, int subfaction, const StrikeForceTemplateSpec &tmpl,
	const Coord3D &pos, const char *customName)
{
	const StrikeForceBuildTemplateSpec *bt = buildTemplateForSubfaction(subfaction);
	const int weight = tmpl.computeWeightClass(bt);
	std::string mapRep = (bt && !bt->mapRep[weight].empty()) ? bt->mapRep[weight] : std::string();
	if (mapRep.empty())
	{
		const ParentFaction pf = parentFactionOf(subfaction);
		mapRep = pf == PARENT_FACTION_NOD ? "NOD_M_SF" : (pf == PARENT_FACTION_ALIEN ? "ALIEN_M_SF" : "GDI_M_SF");
	}

	Object *pawn = spawnMapPawn(mapRep.c_str(), ownerSlot, pos, 0.0f);
	if (!pawn)
		return nullptr;
	if (customName && *customName)
		pawn->setName(AsciiString(customName));

	MetaStrikeForceState sf;
	sf.objectID = pawn->getID();
	sf.ownerSlot = ownerSlot;
	sf.subfaction = subfaction;
	sf.weightClass = weight;
	sf.templateId = tmpl.id;
	sf.customName = (customName && *customName) ? customName : tmpl.id;
	sf.moveStartPos = *pawn->getPosition();
	sf.moveTargetPos = sf.moveStartPos;

	for (const StrikeForceElementSpec &el : tmpl.elements)
	{
		std::string uName = el.objectName.empty() ? resolveWeakObjectName(el.objectHash) : el.objectName;
		if (uName.empty())
			continue;
		int pop = 1;
		const int uCost = unitBuildCostFromTemplate(uName, subfaction, pop);
		const bool air = isAircraftUnitName(uName, subfaction);
		const bool bld = isBuilderUnitName(uName);
		for (int c = 0; c < el.count; ++c)
		{
			MetaStrikeForceUnitEntry ue;
			ue.objectName = uName;
			ue.healthFraction = 1.0f;
			ue.veterancy = 0;
			ue.maxCost = uCost;
			ue.popCount = pop;
			ue.isAircraft = air;
			ue.isBuilder = bld;
			sf.units.push_back(std::move(ue));
		}
	}

	m_strikeForces.push_back(std::move(sf));
	return &m_strikeForces.back();
}

MetaStrikeForceState *Logic::registerPreplacedStrikeForceObject(Object *obj, int ownerSlot, int subfaction)
{
	if (!obj)
		return nullptr;
	if (MetaStrikeForceState *existing = findStrikeForce(obj->getID()))
		return existing;

	MetaStrikeForceState sf;
	sf.objectID = obj->getID();
	sf.ownerSlot = ownerSlot;
	sf.subfaction = subfaction;
	sf.customName = obj->getName().isNotEmpty() ? obj->getName().str() : "Strike Force";
	sf.moveStartPos = *obj->getPosition();
	sf.moveTargetPos = sf.moveStartPos;

	const std::string lowTmpl = lowerAsciiOp(obj->getTemplate() ? obj->getTemplate()->getName().str() : "");
	if (lowTmpl.find("heavy") != std::string::npos || lowTmpl.find("_h_") != std::string::npos) sf.weightClass = 3;
	else if (lowTmpl.find("medium") != std::string::npos || lowTmpl.find("_m_") != std::string::npos) sf.weightClass = 2;
	else sf.weightClass = 1;

	const auto presets = strikeForceTemplatesForSubfaction(subfaction, true, false);
	const StrikeForceTemplateSpec *picked = nullptr;
	for (const StrikeForceTemplateSpec &pt : presets)
		if (pt.computeWeightClass() == sf.weightClass) { picked = &pt; break; }
	if (!picked && !presets.empty())
		picked = &presets.front();
	if (picked)
	{
		sf.templateId = picked->id;
		for (const StrikeForceElementSpec &el : picked->elements)
		{
			std::string uName = el.objectName.empty() ? resolveWeakObjectName(el.objectHash) : el.objectName;
			if (uName.empty()) continue;
			int pop = 1;
			const int uCost = unitBuildCostFromTemplate(uName, subfaction, pop);
			for (int c = 0; c < el.count; ++c)
			{
				MetaStrikeForceUnitEntry ue;
				ue.objectName = uName;
				ue.healthFraction = 1.0f;
				ue.veterancy = 0;
				ue.maxCost = uCost;
				ue.popCount = pop;
				ue.isAircraft = isAircraftUnitName(uName, subfaction);
				ue.isBuilder = isBuilderUnitName(uName);
				sf.units.push_back(std::move(ue));
			}
		}
	}

	m_strikeForces.push_back(std::move(sf));
	return &m_strikeForces.back();
}

bool Logic::resupplyStrikeForce(ObjectID sfId, bool chargeCost)
{
	MetaStrikeForceState *sf = findStrikeForce(sfId);
	if (!sf)
		return false;
	const int missingValue = std::max(0, sf->maxTotalValue() - sf->currentTotalValue());
	const int cost = std::max(100, missingValue / 2);
	if (chargeCost)
	{
		MetaGamePlayerState *ps = player(sf->ownerSlot);
		if (!ps || ps->availableTiberium() < cost)
			return false;
		ps->tiberium -= cost;
	}
	for (MetaStrikeForceUnitEntry &u : sf->units)
		u.healthFraction = 1.0f;
	sf->plagueTurns = 0;
	return true;
}

bool Logic::upgradeStrikeForceLoneWolf(ObjectID sfId, bool chargeCost)
{
	MetaStrikeForceState *sf = findStrikeForce(sfId);
	if (!sf || sf->loneWolfUpgrade)
		return false;
	const int cost = computeOperationCost(MGOP_UPGRADE_STRIKE_FORCE, sf->subfaction, sfId);
	if (chargeCost)
	{
		MetaGamePlayerState *ps = player(sf->ownerSlot);
		if (!ps || ps->availableTiberium() < cost)
			return false;
		ps->tiberium -= cost;
	}
	sf->loneWolfUpgrade = true;
	sf->damageBonusMult *= 1.15f;
	sf->armorBonusMult *= 1.15f;
	for (MetaStrikeForceUnitEntry &u : sf->units)
		if (u.healthFraction > 0.001f && u.veterancy < 1)
			u.veterancy = 1;
	return true;
}

bool Logic::decommissionStrikeForce(ObjectID sfId, bool grantRefund)
{
	MetaStrikeForceState *sf = findStrikeForce(sfId);
	if (!sf)
		return false;
	const int slot = sf->ownerSlot;
	const int curVal = sf->currentTotalValue();
	ObjectID oid = sf->objectID;
	m_strikeForces.erase(std::remove_if(m_strikeForces.begin(), m_strikeForces.end(), [&](const MetaStrikeForceState &x) { return x.objectID == sfId; }), m_strikeForces.end());
	destroyMapPawn(oid);

	// IDA 0x00514060 case 13: 1/4 value refund
	if (grantRefund && curVal > 0)
	{
		if (MetaGamePlayerState *ps = player(slot))
			ps->tiberium = std::min(ps->maxTiberium, ps->tiberium + curVal / 4);
	}
	return true;
}

// IDA 0x0050E53A: 10.0-unit path sampling for strategic StrikeForce movement & turn markers
void Logic::buildSampledMovePath(MetaStrikeForceState &sf, const Coord3D &dest)
{
	sf.sampledPath.clear();
	sf.sampledPathCursor = 0;
	Object *pawn = TheGameLogic ? TheGameLogic->findObjectByID(sf.objectID) : nullptr;
	const Coord3D start = pawn ? *pawn->getPosition() : sf.moveStartPos;
	sf.moveStartPos = start;
	sf.moveTargetPos = dest;

	const float totalDist = dist2DOp(start, dest);
	if (totalDist < 1.0f)
		return;
	const int steps = std::max(1, static_cast<int>(std::ceil(totalDist / 10.0f)));
	sf.sampledPath.reserve(static_cast<size_t>(steps));
	for (int i = 1; i <= steps; ++i)
	{
		const float t = static_cast<float>(i) / static_cast<float>(steps);
		Coord3D pt;
		pt.x = start.x + (dest.x - start.x) * t;
		pt.y = start.y + (dest.y - start.y) * t;
		pt.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(pt.x, pt.y) : 0.0f;
		sf.sampledPath.push_back(pt);
	}
}

void Logic::stepMovementPhase()
{
	if (!TheGameLogic)
	{
		advanceToPhase(MG_PHASE_BATTLE);
		return;
	}

	bool anyMoving = false;
	for (MetaStrikeForceState &sf : m_strikeForces)
	{
		if (sf.disabledTurns > 0 || sf.moveMode == SF_MOVE_NONE)
			continue;
		Object *pawn = TheGameLogic->findObjectByID(sf.objectID);
		if (!pawn || pawn->isEffectivelyDead())
			continue;

		// Update dynamic intercept target
		if (sf.moveMode == SF_MOVE_INTERCEPT && sf.interceptTargetID != INVALID_ID)
		{
			if (const Object *tgt = TheGameLogic->findObjectByID(sf.interceptTargetID))
				buildSampledMovePath(sf, *tgt->getPosition());
			else
				sf.moveMode = SF_MOVE_NONE;
		}

		// Instant teleport transports (Naval / Airlift / Wormhole) complete in a single jump
		if (sf.moveMode == SF_MOVE_NAVAL || sf.moveMode == SF_MOVE_AIRLIFT || sf.moveMode == SF_MOVE_WORMHOLE)
		{
			Coord3D dst = sf.moveTargetPos;
			dst.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(dst.x, dst.y) : dst.z;
			pawn->setPosition(&dst);
			sf.moveStartPos = dst;
			sf.sampledPath.clear();
			sf.sampledPathCursor = 0;
			sf.moveMode = SF_MOVE_NONE;
			continue;
		}

		if (sf.sampledPathCursor < sf.sampledPath.size())
		{
			// Advance up to 6 sampled steps (60 world units/frame) bounded by per-turn move range
			const size_t maxTurnSteps = static_cast<size_t>(std::max(10.0f, sf.moveRangePerTurn) / 10.0f);
			const size_t turnEnd = std::min(sf.sampledPath.size(), maxTurnSteps);
			if (sf.sampledPathCursor < turnEnd)
			{
				sf.sampledPathCursor = std::min(turnEnd, sf.sampledPathCursor + 6);
				Coord3D cur = sf.sampledPath[sf.sampledPathCursor - 1];
				const float dx = cur.x - pawn->getPosition()->x;
				const float dy = cur.y - pawn->getPosition()->y;
				if (std::fabs(dx) > 0.01f || std::fabs(dy) > 0.01f)
					pawn->setOrientation(std::atan2(dy, dx));
				pawn->setPosition(&cur);

				// Stop early on enemy engagement radius proximity unless cloaked by Phase Field
				if (sf.phaseFieldTurns <= 0)
				{
					const KWMetaGameAIUpdate *ai = KWMetaGameAIUpdate::of(pawn);
					const float engageRad = (ai && ai->getEngageRadius() > 0.0f) ? ai->getEngageRadius() : 55.0f;
					bool engaged = false;
					for (const MetaStrikeForceState &other : m_strikeForces)
					{
						if (other.ownerSlot == sf.ownerSlot) continue;
						if (const Object *oo = TheGameLogic->findObjectByID(other.objectID))
							if (dist2DOp(cur, *oo->getPosition()) <= engageRad) { engaged = true; break; }
					}
					for (const MetaBaseState &b : m_bases)
					{
						if (b.ownerSlot == sf.ownerSlot) continue;
						if (const Object *bo = TheGameLogic->findObjectByID(b.objectID))
							if (dist2DOp(cur, *bo->getPosition()) <= engageRad + 20.0f) { engaged = true; break; }
					}
					if (engaged)
					{
						sf.sampledPath.clear();
						sf.sampledPathCursor = 0;
						sf.moveMode = SF_MOVE_NONE;
						continue;
					}
				}
				if (sf.sampledPathCursor < turnEnd)
					anyMoving = true;
			}

			// Reached end of this turn's move allowance
			if (sf.sampledPathCursor >= turnEnd)
			{
				if (sf.sampledPathCursor >= sf.sampledPath.size())
				{
					if (sf.moveMode == SF_MOVE_PATROL_REPEATING || sf.moveMode == SF_MOVE_PATROL)
					{
						sf.patrolHeadingToB = !sf.patrolHeadingToB;
						const Coord3D nextGoal = sf.patrolHeadingToB ? sf.patrolPointB : sf.patrolPointA;
						if (sf.moveMode == SF_MOVE_PATROL && sf.patrolHeadingToB)
							sf.moveMode = SF_MOVE_NONE;
						else
							buildSampledMovePath(sf, nextGoal);
					}
					else
					{
						sf.sampledPath.clear();
						sf.sampledPathCursor = 0;
						sf.moveMode = SF_MOVE_NONE;
					}
				}
				else
				{
					// Carry remaining path into next turn
					sf.sampledPath.erase(sf.sampledPath.begin(), sf.sampledPath.begin() + sf.sampledPathCursor);
					sf.sampledPathCursor = 0;
					sf.moveStartPos = *pawn->getPosition();
				}
			}
		}
		else
		{
			sf.moveMode = SF_MOVE_NONE;
		}
	}

	if (!anyMoving)
		advanceToPhase(MG_PHASE_BATTLE);
}

// ---------------------------------------------------------------------------
// 93-Case MetaGameOperation Cost, Validation, Queue & Execution (0x00514060)
// ---------------------------------------------------------------------------
int Logic::computeOperationCost(int opId, int subfaction, ObjectID sourceID, const char *templateId, int stratSlot) const
{
	if (opId == MGOP_BUILD_STRIKEFORCE || (opId >= MGOP_CONSTRUCT_STRIKE_FORCE_UL && opId <= MGOP_CONSTRUCT_STRIKE_FORCE_UH))
	{
		if (templateId && *templateId)
		{
			if (const StrikeForceTemplateSpec *tmpl = findStrikeForceTemplate(subfaction, templateId))
				return tmpl->computeTotalCost();
			if (const StrikeForceTemplateSpec *tmplAny = findStrikeForceTemplateAnySubfaction(templateId))
				return tmplAny->computeTotalCost();
		}
		if (const StrikeForceBuildTemplateSpec *bt = buildTemplateForSubfaction(subfaction))
		{
			const int w = (opId >= MGOP_CONSTRUCT_STRIKE_FORCE_UL && opId <= MGOP_CONSTRUCT_STRIKE_FORCE_UH)
				? (opId - MGOP_CONSTRUCT_STRIKE_FORCE_UL) : 1;
			return bt->tierCost[std::max(0, std::min(4, w))];
		}
	}
	if (opId == MGOP_RESUPPLY_STRIKE_FORCE)
	{
		if (const MetaStrikeForceState *sf = findStrikeForce(sourceID))
			return std::max(100, (sf->maxTotalValue() - sf->currentTotalValue()) / 2);
	}
	if (opId == MGOP_CONSTRUCT_STRATEGIC_BUILDING && stratSlot >= 0 && stratSlot < 5)
	{
		if (const MetaBaseTemplateMeta *mb = metaBaseMetaForSubfaction(subfaction))
			if (const StratBuildingObjectMeta *sb = findStratBuildingMeta(mb->upgradeBaseStratObject[stratSlot].c_str()))
				if (sb->buildCost > 0)
					return sb->buildCost;
	}
	if (const OperationInfoSpec *info = operationInfo(opId))
	{
		if (subfaction >= 0 && subfaction < SUBFACTION_COUNT)
			return std::max(0, info->factionalCost[subfaction]);
	}
	return 0;
}

bool Logic::canEnqueueOperation(int ownerSlot, int opId, ObjectID sourceID, ObjectID targetID, const Coord3D &targetPos,
	const char *templateId, int stratSlot, std::string *outReason) const
{
	(void)targetID;
	(void)targetPos;
	const MetaGamePlayerState *ps = player(ownerSlot);
	if (!ps || ps->isEliminated || opId < 0 || opId >= MGOP_COUNT)
	{
		if (outReason) *outReason = "Invalid player or operation.";
		return false;
	}
	if (m_phase != MG_PHASE_OPERATIONS)
	{
		if (outReason) *outReason = "Operations can only be issued during the Operations phase.";
		return false;
	}
	const auto ov = ps->opAllowedOverride.find(opId);
	if (ov != ps->opAllowedOverride.end() && !ov->second)
	{
		if (outReason) *outReason = "Operation restricted by mission objectives.";
		return false;
	}
	if (opId == MGOP_CONSTRUCT_STRATEGIC_BUILDING && stratSlot >= 0 && stratSlot < 5
		&& (ps->disallowedStratBuildingMask & (1u << stratSlot)) != 0)
	{
		if (outReason) *outReason = "Strategic building restricted by mission objectives.";
		return false;
	}
	if (opId == MGOP_BUILD_STRIKEFORCE && templateId && *templateId && !isStrikeForceTemplateAllowedByScript(templateId))
	{
		if (outReason) *outReason = "Strike Force restricted by mission objectives.";
		return false;
	}
	if (ps->opCooldowns.count(opId) != 0)
	{
		if (outReason) *outReason = "Operation is cooling down.";
		return false;
	}
	const MetaBaseState *srcBase = findBase(sourceID);
	if (const OperationInfoSpec *info = operationInfo(opId))
	{
		if (info->powerPrereqs != 0)
		{
			const uint32_t mask = computePlayerPowerPrereqMask(ownerSlot, srcBase);
			if ((mask & info->powerPrereqs) != info->powerPrereqs)
			{
				if (outReason) *outReason = "Missing prerequisite base tier or strategic building.";
				return false;
			}
		}
	}
	const int cost = computeOperationCost(opId, ps->subfaction, sourceID, templateId, stratSlot);
	if (cost > 2000000000 || ps->availableTiberium() < cost)
	{
		if (outReason) *outReason = "Insufficient Tiberium.";
		return false;
	}
	return true;
}

int Logic::enqueueOperation(int ownerSlot, int opId, ObjectID sourceID, ObjectID targetID, const Coord3D &targetPos,
	const Coord3D *secondaryPos, const char *templateId, int stratSlot, const char *customName)
{
	if (!Sage::kwMetaGameOpsOn())
		return 0;
	if (opId == MGOP_CANCEL_PENDING_OPERATION)
	{
		for (int i = static_cast<int>(m_pendingOps.size()) - 1; i >= 0; --i)
		{
			if (m_pendingOps[i].ownerSlot == ownerSlot && !m_pendingOps[i].cancelled && !m_pendingOps[i].executed
				&& (sourceID == INVALID_ID || m_pendingOps[i].sourceObjectID == sourceID))
			{
				cancelPendingOperation(m_pendingOps[i].uid, ownerSlot);
				return m_nextOpUid++;
			}
		}
		return 0;
	}

	if (!canEnqueueOperation(ownerSlot, opId, sourceID, targetID, targetPos, templateId, stratSlot))
		return 0;

	MetaGamePlayerState *ps = player(ownerSlot);
	const OperationInfoSpec *info = operationInfo(opId);
	const int cost = computeOperationCost(ownerSlot >= 0 ? opId : opId, ps->subfaction, sourceID, templateId, stratSlot);

	PendingOperation op;
	op.uid = m_nextOpUid++;
	op.opId = opId;
	op.ownerSlot = ownerSlot;
	op.subfaction = ps->subfaction;
	op.sourceObjectID = sourceID;
	op.targetObjectID = targetID;
	op.targetPos = targetPos;
	if (secondaryPos)
		op.secondaryPos = *secondaryPos;
	op.turnsToComplete = info ? static_cast<int>(info->turnsToComplete) : 0;
	op.activeEffectTurns = info && info->effectLength > 0.0f ? std::max(1, static_cast<int>(std::round(info->effectLength))) : 0;
	op.reservedCost = std::max(0, cost);
	op.stratSlot = stratSlot;
	if (templateId) op.templateId = templateId;
	if (customName) op.customName = customName;

	ps->reservedTiberium += op.reservedCost;
	if (info && info->turnsToCoolDown > 0)
		ps->opCooldowns[opId] = static_cast<int>(info->turnsToCoolDown);
	recordTriggeredOperation(ownerSlot, opId, sourceID, targetID, targetPos);

	// Instant-cast operations or immediate movement / decommission / resupply execute or bind right away
	if ((info && info->isInstantCast)
		|| opId == MGOP_DECOMMISSION_BASE
		|| opId == MGOP_DECOMMISSION_STRIKE_FORCE
		|| opId == MGOP_REQUEST_TO_SELL
		|| opId == MGOP_DETAILS_BASE
		|| opId == MGOP_DETAILS_STRIKE_FORCE
		|| opId == MGOP_MOVE_STRIKE_FORCE
		|| opId == MGOP_PATROL_STRIKE_FORCE
		|| opId == MGOP_PATROL_STRIKE_FORCE_REPEATING
		|| opId == MGOP_INTERCEPT_STRIKE_FORCE
		|| opId == MGOP_NAVAL_MOVE
		|| opId == MGOP_AIRLIFT
		|| opId == MGOP_WORMHOLE_MOVE
		|| opId == MGOP_CONSTRUCT_NEW_TIER_1_BASE)
	{
		ps->reservedTiberium -= op.reservedCost;
		ps->tiberium = std::max(0, ps->tiberium - op.reservedCost);
		op.reservedCost = 0;
		executeOperationNow(op);
		op.executed = true;
		return op.uid;
	}

	// Mark base queued state & spawn map marker pawn if specified
	if (MetaBaseState *b = findBase(sourceID))
	{
		if (opId == MGOP_UPGRADE_BASE_TIER_2) b->queuedTier = 2;
		else if (opId == MGOP_UPGRADE_BASE_TIER_3) b->queuedTier = 3;
		else if (opId == MGOP_UPGRADE_BASE_EXTRA_POWER) b->queuedPower = true;
		else if (opId == MGOP_UPGRADE_BASE_DEFENSES) b->queuedDefenses = true;
		else if (opId == MGOP_CONSTRUCT_STRATEGIC_BUILDING && stratSlot >= 0 && stratSlot < 5)
			b->queuedStratMask |= (1u << stratSlot);
	}
	if (info && !info->markerTemplateName.empty())
	{
		if (Object *marker = spawnMapPawn(info->markerTemplateName.c_str(), ownerSlot, targetPos, 0.0f))
			op.markerObjectID = marker->getID();
	}

	const int uid = op.uid;
	m_pendingOps.push_back(std::move(op));
	return uid;
}

// IDA 0x0050857C -> 0x0050E9CB: cancel pending operation & release reserved Tiberium + cooldown
bool Logic::cancelPendingOperation(int opUid, int requestingSlot)
{
	for (auto it = m_pendingOps.begin(); it != m_pendingOps.end(); ++it)
	{
		if (it->uid != opUid || it->executed || it->cancelled)
			continue;
		if (requestingSlot >= 0 && it->ownerSlot != requestingSlot)
			return false;
		if (MetaGamePlayerState *ps = player(it->ownerSlot))
		{
			ps->reservedTiberium = std::max(0, ps->reservedTiberium - it->reservedCost);
			ps->opCooldowns.erase(it->opId);
		}
		if (MetaBaseState *b = findBase(it->sourceObjectID))
		{
			if (it->opId == MGOP_UPGRADE_BASE_TIER_2 || it->opId == MGOP_UPGRADE_BASE_TIER_3) b->queuedTier = 0;
			if (it->opId == MGOP_UPGRADE_BASE_EXTRA_POWER) b->queuedPower = false;
			if (it->opId == MGOP_UPGRADE_BASE_DEFENSES) b->queuedDefenses = false;
			if (it->opId == MGOP_CONSTRUCT_STRATEGIC_BUILDING && it->stratSlot >= 0 && it->stratSlot < 5)
				b->queuedStratMask &= ~(1u << it->stratSlot);
		}
		destroyMapPawn(it->markerObjectID);
		m_pendingOps.erase(it);
		return true;
	}
	return false;
}

void Logic::processPhaseOperations(MetaGamePhase phase)
{
	for (auto it = m_pendingOps.begin(); it != m_pendingOps.end();)
	{
		if (it->cancelled || it->executed)
		{
			destroyMapPawn(it->markerObjectID);
			it = m_pendingOps.erase(it);
			continue;
		}

		const bool isPowerOp = (it->opId >= MGOP_GDI_POWER_ION_BLAST && it->opId <= MGOP_RANDOM_POWER_TIBERIUM_EXPOSURE)
			|| it->opId == MGOP_NOD_POWER_NUCLEAR_MISSILE_WARHEAD
			|| it->opId == MGOP_NOD_POWER_TIBERIUM_PRODUCTION_SURGE
			|| it->opId == MGOP_NOD_POWER_DEACTIVATE_STEALTH_FIELD
			|| it->opId == MGOP_GDI_POWER_ION_BLAST_WARHEAD
			|| it->opId == MGOP_SCRIN_POWER_PLANETARY_BOMBARDMENT_WARHEAD
			|| it->opId == MGOP_SCRIN_POWER_RIFT_GENERATOR
			|| it->opId == MGOP_SCRIN_POWER_RIFT_GENERATOR_WARHEAD
			|| it->opId == MGOP_SCRIN_POWER_BUILD_TOWER;

		const bool runsInThisPhase = (phase == MG_PHASE_RESOLVE_POWERS && isPowerOp)
			|| (phase == MG_PHASE_UPKEEP && !isPowerOp);

		if (!runsInThisPhase)
		{
			++it;
			continue;
		}

		if (it->turnsToComplete > 0)
		{
			--it->turnsToComplete;
			++it;
			continue;
		}

		// Deduct reserved cost upon completion
		if (MetaGamePlayerState *ps = player(it->ownerSlot))
		{
			ps->reservedTiberium = std::max(0, ps->reservedTiberium - it->reservedCost);
			ps->tiberium = std::max(0, ps->tiberium - it->reservedCost);
			it->reservedCost = 0;
		}
		executeOperationNow(*it);
		destroyMapPawn(it->markerObjectID);
		it = m_pendingOps.erase(it);
	}
}

// IDA 0x00514060: Full 93-case strategic operation dispatcher
bool Logic::executeOperationNow(PendingOperation &op)
{
	if (!TheGameLogic)
		return false;
	const StaticDataSpec &sd = staticData();
	MetaGamePlayerState *ps = player(op.ownerSlot);
	if (!ps)
		return false;

	auto damageSFsAndBasesInRadius = [&](const Coord3D &center, float radius, float basePctT2, float basePctT3,
		float sfLightPct, float sfMedPct, float sfHeavyPct, float sfMetaPct, int buildingsToDestroy)
	{
		const float rSq = radius * radius;
		std::vector<ObjectID> deadBases;
		std::vector<ObjectID> deadSFs;
		for (MetaBaseState &b : m_bases)
		{
			if (b.ownerSlot == op.ownerSlot) continue;
			Object *bo = TheGameLogic->findObjectByID(b.objectID);
			if (!bo) continue;
			const float dx = bo->getPosition()->x - center.x, dy = bo->getPosition()->y - center.y;
			if (dx * dx + dy * dy > rSq) continue;
			if (b.boobyTrapped) b.boobyTrapped = false;
			if (buildingsToDestroy > 0)
			{
				for (int k = 0; k < buildingsToDestroy && !b.tacticalStructures.empty(); ++k)
					b.tacticalStructures.pop_back();
			}
			const float pct = b.tier >= 3 ? basePctT3 : basePctT2;
			if (pct >= 0.99f && b.tier <= 1)
				deadBases.push_back(b.objectID);
			else if (pct >= 0.50f && b.tier > 1)
			{
				--b.tier;
				syncBaseVisualConditions(b);
			}
			else if (pct > 0.0f)
			{
				b.hasDefenses = false;
				syncBaseVisualConditions(b);
			}
		}
		for (ObjectID bid : deadBases)
			decommissionBase(bid, false);

		for (MetaStrikeForceState &sf : m_strikeForces)
		{
			if (sf.ownerSlot == op.ownerSlot || sf.phaseFieldTurns > 0) continue;
			Object *so = TheGameLogic->findObjectByID(sf.objectID);
			if (!so) continue;
			const float dx = so->getPosition()->x - center.x, dy = so->getPosition()->y - center.y;
			if (dx * dx + dy * dy > rSq) continue;
			const float dmg = sf.weightClass >= 4 ? sfMetaPct
				: (sf.weightClass == 3 ? sfHeavyPct : (sf.weightClass == 2 ? sfMedPct : sfLightPct));
			for (MetaStrikeForceUnitEntry &u : sf.units)
				if (u.healthFraction > 0.0f)
					u.healthFraction = std::max(0.0f, u.healthFraction - dmg);
			if (sf.aliveUnitCount() == 0)
				deadSFs.push_back(sf.objectID);
		}
		for (ObjectID sid : deadSFs)
			decommissionStrikeForce(sid, false);
	};

	auto modifyCitiesInRadius = [&](const Coord3D &center, float radius, float popDelta, float popReducePct, float unrestDelta)
	{
		const float rSq = radius * radius;
		for (ObjectID cid : m_cities)
		{
			Object *co = TheGameLogic->findObjectByID(cid);
			KWMetaCityBody *cb = KWMetaCityBody::of(co);
			if (!co || !cb) continue;
			const float dx = co->getPosition()->x - center.x, dy = co->getPosition()->y - center.y;
			if (dx * dx + dy * dy > rSq) continue;
			if (std::fabs(popDelta) > 1e-4f)
				cb->modifyPopulation(popDelta);
			if (popReducePct > 0.0f)
				cb->setPopulation(cb->getPopulation() * (1.0f - popReducePct));
			if (std::fabs(unrestDelta) > 1e-4f)
				cb->modifyUnrest(unrestDelta);
		}
	};

	auto modifyTiberiumInRadius = [&](const Coord3D &center, float radius, float tibDelta)
	{
		const float rSq = radius * radius;
		for (ObjectID tid : m_tiberiumNodes)
		{
			Object *to = TheGameLogic->findObjectByID(tid);
			KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(to);
			if (!to || !tb) continue;
			const float dx = to->getPosition()->x - center.x, dy = to->getPosition()->y - center.y;
			if (dx * dx + dy * dy <= rSq)
				tb->modifyTiberiumAmount(tibDelta);
		}
	};

	auto summonStrikeForceByName = [&](const std::string &tmplName, const Coord3D &atPos)
	{
		const StrikeForceTemplateSpec *t = findStrikeForceTemplate(op.subfaction, tmplName.c_str());
		if (!t) t = findStrikeForceTemplateAnySubfaction(tmplName.c_str());
		if (!t)
		{
			const auto presets = strikeForceTemplatesForSubfaction(op.subfaction, true, false);
			if (!presets.empty())
			{
				spawnStrikeForceFromTemplate(op.ownerSlot, op.subfaction, presets.front(), atPos);
				return;
			}
		}
		if (t)
			spawnStrikeForceFromTemplate(op.ownerSlot, op.subfaction, *t, atPos);
	};

	switch (op.opId)
	{
		case MGOP_CONSTRUCT_NEW_TIER_1_BASE:
		{
			Coord3D buildPos = op.targetPos;
			if (MetaStrikeForceState *sf = findStrikeForce(op.sourceObjectID))
			{
				if (Object *pawn = TheGameLogic->findObjectByID(sf->objectID))
					if (buildPos.x == 0.0f && buildPos.y == 0.0f)
						buildPos = *pawn->getPosition();
				// Consume 1 alive builder unit from the StrikeForce; destroy pawn if that was its only unit
				for (MetaStrikeForceUnitEntry &u : sf->units)
				{
					if (u.healthFraction > 0.001f && u.isBuilder)
					{
						u.healthFraction = 0.0f;
						break;
					}
				}
				if (sf->aliveUnitCount() == 0)
					decommissionStrikeForce(sf->objectID, false);
			}
			createStrategicBaseAt(op.ownerSlot, op.subfaction, buildPos, 1, op.customName.empty() ? nullptr : op.customName.c_str());
			addEventNote(op.ownerSlot, "New Tier 1 Base established.", &buildPos);
			return true;
		}
		case MGOP_UPGRADE_BASE_TIER_2:
		case MGOP_UPGRADE_BASE_TIER_3:
		{
			MetaBaseState *b = findBase(op.sourceObjectID);
			if (!b) return false;
			b->tier = (op.opId == MGOP_UPGRADE_BASE_TIER_3) ? 3 : std::max(b->tier, 2);
			b->queuedTier = 0;
			if (const MetaBaseTemplateMeta *meta = metaBaseMetaForSubfaction(b->subfaction))
			{
				b->tacticalStructures = meta->tierBaseObjects[b->tier - 1];
				if (b->hasPower)
					b->tacticalStructures.insert(b->tacticalStructures.end(), meta->upgradeBasePowerObjects.begin(), meta->upgradeBasePowerObjects.end());
				if (b->hasDefenses)
					b->tacticalStructures.insert(b->tacticalStructures.end(), meta->tierBaseDefenseObjects[b->tier - 1].begin(), meta->tierBaseDefenseObjects[b->tier - 1].end());
			}
			syncBaseVisualConditions(*b);
			recalculateAOIAndAuras();
			updateAlienTowerControl();
			return true;
		}
		case MGOP_UPGRADE_BASE_DEFENSES:
		{
			MetaBaseState *b = findBase(op.sourceObjectID);
			if (!b) return false;
			b->hasDefenses = true;
			b->queuedDefenses = false;
			if (const MetaBaseTemplateMeta *meta = metaBaseMetaForSubfaction(b->subfaction))
				b->tacticalStructures.insert(b->tacticalStructures.end(), meta->tierBaseDefenseObjects[b->tier - 1].begin(), meta->tierBaseDefenseObjects[b->tier - 1].end());
			syncBaseVisualConditions(*b);
			return true;
		}
		case MGOP_UPGRADE_BASE_EXTRA_POWER:
		{
			MetaBaseState *b = findBase(op.sourceObjectID);
			if (!b) return false;
			b->hasPower = true;
			b->queuedPower = false;
			if (const MetaBaseTemplateMeta *meta = metaBaseMetaForSubfaction(b->subfaction))
				b->tacticalStructures.insert(b->tacticalStructures.end(), meta->upgradeBasePowerObjects.begin(), meta->upgradeBasePowerObjects.end());
			syncBaseVisualConditions(*b);
			return true;
		}
		case MGOP_REPAIR_BASE:
		{
			MetaBaseState *b = findBase(op.sourceObjectID);
			if (!b) return false;
			b->disabledTurns = 0;
			b->plagueTurns = 0;
			if (const MetaBaseTemplateMeta *meta = metaBaseMetaForSubfaction(b->subfaction))
				b->tacticalStructures = meta->tierBaseObjects[b->tier - 1];
			if (Object *bo = TheGameLogic->findObjectByID(b->objectID))
				if (BodyModuleInterface *bm = bo->getBodyModule())
					bm->internalChangeHealth(bm->getMaxHealth());
			return true;
		}
		case MGOP_DECOMMISSION_BASE:
		case MGOP_REQUEST_TO_SELL:
		{
			if (findBase(op.sourceObjectID))
				return decommissionBase(op.sourceObjectID, true);
			if (findStrikeForce(op.sourceObjectID))
				return decommissionStrikeForce(op.sourceObjectID, true);
			return false;
		}
		case MGOP_CONSTRUCT_STRIKE_FORCE_UL:
		case MGOP_CONSTRUCT_STRIKE_FORCE_L:
		case MGOP_CONSTRUCT_STRIKE_FORCE_M:
		case MGOP_CONSTRUCT_STRIKE_FORCE_H:
		case MGOP_CONSTRUCT_STRIKE_FORCE_UH:
		case MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_UL:
		case MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_L:
		case MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_M:
		case MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_H:
		case MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_UH:
		case MGOP_BUILD_STRIKEFORCE:
		{
			Coord3D spawnPos = op.targetPos;
			if (const MetaBaseState *b = findBase(op.sourceObjectID))
			{
				if (const Object *bo = TheGameLogic->findObjectByID(b->objectID))
				{
					if (spawnPos.x == 0.0f && spawnPos.y == 0.0f)
					{
						spawnPos = *bo->getPosition();
						spawnPos.x += 40.0f;
						spawnPos.y += 20.0f;
					}
				}
			}
			const StrikeForceTemplateSpec *tmpl = !op.templateId.empty() ? findStrikeForceTemplate(op.subfaction, op.templateId.c_str()) : nullptr;
			if (!tmpl && !op.templateId.empty())
				tmpl = findStrikeForceTemplateAnySubfaction(op.templateId.c_str());
			if (!tmpl)
			{
				const auto presets = strikeForceTemplatesForSubfaction(op.subfaction, true, false);
				if (!presets.empty())
					return spawnStrikeForceFromTemplate(op.ownerSlot, op.subfaction, presets.front(), spawnPos, op.customName.c_str()) != nullptr;
				return false;
			}
			return spawnStrikeForceFromTemplate(op.ownerSlot, tmpl->subfaction, *tmpl, spawnPos, op.customName.c_str()) != nullptr;
		}
		case MGOP_DECOMMISSION_STRIKE_FORCE:
			return decommissionStrikeForce(op.sourceObjectID, true);
		case MGOP_RESUPPLY_STRIKE_FORCE:
			return resupplyStrikeForce(op.sourceObjectID, false);
		case MGOP_UPGRADE_STRIKE_FORCE:
			return upgradeStrikeForceLoneWolf(op.sourceObjectID, false);
		case MGOP_MOVE_STRIKE_FORCE:
		{
			MetaStrikeForceState *sf = findStrikeForce(op.sourceObjectID);
			if (!sf) return false;
			sf->moveMode = SF_MOVE_STANDARD;
			buildSampledMovePath(*sf, op.targetPos);
			return true;
		}
		case MGOP_PATROL_STRIKE_FORCE:
		case MGOP_PATROL_STRIKE_FORCE_REPEATING:
		{
			MetaStrikeForceState *sf = findStrikeForce(op.sourceObjectID);
			if (!sf) return false;
			const Object *pawn = TheGameLogic->findObjectByID(sf->objectID);
			sf->patrolPointA = pawn ? *pawn->getPosition() : sf->moveStartPos;
			sf->patrolPointB = op.targetPos;
			sf->patrolHeadingToB = true;
			sf->moveMode = (op.opId == MGOP_PATROL_STRIKE_FORCE_REPEATING) ? SF_MOVE_PATROL_REPEATING : SF_MOVE_PATROL;
			buildSampledMovePath(*sf, op.targetPos);
			return true;
		}
		case MGOP_INTERCEPT_STRIKE_FORCE:
		{
			MetaStrikeForceState *sf = findStrikeForce(op.sourceObjectID);
			if (!sf) return false;
			sf->moveMode = SF_MOVE_INTERCEPT;
			sf->interceptTargetID = op.targetObjectID;
			Coord3D goal = op.targetPos;
			if (const Object *tgt = TheGameLogic->findObjectByID(op.targetObjectID))
				goal = *tgt->getPosition();
			buildSampledMovePath(*sf, goal);
			return true;
		}
		case MGOP_CONSTRUCT_STRATEGIC_BUILDING:
		case MGOP_CONSTRUCT_QUEUED_STRATEGIC_BUILDING:
		{
			MetaBaseState *b = findBase(op.sourceObjectID);
			if (!b) return false;
			int slotIdx = op.stratSlot;
			if (slotIdx < 0 || slotIdx >= 5)
			{
				for (int k = 0; k < 5; ++k)
					if ((b->stratBuildingMask & (1u << k)) == 0) { slotIdx = k; break; }
			}
			if (slotIdx >= 0 && slotIdx < 5)
			{
				b->stratBuildingMask |= (1u << slotIdx);
				b->queuedStratMask &= ~(1u << slotIdx);
				if (ps->parentFaction == PARENT_FACTION_NOD && slotIdx == 4)
					b->stealthFieldTurns = -1; // Nod Stealth Tower permanent cloak
				syncBaseVisualConditions(*b);
			}
			return true;
		}
		case MGOP_NAVAL_MOVE:
		case MGOP_AIRLIFT:
		case MGOP_WORMHOLE_MOVE:
		case MGOP_SCRIN_POWER_ORBITAL_TRANSPORT:
		case MGOP_SPECIAL_TRAVEL_POWERS:
		{
			MetaStrikeForceState *sf = findStrikeForce(op.sourceObjectID != INVALID_ID ? op.sourceObjectID : op.targetObjectID);
			if (!sf) return false;
			sf->moveTargetPos = op.targetPos;
			sf->moveMode = (op.opId == MGOP_NAVAL_MOVE) ? SF_MOVE_NAVAL
				: (op.opId == MGOP_WORMHOLE_MOVE ? SF_MOVE_WORMHOLE : SF_MOVE_AIRLIFT);
			return true;
		}

		// --- GDI Strategic Powers (24..34, 84) ---
		case MGOP_GDI_POWER_ION_BLAST:
		case MGOP_GDI_POWER_ION_BLAST_WARHEAD:
			damageSFsAndBasesInRadius(op.targetPos, 110.0f,
				sd.gdiIonBlastTier2BaseDestruction, sd.gdiIonBlastTier3BaseDestruction,
				1.0f, sd.gdiIonBlastMediumSFDestruction, sd.gdiIonBlastHeavySFDestruction, sd.gdiIonBlastMetaUnitSFDestruction, 4);
			addEventNote(op.ownerSlot, "GDI Ion Cannon strike!", &op.targetPos);
			return true;
		case MGOP_GDI_POWER_REFUGEE_AID:
			modifyCitiesInRadius(op.targetPos, 160.0f, 15.0f, 0.0f, sd.gdiRefugeeAidUnrestMod);
			return true;
		case MGOP_GDI_POWER_SKY_SENTRY:
			if (Object *sentry = spawnMapPawn("MG_GDI_SkySentry", op.ownerSlot, op.targetPos))
				(void)sentry;
			return true;
		case MGOP_GDI_POWER_FIREHAWK_RAID:
			damageSFsAndBasesInRadius(op.targetPos, 95.0f, 0.25f, 0.20f,
				sd.gdiOrcaStrikeLightSFDestruction, sd.gdiOrcaStrikeMediumSFDestruction,
				sd.gdiOrcaStrikeHeavySFDestruction, sd.gdiOrcaStrikeMetaUnitSFDestruction, sd.gdiOrcaStrikeBuildingsToDestroy);
			return true;
		case MGOP_GDI_POWER_MEDIA_BLITZ:
			ps->mediaBlitzTurns = std::max(ps->mediaBlitzTurns, 2);
			return true;
		case MGOP_GDI_POWER_FIRESTORM_GENERATOR:
			if (MetaBaseState *b = findBase(op.targetObjectID != INVALID_ID ? op.targetObjectID : op.sourceObjectID))
				b->hasDefenses = true;
			return true;
		case MGOP_GDI_POWER_COMMANDO_STRIKE:
			if (MetaBaseState *b = findBase(op.targetObjectID))
			{
				b->disabledTurns = std::max(b->disabledTurns, 1);
				b->stratBuildingMask = 0;
				syncBaseVisualConditions(*b);
			}
			return true;
		case MGOP_GDI_POWER_STATE_OF_EMERGENCY:
			ps->stateOfEmergencyTurns = std::max(ps->stateOfEmergencyTurns, 2);
			modifyCitiesInRadius(op.targetPos, 240.0f, 0.0f, 0.0f, -20.0f);
			return true;
		case MGOP_GDI_POWER_SPECIAL_FORCES:
			summonStrikeForceByName(sd.summonSFSpecialForces, op.targetPos);
			return true;
		case MGOP_GDI_POWER_SONIC_AGITATION:
			modifyTiberiumInRadius(op.targetPos, 150.0f, -sd.gdiEmergencyCleanupTibDamage);
			return true;
		case MGOP_GDI_POWER_ZOCOM_INFILTRATION:
			modifyTiberiumInRadius(op.targetPos, 140.0f, -sd.gdiZocomInfiltrationTibDamage);
			damageSFsAndBasesInRadius(op.targetPos, 120.0f,
				sd.gdiZocomInfiltrationBaseDamagePct, sd.gdiZocomInfiltrationBaseDamagePct,
				sd.gdiZocomInfiltrationSFDamagePct, sd.gdiZocomInfiltrationSFDamagePct,
				sd.gdiZocomInfiltrationSFDamagePct, sd.gdiZocomInfiltrationSFDamagePct, 1);
			return true;

		// --- Nod Strategic Powers (35..50, 79..81) ---
		case MGOP_NOD_POWER_VERTIGO_STRIKE:
			damageSFsAndBasesInRadius(op.targetPos, 95.0f, 0.25f, 0.20f,
				sd.nodVertigoStrikeLightSFDestruction, sd.nodVertigoStrikeMediumSFDestruction,
				sd.nodVertigoStrikeHeavySFDestruction, sd.nodVertigoStrikeMetaUnitSFDestruction, sd.nodVertigoStrikeBuildingsToDestroy);
			return true;
		case MGOP_NOD_POWER_DOGS_OF_WAR:
			summonStrikeForceByName(sd.summonSFBlackHandT1, op.targetPos);
			return true;
		case MGOP_NOD_POWER_THE_FURY_OF_NOD:
			modifyCitiesInRadius(op.targetPos, 220.0f, 0.0f, 0.0f, sd.nodFuryOfNodUnrestMod);
			damageSFsAndBasesInRadius(op.targetPos, 160.0f, 0.0f, 0.0f,
				sd.nodFuryOfNodTroopDamagePct, sd.nodFuryOfNodTroopDamagePct,
				sd.nodFuryOfNodTroopDamagePct, sd.nodFuryOfNodTroopDamagePct, 0);
			return true;
		case MGOP_NOD_POWER_STEALTH_FIELD:
			if (MetaStrikeForceState *sf = findStrikeForce(op.targetObjectID != INVALID_ID ? op.targetObjectID : op.sourceObjectID))
				sf->stealthTurns = std::max(sf->stealthTurns, 3);
			else if (MetaBaseState *b = findBase(op.targetObjectID != INVALID_ID ? op.targetObjectID : op.sourceObjectID))
				b->stealthFieldTurns = std::max(b->stealthFieldTurns, 3);
			return true;
		case MGOP_NOD_POWER_DEACTIVATE_STEALTH_FIELD:
			if (MetaStrikeForceState *sf = findStrikeForce(op.sourceObjectID)) sf->stealthTurns = 0;
			if (MetaBaseState *b = findBase(op.sourceObjectID)) b->stealthFieldTurns = 0;
			return true;
		case MGOP_NOD_POWER_BLACK_HAND:
			summonStrikeForceByName(sd.summonSFBlackHandT2.empty() ? sd.summonSFBlackHandT1 : sd.summonSFBlackHandT2, op.targetPos);
			return true;
		case MGOP_NOD_POWER_MARKED_OF_KANE:
			summonStrikeForceByName(sd.summonSFMarkedOfKane, op.targetPos);
			return true;
		case MGOP_NOD_POWER_KANE_LIVES:
			summonStrikeForceByName(sd.summonSFKaneLives, op.targetPos);
			return true;
		case MGOP_NOD_POWER_FRIENDS_OF_NOD:
			ps->friendsOfNodTurns = std::max(ps->friendsOfNodTurns, 2);
			return true;
		case MGOP_NOD_POWER_NUCLEAR_MISSILE:
		case MGOP_NOD_POWER_NUCLEAR_MISSILE_WARHEAD:
			damageSFsAndBasesInRadius(op.targetPos, 130.0f,
				sd.nodNuclearMissileTier2BaseDestruction, sd.nodNuclearMissileTier3BaseDestruction,
				1.0f, sd.nodNuclearMissileMediumSFDestruction, sd.nodNuclearMissileHeavySFDestruction,
				sd.nodNuclearMissileMetaUnitSFDestruction, 5);
			modifyCitiesInRadius(op.targetPos, 130.0f, 0.0f, 0.45f, 35.0f);
			addEventNote(op.ownerSlot, "Nod Nuclear Missile detonated!", &op.targetPos);
			return true;
		case MGOP_NOD_POWER_BOOBY_TRAPS:
			if (MetaBaseState *b = findBase(op.targetObjectID != INVALID_ID ? op.targetObjectID : op.sourceObjectID))
				b->boobyTrapped = true;
			return true;
		case MGOP_NOD_POWER_FORCEABLE_EVOLUTION:
			modifyTiberiumInRadius(op.targetPos, 160.0f, 35.0f);
			modifyCitiesInRadius(op.targetPos, 160.0f, -20.0f, 0.0f, 25.0f);
			return true;
		case MGOP_NOD_POWER_RAISE_INSURRECTION:
			modifyCitiesInRadius(op.targetPos, 180.0f, 0.0f, 0.0f, sd.nodRaiseInsurrectionUnrestMod);
			return true;
		case MGOP_NOD_POWER_SABOTAGE:
			if (GameLogicRandomValueReal(0.0f, 1.0f) <= sd.nodSabotageChanceOfSuccess)
			{
				if (MetaBaseState *b = findBase(op.targetObjectID))
				{
					b->disabledTurns = std::max(b->disabledTurns, 2);
					if (MetaGamePlayerState *enemyPs = player(b->ownerSlot))
					{
						const int stolen = std::min(1500, enemyPs->tiberium);
						enemyPs->tiberium -= stolen;
						ps->tiberium = std::min(ps->maxTiberium, ps->tiberium + stolen);
					}
				}
			}
			return true;
		case MGOP_NOD_POWER_TRAITOR:
			if (MetaStrikeForceState *sf = findStrikeForce(op.targetObjectID))
			{
				if (sf->ownerSlot != op.ownerSlot && sf->weightClass <= 2)
				{
					sf->ownerSlot = op.ownerSlot;
					if (Object *pawn = TheGameLogic->findObjectByID(sf->objectID))
						if (Player *engP = enginePlayerForSlot(op.ownerSlot))
							if (Team *tm = engP->getDefaultTeam())
								pawn->setTeam(tm);
				}
			}
			return true;
		case MGOP_NOD_POWER_DECOY_BASE:
			if (Object *decoyObj = createStrategicBaseAt(op.ownerSlot, op.subfaction, op.targetPos, 1, "Decoy Base"))
			{
				if (MetaBaseState *db = findBase(decoyObj->getID()))
				{
					db->isDecoy = true;
					db->decoyTurns = 3;
				}
			}
			return true;
		case MGOP_NOD_POWER_GUERRILLA_WARFARE:
			if (MetaStrikeForceState *sf = findStrikeForce(op.targetObjectID != INVALID_ID ? op.targetObjectID : op.sourceObjectID))
			{
				sf->stealthTurns = std::max(sf->stealthTurns, 2);
				sf->damageBonusMult *= 1.20f;
			}
			return true;
		case MGOP_NOD_POWER_TIBERIUM_PRODUCTION_SURGE:
			ps->tiberiumSurgeTurns = std::max(ps->tiberiumSurgeTurns, 3);
			return true;

		// --- Scrin Strategic Powers (51..61, 86, 90..92) ---
		case MGOP_SCRIN_POWER_WORMHOLE:
			spawnMapPawn("MG_Alien_Wormhole", op.ownerSlot, op.targetPos);
			if (op.secondaryPos.x != 0.0f || op.secondaryPos.y != 0.0f)
				spawnMapPawn("MG_Alien_Wormhole", op.ownerSlot, op.secondaryPos);
			return true;
		case MGOP_SCRIN_POWER_ION_SUPERSTORM:
			spawnMapPawn("MG_Alien_IonSuperstorm", op.ownerSlot, op.targetPos);
			damageSFsAndBasesInRadius(op.targetPos, 140.0f,
				sd.scrinIonSuperStormBaseDestruction, sd.scrinIonSuperStormBaseDestruction,
				sd.scrinIonSuperStormSFDestruction, sd.scrinIonSuperStormSFDestruction,
				sd.scrinIonSuperStormSFDestruction, sd.scrinIonSuperStormSFDestruction, 2);
			return true;
		case MGOP_SCRIN_POWER_PHASE_FIELD:
			if (MetaStrikeForceState *sf = findStrikeForce(op.targetObjectID != INVALID_ID ? op.targetObjectID : op.sourceObjectID))
				sf->phaseFieldTurns = std::max(sf->phaseFieldTurns, 2);
			return true;
		case MGOP_SCRIN_POWER_DROPSHIP:
			summonStrikeForceByName(sd.summonSFAlienDropship, op.targetPos);
			return true;
		case MGOP_SCRIN_POWER_ERADICATE:
			modifyCitiesInRadius(op.targetPos, 160.0f, sd.scrinEradicatePopulationMod, 0.0f, 20.0f);
			return true;
		case MGOP_SCRIN_POWER_ASSIMILATE_TECHNOLOGY:
			if (const MetaBaseState *enemyBase = findBase(op.targetObjectID))
				ps->assimilatedPrereqMask |= computePlayerPowerPrereqMask(enemyBase->ownerSlot, enemyBase);
			return true;
		case MGOP_SCRIN_POWER_ICHOR_INJECTION:
			modifyTiberiumInRadius(op.targetPos, 160.0f, sd.scrinIchorInjectionTiberiumMod);
			return true;
		case MGOP_SCRIN_POWER_ALIEN_PLAGUE:
			for (MetaStrikeForceState &sf : m_strikeForces)
				if (sf.ownerSlot != op.ownerSlot)
					if (const Object *so = TheGameLogic->findObjectByID(sf.objectID))
						if (dist2DOp(*so->getPosition(), op.targetPos) <= 130.0f)
							sf.plagueTurns = std::max(sf.plagueTurns, 3);
			return true;
		case MGOP_SCRIN_POWER_INFESTATION:
			if (MetaBaseState *b = findBase(op.targetObjectID))
				b->plagueTurns = std::max(b->plagueTurns, 3);
			return true;
		case MGOP_SCRIN_POWER_PLANETARY_BOMBARDMENT:
		case MGOP_SCRIN_POWER_PLANETARY_BOMBARDMENT_WARHEAD:
			damageSFsAndBasesInRadius(op.targetPos, 150.0f,
				sd.scrinPlanetaryBombardmentBaseDestruction, sd.scrinPlanetaryBombardmentBaseDestruction,
				sd.scrinPlanetaryBombardmentSFDestruction, sd.scrinPlanetaryBombardmentSFDestruction,
				sd.scrinPlanetaryBombardmentSFDestruction, sd.scrinPlanetaryBombardmentSFDestruction, 3);
			modifyCitiesInRadius(op.targetPos, 150.0f, 0.0f, sd.scrinPlanetaryBombardmentPopReductionPct, 30.0f);
			return true;
		case MGOP_SCRIN_POWER_RIFT_GENERATOR:
		case MGOP_SCRIN_POWER_RIFT_GENERATOR_WARHEAD:
			damageSFsAndBasesInRadius(op.targetPos, 130.0f,
				sd.scrinRiftGeneratorTier2BaseDestruction, sd.scrinRiftGeneratorTier3BaseDestruction,
				1.0f, sd.scrinRiftGeneratorMediumSFDestruction, sd.scrinRiftGeneratorHeavySFDestruction,
				sd.scrinRiftGeneratorMetaUnitSFDestruction, 5);
			addEventNote(op.ownerSlot, "Scrin Rift Generator activated!", &op.targetPos);
			return true;
		case MGOP_SCRIN_POWER_BUILD_TOWER:
		{
			Object *tower = spawnMapPawn("MG_Alien_Tower", op.ownerSlot, op.targetPos);
			if (!tower)
				tower = spawnMapPawn("ALIENMetaTower", op.ownerSlot, op.targetPos);
			if (tower)
			{
				m_alienTowers.push_back(tower->getID());
				++ps->alienTowersCount;
				addEventNote(op.ownerSlot, "Scrin Threshold Tower constructed!", &op.targetPos);
				return true;
			}
			return false;
		}

		// --- Random Global Events (62..73) ---
		case MGOP_RANDOM_POWER_FAMINE:
			modifyCitiesInRadius(op.targetPos, 250.0f, -20.0f, 0.0f, 15.0f);
			return true;
		case MGOP_RANDOM_POWER_POPULATION_BOOM:
			modifyCitiesInRadius(op.targetPos, 250.0f, 25.0f, 0.0f, -10.0f);
			return true;
		case MGOP_RANDOM_POWER_LOGISTICS_SNAFU:
			ps->logisticsSnafuTurns = std::max(ps->logisticsSnafuTurns, 1);
			return true;
		case MGOP_RANDOM_POWER_CORRUPTION:
			ps->tiberium = std::max(0, ps->tiberium - 1000);
			return true;
		case MGOP_RANDOM_POWER_FIELD_REFIT:
			if (MetaStrikeForceState *sf = findStrikeForce(op.targetObjectID != INVALID_ID ? op.targetObjectID : op.sourceObjectID))
				resupplyStrikeForce(sf->objectID, false);
			return true;
		case MGOP_RANDOM_POWER_TIBERIUM_EXPOSURE:
			modifyTiberiumInRadius(op.targetPos, 220.0f, 25.0f);
			return true;
		default:
			return true;
	}
}

} // namespace KWMetaGame
