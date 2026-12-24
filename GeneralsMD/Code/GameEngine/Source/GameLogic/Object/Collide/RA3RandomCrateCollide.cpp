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

// RA3RandomCrateCollide.cpp -- Red Alert 3's RandomCrateCollide (1:1 module).

#include "PreRTS.h"

#include "GameLogic/Module/RA3RandomCrateCollide.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void RA3RandomCrateCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3CrateCollideModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "AllowAIPickup", INI::parseBool, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_allowAIPickup) },
		{ "AttributeCrateChance", INI::parseReal, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_attrChance) },
		{ "UnitCrateChance", INI::parseReal, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_unitChance) },
		{ "BombCrateChance", INI::parseReal, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_bombChance) },
		{ "HealCrateChance", INI::parseReal, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_healChance) },
		{ "MoneyCrateChance", INI::parseReal, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_moneyChance) },
		{ "ShroudCrateChance", INI::parseReal, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_shroudChance) },
		{ "VeterancyCrateChance", INI::parseReal, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_vetChance) },
		{ "RandomTemplates", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3RandomCrateCollideModuleData, m_randomTemplates) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3RandomCrateCollide::RA3RandomCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3RandomCrateCollide::~RA3RandomCrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3RandomCrateCollide::isValidToExecute(const Object *other) const
{
	if (!RA3CrateCollide::isValidToExecute(other))
		return FALSE;
	const RA3RandomCrateCollideModuleData *d = getRA3RandomCrateCollideModuleData();
	if (!d->m_allowAIPickup && other->getControllingPlayer() && other->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN)
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3RandomCrateCollide::executeCrateBehavior(Object *other)
{
	const RA3RandomCrateCollideModuleData *d = getRA3RandomCrateCollideModuleData();
	const char *crateOld = GGC_LOGIC_ENV("GGC_RA3_CRATE_PARITY_OLD");
	const Bool ra3Crate = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(crateOld != nullptr && crateOld[0] == '1');
	const Real chances[7] = {
		d->m_attrChance, d->m_unitChance, d->m_bombChance, d->m_healChance,
		d->m_moneyChance, d->m_shroudChance, d->m_vetChance
	};
	Real total = 0.0f;
	for (int i = 0; i < 7; ++i)
		total += std::max(0.0f, chances[i]);
	int chosen = ra3Crate ? 1 : 4; // 7B20C0: default UnitCrate (1) when all weights are 0; old: MoneyCrate (4)
	if (total > 0.0f)
	{
		Real roll = GameLogicRandomValueReal(0.0f, total);
		for (int i = 0; i < 7; ++i)
		{
			roll -= std::max(0.0f, chances[i]);
			if (ra3Crate ? (roll < 0.0f) : (roll <= 0.0f))
			{
				chosen = i;
				break;
			}
		}
	}
	if (chosen >= 0 && (size_t)chosen < d->m_randomTemplates.size())
	{
		if (const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_randomTemplates[chosen]))
		{
			Team *spawnTeam = (ra3Crate && other && other->getControllingPlayer())
				? other->getControllingPlayer()->getDefaultTeam()
				: getObject()->getTeam();
			if (Object *spawned = TheThingFactory->newObject(tmpl, spawnTeam))
			{
				spawned->setPosition(getObject()->getPosition());
				if (ra3Crate)
				{
					for (BehaviorModule **m = spawned->getBehaviorModules(); m && *m; ++m)
					{
						if (CollideModuleInterface *cm = (*m)->getCollide())
						{
							if (RA3CrateCollide *cc = dynamic_cast<RA3CrateCollide *>(*m))
							{
								cc->executeDirect(other);
								break;
							}
							(void)cm;
						}
					}
					TheGameLogic->destroyObject(spawned);
				}
				else
				{
					spawned->onCollide(other, getObject()->getPosition(), nullptr);
				}
			}
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3RandomCrateCollide::crc(Xfer *xfer)
{
	RA3CrateCollide::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3RandomCrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3CrateCollide::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3RandomCrateCollide::loadPostProcess()
{
	RA3CrateCollide::loadPostProcess();
}
