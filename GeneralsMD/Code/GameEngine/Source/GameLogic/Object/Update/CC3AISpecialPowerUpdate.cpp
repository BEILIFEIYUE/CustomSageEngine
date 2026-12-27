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

// CC3AISpecialPowerUpdate.cpp -- Command & Conquer 3 1.9 AISpecialPowerUpdate
// (0x670D2F, 0x5E2604, 0x5E28A3, 0x6D104A, 0x6E10EB, 0x6CE7D3, 0x6CE81C, 0x5E2A02).

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3AISpecialPowerUpdate.h"
#include "GameLogic/Module/CC3CaptureBehavior.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Module/CC3TiberiumFieldBehavior.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3LogicCommand.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cmath>

namespace
{
// CC3 1.9 0x46BD8F(seconds, 0): truncate seconds * 15.0f to whole logic frames.
UnsignedInt wholeFrames(Real seconds)
{
	return seconds > 0.0f ? (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND) : 0;
}

Bool hasNamedKind(const Object *obj, const AsciiString &name)
{
	if (obj == nullptr || name.isEmpty())
		return FALSE;
	const Int bit = KindOfMaskType::getSingleBitFromName(name.str());
	if (bit >= 0 && obj->isKindOf((KindOfType)bit))
		return TRUE;
	return RA3GameObjectTemplate::isNamedKindOf(obj->getTemplate(), name.str());
}

Bool hasAnyNamedKind(const Object *obj, const std::vector<AsciiString> &kinds)
{
	for (const AsciiString &k : kinds)
		if (hasNamedKind(obj, k))
			return TRUE;
	return FALSE;
}

Bool matchesKindMask(const Object *obj, const std::vector<AsciiString> &mustHave, const std::vector<AsciiString> &mustNotHave)
{
	if (obj == nullptr)
		return FALSE;
	if (!mustHave.empty() && !hasAnyNamedKind(obj, mustHave))
		return FALSE;
	if (!mustNotHave.empty() && hasAnyNamedKind(obj, mustNotHave))
		return FALSE;
	return TRUE;
}

Real healthRatioOf(const Object *obj)
{
	if (obj == nullptr)
		return 1.0f;
	const Bool isHorde = obj->isKindOf(KINDOF_MOB_NEXUS) ||
		RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_HORDE);
	if (isHorde)
	{
		if (const CC3HordeContain *hc = CC3HordeContain::of(obj))
		{
			Real cur = 0.0f, mx = 0.0f;
			for (Int i = 0; i < hc->getMemberCount(); ++i)
			{
				if (const Object *mem = TheGameLogic->findObjectByID(hc->getMember(i)))
				{
					if (const BodyModuleInterface *b = mem->getBodyModule())
					{
						cur += b->getHealth();
						mx += b->getMaxHealth();
					}
				}
			}
			return mx > 0.0f ? (cur / mx) : 1.0f;
		}
	}
	const BodyModuleInterface *body = obj->getBodyModule();
	if (body == nullptr || body->getMaxHealth() <= 0.0f)
		return 1.0f;
	return body->getHealth() / body->getMaxHealth();
}
}

