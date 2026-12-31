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
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3RunOffMapBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (the BUSY package, B4) parseAbilityOptions, optParseOn
#include "GameLogic/Object.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/AI.h"
#include "Common/SageGame.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/RA3Pathfinder.h"	// CustomSageEngine (rules 4, E179 12-06, M-13's rest) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E179 12-06, the command give-back package: M-13's rest; claude_docs/pkg_cmdrestore_1206.md) with Options'
	RECONSTITUTE_STORED_COMMAND (bit 26: the Century bomber's and the Soviet support bomber's untargeted drops; the man-cannon has none)
	the transport's command is kept as the ability starts (the family's 0x55: 76D500) and given back at its normal end, the last one
	out (773E10 -> 76D5D0); the original runs this module on the family's machine (its vtable's slot 27 = the base's 7BBFD0, E2).
	(CSE_RA3_ABILITY_KINDS_OLD=1's way only, RA3EjectPassengersUpdateOld.inl; else the ability's own machine does it) It does not put the transport in the ability's state meanwhile (it flies on); the give-back in the frame of the last
	one out. CSE_RA3_EJECT_RESTORE_OLD=1: nothing kept, as before */
//-------------------------------------------------------------------------------------------------
static Bool ra3EjectRestore( const RA3EjectPassengersUpdateModuleData *d )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_EJECT_RESTORE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') && RA3SpecialAbilityUpdate::optParseOn() &&
		((d->m_abilityOptions[0] >> 26) & 1u) != 0;
}

//-------------------------------------------------------------------------------------------------
static void parseRange(INI *ini, void *instance, void *, const void *)
{
	static_cast<RA3EjectPassengersUpdateModuleData *>(instance)->setRange(INI::scanReal(ini->getNextToken()));
}

void RA3EjectPassengersUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	static const FieldParse dataFieldParse[] =
	{
		{ "StartAbilityRange", parseRange, nullptr, 0 },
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
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);		// (first: its range)
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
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
	: RA3SpecialAbilityUpdate( thing, moduleData ), m_state(STATE_IDLE), m_targeted(FALSE), m_nextEject(0), m_ejected(0),
	  m_moving(FALSE)
{
	m_placeOld.zero();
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
	RA3SpecialAbilityUpdate::onDelete();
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
static void setFlying( Object *passenger, Bool on );

static ModelConditionFlagType ra3Collapsing()
{
	static const Int bit = ModelConditionFlags::getSingleBitFromName("COLLAPSING");
	return (ModelConditionFlagType)bit;
}

Bool RA3EjectPassengersUpdate::ra3Falls(const Object *obj)
{
	return ra3Collapsing() >= 0 && obj->getDrawable() != nullptr && obj->getDrawable()->getModelConditionFlags().test(ra3Collapsing());
}

Bool RA3EjectPassengersUpdate::ra3FallToDeath(Object *obj)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FALL_TO_DEATH_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1') || ra3Collapsing() < 0)
		return FALSE;
	const Drawable *draw = obj->getDrawable();
	const Bool shot = draw != nullptr && draw->getModelConditionFlags().test(MODELCONDITION_LAUNCHED);
	if (!shot && !RA3WeaponStatuses::isOn(obj, "PARACHUTING"))
		return FALSE;
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(obj);
	AIUpdateInterface *ai = obj->getAI();
	if (physics == nullptr || ai == nullptr)
		return FALSE;

	Coord3D way;
	if (!RA3ObjectExtension::speedToNext(obj, way))	// (7D2150)
		RA3ObjectExtension::poseVelocity(obj, way, FALSE);
	auto atMost3 = [](Real x) { return x < -3.0f ? -3.0f : x > 3.0f ? 3.0f : x; };
	way.set(atMost3(way.x), atMost3(way.y), 0.0f);

	obj->setEffectivelyDead(FALSE);
	setFlying(obj, FALSE);
	RA3WeaponStatuses::set(obj, "IGNORE_AI_COMMAND", FALSE);
	RA3WeaponStatuses::setByData(obj, "AIRBORNE_TARGET", FALSE);
	obj->clearDisabled(DISABLED_FREEFALL);
	{
		const RA3Orders::AsCommand asCommand;	// (71EDB0 -> 787500)
		ai->aiBusy(CMD_FROM_AI);	// (71B640, command 45) its state 107 left; what that puts on or off as it ends goes below
	}
	RA3WeaponStatuses::setByData(obj, "PARACHUTING", FALSE);
	obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_LAUNCHED, MODELCONDITION_PARACHUTING));
	obj->setModelConditionState(ra3Collapsing());
	obj->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
	physics->ra3NotUnderChute();
	physics->ra3LaunchWithVelocity(way, nullptr, nullptr, FALSE);
	physics->ra3SetKillOnLand();
	return TRUE;
}

