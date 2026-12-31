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

#include "PreRTS.h"

#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/Module/RA3FlingStoredSpecialPower.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AddToLiftSpecialPower.h"
#include "GameLogic/Module/RA3DynamicsUpdate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

// =================================================================================================
// 2. RA3FlingStoredSpecialPower (FlingStoredObjectsSpecialPower, RAU 0x007F3F60)
// =================================================================================================
void RA3FlingStoredSpecialPowerModuleData::parseObjectMap(INI *ini, void *, void *store, const void *)
{
	const char *src = ini->getNextToken();
	const char *dst = ini->getNextToken();
	if (src && dst)
		static_cast<std::vector<std::pair<AsciiString, AsciiString> > *>(store)->emplace_back(src, dst);
}

void RA3FlingStoredSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LiftObjectLinkID", INI::parseInt, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_liftLinkId) },
		{ "StoreObjectsLinkID", INI::parseInt, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_storeLinkId) },
		{ "MinimumVelocity", INI::parseReal, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_minVelocity) },
		{ "MaximumVelocity", INI::parseReal, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_maxVelocity) },
		{ "ObjectMap", RA3FlingStoredSpecialPowerModuleData::parseObjectMap, nullptr, offsetof(RA3FlingStoredSpecialPowerModuleData, m_objectMap) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3FlingStoredSpecialPower::RA3FlingStoredSpecialPower(Thing *thing, const ModuleData *moduleData)
	: RA3SpecialPowerModule(thing, moduleData)
{
}

RA3FlingStoredSpecialPower::~RA3FlingStoredSpecialPower() {}

/// 0x6E6C50: the power that stored them, by StoreObjectsLinkID
RA3AddToLiftSpecialPower *RA3FlingStoredSpecialPower::storePower() const
{
	for (BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m)
		if (RA3AddToLiftSpecialPower *p = dynamic_cast<RA3AddToLiftSpecialPower *>(*m))
			if (p->getStoreLinkId() == getStoreLinkId())
				return p;
	return nullptr;
}

/** 0x7F3F60: each one stored is thrown at the place, all but the first beside it (up to RadiusCursorRadius off); with an ObjectMap it
	is made another object first. The FLINGABLE_PROPs fly (0x922B00); of the others the velocity only goes to their models' ragdolls
	(the draw modules' interface +200: RA3DrawableExtension::s_dynamicsFling), they are let go */
void RA3FlingStoredSpecialPower::flingAllTo(const Coord3D &targetPos)
{
	const RA3FlingStoredSpecialPowerModuleData *d = getRA3FlingStoredSpecialPowerModuleData();
	Object *caster = getObject();
	RA3AddToLiftSpecialPower *store = storePower();
	const RA3SpecialPowerTemplate *power = getSpecialPowerTemplate();
	if (!store || !power)
		return;
	std::vector<ObjectID> ids;
	store->takeStored(ids);
	RA3LiftObjectUpdate *lift = RA3LiftObjectUpdate::ofLink(caster, d->m_liftLinkId);
	const Int flingable = RA3GameObjectTemplate::kindOfBit("FLINGABLE_PROP");
	auto isProp = [flingable](const Object *o) { return flingable >= 0 && RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(flingable); };
	// 0xCC6A44 (-160) x 1.5 (0x7F434D, 0x7F4360): the speed's alone, what it falls by is 160 (RA3DynamicsUpdate::stepOn)
	const Real gravity = 240.0f;
	const Real reach = (power->getRA3MaxCastRange() * 2.0f) * 0.75f;
	Coord2D aside = { 0.0f, 0.0f };

	for (ObjectID id : ids)
	{
		Object *victim = TheGameLogic->findObjectByID(id);
		if (!victim || victim->isEffectivelyDead())
			continue;
		const Coord3D from = *victim->getPosition();
		const Real dx = (targetPos.x + aside.x) - from.x, dy = (targetPos.y + aside.y) - from.y, dz = targetPos.z - from.z;
		const Real radius = power->getRadiusCursorRadius();
		if (radius != 0.0f)
		{
			const Real angle = GameLogicRandomValueReal(-3.1415927f, 3.1415927f);
			const Real c = DetMath::cos(angle), s = DetMath::sin(angle);
			const Real off = GameLogicRandomValueReal(-radius, radius);
			aside.x = off * c;
			aside.y = s * off;
		}
		// the speed: 0.8 of it up to 0.8 of the reach, all of it at the reach; at least 0.2 s on the way
		const Real dist = sqrtf(dx * dx + dy * dy);
		const Real part = reach > 0.0f ? dist / reach : 1.0f;
		const Real speed = (Real)GameLogicRandomValue((Int)d->m_minVelocity, (Int)d->m_maxVelocity) * (part >= 0.8f ? (part <= 1.0f ? part : 1.0f) : 0.8f);
		const Real time = speed > 0.0f && dist / speed >= 0.2f ? dist / speed : 0.2f;
		Coord3D v;
		v.x = dx / time;
		v.y = dy / time;
		v.z = (time * gravity) * 0.5f + dz / time;

		// 0x6FC2C0: the ObjectMap's object in its place
		if (!isProp(victim))
			for (const auto &kv : d->m_objectMap)
				if (victim->getTemplate()->getName().compareNoCase(kv.first) == 0)
				{
					if (const ThingTemplate *made = TheThingFactory->findTemplate(kv.second))
						if (Object *rep = TheThingFactory->newObject(made, victim->getTeam()))
						{
							rep->setTransformMatrix(victim->getTransformMatrix());
							if (lift)
								lift->takeLifted(id, FALSE);
							TheGameLogic->destroyObject(victim);
							victim = rep;
						}
					break;
				}
		const Bool flies = isProp(victim) && RA3DynamicsUpdate::of(victim) != nullptr;
		if (lift)
			lift->takeLifted(victim->getID(), !flies);
		if (flies)
			RA3DynamicsUpdate::of(victim)->launch(v, gravity, caster->getID());
		else if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DYNAMICS_OLD")))
		{
			// (7F3F60, E1) the pieces fly from where it hangs, the object stays there
			if (RA3DrawableExtension::s_dynamicsFling != nullptr && victim->getDrawable() != nullptr)
				RA3DrawableExtension::s_dynamicsFling(victim->getDrawable(), v);
		}
		else if (victim->getID() != id)
		{
			// CSE_RA3_DYNAMICS_OLD=1: it lies below
			Coord3D down = *victim->getPosition();
			down.z = TheTerrainLogic->getGroundHeight(down.x, down.y);
			victim->setPosition(&down);
		}
	}
}

/// (7F3F60 without a place, E2) each one that lives let go, as it is; a FLINGABLE_PROP too, thrown with no speed (922B00)
void RA3FlingStoredSpecialPower::dropAll()
{
	RA3AddToLiftSpecialPower *store = storePower();
	if (store == nullptr)
		return;
	std::vector<ObjectID> ids;
	store->takeStored(ids);
	RA3LiftObjectUpdate *lift = RA3LiftObjectUpdate::ofLink(getObject(), getRA3FlingStoredSpecialPowerModuleData()->m_liftLinkId);
	const Int flingable = RA3GameObjectTemplate::kindOfBit("FLINGABLE_PROP");
	for (const ObjectID id : ids)
	{
		Object *held = TheGameLogic->findObjectByID(id);
		if (held == nullptr || held->isEffectivelyDead())
			continue;
		RA3DynamicsUpdate *body = flingable >= 0 && RA3GameObjectTemplate::of(held->getTemplate()).hasKindOfBit(flingable) ? RA3DynamicsUpdate::of(held) : nullptr;
		if (lift != nullptr)
			lift->takeLifted(id, body == nullptr);
		if (body != nullptr)
		{
			Coord3D still;
			still.zero();
			body->launch(still, 240.0f, getObject()->getID());
		}
	}
}

void RA3FlingStoredSpecialPower::letFall()
{
	RA3SpecialPowerModule::doSpecialPower(0);
	dropAll();
}

void RA3FlingStoredSpecialPower::doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions)
{
	if (RA3AddToLiftSpecialPower::ownSteps() && obj != nullptr)		// (7F89E0)
	{
		RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
		flingAllTo(*obj->getPosition());
		return;
	}
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	flingAllTo(obj ? *obj->getPosition() : *getObject()->getPosition());
}

void RA3FlingStoredSpecialPower::doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions)
{
	if (RA3AddToLiftSpecialPower::ownSteps())		// (7F89B0, 7F8980)
	{
		if (loc == nullptr)
		{
			letFall();
			return;
		}
		const Coord3D at = *loc;
		RA3SpecialPowerModule::doSpecialPowerAtLocation(&at, angle, commandOptions);
		flingAllTo(at);
		return;
	}
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
	flingAllTo(loc ? *loc : *getObject()->getPosition());
}

void RA3FlingStoredSpecialPower::crc(Xfer *xfer) { RA3SpecialPowerModule::crc(xfer); }
void RA3FlingStoredSpecialPower::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3SpecialPowerModule::xfer(xfer);
}
void RA3FlingStoredSpecialPower::loadPostProcess() { RA3SpecialPowerModule::loadPostProcess(); }

