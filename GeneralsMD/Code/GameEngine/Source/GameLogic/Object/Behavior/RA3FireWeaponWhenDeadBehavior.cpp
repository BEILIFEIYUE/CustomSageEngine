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

// RA3FireWeaponWhenDeadBehavior.cpp -- 1:1 module for FireWeaponWhenDeadBehavior.xsd

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/RandomValue.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
Bool ra3DeathWeaponChanceOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DEATHWEAPON_CHANCE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (7A0C90 E2) the killer that fires and the target at the destination only have to exist, dying ones too; the ground's height is for
/// the shot at the object's own place alone. CSE_RA3_DEATHWEAPON_LIVE_OLD=1: both alive, the height for either shot, as before
Bool ra3DeathWeaponLiveOnly()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DEATHWEAPON_LIVE_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (v != nullptr && v[0] == '1');
}
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponWhenDeadBehaviorModuleData::parseFireChance(INI *ini, void *, void *store, const void *)
{
	std::pair<Int, DeathTypeFlags> entry;
	entry.first = INI::scanInt(ini->getNextToken());
	entry.second = DEATH_TYPE_FLAGS_ALL;
	INI::parseDeathTypeFlags(ini, nullptr, &entry.second, nullptr);
	static_cast<std::vector<std::pair<Int, DeathTypeFlags> > *>(store)->push_back(entry);
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponWhenDeadBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	static const FieldParse dataFieldParse[] =
	{
		{ "StartsActive",       INI::parseBool,              nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_initiallyActive) },
		{ "DeathWeapon",        INI::parseWeaponTemplate,    nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_deathWeapon) },
		{ "AtDestination",      INI::parseBool,              nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_atDestination) },
		{ "RA3AtDestination",   INI::parseBool,              nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_atDestination) },
		{ "KillerIsSource",     INI::parseBool,              nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_killerIsSource) },
		{ "RA3KillerIsSource",  INI::parseBool,              nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_killerIsSource) },
		{ "FireAtGround",       INI::parseBool,              nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_fireAtGround) },
		{ "RA3FireAtGround",    INI::parseBool,              nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_fireAtGround) },
		{ "FocusFireKindOf",    KindOfMaskType::parseFromINI, nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_focusFireKindOf) },
		{ "RA3FocusFireKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_focusFireKindOf) },
		{ "FireChance",         RA3FireWeaponWhenDeadBehaviorModuleData::parseFireChance, nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_fireChance) },
		{ "RA3FireChance",      RA3FireWeaponWhenDeadBehaviorModuleData::parseFireChance, nullptr, offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_fireChance) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	BehaviorModuleData::buildFieldParse(p);
	p.add(dataFieldParse);
	p.add(RA3UpgradeMuxData::getFieldParse(), offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_upgradeMuxData));
	p.add(RA3DieMuxData::getFieldParse(), offsetof(RA3FireWeaponWhenDeadBehaviorModuleData, m_dieMuxData));
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponWhenDeadBehavior::RA3FireWeaponWhenDeadBehavior(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData)
{
	if (getRA3FireWeaponWhenDeadBehaviorModuleData()->m_initiallyActive)
		giveSelfUpgrade();
}