/// one of the flights below: it falls already, its launcher has no more to do with it
static Bool fallsById(ObjectID id)
{
	const Object *obj = TheGameLogic->findObjectByID(id);
	return obj != nullptr && RA3EjectPassengersUpdate::ra3Falls(obj);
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
		if (isThrown(f) || fallsById(f.id))
		{
			const ObjectID launcher = of.launcherId;
			if (!stepThrown(f, launcher))
				++i;
			else if (i < s_orphanedFlights.size() && s_orphanedFlights[i].passengerId == f.id)
				s_orphanedFlights.erase(s_orphanedFlights.begin() + static_cast<ptrdiff_t>(i));
		}
		else if (now >= of.landFrame)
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
	return contain != nullptr && contain->getContainCount() > 0 && (!ownMachine() || RA3SpecialAbilityUpdate::ra3CanUseAt( at, angle ));
}

//-------------------------------------------------------------------------------------------------
/** (2026-10-29, test4) CSE_RA3_EJECT_HIDDEN=1: those in the air hidden till they are down, as before */
//-------------------------------------------------------------------------------------------------
Bool RA3EjectPassengersUpdate::hiddenFlight()
{
	const Bool hidden = CSE_LOGIC_ENV("CSE_RA3_EJECT_HIDDEN") && CSE_LOGIC_ENV("CSE_RA3_EJECT_HIDDEN")[0] == '1';
	return hidden;
}

//-------------------------------------------------------------------------------------------------
/** Out of play while it flies: held, not to be targeted or chosen, nor bumped into (CSE_RA3_EJECT_HIDDEN=1: hidden) */
//-------------------------------------------------------------------------------------------------
static void setFlying( Object *passenger, Bool on )
{
	const Bool selOld = CSE_LOGIC_ENV("CSE_RA3_PARACHUTE_SELECT_OLD") && CSE_LOGIC_ENV("CSE_RA3_PARACHUTE_SELECT_OLD")[0] == '1';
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
/// CSE_RA3_EJECT_THROW_OLD=1: its launcher moves it, up and over in so many frames, as before
static Bool ra3EjectThrowOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_EJECT_THROW_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && RA3Pathfinder::ra3EjectSurfaceFifoOn() &&
		!RA3EjectPassengersUpdate::hiddenFlight() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_EJECT_PLACE_OLD=1: over the water's surface, always turned as its unit, a death as he lands is its unit's kill
static Bool throwsAsOriginal()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_EJECT_PLACE_OLD"));
}

/// (85FB50 with 1, 5C6500, E1) the highest whole bridge there, or the ground, though it is under water
static Real highestSurface( const Coord3D &at )
{
	Coord3D above = at;
	above.z = 9999.0f;
	return TheTerrainLogic->getLayerHeight(at.x, at.y, TheTerrainLogic->getHighestLayerForDestination(&above, TRUE));
}

