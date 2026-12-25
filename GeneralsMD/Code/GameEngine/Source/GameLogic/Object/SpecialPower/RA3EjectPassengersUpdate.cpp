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

// RA3EjectPassengersUpdate.cpp -- Red Alert 3's EjectPassengersSpecialAbilityUpdate (RA3EjectPassengersUpdate.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/SageSettings/SageUnitAISettings.h"


#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3RunOffMapBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (the BUSY package, B4) parseAbilityOptions, optParseOn
#include "GameLogic/Object.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"	// OpenCNC (rules 4, E179 12-06, M-13's rest) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E179 12-06, the command give-back package: M-13's rest; claude_docs/pkg_cmdrestore_1206.md) with Options'
	RECONSTITUTE_STORED_COMMAND (bit 26: the Century bomber's and the Soviet support bomber's untargeted drops; the man-cannon has none)
	the transport's command is kept as the ability starts (the family's 0x55: 76D500) and given back at its normal end, the last one
	out (773E10 -> 76D5D0); the original runs this module on the family's machine (its vtable's slot 27 = the base's 7BBFD0, E2).
	STAND-IN: ours does not put the transport in the ability's state meanwhile (it flies on); the give-back in the frame of the last
	one out. GGC_RA3_EJECT_RESTORE_OLD=1: nothing kept, as before */
//-------------------------------------------------------------------------------------------------
static Bool ra3EjectRestore( const RA3EjectPassengersUpdateModuleData *d )
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_EJECT_RESTORE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') && RA3SpecialAbilityUpdate::optParseOn() &&
		((d->m_abilityOptions[0] >> 26) & 1u) != 0;
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_specialPowerTemplate) },
		{ "StartAbilityRange", INI::parseReal, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_startAbilityRange) },
		{ "TimePerPassenger", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_timePerPassenger) },
		{ "Speed", INI::parseReal, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_speed) },
		{ "Height", INI::parseReal, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_height) },
		{ "ApexHeight", INI::parseReal, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_apexHeight) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_radius) },
		{ "EjectionFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_ejectionFX) },
		{ "EjectionBoneName", INI::parseAsciiString, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_ejectionBoneName) },
		{ "EjectionBoneOffset", INI::parseCoord3D, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_ejectionBoneOffset) },
		{ "RunOffMapWhenDone", INI::parseBool, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_runOffMapWhenDone) },
		{ "IgnoreTargetLocation", INI::parseBool, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_ignoreTargetLocation) },
		{ "AbilityOptions", RA3SpecialAbilityUpdateModuleData::parseAbilityOptions, nullptr, offsetof(RA3EjectPassengersUpdateModuleData, m_abilityOptions) },	// (the BUSY package, B4)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

namespace
{
struct OrphanedFlight
{
	ObjectID passengerId = INVALID_ID;
	ObjectID launcherId = INVALID_ID;
	UnsignedInt landFrame = 0;
	Coord3D landPos = {0.0f, 0.0f, 0.0f};
	Coord3D fromPos = {0.0f, 0.0f, 0.0f};
	UnsignedInt startFrame = 0;
	UnsignedInt fallFrame = 0;
	Real topZ = 0.0f;
	Real apexHeight = 0.0f;
	UnsignedInt handedOffFrame = 0;
};
std::vector<OrphanedFlight> s_orphanedFlights;
} // namespace