//-------------------------------------------------------------------------------------------------
RA3FireWeaponWhenDeadBehavior::~RA3FireWeaponWhenDeadBehavior()
{
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponWhenDeadBehavior::aimAt( Object *obj, ObjectID target )
{
	static const NameKeyType key = NAMEKEY("RA3FireWeaponWhenDeadBehavior");
	for (BehaviorModule **module = obj->getBehaviorModules(); *module != nullptr; ++module)
		if ((*module)->getModuleNameKey() == key)
		{
			static_cast<RA3FireWeaponWhenDeadBehavior *>(*module)->m_target = target;
			return;
		}
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponWhenDeadBehavior::onDie(const DamageInfo *damageInfo)
{
	const RA3FireWeaponWhenDeadBehaviorModuleData *d = getRA3FireWeaponWhenDeadBehaviorModuleData();
	Object *obj = getObject();

	if (!isUpgradeActive())
		return;

	if (!d->m_dieMuxData.isDieApplicable(obj, damageInfo))
		return;

	if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	if (!ra3DeathWeaponLiveOnly() && RA3WeaponStatuses::isOn(obj, "BUILD_BEING_CANCELED"))	// (7A0C90 E2)
		return;

	RA3UpgradeMaskType activation, conflicting;
	getUpgradeActivationMasks(activation, conflicting);

	if (RA3ObjectExtension::completedUpgrades(obj).testForAny(conflicting))
		return;
	if (obj->getControllingPlayer() && RA3Player::techManagerOf(obj->getControllingPlayer()) &&
	    RA3Player::techManagerOf(obj->getControllingPlayer())->getCompletedUpgradeMask().testForAny(conflicting))
		return;

	if (!d->m_deathWeapon)
		return;

	if (!d->m_fireChance.empty() && ra3DeathWeaponChanceOn())
	{
		const Int draw = GameLogicRandomValue(1, 100);
		const std::pair<Int, DeathTypeFlags> *taken = nullptr;
		for (const std::pair<Int, DeathTypeFlags> &e : d->m_fireChance)
			if (getDeathTypeFlag(e.second, damageInfo->in.m_deathType))
			{
				taken = &e;
				break;
			}
		if (taken == nullptr || draw > taken->first)
			return;
	}

	const Object *source = obj;
	if (d->m_killerIsSource && damageInfo)
		if (const Object *killer = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
			if (!ra3DeathWeaponLiveOnly() || !killer->isEffectivelyDead())
				source = killer;

	const Coord3D *at = obj->getPosition();
	Object *focus = nullptr;
	if (d->m_atDestination)
	{
		ObjectID storedTarget = INVALID_ID;
		Bool hasDest = FALSE;
		if (const RA3BezierProjectileUpdate *bp = RA3BezierProjectileUpdate::of(obj))
		{
			at = &bp->getRA3Destination();
			storedTarget = bp->getRA3StoredTarget();
			hasDest = TRUE;
		}
		else if (const RA3ProjectileUpdate *pu = RA3ProjectileUpdate::of(obj))
		{
			at = &pu->getRA3Destination();
			storedTarget = pu->getRA3StoredTarget();
			hasDest = TRUE;
		}
		if (hasDest)
		{
			const Bool focusOld = CSE_LOGIC_ENV("CSE_RA3_FOCUSFIRE_OLD") && CSE_LOGIC_ENV("CSE_RA3_FOCUSFIRE_OLD")[0] == '1';
			if (!focusOld && d->m_focusFireKindOf.any() && ra3V4AimOn())
				if (Object *t = TheGameLogic->findObjectByID(storedTarget))
					if ((!ra3DeathWeaponLiveOnly() || !t->isEffectivelyDead()) && t->getTemplate()->isAnyKindOf(d->m_focusFireKindOf))
						focus = t;
		}
	}

	Coord3D groundPos;
	if (d->m_fireAtGround && (!d->m_atDestination || ra3DeathWeaponLiveOnly()) && TheTerrainLogic && RA3Pathfinder::ra3Rules4Game() &&
	    !(CSE_LOGIC_ENV("CSE_RAU_BEHAVIORS_XSD_OLD") && CSE_LOGIC_ENV("CSE_RAU_BEHAVIORS_XSD_OLD")[0] == '1'))
	{
		groundPos = *at;
		Real waterZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(groundPos.x, groundPos.y, &waterZ))
			groundPos.z = waterZ;
		else
			groundPos.z = TheTerrainLogic->getGroundHeight(groundPos.x, groundPos.y);
		at = &groundPos;
	}

	static const bool logEffects = getenv("CSE_RA3_EFFECTS") && getenv("CSE_RA3_EFFECTS")[0] == '1';
	if (logEffects)
		fprintf(stderr, "[ra3effects] frame %u %s %u dies: %s at %.1f %.1f %.1f\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), d->m_deathWeapon->getName().str(), at->x, at->y, at->z);

	if (d->m_atDestination)
	{
		Weapon *w = TheWeaponStore->allocateNewWeapon(d->m_deathWeapon, PRIMARY_WEAPON);
		RA3Weapon::orNone(w).ra3SetTemp();
		w->loadAmmoNow(source);
		if (focus != nullptr)
			w->forceFireWeaponAt(source, focus);
		else
			w->forceFireWeapon(source, at);
		deleteInstance(w);
	}
	else if (Object *target = m_target != INVALID_ID ? TheGameLogic->findObjectByID(m_target) : nullptr)
	{
		// (7A10F5 names the bridge's part in the request for the place, 79F9F0 fires it as any shot, no warhead, and 75A692 puts the part's place for the
		// one asked, E2) a shot at that part: its blast is round the part, not round the one that dies
		TheRA3WeaponStore->createAndForceFireTempWeapon(d->m_deathWeapon, source, target);
	}
	else
	{
		TheWeaponStore->createAndFireTempWeapon(d->m_deathWeapon, source, at);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponWhenDeadBehavior::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
	RA3UpgradeMux::upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponWhenDeadBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;		// 2: its target
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);
	RA3UpgradeMux::upgradeMuxXfer(xfer);
	if (version >= 2)
		xfer->xferObjectID(&m_target);
}

//-------------------------------------------------------------------------------------------------
void RA3FireWeaponWhenDeadBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
	RA3UpgradeMux::upgradeMuxLoadPostProcess();
}