//-------------------------------------------------------------------------------------------------
/** (7D3E80, 757840 E1) its orders gone, put at the bone when there is one, and thrown: its physics takes it along a curve that ends Height
	above the surface it is to land on. Its launcher has no more to do with it */
//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::throwOut( Object *passenger, const Coord3D &surface, const Coord3D *from )
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	if (AIUpdateInterface *ai = passenger->getAI())
	{
		if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_EJECT_ORDER_OLD")))
		{
			const RA3Orders::AsCommand asCommand;	// (7D4076: AI +648, whom he had his last command from; 7D4084: 54B0A0 -> 787500)
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, ai->getLastCommandSource());
		}
		else
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	}
	const Bool own = throwsAsOriginal();
	if (from != nullptr)
	{
		const Coord3D &off = d->m_ejectionBoneOffset;
		if (!own)
			passenger->setOrientation(getObject()->getOrientation());
		else if (off.x != 0.0f || off.y != 0.0f || off.z != 0.0f)
			passenger->setTransformMatrix(getObject()->getTransformMatrix());	// (turned as its unit only with an EjectionBoneOffset)
		passenger->setPosition(from);
	}
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(passenger);
	const Bool byItself = physics->ra3SetUnderChute();		// (7CDEB0) its own state 107 takes it from the curve's end to the ground
	if (!byItself)
		setFlying(passenger, TRUE);
	else if (RA3PhysicsBehavior::ra3Own(CSE_LOGIC_ENV("CSE_RA3_THROWN_STUNNED_OLD")))
		physics->setStunned(TRUE);	// (757950) till the curve's end; =1: not
	Coord3D top = surface;
	top.z += d->m_height;
	physics->ra3LaunchCurve(top, d->m_apexHeight, d->m_speed, own ? nullptr : getObject());	// (757840 is given no launcher: who dies as he lands is nobody's kill)
	passenger->setModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_LAUNCHED, MODELCONDITION_PARACHUTING));
	if (byItself)
		return;
	Flying f;
	f.id = passenger->getID();
	f.landFrame = 0;
	f.landPos = surface;
	f.fromPos = *passenger->getPosition();
	m_flying.push_back(f);
}

//-------------------------------------------------------------------------------------------------
static Bool landsOnBridges()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DRIFT_BRIDGE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (85F8C0, 7F4030) how high the surface under it is: the nearest bridge's, else the water's or the ground's
static Real surfaceUnder( const Coord3D &at )
{
	const PathfindLayerEnum layer = (PathfindLayerEnum)RA3Pathfinder::get()->ra3LayerOfPoint(at);
	if (layer > LAYER_GROUND && layer <= 15)
		return TheTerrainLogic->getLayerHeight(at.x, at.y, layer);
	Real water;
	if (TheTerrainLogic->isUnderwater(at.x, at.y, &water))
		return water;
	return TheTerrainLogic->getGroundHeight(at.x, at.y);
}