//-------------------------------------------------------------------------------------------------
RA3EjectPassengersUpdate::RA3EjectPassengersUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData ), m_state(STATE_IDLE), m_targeted(FALSE), m_nextEject(0), m_ejected(0),
	  m_moving(FALSE)
{
	m_targetPos.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3EjectPassengersUpdate::~RA3EjectPassengersUpdate()
{
	handOffOrphanedFlights();
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::onDelete()
{
	handOffOrphanedFlights();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::handOffOrphanedFlights()
{
	if (m_flying.empty())
		return;
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	const Real apex = d ? d->m_apexHeight : 0.0f;
	const Object *obj = getObject();
	const ObjectID launcherId = obj ? obj->getID() : INVALID_ID;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	for (const Flying &f : m_flying)
	{
		OrphanedFlight of;
		of.passengerId = f.id;
		of.launcherId = launcherId;
		of.landFrame = f.landFrame;
		of.landPos = f.landPos;
		of.fromPos = f.fromPos;
		of.startFrame = f.startFrame;
		of.fallFrame = f.fallFrame;
		of.topZ = f.topZ;
		of.apexHeight = apex;
		of.handedOffFrame = now;
		s_orphanedFlights.push_back(of);
	}
	m_flying.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::clearOrphanedFlights()
{
	s_orphanedFlights.clear();
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::updateOrphanedFlights()
{
	if (s_orphanedFlights.empty() || !TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (size_t i = 0; i < s_orphanedFlights.size();)
	{
		const OrphanedFlight &of = s_orphanedFlights[i];
		Flying f;
		f.id = of.passengerId;
		f.landFrame = of.landFrame;
		f.landPos = of.landPos;
		f.fromPos = of.fromPos;
		f.startFrame = of.startFrame;
		f.fallFrame = of.fallFrame;
		f.topZ = of.topZ;
		if (now >= of.landFrame)
		{
			if (Object *p = TheGameLogic->findObjectByID(of.passengerId))
				if (!p->isEffectivelyDead())
					landPassenger(p, of.landPos, of.launcherId);
			s_orphanedFlights.erase(s_orphanedFlights.begin() + static_cast<ptrdiff_t>(i));
		}
		else
		{
			if (!hiddenFlight())
				if (Object *p = TheGameLogic->findObjectByID(of.passengerId))
					if (!p->isEffectivelyDead())
						moveFlyingWithApex(p, f, of.apexHeight, now);
			++i;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Its special power: at a place (the man-cannon), or none (below it). Only with passengers. */
//-------------------------------------------------------------------------------------------------
/** (709CB0) someone is in it */
Bool RA3EjectPassengersUpdate::ra3CanUseAt( const Coord3D *at, Real angle ) const
{
	const ContainModuleInterface *contain = getObject()->getContain();
	return contain != nullptr && contain->getContainCount() > 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3EjectPassengersUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate,
	const Object *targetObj, const Coord3D *targetPos, const Waypoint *, UnsignedInt )
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || m_state != STATE_IDLE)
		return FALSE;
	ContainModuleInterface *contain = obj->getContain();
	if (!contain || contain->getContainCount() == 0)
		return FALSE;
	m_targeted = !d->m_ignoreTargetLocation && (targetObj != nullptr || targetPos != nullptr);
	m_targetPos = !m_targeted ? *obj->getPosition() : (targetObj ? *targetObj->getPosition() : (targetPos ? *targetPos : *obj->getPosition()));
	m_state = m_targeted && d->m_startAbilityRange > 0.0f ? STATE_APPROACH : STATE_EJECTING;
	m_nextEject = TheGameLogic->getFrame();
	m_ejected = 0;
	m_moving = FALSE;
	const UnsignedInt initCount = contain->getContainCount();
	m_ejectAngle = 0.0f;
	m_stepAngle = initCount > 0 ? (2.0f * PI / (Real)initCount) : 0.0f;
	m_cooldownTriggered = FALSE;
	if (ra3EjectRestore(d))	// (rules 4, E179 12-06, M-13's rest: the family's 0x55)
		if (AIUpdateInterface *ai = obj->getAI())
			RA3AIUpdateInterface::fromAI(ai)->ra3StoreCommand();
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (2026-10-29, test4) GGC_RA3_EJECT_HIDDEN=1: those in the air hidden till they are down, as before */
//-------------------------------------------------------------------------------------------------
Bool RA3EjectPassengersUpdate::hiddenFlight()
{
	const Bool hidden = GGC_LOGIC_ENV("GGC_RA3_EJECT_HIDDEN") && GGC_LOGIC_ENV("GGC_RA3_EJECT_HIDDEN")[0] == '1';
	return hidden;
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::callOffOnCommand()
{
	if (!RA3Pathfinder::ra3EjectSurfaceFifoOn() || m_state == STATE_IDLE)
		return;
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	if (RA3SpecialAbilityUpdate::optParseOn() && ((d->m_abilityOptions[0] >> 12) & 1u) != 0)
		return;
	m_state = STATE_IDLE;
	m_moving = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Out of play while it flies: held, not to be targeted or chosen, nor bumped into (GGC_RA3_EJECT_HIDDEN=1: hidden) */
//-------------------------------------------------------------------------------------------------
static void setFlying( Object *passenger, Bool on )
{
	const Bool selOld = GGC_LOGIC_ENV("GGC_RA3_PARACHUTE_SELECT_OLD") && GGC_LOGIC_ENV("GGC_RA3_PARACHUTE_SELECT_OLD")[0] == '1';
	if (!RA3Pathfinder::ra3Rules4Game() || selOld)
	{
		passenger->setStatus(MAKE_OBJECT_STATUS_MASK3(OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE, OBJECT_STATUS_NO_COLLISIONS), on);
		if (on)
		{
			passenger->setDisabled(DISABLED_HELD);
			TheGameLogic->deselectObject(passenger, PLAYERMASK_ALL, TRUE);
		}
		else
			passenger->clearDisabled(DISABLED_HELD);
	}
	else
	{
		passenger->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS), on);
		if (on)
			passenger->setDisabled(DISABLED_FREEFALL);
		else
		{
			passenger->clearDisabled(DISABLED_FREEFALL);
			passenger->clearDisabled(DISABLED_HELD);
		}
	}
	if (Drawable *draw = passenger->getDrawable())
		draw->setDrawableHidden(on && RA3EjectPassengersUpdate::hiddenFlight());
	if (!on)
		passenger->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_LAUNCHED, MODELCONDITION_PARACHUTING));
}

//-------------------------------------------------------------------------------------------------
/** (2026-10-29, test4) where one in the air is now: the man-cannon's shot up and over to Height above where it lands
	(ApexHeight more in the middle), LAUNCHED (the conscript's MCNA); then straight down under its parachute, PARACHUTING
	(MCNC, its ParachuteDraw), as the original's f4016-4074. Its physics kept still (it is moved here) */
//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::moveFlyingWithApex( Object *passenger, const Flying &f, Real apexHeight, UnsignedInt now )
{
	Coord3D pos;
	if (now < f.fallFrame)
	{
		const Real t = (Real)(now - f.startFrame) / (Real)(f.fallFrame > f.startFrame ? f.fallFrame - f.startFrame : 1);
		pos.x = f.fromPos.x + (f.landPos.x - f.fromPos.x) * t;
		pos.y = f.fromPos.y + (f.landPos.y - f.fromPos.y) * t;
		pos.z = f.fromPos.z + (f.topZ - f.fromPos.z) * t + apexHeight * 4.0f * t * (1.0f - t);
		passenger->setModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_LAUNCHED));
	}
	else
	{
		const Real t = (Real)(now - f.fallFrame) / (Real)(f.landFrame > f.fallFrame ? f.landFrame - f.fallFrame : 1);
		pos.x = f.landPos.x;
		pos.y = f.landPos.y;
		pos.z = f.topZ + (f.landPos.z - f.topZ) * (t < 1.0f ? t : 1.0f);
		passenger->clearModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_LAUNCHED));
		passenger->setModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_PARACHUTING));
	}
	passenger->setPosition(&pos);
	if (PhysicsBehavior *phys = passenger->getPhysics())
		phys->resetDynamicPhysics();
}