//-------------------------------------------------------------------------------------------------
void CC3AISpecialPowerUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "CommandButtonName", INI::parseAsciiString, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_commandButtonName) },
		{ "SecondaryCommandButtonName", INI::parseAsciiString, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_secondaryCommandButtonName) },
		{ "SpecialPowerAIType", INI::parseInt, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_specialPowerAIType) },
		{ "SpecialPowerRadius", INI::parseReal, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_specialPowerRadius) },
		{ "ReinforceDistance", INI::parseReal, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_reinforceDistance) },
		{ "SpellMakesAStructure", INI::parseAsciiString, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_spellMakesAStructure) },
		{ "SpecificUnit", INI::parseAsciiString, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_specificUnit) },
		{ "UnitKindOf", INI::parseAsciiStringVector, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_unitKindOf) },
		{ "AllyUnitInclude", INI::parseAsciiStringVector, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_allyUnitInclude) },
		{ "AllyUnitExclude", INI::parseAsciiStringVector, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_allyUnitExclude) },
		{ "EnemyUnitInclude", INI::parseAsciiStringVector, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_enemyUnitInclude) },
		{ "EnemyUnitExclude", INI::parseAsciiStringVector, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_enemyUnitExclude) },
		{ "MinimumCutoff", INI::parseInt, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_minimumCutoff) },
		{ "UpdateTimeSeconds", INI::parseReal, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_updateTimeSeconds) },
		{ "MaxFrequency", INI::parseInt, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_maxFrequency) },
		{ "RandomizeTargetLocation", INI::parseBool, nullptr, offsetof(CC3AISpecialPowerUpdateModuleData, m_randomizeTargetLocation) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3AISpecialPowerUpdate::CC3AISpecialPowerUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
CC3AISpecialPowerUpdate::~CC3AISpecialPowerUpdate()
{
}

//-------------------------------------------------------------------------------------------------
CC3AISpecialPowerUpdate *CC3AISpecialPowerUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("CC3AISpecialPowerUpdate");
	return obj ? static_cast<CC3AISpecialPowerUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5E2604: resolve CommandButtonName / SecondaryCommandButtonName on unit's LogicCommandSet.
void CC3AISpecialPowerUpdate::lazyInit()
{
	m_initialized = TRUE;
	m_enabled = FALSE;
	m_primaryCommand = nullptr;
	m_secondaryCommand = nullptr;

	Object *me = getObject();
	const CC3AISpecialPowerUpdateModuleData *d = getCC3AISpecialPowerUpdateModuleData();
	if (me == nullptr || d->m_commandButtonName.isEmpty())
		return;

	if (TheRA3LogicCommandSetStore != nullptr)
	{
		if (const RA3LogicCommandSet *cs = TheRA3LogicCommandSetStore->findForObject(me))
		{
			for (const RA3LogicCommand *cmd : cs->getCommands())
			{
				if (cmd == nullptr)
					continue;
				if (m_primaryCommand == nullptr &&
				    (cmd->getRawName().compareNoCase(d->m_commandButtonName) == 0 ||
				     cmd->getEngineName().compareNoCase(d->m_commandButtonName) == 0))
				{
					m_primaryCommand = cmd;
				}
				if (m_secondaryCommand == nullptr && d->m_secondaryCommandButtonName.isNotEmpty() &&
				    (cmd->getRawName().compareNoCase(d->m_secondaryCommandButtonName) == 0 ||
				     cmd->getEngineName().compareNoCase(d->m_secondaryCommandButtonName) == 0))
				{
					m_secondaryCommand = cmd;
				}
			}
		}
	}

	// Fallback direct lookup in command store if command set overrides changed or weakref hash was stored
	auto lookupCmd = [](const AsciiString &name) -> const RA3LogicCommand *
	{
		if (name.isEmpty() || TheRA3LogicCommandStore == nullptr)
			return nullptr;
		if (const RA3LogicCommand *c = TheRA3LogicCommandStore->findLogicCommand(name))
			return c;
		if (name.str()[0] == '#')
		{
			const UnsignedInt id = (UnsignedInt)strtoul(name.str() + 1, nullptr, 16);
			if (id != 0)
				return TheRA3LogicCommandStore->findLogicCommandById(id);
		}
		if (name.str()[0] == '0' && (name.str()[1] == 'x' || name.str()[1] == 'X'))
		{
			const UnsignedInt id = (UnsignedInt)strtoul(name.str() + 2, nullptr, 16);
			if (id != 0)
				return TheRA3LogicCommandStore->findLogicCommandById(id);
		}
		return nullptr;
	};
	if (m_primaryCommand == nullptr)
		m_primaryCommand = lookupCmd(d->m_commandButtonName);
	if (m_secondaryCommand == nullptr && d->m_secondaryCommandButtonName.isNotEmpty())
		m_secondaryCommand = lookupCmd(d->m_secondaryCommandButtonName);

	if (m_primaryCommand != nullptr)
	{
		m_enabled = TRUE;
		if (const RA3SpecialPowerTemplate *sp = m_primaryCommand->getSpecialPowerTemplate())
			m_castRange = sp->getRA3MaxCastRange();
	}
}

//-------------------------------------------------------------------------------------------------
Real CC3AISpecialPowerUpdate::effectiveScanRange() const
{
	const CC3AISpecialPowerUpdateModuleData *d = getCC3AISpecialPowerUpdateModuleData();
	if (m_castRange > 0.0f && m_castRange < 50000.0f)
		return m_castRange;
	if (d->m_specialPowerRadius > 0.0f)
		return d->m_specialPowerRadius;
	return 350.0f;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x6CE844: unit has an active attack target.
Bool CC3AISpecialPowerUpdate::isUnitEngaged() const
{
	Object *me = const_cast<Object *>(getObject());
	if (me == nullptr)
		return FALSE;
	AIUpdateInterface *ai = me->getAI();
	return ai != nullptr && ai->getGoalObject() != nullptr && me->getRelationship(ai->getGoalObject()) == ENEMIES;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5E2930 + 0x6DB57D: verify special power module is ready, usable, and affordable.
Bool CC3AISpecialPowerUpdate::isCommandReadyAndAffordable(const RA3LogicCommand *cmd) const
{
	const Object *me = getObject();
	if (me == nullptr || cmd == nullptr || me->isEffectivelyDead())
		return FALSE;
	if (me->isDisabled() || me->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || me->testStatus(OBJECT_STATUS_SOLD))
		return FALSE;

	if (cmd->getCommandType() == RA3_LOGIC_COMMAND_SPECIAL_POWER)
	{
		const RA3SpecialPowerTemplate *sp = cmd->getSpecialPowerTemplate();
		if (sp == nullptr)
			return FALSE;
		const RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(me, sp);
		if (spm == nullptr || !spm->isReady() || !spm->ra3CanUse(nullptr))
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x6D104A / 0x6E10EB: 19 SpecialPowerAIType heuristics.
Bool CC3AISpecialPowerUpdate::evaluateHeuristic(Object *&outTargetObj, Coord3D &outTargetPos, Bool &outUsePos) const
{
	Object *me = const_cast<Object *>(getObject());
	Player *player = me ? me->getControllingPlayer() : nullptr;
	const CC3AISpecialPowerUpdateModuleData *d = getCC3AISpecialPowerUpdateModuleData();
	if (me == nullptr || player == nullptr || ThePartitionManager == nullptr)
		return FALSE;

	outTargetObj = nullptr;
	outTargetPos = *me->getPosition();
	outUsePos = FALSE;

	const Coord3D *myPos = me->getPosition();
	const Real scanRange = effectiveScanRange();
	const Real spRadius = d->m_specialPowerRadius > 0.0f ? d->m_specialPowerRadius : 100.0f;

	switch (d->m_specialPowerAIType)
	{
	case CC3_AI_SP_BASIC_SELF_BUFF: // 0: 0x6E0DB3
	{
		if (!isUnitEngaged())
			return FALSE;
		const Real hp = healthRatioOf(me);
		if (hp < 0.4f)
			return TRUE;
		if (hp < 0.7f)
		{
			PartitionFilterAlive filterAlive;
			PartitionFilter *filters[] = { &filterAlive, nullptr };
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, 50.0f, FROM_CENTER_2D, filters);
			MemoryPoolObjectHolder hold(iter);
			Int enemies = 0, allies = 0;
			for (Object *other = iter->first(); other != nullptr; other = iter->next())
			{
				if (other == me)
					continue;
				const Relationship rel = me->getRelationship(other);
				if (rel == ENEMIES)
					++enemies;
				else if (rel == ALLIES)
					++allies;
			}
			if (enemies > allies)
				return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_AOE_BUFF: // 1: 0x6E65F2
	{
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &filterAlive, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, scanRange, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *cand = iter->first(); cand != nullptr; cand = iter->next())
		{
			// For powers targeting crystals/refineries (e.g. Devourer ConversionBeam), validate target directly
			if (m_primaryCommand != nullptr && m_primaryCommand->getSpecialPowerTemplate() != nullptr)
			{
				const RA3SpecialPowerTemplate *sp = m_primaryCommand->getSpecialPowerTemplate();
				if (m_primaryCommand->needsTargetObject() || (sp->needsObjectFilter() && d->m_allyUnitInclude.empty()))
				{
					if (sp->ra3TargetAllows(cand) && RA3SpecialPowerModule::ra3TargetValid(me, sp, nullptr, cand, nullptr))
					{
						outTargetObj = cand;
						outUsePos = FALSE;
						return TRUE;
					}
					continue;
				}
			}
			if (me->getRelationship(cand) == ALLIES && matchesKindMask(cand, d->m_allyUnitInclude, d->m_allyUnitExclude))
			{
				outTargetPos = *cand->getPosition();
				outUsePos = TRUE;
				return TRUE;
			}
		}
		return FALSE;
	}

	case CC3_AI_SP_CAPTURE_BUILDING: // 2: 0x6E0AB0
	{
		if (me->getContainedBy() != nullptr || isUnitEngaged())
			return FALSE;
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &filterAlive, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, 200.0f, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *cand = iter->first(); cand != nullptr; cand = iter->next())
		{
			if (!cand->isKindOf(KINDOF_STRUCTURE) || me->getRelationship(cand) == ALLIES)
				continue;
			Bool capturable = cand->isKindOf(KINDOF_CAPTURABLE);
			if (!capturable)
			{
				for (BehaviorModule **bm = cand->getBehaviorModules(); bm != nullptr && *bm != nullptr; ++bm)
				{
					if (dynamic_cast<const CC3CaptureBehavior *>(*bm) != nullptr)
					{
						capturable = TRUE;
						break;
					}
				}
			}
			if (!capturable)
				continue;
			outTargetObj = cand;
			return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_ENEMY_TYPE_KILLER_STRUCTURES: // 3: 0x6E0CA6
	{
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &filterAlive, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, scanRange, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		Object *best = nullptr;
		Real bestHp = -1.0f;
		for (Object *cand = iter->first(); cand != nullptr; cand = iter->next())
		{
			if (me->getRelationship(cand) != ENEMIES)
				continue;
			if (!d->m_unitKindOf.empty() && !hasAnyNamedKind(cand, d->m_unitKindOf))
				continue;
			if (d->m_unitKindOf.empty() && !cand->isKindOf(KINDOF_STRUCTURE))
				continue;
			const RA3GameObjectTemplate &ext = RA3GameObjectTemplate::of(cand->getTemplate());
			if (ext.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_WALL_SEGMENT) ||
			    ext.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_WALL_HUB))
				continue;
			const Real hp = healthRatioOf(cand);
			if (best == nullptr || hp > bestHp)
			{
				best = cand;
				bestHp = hp;
			}
		}
		if (best != nullptr)
		{
			outTargetObj = best;
			outTargetPos = *best->getPosition();
			outUsePos = m_primaryCommand != nullptr && m_primaryCommand->needsTargetPos() && !m_primaryCommand->needsTargetObject();
			return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_RANGED_AOE_ATTACK: // 4: 0x6E695B
	{
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &filterAlive, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, scanRange, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *enemy = iter->first(); enemy != nullptr; enemy = iter->next())
		{
			if (me->getRelationship(enemy) != ENEMIES)
				continue;
			if (!matchesKindMask(enemy, d->m_enemyUnitInclude, d->m_enemyUnitExclude))
				continue;
			SimpleObjectIterator *allyIter = ThePartitionManager->iterateObjectsInRange(enemy->getPosition(), 100.0f, FROM_CENTER_2D, filters);
			MemoryPoolObjectHolder holdAlly(allyIter);
			Bool allyBlocking = FALSE;
			for (Object *ally = allyIter->first(); ally != nullptr; ally = allyIter->next())
			{
				if (me->getRelationship(ally) == ALLIES && matchesKindMask(ally, d->m_allyUnitInclude, d->m_allyUnitExclude))
				{
					allyBlocking = TRUE;
					break;
				}
			}
			if (!allyBlocking)
			{
				outTargetObj = enemy;
				outTargetPos = *enemy->getPosition();
				outUsePos = TRUE;
				return TRUE;
			}
		}
		return FALSE;
	}

	case CC3_AI_SP_MOVEMENT: // 5: 0x6D0C18
	{
		if (isUnitEngaged())
			return FALSE;
		const AIUpdateInterface *ai = me->getAI();
		if (ai == nullptr || !ai->isMoving())
			return FALSE;
		const Coord3D *goal = ai->getGoalPosition();
		if (goal == nullptr)
			return FALSE;
		const Real dx = goal->x - myPos->x, dy = goal->y - myPos->y;
		const Real cutoff = (Real)std::max(0, d->m_minimumCutoff);
		if (dx * dx + dy * dy > cutoff * cutoff)
		{
			outTargetPos = *goal;
			outUsePos = TRUE;
			return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_BUILD_CONYARD: // 6: 0x6DB4E7
	{
		struct ConYardCheck { Bool hasConYard = FALSE; } chk;
		player->iterateObjects([](Object *obj, void *ud) {
			if (obj != nullptr && !obj->isEffectivelyDead() && obj->isKindOf(KINDOF_FS_FACTORY) && obj->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))
			{
				if (const RA3LogicCommandSet *cs = TheRA3LogicCommandSetStore ? TheRA3LogicCommandSetStore->findForObject(obj) : nullptr)
				{
					if (cs->isConstructionYardSet())
						static_cast<ConYardCheck *>(ud)->hasConYard = TRUE;
				}
			}
		}, &chk);
		if (!chk.hasConYard)
		{
			outTargetPos = *myPos;
			outUsePos = m_primaryCommand != nullptr && m_primaryCommand->needsTargetPos();
			return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_BUFF_ALLY: // 7: 0x6E09BD
	{
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &filterAlive, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, spRadius, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *ally = iter->first(); ally != nullptr; ally = iter->next())
		{
			if (me->getRelationship(ally) != ALLIES)
				continue;
			if (!matchesKindMask(ally, d->m_unitKindOf, d->m_allyUnitExclude))
				continue;
			outTargetObj = ally;
			return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_SUPERWEAPON: // 8: 0x6E6E9F / 0x6E0ED1
	{
		Object *bestCluster = nullptr;
		Int bestValue = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || !obj->isKindOf(KINDOF_STRUCTURE) || me->getRelationship(obj) != ENEMIES)
				continue;
			PartitionFilterAlive filterAlive;
			PartitionFilter *filters[] = { &filterAlive, nullptr };
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), 300.0f, FROM_CENTER_2D, filters);
			MemoryPoolObjectHolder hold(iter);
			Int clusterVal = 0;
			for (Object *nearObj = iter->first(); nearObj != nullptr; nearObj = iter->next())
			{
				if (me->getRelationship(nearObj) == ENEMIES)
					clusterVal += std::max(100, nearObj->getTemplate()->calcCostToBuild(nearObj->getControllingPlayer()));
			}
			if (clusterVal > bestValue)
			{
				bestValue = clusterVal;
				bestCluster = obj;
			}
		}
		if (bestCluster != nullptr)
		{
			outTargetPos = *bestCluster->getPosition();
			outUsePos = TRUE;
			return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_REINFORCEMENT: // 9: 0x6E6AD7
	{
		if (d->m_specialPowerRadius < 0.0f)
		{
			outTargetPos = *myPos;
			outUsePos = TRUE;
			return TRUE;
		}
		Object *nearestEnemy = nullptr;
		Real bestDistSqr = 1.0e18f;
		const Real engageR2 = spRadius * spRadius;
		for (Object *enemy = TheGameLogic->getFirstObject(); enemy != nullptr; enemy = enemy->getNextObject())
		{
			if (enemy->isEffectivelyDead() || me->getRelationship(enemy) != ENEMIES)
				continue;
			const Real dx = myPos->x - enemy->getPosition()->x;
			const Real dy = myPos->y - enemy->getPosition()->y;
			const Real d2 = dx * dx + dy * dy;
			if (d2 >= bestDistSqr)
				continue;
			PartitionFilterAlive filterAlive;
			PartitionFilter *filters[] = { &filterAlive, nullptr };
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(enemy->getPosition(), spRadius, FROM_CENTER_2D, filters);
			MemoryPoolObjectHolder hold(iter);
			for (Object *ally = iter->first(); ally != nullptr; ally = iter->next())
			{
				if (me->getRelationship(ally) == ALLIES && ally != me)
				{
					const Real ex = ally->getPosition()->x - enemy->getPosition()->x;
					const Real ey = ally->getPosition()->y - enemy->getPosition()->y;
					if (ex * ex + ey * ey < engageR2)
					{
						nearestEnemy = enemy;
						bestDistSqr = d2;
						break;
					}
				}
			}
		}
		if (nearestEnemy != nullptr)
		{
			Coord3D dir = { myPos->x - nearestEnemy->getPosition()->x, myPos->y - nearestEnemy->getPosition()->y, 0.0f };
			const Real len = sqrtf(dir.x * dir.x + dir.y * dir.y);
			if (len > 0.001f)
			{
				dir.x /= len;
				dir.y /= len;
			}
			outTargetPos.x = nearestEnemy->getPosition()->x + dir.x * d->m_reinforceDistance;
			outTargetPos.y = nearestEnemy->getPosition()->y + dir.y * d->m_reinforceDistance;
			outTargetPos.z = nearestEnemy->getPosition()->z;
			outUsePos = TRUE;
			return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_HEAL_AOE: // 10: 0x6E675C
	{
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &filterAlive, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, spRadius, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *ally = iter->first(); ally != nullptr; ally = iter->next())
		{
			if (me->getRelationship(ally) != ALLIES)
				continue;
			if (!matchesKindMask(ally, d->m_allyUnitInclude, d->m_allyUnitExclude))
				continue;
			if (healthRatioOf(ally) < 0.5f)
			{
				outTargetPos = *ally->getPosition();
				outUsePos = TRUE;
				return TRUE;
			}
		}
		return FALSE;
	}

	case CC3_AI_SP_TARGET_STEALTH: // 11: 0x6E6ECC
	{
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &filterAlive, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, scanRange, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *enemy = iter->first(); enemy != nullptr; enemy = iter->next())
		{
			if (me->getRelationship(enemy) != ENEMIES)
				continue;
			if (!matchesKindMask(enemy, d->m_enemyUnitInclude, d->m_enemyUnitExclude))
				continue;
			if (enemy->testStatus(OBJECT_STATUS_STEALTHED) && enemy->testStatus(OBJECT_STATUS_DETECTED))
			{
				outTargetObj = enemy;
				outTargetPos = *enemy->getPosition();
				outUsePos = TRUE;
				return TRUE;
			}
		}
		return FALSE;
	}

	case CC3_AI_SP_SPECIFIC_UNIT: // 12: 0x6E6D73
	{
		if (d->m_specificUnit.isEmpty() || TheThingFactory == nullptr)
			return FALSE;
		const ThingTemplate *specTmpl = TheThingFactory->findTemplate(d->m_specificUnit);
		if (specTmpl == nullptr)
			return FALSE;
		for (Object *unit = TheGameLogic->getFirstObject(); unit != nullptr; unit = unit->getNextObject())
		{
			if (unit->isEffectivelyDead() || !unit->getTemplate()->isEquivalentTo(specTmpl) || me->getRelationship(unit) != ALLIES)
				continue;
			PartitionFilterAlive filterAlive;
			PartitionFilter *filters[] = { &filterAlive, nullptr };
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(unit->getPosition(), spRadius, FROM_CENTER_2D, filters);
			MemoryPoolObjectHolder hold(iter);
			for (Object *enemy = iter->first(); enemy != nullptr; enemy = iter->next())
			{
				if (me->getRelationship(enemy) == ENEMIES)
				{
					outTargetObj = enemy;
					outTargetPos = *enemy->getPosition();
					outUsePos = TRUE;
					return TRUE;
				}
			}
		}
		return FALSE;
	}

	case CC3_AI_SP_SEED_TIBERIUM: // 13: 0x6E0FD2
	{
		for (Object *fieldObj = TheGameLogic->getFirstObject(); fieldObj != nullptr; fieldObj = fieldObj->getNextObject())
		{
			if (fieldObj->isEffectivelyDead())
				continue;
			if (const CC3TiberiumFieldBehavior *tf = CC3TiberiumFieldBehavior::of(fieldObj))
			{
				const Int maxVal = tf->getMaxFieldMoney();
				if (maxVal > 0 && (Real)tf->getCrystalMoney() < (Real)maxVal * 0.5f)
				{
					outTargetObj = fieldObj;
					outTargetPos = *fieldObj->getPosition();
					outUsePos = m_primaryCommand != nullptr && m_primaryCommand->needsTargetPos() && !m_primaryCommand->needsTargetObject();
					return TRUE;
				}
			}
			else if (const CC3TiberiumField *legacyTf = CC3TiberiumField::of(fieldObj))
			{
				const Int maxVal = legacyTf->getMaxFieldMoney();
				if (maxVal > 0 && (Real)legacyTf->getCrystalMoney() < (Real)maxVal * 0.5f)
				{
					outTargetObj = fieldObj;
					outTargetPos = *fieldObj->getPosition();
					outUsePos = m_primaryCommand != nullptr && m_primaryCommand->needsTargetPos() && !m_primaryCommand->needsTargetObject();
					return TRUE;
				}
			}
		}
		return FALSE;
	}

	case CC3_AI_SP_EMP_COUNTER: // 14: 0x6DB520
	{
		PartitionFilterAlive filterAlive;
		PartitionFilter *filters[] = { &filterAlive, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, spRadius, FROM_CENTER_2D, filters);
		MemoryPoolObjectHolder hold(iter);
		for (Object *ally = iter->first(); ally != nullptr; ally = iter->next())
		{
			if (me->getRelationship(ally) == ALLIES && ally->isDisabledByType(DISABLED_EMP))
				return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_DECOY_ARMY: // 15: 0x6E6F9D
	{
		if (m_secondaryCommand != nullptr && !isCommandReadyAndAffordable(m_secondaryCommand))
			return FALSE;
		for (Object *ally = TheGameLogic->getFirstObject(); ally != nullptr; ally = ally->getNextObject())
		{
			if (ally->isEffectivelyDead() || ally == me || me->getRelationship(ally) != ALLIES || ally->isKindOf(KINDOF_STRUCTURE))
				continue;
			outTargetPos = *ally->getPosition();
			outUsePos = TRUE;
			return TRUE;
		}
		return FALSE;
	}

	case CC3_AI_SP_STANCE_BATTLE: // 16: 0x6D0EC4
		return !isUnitEngaged();

	case CC3_AI_SP_STANCE_AGGRESSIVE: // 17: 0x6D0E37
		return isUnitEngaged() && healthRatioOf(me) > 0.5f;

	case CC3_AI_SP_STANCE_HOLD_GROUND: // 18: 0x6D0F0B
		return isUnitEngaged() && healthRatioOf(me) < 0.5f;

	default:
		return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x6277F6 / 0x627A3B / 0x627B53: execute LogicCommand on caster.
void CC3AISpecialPowerUpdate::executeHeuristicCommand(const RA3LogicCommand *cmd, Object *targetObj,
	const Coord3D &targetPos, Bool usePos)
{
	Object *me = getObject();
	const CC3AISpecialPowerUpdateModuleData *d = getCC3AISpecialPowerUpdateModuleData();
	if (me == nullptr || cmd == nullptr)
		return;

	Coord3D castPos = targetPos;
	if (usePos && d->m_randomizeTargetLocation)
	{
		const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real dist = GameLogicRandomValueReal(15.0f, 75.0f);
		castPos.x += Cos(angle) * dist;
		castPos.y += Sin(angle) * dist;
	}

	switch (cmd->getCommandType())
	{
	case RA3_LOGIC_COMMAND_SPECIAL_POWER:
	{
		const RA3SpecialPowerTemplate *sp = cmd->getSpecialPowerTemplate();
		if (sp == nullptr)
			break;
		const Bool prevFromAI = RA3SpecialPowerModule::s_ra3FromAI;
		RA3SpecialPowerModule::s_ra3FromAI = TRUE;
		if (targetObj != nullptr && !usePos)
			RA3SpecialPowerModule::order(me, sp, targetObj, nullptr, INVALID_ANGLE, cmd->getOptions(), TRUE);
		else if (usePos || cmd->needsTargetPos())
			RA3SpecialPowerModule::order(me, sp, nullptr, &castPos, INVALID_ANGLE, cmd->getOptions(), TRUE);
		else if (targetObj != nullptr && cmd->needsTargetObject())
			RA3SpecialPowerModule::order(me, sp, targetObj, nullptr, INVALID_ANGLE, cmd->getOptions(), TRUE);
		else
			RA3SpecialPowerModule::order(me, sp, nullptr, nullptr, INVALID_ANGLE, cmd->getOptions(), TRUE);
		RA3SpecialPowerModule::s_ra3FromAI = prevFromAI;
		break;
	}

	case RA3_LOGIC_COMMAND_EVACUATE:
		if (ContainModuleInterface *contain = me->getContain())
			contain->orderAllPassengersToExit(CMD_FROM_AI, FALSE);
		break;

	case RA3_LOGIC_COMMAND_STOP:
		if (AIUpdateInterface *ai = me->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_AI_PLAYER, CMD_FROM_AI);
		break;

	case RA3_LOGIC_COMMAND_GARRISON_BUILDING:
		if (targetObj != nullptr)
			if (AIUpdateInterface *ai = me->getAI())
				RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_AI_PLAYER, targetObj, CMD_FROM_AI);
		break;

	case RA3_LOGIC_COMMAND_ATTACK_MOVE:
		if (AIUpdateInterface *ai = me->getAI())
			RA3Orders::aiAttackMoveToPosition(ai, RA3Orders::ORIGIN_AI_PLAYER, &castPos, -1, CMD_FROM_AI);
		break;

	default:
		break;
	}
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5E28A3: lazy-init, auto-disable on human players (0x495501), periodic AI evaluation.
UpdateSleepTime CC3AISpecialPowerUpdate::update()
{
	if (!m_initialized)
		lazyInit();

	if (!m_enabled)
		return UPDATE_SLEEP_FOREVER;

	Object *me = getObject();
	if (me == nullptr || me->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;

	Player *player = me->getControllingPlayer();
	if (player == nullptr)
		return UPDATE_SLEEP(wholeFrames(10.0f));

	// CC3 1.9 0x5E28D0 / 0x495501: immediately disable on human-controlled players so human units never auto-fire.
	if (player->getPlayerType() == PLAYER_HUMAN)
	{
		m_enabled = FALSE;
		return UPDATE_SLEEP(1);
	}

	if (player->getPlayerType() != PLAYER_COMPUTER || player->getSkirmishAI() == nullptr)
		return UPDATE_SLEEP(wholeFrames(10.0f));

	const CC3AISpecialPowerUpdateModuleData *d = getCC3AISpecialPowerUpdateModuleData();
	const UnsignedInt stepFrames = std::max<UnsignedInt>(1, wholeFrames(d->m_updateTimeSeconds));

	// CC3 1.9 0x6CE75B: second stage of decoy army fires m_secondaryCommand on next update.
	if (m_decoyPendingSecondary)
	{
		m_decoyPendingSecondary = FALSE;
		if (m_secondaryCommand != nullptr && isCommandReadyAndAffordable(m_secondaryCommand))
			executeHeuristicCommand(m_secondaryCommand, nullptr, m_decoyTargetPos, TRUE);
		return UPDATE_SLEEP(stepFrames);
	}

	m_elapsedFrames += stepFrames;

	if (isCommandReadyAndAffordable(m_primaryCommand))
	{
		const UnsignedInt minInterval = (d->m_specialPowerAIType == CC3_AI_SP_REINFORCEMENT && d->m_maxFrequency > 0)
			? (UnsignedInt)d->m_maxFrequency
			: wholeFrames(5.0f);

		if (m_elapsedFrames >= minInterval)
		{
			Object *targetObj = nullptr;
			Coord3D targetPos = *me->getPosition();
			Bool usePos = FALSE;
			if (evaluateHeuristic(targetObj, targetPos, usePos))
			{
				m_elapsedFrames = 0;
				executeHeuristicCommand(m_primaryCommand, targetObj, targetPos, usePos);
				if (d->m_specialPowerAIType == CC3_AI_SP_DECOY_ARMY && m_secondaryCommand != nullptr)
				{
					m_decoyPendingSecondary = TRUE;
					m_decoyTargetPos = targetPos;
				}
			}
		}
	}

	return UPDATE_SLEEP(stepFrames);
}

//-------------------------------------------------------------------------------------------------
void CC3AISpecialPowerUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferBool(&m_enabled);
	xfer->xferBool(&m_initialized);
	xfer->xferUnsignedInt(&m_elapsedFrames);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5E2A02: xfer version 1.
void CC3AISpecialPowerUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	xfer->xferBool(&m_initialized);
	if (xfer->getXferMode() == XFER_LOAD && m_initialized)
		lazyInit();
	xfer->xferBool(&m_enabled);
	xfer->xferUnsignedInt(&m_elapsedFrames);
	xfer->xferBool(&m_decoyPendingSecondary);
	xfer->xferCoord3D(&m_decoyTargetPos);
}

//-------------------------------------------------------------------------------------------------
void CC3AISpecialPowerUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