//-------------------------------------------------------------------------------------------------
/** (7F40D0 E1) at the end of its curve it comes down ParachuteDriftSpeed a frame, straight, till it is on the surface. TRUE: no more to do */
//-------------------------------------------------------------------------------------------------
Bool RA3EjectPassengersUpdate::stepThrown( const Flying &f, ObjectID launcherId )
{
	Object *passenger = TheGameLogic->findObjectByID(f.id);
	if (passenger == nullptr || passenger->isEffectivelyDead() || ra3Falls(passenger))
		return TRUE;
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(passenger);
	if (physics != nullptr && physics->ra3InFlight())
		return FALSE;
	setFlying(passenger, TRUE);		// (the curve's end let it go: it would fall)
	passenger->clearModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_LAUNCHED));
	Coord3D at = *passenger->getPosition();
	const Real surface = landsOnBridges() ? surfaceUnder(at) : f.landPos.z;
	at.z -= SageUnitAISettings::get().m_parachuteDriftSpeed;
	if (at.z > surface)
	{
		passenger->setPosition(&at);
		if (physics != nullptr)
			physics->resetDynamicPhysics();
		return FALSE;
	}
	at.z = surface;
	if (landsOnBridges())
		passenger->setLayer(RA3Pathfinder::layerUnder(*passenger->getPosition(), TRUE));
	landPassenger(passenger, at, launcherId);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::landPassenger( Object *passenger, const Coord3D &pos, ObjectID launcherId )
{
	passenger->setPosition(&pos);
	setFlying(passenger, FALSE);
	if (AIUpdateInterface *ai = passenger->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	// CustomSageEngine (rules 4, IDA displacement package 1: 0x7D3E80 -> 0x757840 -> 0x7BA340 -> 0x70CEB0, E1 + E2)
	if (TheAI && !passenger->isEffectivelyDead())
		RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(passenger, launcherId, TRUE);
}

void RA3EjectPassengersUpdate::land( Object *passenger, const Coord3D &pos )
{
	landPassenger(passenger, pos, getObject() ? getObject()->getID() : INVALID_ID);
}

#include "RA3EjectPassengersUpdateOld.inl"

//-------------------------------------------------------------------------------------------------
/** (753320) one round of the circle for all who are in it now: Radius around its goal, the first straight ahead of the axis */
Bool RA3EjectPassengersUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at,
	const Waypoint *way, UnsignedInt options )
{
	if( !ownMachine() )
		return startOld( power, target, at );
	const ContainModuleInterface *contain = getObject()->getContain();
	const UnsignedInt aboard = contain != nullptr ? contain->getContainCount() : 0;
	m_nextEject = 0;
	m_ejectAngle = 0.0f;
	m_stepAngle = aboard > 0 ? 2.0f * PI / (Real)aboard : 0.0f;
	return RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( power, target, at, way, options );
}

/// (6EAD80) RunOffMapWhenDone: told once, as the first of them is to go, to leave over the nearest edge
void RA3EjectPassengersUpdate::leaveMap()
{
	if( m_ranOff || !getRA3EjectPassengersUpdateModuleData()->m_runOffMapWhenDone )
		return;
	m_ranOff = TRUE;
	if( RA3RunOffMapBehavior *away = RA3RunOffMapBehavior::of( getObject() ) )
		away->leaveTo( TheTerrainLogic->findClosestEdgePoint( getObject()->getPosition() ) );
}

//-------------------------------------------------------------------------------------------------
/** (7D3E80) it gets ready for its trigger by letting them out, one each TimePerPassenger, the first of those inside first. Each has its place on
	* the circle around the goal, or below it, when its power takes no target or with IgnoreTargetLocation. One that cannot stand there stays in, and is
	* tried again in the next frame at the next place of the circle. Out: no orders, its unit's bone and EjectionFX when there is a bone, under its
	* parachute, and thrown along a curve that ends Height above the place. The last one out, it is ready.
	* The original's, kept: without EjectionBoneName its EjectionFX is not played */