void RA3EjectPassengersUpdate::moveFlying( Object *passenger, const Flying &f, UnsignedInt now ) const
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	moveFlyingWithApex(passenger, f, d->m_apexHeight, now);
}

//-------------------------------------------------------------------------------------------------
/** The next passenger out: to the place (spread around it), or below it */
//-------------------------------------------------------------------------------------------------
Bool RA3EjectPassengersUpdate::ejectOne()
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	Object *obj = getObject();
	ContainModuleInterface *contain = obj->getContain();
	const ContainedItemsList *items = contain ? contain->getContainedItemsList() : nullptr;
	if (!items || items->empty())
		return FALSE;
	Object *passenger = items->front();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool fifoGate = RA3Pathfinder::ra3EjectSurfaceFifoOn();
	Coord3D land = m_targeted ? m_targetPos : *obj->getPosition();
	if (fifoGate)
	{
		if (!m_cooldownTriggered)
		{
			if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPowerTemplate))
				spm->markSpecialPowerTriggered(&m_targetPos);
			m_cooldownTriggered = TRUE;
		}
		if (d->m_radius != 0.0f)
		{
			land.x += d->m_radius * DETMATH_cosf(m_ejectAngle);
			land.y += d->m_radius * DETMATH_sinf(m_ejectAngle);
		}
		m_ejectAngle += m_stepAngle;
		land.z = TheTerrainLogic->getGroundHeight(land.x, land.y);
		if (RA3Pathfinder::ra3LandingSurfaceKillOn())
		{
			Real waterZ = 0.0f;
			if (TheTerrainLogic->isUnderwater(land.x, land.y, &waterZ) && waterZ > land.z)
				land.z = waterZ;
		}
		if (TheAI && !RA3Pathfinder::get()->ra3EjectDropCellLegal(obj, passenger, land))
			return FALSE;
		contain->removeFromContain(passenger, TRUE);
	}
	else
	{
		contain->removeFromContain(passenger, TRUE);
		// (around the place: each one a little apart; the first in the middle)
		if (m_ejected > 0)
		{
			const Real angle = (Real)m_ejected * 2.4f, r = 12.0f + 4.0f * (Real)(m_ejected % 4);
			land.x += r * DETMATH_cosf(angle);
			land.y += r * DETMATH_sinf(angle);
		}
		land.z = TheTerrainLogic->getGroundHeight(land.x, land.y);
		if (RA3Pathfinder::ra3LandingSurfaceKillOn())
		{
			Real waterZ = 0.0f;
			if (TheTerrainLogic->isUnderwater(land.x, land.y, &waterZ) && waterZ > land.z)
				land.z = waterZ;
		}
	}
	// how long it is in the air: the man-cannon's flight at Speed (a Red Alert 3 frame is two of ours); a paratrooper's
	// fall from Height at about 75 a second
	UnsignedInt flight;
	if (m_targeted)
	{
		const Real dx = land.x - obj->getPosition()->x, dy = land.y - obj->getPosition()->y;
		const Real perFrame = d->m_speed > 0.0f ? d->m_speed * 0.5f : 10.0f;
		flight = (UnsignedInt)(sqrtf(dx * dx + dy * dy) / perFrame) + 1;
	}
	else
		flight = (UnsignedInt)(d->m_height / 2.5f) + 1;
	const char *manCannonOld = GGC_LOGIC_ENV("GGC_RA3_MANCANNON_FX_BONE_OLD");
	const Bool exactBoneFX = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(manCannonOld != nullptr && manCannonOld[0] == '1');
	Matrix3D ejectMtx = *obj->getTransformMatrix();
	Coord3D bonePos = *obj->getPosition();
	Bool hasEjectBone = FALSE;
	if (!d->m_ejectionBoneName.isEmpty() && obj->getDrawable())
	{
		if (obj->getSingleLogicalBonePosition(d->m_ejectionBoneName.str(), &bonePos, &ejectMtx))
			hasEjectBone = TRUE;
	}
	if (d->m_ejectionFX)
	{
		if (exactBoneFX && hasEjectBone)
			SageFXList::doFXPos(d->m_ejectionFX, &bonePos, &ejectMtx);
		else
			SageFXList::doFXObj(d->m_ejectionFX, obj);
	}
	setFlying(passenger, TRUE);
	Flying f;
	f.id = passenger->getID();
	f.landFrame = now + flight;
	f.landPos = land;
	f.fromPos = hasEjectBone ? bonePos : *obj->getPosition();
	if (exactBoneFX && hasEjectBone)
	{
		Vector3 worldOff;
		Matrix3D::Transform_Vector(ejectMtx, Vector3(d->m_ejectionBoneOffset.x, d->m_ejectionBoneOffset.y, d->m_ejectionBoneOffset.z), &worldOff);
		f.fromPos.x = worldOff.X;
		f.fromPos.y = worldOff.Y;
		f.fromPos.z = worldOff.Z;
	}
	else
	{
		f.fromPos.x += d->m_ejectionBoneOffset.x;
		f.fromPos.y += d->m_ejectionBoneOffset.y;
		f.fromPos.z += d->m_ejectionBoneOffset.z;
	}
	f.startFrame = now;
	f.fallFrame = f.landFrame;
	f.topZ = land.z;
	if (!hiddenFlight())
	{
		// (seen: the man-cannon's shot up to Height over the place, then the parachute; a paratrooper from where it is.
		// Down under the parachute at UnitAISettings' ParachuteDriftSpeed a frame (7F40D0, UnitAIDriftState's update: 4 in Red
		// Alert 3's data, 8 in Uprising's): the original's conscript opens it about f4050 and is still in the air at f4070)
		const Real FALL_PER_FRAME = std::max(0.1f, SageUnitAISettings::get().m_parachuteDriftSpeed);
		f.fromPos.z += 20.0f;
		f.topZ = m_targeted ? land.z + d->m_height : f.fromPos.z;
		f.fallFrame = m_targeted ? now + flight : now;
		f.landFrame = f.fallFrame + (UnsignedInt)(std::max(0.0f, f.topZ - land.z) / FALL_PER_FRAME) + 1;
	}
	m_flying.push_back(f);
	if (!hiddenFlight())
		moveFlying(passenger, f, now);
	if (!fifoGate && m_ejected == 0)
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, d->m_specialPowerTemplate))
			spm->markSpecialPowerTriggered(&m_targetPos);
	++m_ejected;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::landPassenger( Object *passenger, const Coord3D &pos, ObjectID launcherId )
{
	passenger->setPosition(&pos);
	setFlying(passenger, FALSE);
	if (AIUpdateInterface *ai = passenger->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	// OpenCNC (rules 4, IDA displacement package 1: 0x7D3E80 -> 0x757840 -> 0x7BA340 -> 0x70CEB0, E1 + E2)
	if (TheAI && !passenger->isEffectivelyDead())
		RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(passenger, launcherId, TRUE);
}

void RA3EjectPassengersUpdate::land( Object *passenger, const Coord3D &pos )
{
	landPassenger(passenger, pos, getObject() ? getObject()->getID() : INVALID_ID);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3EjectPassengersUpdate::update()
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// those in the air: down when their time comes
	for (size_t i = 0; i < m_flying.size();)
	{
		if (now >= m_flying[i].landFrame)
		{
			if (Object *p = TheGameLogic->findObjectByID(m_flying[i].id))
				if (!p->isEffectivelyDead())
					land(p, m_flying[i].landPos);
			m_flying.erase(m_flying.begin() + i);
		}
		else
		{
			if (!hiddenFlight())
				if (Object *p = TheGameLogic->findObjectByID(m_flying[i].id))
					if (!p->isEffectivelyDead())
						moveFlying(p, m_flying[i], now);
			++i;
		}
	}
	if (obj->isEffectivelyDead())
		handOffOrphanedFlights();
	if (m_state == STATE_IDLE)
		return m_flying.empty() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
	// If the launcher was disabled while idle/finished, do not abort an active approach unless dead; just keep flying updated
	if (obj->isDisabled() && !obj->isEffectivelyDead())
		return UPDATE_SLEEP_NONE;
	ContainModuleInterface *contain = obj->getContain();
	if (obj->isEffectivelyDead() || !contain || contain->getContainCount() == 0)
	{
		if (!obj->isEffectivelyDead())
		{
			if (d->m_runOffMapWhenDone)
			{
				if (RA3RunOffMapBehavior *rom = RA3RunOffMapBehavior::of(obj))
					rom->triggerRunOffMap();
			}
			else if (m_moving && obj->getAI())
			{
				RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
			}
		}
		m_state = STATE_IDLE;
		return m_flying.empty() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
	}
	if (m_state == STATE_APPROACH)
	{
		const Real dx = m_targetPos.x - obj->getPosition()->x, dy = m_targetPos.y - obj->getPosition()->y;
		if (dx * dx + dy * dy > d->m_startAbilityRange * d->m_startAbilityRange)
		{
			AIUpdateInterface *ai = obj->getAI();
			if (!ai)
			{
				m_state = STATE_IDLE;
				return UPDATE_SLEEP_NONE;
			}
			if (!m_moving)
			{
				Coord3D goal = m_targetPos;
				RA3Orders::aiMoveToPosition(ai, RA3Orders::ORIGIN_ABILITY, &goal, CMD_FROM_AI);
				m_moving = TRUE;
				m_walkFrom = now;	// (rules 4, SM-17) when its walk was given
			}
			// OpenCNC (rules 4, SM-17; IDA R34-14, E1 + E2: the ability machine 8107C0's 1 / 110, as RA3SpecialAbilityUpdate's)
			// its walk over and still out of range: with Options bit 30 (FAIL_WITH_INVALID_APPROACH: the Bullfrog's) it fails, they
			// stay in; without, it throws them from where it stands (from the next frame). STAND-IN: the walk is over when its AI
			// no longer moves (nor waits for a path) a second at least after it was given. GGC_RA3_ABILITY_RANGEBITS_OLD=1: it
			// waits there, as before
			if (m_moving && RA3SpecialAbilityUpdate::rangeBitsOn() && now >= m_walkFrom + LOGICFRAMES_PER_SECOND &&
			    !ai->isMoving() && !ai->isWaitingForPath())
			{
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
				m_moving = FALSE;
				m_state = ((d->m_abilityOptions[0] >> 30) & 1u) != 0 ? STATE_IDLE : STATE_EJECTING;
				m_nextEject = now;
			}
			return UPDATE_SLEEP_NONE;
		}
		if (m_moving && obj->getAI())
			RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		m_moving = FALSE;
		const char *bfOld = GGC_LOGIC_ENV("GGC_RA3_BULLFROG_FACE_WATER_OLD");
		const Bool faceTargetFirst = !(bfOld != nullptr && bfOld[0] == '1') &&
			TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			m_targeted && !d->m_ignoreTargetLocation &&
			!obj->isKindOf(KINDOF_IMMOBILE) && !obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_AIRCRAFT) &&
			obj->getAI() != nullptr;
		if (faceTargetFirst)
		{
			m_state = STATE_FACE;
			m_faceUntil = now + 3 * LOGICFRAMES_PER_SECOND;
			RA3Orders::aiFacePosition(obj->getAI(), RA3Orders::ORIGIN_ABILITY, &m_targetPos, CMD_FROM_AI);
		}
		else
		{
			m_state = STATE_EJECTING;
			m_nextEject = now;
		}
	}
	if (m_state == STATE_FACE)
	{
		Real off = DETMATH_atan2f(m_targetPos.y - obj->getPosition()->y, m_targetPos.x - obj->getPosition()->x) - obj->getOrientation();
		while (off > PI)
			off -= 2.0f * PI;
		while (off < -PI)
			off += 2.0f * PI;
		const Real tolerance = 0.15707964f;
		if (fabsf(off) >= tolerance && now < m_faceUntil)
			return UPDATE_SLEEP_NONE;
		if (fabsf(off) < tolerance)
			obj->setOrientation(DETMATH_atan2f(m_targetPos.y - obj->getPosition()->y, m_targetPos.x - obj->getPosition()->x));
		if (obj->getAI())
			RA3Orders::aiIdle(obj->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
		m_state = STATE_EJECTING;
		m_nextEject = now;
	}
	if (m_state == STATE_EJECTING && now >= m_nextEject)
	{
		if (ejectOne())
		{
			m_nextEject = now + (d->m_timePerPassenger > 0 ? d->m_timePerPassenger : 1);
			if (contain->getContainCount() == 0)
			{
				m_state = STATE_IDLE;
				// OpenCNC (rules 4, E179 12-06, M-13's rest) the last one out: the kept command given back (773E10 -> 76D5D0)
				if (ra3EjectRestore(d))
					RA3SpecialAbilityUpdate::ra3GiveBackStored(obj);
			}
		}
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferUnsignedInt( &m_nextEject );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state, the place, the next one's frame, those in the air
	* 2: (2026-10-29) those in the air: where from, when, how high */
//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	xfer->xferBool( &m_targeted );
	xfer->xferCoord3D( &m_targetPos );
	xfer->xferUnsignedInt( &m_nextEject );
	xfer->xferUnsignedInt( &m_ejected );
	xfer->xferBool( &m_moving );
	UnsignedShort count = (UnsignedShort)m_flying.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_flying.resize(count);
	for (Flying &f : m_flying)
	{
		xfer->xferObjectID( &f.id );
		xfer->xferUnsignedInt( &f.landFrame );
		xfer->xferCoord3D( &f.landPos );
		if (version >= 2)
		{
			xfer->xferCoord3D( &f.fromPos );
			xfer->xferUnsignedInt( &f.startFrame );
			xfer->xferUnsignedInt( &f.fallFrame );
			xfer->xferReal( &f.topZ );
		}
		else if (xfer->getXferMode() == XFER_LOAD)
		{
			f.fromPos = f.landPos;
			f.fallFrame = f.landFrame;
			f.topZ = f.landPos.z;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
