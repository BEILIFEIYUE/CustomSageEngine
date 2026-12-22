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

#include "GameLogic/Module/RA3FlingStoredSpecialPower.h"
#include "GameLogic/Module/RA3ChronoSpecialPower.h"
#include "GameLogic/Module/RA3FlungUpdate.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"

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

void RA3FlingStoredSpecialPower::flingAllTo(const Coord3D &targetPos)
{
	const RA3FlingStoredSpecialPowerModuleData *d = getRA3FlingStoredSpecialPowerModuleData();
	Object *caster = getObject();
	if (!caster || caster->isEffectivelyDead())
		return;
	RA3LiftObjectUpdate *liftMod = RA3LiftObjectUpdate::ofLink(caster, d->m_liftLinkId);
	if (!liftMod)
		return;
	std::vector<ObjectID> ids;
	liftMod->takeAllLifted(ids);
	const Real loV = std::min(d->m_minVelocity, d->m_maxVelocity);
	const Real hiV = std::max(d->m_minVelocity, d->m_maxVelocity);

	for (ObjectID id : ids)
	{
		Object *victim = TheGameLogic->findObjectByID(id);
		if (!victim || victim->isEffectivelyDead())
			continue;

		// RAU 0x006FC2C0: optional <ObjectMap Source="..." Target="..."/> replacement before flinging
		const AsciiString &curName = victim->getTemplate()->getName();
		for (const auto &kv : d->m_objectMap)
		{
			if (curName.compareNoCase(kv.first) == 0)
			{
				if (const ThingTemplate *repTmpl = TheThingFactory->findTemplate(kv.second))
				{
					Team *tm = victim->getTeam();
					const Coord3D oldPos = *victim->getPosition();
					const Real oldOri = victim->getOrientation();
					const Real hpRatio = victim->getBodyModule() && victim->getBodyModule()->getMaxHealth() > 0.0f
						? (victim->getBodyModule()->getHealth() / victim->getBodyModule()->getMaxHealth())
						: 1.0f;
					const Real oldPurchasePrice = victim->getRA3PurchasePrice();
					Object *rep = TheThingFactory->newObject(repTmpl, tm);
					if (rep)
					{
						if (Object::ra3PurchasePriceOn())
							rep->setRA3PurchasePrice(oldPurchasePrice);
						rep->setPosition(&oldPos);
						rep->setOrientation(oldOri);
						if (BodyModuleInterface *rb = rep->getBodyModule())
							rb->internalChangeHealth((hpRatio - 1.0f) * rb->getMaxHealth());
						TheGameLogic->destroyObject(victim);
						victim = rep;
					}
				}
				break;
			}
		}

		// RAU 0x007F3F60: compute ballistic velocity toward targetPos with random speed in [MinimumVelocity, MaximumVelocity]
		const Real rawSpeed = loV < hiV ? GameLogicRandomValueReal(loV, hiV) : loV;
		const Real frameSpeed = std::max(5.0f, rawSpeed / (Real)LOGICFRAMES_PER_SECOND);
		RA3WeaponStatuses::set(victim, "FLUNG_INTO_AIR", TRUE);
		if (RA3PhysicsBehavior *phys = RA3PhysicsBehavior::of(victim))
		{
			phys->ra3SetReleaseHeldOnLand();
			if (!phys->ra3LaunchCurve(targetPos, 40.0f, frameSpeed, caster, nullptr))
			{
				Coord3D vel;
				vel.x = targetPos.x - victim->getPosition()->x;
				vel.y = targetPos.y - victim->getPosition()->y;
				const Real dist = std::max(1.0f, sqrtf(vel.x * vel.x + vel.y * vel.y));
				vel.x = vel.x / dist * frameSpeed;
				vel.y = vel.y / dist * frameSpeed;
				vel.z = 8.0f;
				phys->ra3LaunchWithVelocity(vel, caster, nullptr, TRUE);
			}
		}
		else
		{
			Coord3D land = targetPos;
			land.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(land.x, land.y) : land.z;
			if (TheTerrainLogic && Pathfinder::ra3LandingSurfaceKillOn())
			{
				Real waterZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(land.x, land.y, &waterZ) && waterZ > land.z)
					land.z = waterZ;
			}
			victim->setPosition(&land);
			if (TheAI && !victim->isEffectivelyDead())
				TheAI->pathfinder()->ra3CheckLandingSurfaceOrKill(victim, caster ? caster->getID() : INVALID_ID, TRUE);
		}
	}
}

void RA3FlingStoredSpecialPower::doSpecialPower(UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPower(commandOptions);
	flingAllTo(*getObject()->getPosition());
}

void RA3FlingStoredSpecialPower::doSpecialPowerAtObject(Object *obj, UnsignedInt commandOptions)
{
	if (getObject()->isDisabled())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
	flingAllTo(obj ? *obj->getPosition() : *getObject()->getPosition());
}

void RA3FlingStoredSpecialPower::doSpecialPowerAtLocation(const Coord3D *loc, Real angle, UnsignedInt commandOptions)
{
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