Bool RA3EjectPassengersUpdate::isPrepared()
{
	const RA3EjectPassengersUpdateModuleData *d = getRA3EjectPassengersUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (7D3E92 with 6D7450 and 6D7460, E2: +0xC5, on as any kind of disabling comes on and off as one ends) nobody goes while it is disabled, though its
	// ability goes on under HELD. CSE_RA3_EJECT_HELD_OLD=1: they go
	if( obj->isDisabled() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_EJECT_HELD_OLD") ) )
		return FALSE;
	leaveMap();
	if( now < m_nextEject )
		return FALSE;
	ContainModuleInterface *contain = obj->getContain();
	if( contain == nullptr || contain->getContainCount() == 0 )
		return RA3SpecialAbilityUpdate::isPrepared();
	const ContainedItemsList *inside = contain->getContainedItemsList();
	Object *passenger = inside != nullptr && !inside->empty() ? inside->front() : nullptr;
	if( passenger == nullptr )
		return FALSE;

	Coord3D place = m_noTarget || d->m_ignoreTargetLocation ? *obj->getPosition() : m_targetPos;
	place.x += d->m_radius * DETMATH_cosf( m_ejectAngle );
	place.y += d->m_radius * DETMATH_sinf( m_ejectAngle );
	place.z = throwsAsOriginal() ? highestSurface( place ) : surfaceUnder( place );
	m_ejectAngle += m_stepAngle;
	if( !RA3Pathfinder::get()->ra3EjectDropCellLegal( obj, passenger, place ) )
		return FALSE;

	contain->removeFromContain( passenger, TRUE );
	Coord3D from;
	Matrix3D bone;
	const Bool atBone = d->m_ejectionBoneName.isNotEmpty() && obj->getDrawable() != nullptr &&
		obj->getSingleLogicalBonePosition( d->m_ejectionBoneName.str(), &from, &bone );
	if( atBone )
	{
		if( d->m_ejectionFX != nullptr )
			SageFXList::doFXPos( d->m_ejectionFX, &from, &bone );
		Vector3 off;		// (turned as its unit is, not as the bone)
		Matrix3D::Rotate_Vector( *obj->getTransformMatrix(), Vector3( d->m_ejectionBoneOffset.x, d->m_ejectionBoneOffset.y, d->m_ejectionBoneOffset.z ), &off );
		from.x += off.X;
		from.y += off.Y;
		from.z += off.Z;
	}
	throwOut( passenger, place, atBone ? &from : nullptr );
	if( contain->getContainCount() == 0 )
		return RA3SpecialAbilityUpdate::isPrepared();
	m_nextEject = now + d->m_timePerPassenger;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// those who do not land by themselves (no state 107) are brought down here
void RA3EjectPassengersUpdate::stepFlights()
{
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// those in the air: down when their time comes
	for (size_t i = 0; i < m_flying.size();)
	{
		if (isThrown(m_flying[i]) || fallsById(m_flying[i].id))
		{
			const Flying one = m_flying[i];		// (its landing can end it, and this object with it)
			if (!stepThrown(one, obj->getID()))
				++i;
			else if (i < m_flying.size() && m_flying[i].id == one.id)
				m_flying.erase(m_flying.begin() + i);
		}
		else if (now >= m_flying[i].landFrame)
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
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3EjectPassengersUpdate::update()
{
	if( !ownMachine() )
		return stepOld();
	stepFlights();
	if( getObject()->isDisabled() && !getObject()->getDisabledFlags().anyIntersectionWith( RA3SpecialAbilityUpdate::getDisabledTypesToProcess() ) )
		return UPDATE_SLEEP_NONE;		// (awake for the flights alone)
	const UpdateSleepTime own = RA3SpecialAbilityUpdate::update();
	return m_flying.empty() ? own : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::crc( Xfer *xfer )
{
	if (ownMachine())
	{
		RA3SpecialAbilityUpdate::crc( xfer );
		xfer->xferUnsignedInt( &m_nextEject );
		xfer->xferReal( &m_ejectAngle );
		return;
	}
	UpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferUnsignedInt( &m_nextEject );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state, the place, the next one's frame, those in the air
	* 2: (2026-10-29) those in the air: where from, when, how high
	* 3: the ability it is, whole; its circle; told to leave the map */
//-------------------------------------------------------------------------------------------------
void RA3EjectPassengersUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version >= 3)
	{
		RA3SpecialAbilityUpdate::xfer( xfer );
		xfer->xferReal( &m_ejectAngle );
		xfer->xferReal( &m_stepAngle );
		xfer->xferBool( &m_ranOff );
	}
	else
		UpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	xfer->xferBool( &m_targeted );
	xfer->xferCoord3D( &m_placeOld );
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
	RA3SpecialAbilityUpdate::loadPostProcess();
}
