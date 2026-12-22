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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: FireWeaponWhenDeadBehavior.cpp ///////////////////////////////////////////////////////////////////////
// Author:
// Desc:
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#define DEFINE_SLOWDEATHPHASE_NAMES

#include "Common/LogicSwitch.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/INI.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "Common/Player.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/DumbProjectileBehavior.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/AIPathfind.h"	// OpenCNC (E128 12-01, NBM-15): Pathfinder::ra3Rules4Game


//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E128 12-01, NBM-15) "RA3FireChance = <percentage> <deaths, as DeathTypes>" */
//-------------------------------------------------------------------------------------------------
void FireWeaponWhenDeadBehaviorModuleData::parseRA3FireChance( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
{
	std::pair<Int, DeathTypeFlags> entry;
	entry.first = INI::scanInt(ini->getNextToken());
	entry.second = DEATH_TYPE_FLAGS_ALL;
	INI::parseDeathTypeFlags(ini, nullptr, &entry.second, nullptr);
	static_cast< std::vector< std::pair<Int, DeathTypeFlags> > * >(store)->push_back(entry);
}

/// OpenCNC (rules 4, E128 12-01, NBM-15) the chances read: not GGC_RA3_DEATHWEAPON_CHANCE_OLD=1
static Bool ra3DeathWeaponChanceOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEATHWEAPON_CHANCE_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

const Int MAX_IDX = 32;

const Real BEGIN_MIDPOINT_RATIO = 0.35f;
const Real END_MIDPOINT_RATIO = 0.65f;


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
FireWeaponWhenDeadBehavior::FireWeaponWhenDeadBehavior( Thing *thing, const ModuleData* moduleData ) :
	BehaviorModule( thing, moduleData )
{
	if (getFireWeaponWhenDeadBehaviorModuleData()->m_initiallyActive)
	{
		giveSelfUpgrade();
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
FireWeaponWhenDeadBehavior::~FireWeaponWhenDeadBehavior()
{
}

//-------------------------------------------------------------------------------------------------
/** The die callback. */
//-------------------------------------------------------------------------------------------------
void FireWeaponWhenDeadBehavior::onDie( const DamageInfo *damageInfo )
{
	const FireWeaponWhenDeadBehaviorModuleData* d = getFireWeaponWhenDeadBehaviorModuleData();
	Object *obj = getObject();

	if (!isUpgradeActive())
		return;

	// right type?
	if (!d->m_dieMuxData.isDieApplicable(getObject(), damageInfo))
		return;

	// This will never apply until built.  Otherwise canceling construction sets it off, and killing
	// a one hitpoint one percent building will too.
	if( obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return;


	UpgradeMaskType activation, conflicting;
	getUpgradeActivationMasks( activation, conflicting );

	if( obj->getObjectCompletedUpgradeMask().testForAny( conflicting ) )
	{
		return;
	}
	if( obj->getControllingPlayer() && obj->getControllingPlayer()->getCompletedUpgradeMask().testForAny( conflicting ) )
	{
		return;
	}

	if (d->m_deathWeapon)
	{
		// OpenCNC (rules 4, E128 12-01, NBM-15; 7A0C90, E1) WeaponFireProbability: one draw 1..100 (Rand_rangeInt), then the first
		// entry whose deaths take this death (the original tests its DieMux with that entry's DeathType: the rest of it has passed
		// above); fired only when the draw is at most its percentage; none takes it: not fired. GGC_RA3_DEATHWEAPON_CHANCE_OLD=1:
		// always fired, no draw (as before)
		if (!d->m_ra3FireChance.empty() && ra3DeathWeaponChanceOn())
		{
			const Int draw = GameLogicRandomValue(1, 100);
			const std::pair<Int, DeathTypeFlags> *taken = nullptr;
			for (const std::pair<Int, DeathTypeFlags> &e : d->m_ra3FireChance)
				if (getDeathTypeFlag(e.second, damageInfo->in.m_deathType))
				{
					taken = &e;
					break;
				}
			if (taken == nullptr || draw > taken->first)
				return;
		}
		// OpenCNC (Red Alert 3, R5.11): fired by its killer (a catalyst chain), at where a projectile was going (the V4's MIRV:
		// its rockets from where it bursts onto its target)
		const Object *source = obj;
		if (d->m_ra3KillerIsSource && damageInfo)
			if (const Object *killer = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
				if (!killer->isEffectivelyDead())
					source = killer;
		const Coord3D *at = obj->getPosition();
		Object *focus = nullptr;
		if (d->m_ra3AtDestination)
		{
			ObjectID storedTarget = INVALID_ID;
			Bool hasDest = FALSE;
			if (const RA3BezierProjectileUpdate *bp = RA3BezierProjectileUpdate::of(obj))
			{
				at = &bp->getRA3Destination();
				storedTarget = bp->getRA3StoredTarget();
				hasDest = TRUE;
			}
			else
			{
				static const NameKeyType key = NAMEKEY("DumbProjectileBehavior");
				if (const DumbProjectileBehavior *dp = static_cast<const DumbProjectileBehavior *>(obj->findUpdateModule(key)))
				{
					at = &dp->getRA3Destination();
					storedTarget = dp->getRA3StoredTarget();
					hasDest = TRUE;
				}
			}
			if (hasDest)
			{
				// OpenCNC (rules 4, round 26 D S-7, E1: 7A0C90 3308-3346 + fd26.asm 7A0F31-7A0F37) FocusFireKindOfFlag: the
				// stored target alive and of one of its kinds -> at it, as the victim; else at the destination.
				const Bool focusOld = GGC_LOGIC_ENV("GGC_RA3_FOCUSFIRE_OLD") && GGC_LOGIC_ENV("GGC_RA3_FOCUSFIRE_OLD")[0] == '1';
				if (!focusOld && d->m_ra3FocusFireKindOf.any() && ra3V4AimOn())
					if (Object *t = TheGameLogic->findObjectByID(storedTarget))
						if (!t->isEffectivelyDead() && t->getTemplate()->isAnyKindOf(d->m_ra3FocusFireKindOf))
							focus = t;
			}
		}
		Coord3D groundPos;
		if (d->m_ra3FireAtGround && TheTerrainLogic && Pathfinder::ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1'))
		{
			groundPos = *at;
			Real waterZ = 0.0f;
			if (TheTerrainLogic->isUnderwater(groundPos.x, groundPos.y, &waterZ))
				groundPos.z = waterZ;
			else
				groundPos.z = TheTerrainLogic->getGroundHeight(groundPos.x, groundPos.y);
			at = &groundPos;
		}
		// (GGC_RA3_EFFECTS=1: each in the log)
		static const bool logEffects = getenv("GGC_RA3_EFFECTS") && getenv("GGC_RA3_EFFECTS")[0] == '1';
		if (logEffects)
			fprintf(stderr, "[ra3effects] frame %u %s %u dies: %s at %.1f %.1f %.1f\n", TheGameLogic->getFrame(),
				obj->getTemplate()->getName().str(), (unsigned)obj->getID(), d->m_deathWeapon->getName().str(), at->x, at->y, at->z);
		// fire the default weapon; (OpenCNC) on to where a projectile was going: whatever the weapon's range
		if (d->m_ra3AtDestination)
		{
			Weapon *w = TheWeaponStore->allocateNewWeapon(d->m_deathWeapon, PRIMARY_WEAPON);
			w->ra3SetTemp();	// OpenCNC (rules 4, E222 12-12, 10'-b TW1) a death weapon: temporary (Weapon::ra3TempDrawsOn)
			w->loadAmmoNow(source);
			if (focus != nullptr)
				w->forceFireWeaponAt(source, focus);	// (S-7) at the focus target, as the victim
			else
				w->forceFireWeapon(source, at);
			deleteInstance(w);
		}
		else
		  TheWeaponStore->createAndFireTempWeapon(d->m_deathWeapon, source, at);
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void FireWeaponWhenDeadBehavior::crc( Xfer *xfer )
{

	// extend base class
	BehaviorModule::crc( xfer );

	// extend upgrade mux
	UpgradeMux::upgradeMuxCRC( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void FireWeaponWhenDeadBehavior::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	BehaviorModule::xfer( xfer );

	// extend upgrade mux
	UpgradeMux::upgradeMuxXfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void FireWeaponWhenDeadBehavior::loadPostProcess()
{

	// extend base class
	BehaviorModule::loadPostProcess();

	// extend upgrade mux
	UpgradeMux::upgradeMuxLoadPostProcess();

}
