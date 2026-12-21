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

// RA3GrapplingHookUpdate.cpp -- the Apocalypse tank's harpoon (RA3GrapplingHookUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "Common/DrawModule.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

static void parseGrappleFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

static Bool ra3HarpoonKeepAliveOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HARPOON_KEEPALIVE_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "PullRate", INI::parseReal, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_pullRate) },
		{ "SingleFireWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_singleFire) },
		{ "ContinuousFireWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_continuousFire) },
		{ "ContinuousFireWeaponDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_continuousDelay) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_requiredStatus) },
		{ "KeepAliveFilter", parseGrappleFilter, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_keepAliveFilter) },
		{ "MinBounceDelay", INI::parseReal, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_minBounceDelay) },
		{ "MaxBounceDelay", INI::parseReal, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_maxBounceDelay) },
		{ "BouncePercentage", INI::parseReal, nullptr, offsetof(RA3GrapplingHookUpdateModuleData, m_bouncePercentage) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3GrapplingHookUpdate::RA3GrapplingHookUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_victim(INVALID_ID), m_arrived(FALSE), m_nextGrind(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3GrapplingHookUpdate::~RA3GrapplingHookUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3GrapplingHookUpdate *RA3GrapplingHookUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3GrapplingHookUpdate");
	return obj ? static_cast<RA3GrapplingHookUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3GrapplingHookUpdate::allowed() const
{
	const RA3GrapplingHookUpdateModuleData *d = getRA3GrapplingHookUpdateModuleData();
	if (getObject()->isEffectivelyDead())
		return FALSE;
	if (d->m_requiredStatus.empty())
		return TRUE;
	for (const AsciiString &st : d->m_requiredStatus)
		if (RA3WeaponStatuses::isOn(getObject(), st.str()))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (test4) the harpoon's line (the Apocalypse tank's LaserDraw of LaserStateID 1: the original's red line and green
	* magnetic beam f5608-5740): lit from the hook to the victim while it holds it (its weapon has no ActivateLaserNugget:
	* GrapplingHookUpdate keeps it), out when it lets go. Draw only. GGC_RA3_HARPOON_BEAM=0: none */
static WeaponSlotType harpoonWeaponSlot( const Object *obj )
{
	if (obj != nullptr)
		for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
			if (obj->getRA3SlotIdOf((WeaponSlotType)i) == 2)
				return (WeaponSlotType)i;
	return SECONDARY_WEAPON;
}

static void harpoonBeam( Object *obj, Object *victim, Bool on )
{
	static const Bool beam = !getenv("GGC_RA3_HARPOON_BEAM") || getenv("GGC_RA3_HARPOON_BEAM")[0] != '0';
	Drawable *draw = obj ? obj->getDrawable() : nullptr;
	if (!beam || !draw)
		return;
	const char *harpoonOld = GGC_LOGIC_ENV("GGC_RA3_HARPOON_FX_OLD");
	const Bool harpoonFix = !(harpoonOld != nullptr && harpoonOld[0] == '1') &&
		TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game();
	WeaponSlotType slot = PRIMARY_WEAPON;
	if (harpoonFix)
		slot = harpoonWeaponSlot(obj);
	else
		obj->getCurrentWeapon(&slot);
	const Coord3D at = victim ? *victim->getPosition() : *obj->getPosition();
	const UnsignedInt frames = on ? 0x7FFFFFFFu : (harpoonFix ? 0u : 1u);
	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
			li->activateLaser(1, slot, on && victim ? victim->getID() : INVALID_ID, at, frames, 0);
}

static void fireHarpoonGrindWeapon( const WeaponTemplate *wt, Object *obj, Object *victim )
{
	if (!wt || !obj || !victim)
		return;
	const char *harpoonOld = GGC_LOGIC_ENV("GGC_RA3_HARPOON_FX_OLD");
	const Bool harpoonFix = !(harpoonOld != nullptr && harpoonOld[0] == '1') &&
		TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game();
	Int *firing = Drawable::ra3FiringSlot();
	if (harpoonFix)
	{
		firing[0] = 2; // SECONDARY_WEAPON (FX_Harpoon grinder mouth bone)
		firing[1] = 0;
		firing[2] = (Int)obj->getID();
	}
	TheWeaponStore->createAndForceFireTempWeapon(wt, obj, victim);
	if (harpoonFix)
		firing[0] = -1;
}

//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::hook( Object *victim )
{
	if (!victim || victim == getObject() || victim->isEffectivelyDead() || !allowed() || m_victim != INVALID_ID)
		return;
	if (victim->isKindOf(KINDOF_STRUCTURE) || victim->isKindOf(KINDOF_IMMOBILE))
		return;
	m_victim = victim->getID();
	m_arrived = FALSE;
	m_nextVisualBounce = 0;
	victim->setDisabled(DISABLED_HELD);
	// (R11.1 (2)) Red Alert 3's statuses for it: the vehicle IS_BEING_DRAGGED (it cannot pack or unpack), the tank
	// GRAPPLE_UPDATE_ACTIVE
	RA3WeaponStatuses::setByEngine(victim, "IS_BEING_DRAGGED", TRUE);
	RA3WeaponStatuses::setByEngine(getObject(), "GRAPPLE_UPDATE_ACTIVE", TRUE);
	const char *harpoonOld = GGC_LOGIC_ENV("GGC_RA3_HARPOON_FX_OLD");
	if (!(harpoonOld != nullptr && harpoonOld[0] == '1') && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game())
		getObject()->setModelConditionState(MODELCONDITION_WEAPONSTATE_ONE);
	if (AIUpdateInterface *ai = victim->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	harpoonBeam(getObject(), victim, TRUE);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::release( Object *victim )
{
	if (victim)
	{
		victim->clearDisabled(DISABLED_HELD);
		RA3WeaponStatuses::setByEngine(victim, "IS_BEING_DRAGGED", FALSE);
	}
	if (m_victim != INVALID_ID)
	{
		RA3WeaponStatuses::setByEngine(getObject(), "GRAPPLE_UPDATE_ACTIVE", FALSE);
		const char *harpoonOld = GGC_LOGIC_ENV("GGC_RA3_HARPOON_FX_OLD");
		if (!(harpoonOld != nullptr && harpoonOld[0] == '1') && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game())
			getObject()->clearModelConditionState(MODELCONDITION_WEAPONSTATE_ONE);
		harpoonBeam(getObject(), victim, FALSE);
	}
	m_victim = INVALID_ID;
	m_arrived = FALSE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3GrapplingHookUpdate::update()
{
	const RA3GrapplingHookUpdateModuleData *d = getRA3GrapplingHookUpdateModuleData();
	Object *obj = getObject();
	Object *victim = TheGameLogic->findObjectByID(m_victim);
	if (!victim || victim->isEffectivelyDead() || !allowed())
	{
		release(victim);
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const Coord3D *me = obj->getPosition();
	Coord3D pos = *victim->getPosition();
	const Real dx = me->x - pos.x, dy = me->y - pos.y;
	const Real dist = sqrtf(dx * dx + dy * dy);
	const Real contact = obj->getGeometryInfo().getBoundingCircleRadius() + victim->getGeometryInfo().getBoundingCircleRadius();
	if (!m_arrived)
	{
		// pulled in at PullRate a second
		const Real step = d->m_pullRate / LOGICFRAMES_PER_SECOND;
		if (dist - step > contact)
		{
			pos.x += dx / dist * step;
			pos.y += dy / dist * step;
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			victim->setPosition(&pos);
			// OpenCNC (rules 4, Phase 1B-2: GrapplingHookUpdate visual bounce timer 0x73CA90, client-only 0-CRC)
			if (ra3HarpoonKeepAliveOn() && d->m_bouncePercentage > 0.0f && d->m_maxBounceDelay > 0.0f &&
				victim->getDrawable() != nullptr && now >= m_nextVisualBounce)
			{
				const Real delaySec = GameClientRandomValueReal(d->m_minBounceDelay, d->m_maxBounceDelay);
				const UnsignedInt delayFrames = (UnsignedInt)(delaySec * LOGICFRAMES_PER_SECOND);
				m_nextVisualBounce = now + (delayFrames > 0 ? delayFrames : 1u);
			}
			return UPDATE_SLEEP_NONE;
		}
		// OpenCNC (rules 4, Phase 1B-2: GrapplingHookUpdate arrival 0x7CD250, E1/E2)
		if (ra3HarpoonKeepAliveOn())
		{
			if (d->m_keepAliveFilter.isSet() && !d->m_keepAliveFilter.matches(victim, obj))
			{
				release(victim);
				return UPDATE_SLEEP_FOREVER;
			}
			m_arrived = TRUE;
			if (d->m_singleFire && obj->getCrusherLevel() > victim->getCrushableLevel())
				fireHarpoonGrindWeapon(d->m_singleFire, obj, victim);
			m_nextGrind = now;
		}
		else
		{
			m_arrived = TRUE;
			if (d->m_singleFire)
				fireHarpoonGrindWeapon(d->m_singleFire, obj, victim);
			m_nextGrind = now;
		}
	}
	else if (ra3HarpoonKeepAliveOn() && d->m_bouncePercentage > 0.0f && d->m_maxBounceDelay > 0.0f &&
		victim->getDrawable() != nullptr && now >= m_nextVisualBounce)
	{
		const Real delaySec = GameClientRandomValueReal(d->m_minBounceDelay, d->m_maxBounceDelay);
		const UnsignedInt delayFrames = (UnsignedInt)(delaySec * LOGICFRAMES_PER_SECOND);
		m_nextVisualBounce = now + (delayFrames > 0 ? delayFrames : 1u);
	}
	if (d->m_continuousFire && now >= m_nextGrind)
	{
		fireHarpoonGrindWeapon(d->m_continuousFire, obj, victim);
		m_nextGrind = now + (d->m_continuousDelay > 0 ? d->m_continuousDelay : 1);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::onDelete()
{
	release(TheGameLogic->findObjectByID(m_victim));
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_victim );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the one hooked, whether it is in, the next grind */
//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_victim );
	xfer->xferBool( &m_arrived );
	xfer->xferUnsignedInt( &m_nextGrind );
}

//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
