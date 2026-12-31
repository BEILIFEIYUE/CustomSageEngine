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
#include "Common/RA3Player.h"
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

#include "RA3RandomCrateCollideOld.inl"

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
/// (C40578, slot 22 = 6E6D30) as any crate: 1.12 never looks at AllowAIPickup here, though the data writes it
Bool RA3RandomCrateCollide::isValidToExecute(const Object *other) const
{
	return ownPickup() ? RA3CrateCollide::isValidToExecute(other) : isValidToExecuteOld(other);
}

//-------------------------------------------------------------------------------------------------
/// (7B20C0, E1) a crate of the kind chosen comes for the collector's player, where this one is, does what it does for him, and dies:
/// its death modules go off (the bomb, the shroud's revealer)
Bool RA3RandomCrateCollide::executeCrateBehavior(Object *other)
{
	if (!ownEffect())
		return executeCrateBehaviorOld(other);
	if (other == nullptr)
		return TRUE;

	const RA3RandomCrateCollideModuleData *d = getRA3RandomCrateCollideModuleData();
	const size_t kind = (size_t)chooseKind();
	const ThingTemplate *tmpl = kind < d->m_randomTemplates.size() ? TheThingFactory->findTemplate(d->m_randomTemplates[kind]) : nullptr;
	Player *player = other->getControllingPlayer();
	Object *crate = tmpl != nullptr && player != nullptr ? TheThingFactory->newObject(tmpl, RA3Player::givenTeam(player)) : nullptr;
	if (crate == nullptr)
		return TRUE;

	crate->setPosition(getObject()->getPosition());
	for (BehaviorModule **m = crate->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		if (RA3CrateCollide *collide = dynamic_cast<RA3CrateCollide *>(*m))
		{
			collide->executeDirect(other);
			break;
		}
	}
	crate->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (6D5D80, E1) one draw over the sum of the seven chances; the kinds in turn, those with no chance passed over. None hit (the
/// data's are all 0, a map gives them): the unit crate 7B20C0 began with
Int RA3RandomCrateCollide::chooseKind() const
{
	enum { UNIT_CRATE = 1, KINDS = 7 };
	const RA3RandomCrateCollideModuleData *d = getRA3RandomCrateCollideModuleData();
	const Real chance[KINDS] = { d->m_attrChance, d->m_unitChance, d->m_bombChance, d->m_healChance, d->m_moneyChance,
		d->m_shroudChance, d->m_vetChance };
	const Real sum = d->m_vetChance + d->m_moneyChance + d->m_healChance + d->m_bombChance + d->m_unitChance + d->m_attrChance +
		d->m_shroudChance;		// in 1.12's order
	const Real draw = GameLogicRandomValueReal(0.0f, sum);
	Real from = 0.0f;
	for (Int kind = 0; kind < KINDS; ++kind)
	{
		if (chance[kind] <= 0.0f)
			continue;
		const Real to = chance[kind] + from;
		if (draw >= from && draw < to)
			return kind;
		from = to;
	}
	return UNIT_CRATE;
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
