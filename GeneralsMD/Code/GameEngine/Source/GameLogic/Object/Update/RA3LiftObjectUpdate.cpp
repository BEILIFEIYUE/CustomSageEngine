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

// RA3LiftObjectUpdate.cpp -- Yuriko's psychic crush (RA3LiftObjectUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"


#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "WWMath/DetMath.h"

namespace
{
const Real MAX_HEIGHT = 25.0f;   ///< (an air target above 30)

Real groundUnder(const Object *o)
{
	Real z = TheTerrainLogic->getGroundHeight(o->getPosition()->x, o->getPosition()->y);
	if (RA3Pathfinder::ra3LandingSurfaceKillOn())
	{
		Real waterZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(o->getPosition()->x, o->getPosition()->y, &waterZ) && waterZ > z)
			z = waterZ;
	}
	return z;
}

/// (2026-10-30, test5) as the original: up to MaxElevationFromGround while she holds it (the warrior she held from f3746
/// was about 45 up by f3770), marked LIFTED_INTO_AIR (an air target then, but one her crush still takes and her
/// AirborneKiller does not: ANTI_LIFTED_GROUND_UNIT); let go, it falls (the warrior: down in about 10 frames from there,
/// 225 units/s^2). CSE_RA3_LIFT_OLD=1: as before (25 up at most, lowered as fast as it rose)
bool liftOld()
{
	const bool old = CSE_LOGIC_ENV("CSE_RA3_LIFT_OLD") && CSE_LOGIC_ENV("CSE_RA3_LIFT_OLD")[0] == '1';
	return old;
}

bool liftAaFlailOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LIFT_AA_FLAIL_OLD");
	return liftOld() || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1');
}

/// CustomSageEngine (Empire Playtest-2 E4, IDA 0x007D6100 + JapanCommandoTech1.xml:577-591, 692-702 + Weapon.xml:372-441):
/// JapanCommandoTech1AirborneKiller targets any airborne unit (RequiredAntiMask="ANTI_AIRBORNE_VEHICLE ANTI_AIRBORNE_INFANTRY",
/// ForbiddenAntiMask="ANTI_LIFTED_GROUND_UNIT", SpecialObjectFilter="TRANSFORMER INFANTRY VEHICLE STRUCTURE"), NOT just KINDOF_AIRCRAFT
/// (zero Empire airborne units -- Rocket Angel, Jet Tengu, Chopper-VX, Sky-Wing, Burst Drone -- have KINDOF_AIRCRAFT).
bool ykAirborneKillOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_YURIKO_AIRBORNE_KILL_OLD");
	return !liftAaFlailOld() && !(v != nullptr && v[0] == '1');
}

Bool isAirborneCrashTarget(const Object *o)
{
	if (!o)
		return FALSE;
	if (ykAirborneKillOn())
		return o->isAirborneTarget() && !RA3WeaponStatuses::isOn(o, "LIFTED_INTO_AIR");
	return o->isKindOf(KINDOF_AIRCRAFT);
}

struct CrashingAirbornePair
{
	const RA3LiftObjectUpdate *lifter;
	ObjectID victimId;
};
std::vector<CrashingAirbornePair> s_crashingAirborne;

void setCrashingAirborneFor(const RA3LiftObjectUpdate *lifter, ObjectID victimId)
{
	for (size_t i = 0; i < s_crashingAirborne.size();)
	{
		if (s_crashingAirborne[i].lifter == lifter || (victimId != INVALID_ID && s_crashingAirborne[i].victimId == victimId))
			s_crashingAirborne.erase(s_crashingAirborne.begin() + i);
		else
			++i;
	}
	if (lifter != nullptr && victimId != INVALID_ID)
		s_crashingAirborne.push_back(CrashingAirbornePair{lifter, victimId});
}

void crashLiftedAircraft(Object *lifter, Object *victim, const WeaponTemplate *crashWeapon)
{
	if (!victim)
		return;
	const Coord3D crashPos = *victim->getPosition();
	if (!victim->isEffectivelyDead())
	{
		DamageInfo di;
		di.in.m_damageType = DAMAGE_UNRESISTABLE;
		di.in.m_deathType = DEATH_EXPLODED;
		di.in.m_sourceID = lifter ? lifter->getID() : INVALID_ID;
		di.in.m_amount = HUGE_DAMAGE_AMOUNT;
		victim->attemptDamage(&di);
	}
	if (crashWeapon)
		TheWeaponStore->createAndFireTempWeapon(crashWeapon, victim, &crashPos);
}

void updateImpendingDoom(Object *o)
{
	if (!o || liftAaFlailOld() || !o->isKindOf(KINDOF_INFANTRY))
		return;
	const BodyModuleInterface *body = o->getBodyModule();
	if (body && body->getMaxHealth() > 0.0f && body->getHealth() <= 0.1f * body->getMaxHealth())
		o->setModelConditionState(MODELCONDITION_IMPENDING_DOOM);
}

void setLifted(Object *o, Bool on)
{
	if (!o || liftOld())
		return;
	const bool aaFlail = !liftAaFlailOld();
	const Bool isAir = on ? isAirborneCrashTarget(o) : FALSE;
	if (!aaFlail || !isAir)
		RA3WeaponStatuses::set(o, "LIFTED_INTO_AIR", on);
	if (aaFlail && (!isAir || !on))
	{
		if (on)
		{
			o->setModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			updateImpendingDoom(o);
		}
		else
		{
			o->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			o->clearModelConditionState(MODELCONDITION_IMPENDING_DOOM);
		}
	}
}

/// (P2) the ballistic flight's way (claude/P2 ballistic motion spec sec. 2): what it holds rises LiftVelocity a frame, held while its
/// holds last, thrown when let go; not with CSE_RA3_LIFT_OLD=1
RA3PhysicsBehavior *ballisticPhysics(Object *o)
{
	if (!o || liftOld() || !RA3PhysicsBehavior::ra3Ballistic(o))
		return nullptr;
	return RA3PhysicsBehavior::of(o);
}

Bool ballisticLog()
{
	static const Bool on = getenv("CSE_RA3_BALLISTICLOG") != nullptr && getenv("CSE_RA3_BALLISTICLOG")[0] == '1';
	return on;
}
} // namespace

void RA3LiftObjectUpdateModuleData::parseModelStateFilter(INI *ini, void *, void *store, const void *)
{
	const char *condTok = ini->getNextToken();
	if (!condTok)
		return;
	const Int bit = ModelConditionFlags::getSingleBitFromName(condTok);
	if (bit < 0)
		return;
	ModelStateEntry e;
	e.m_condition = (ModelConditionFlagType)bit;
	e.m_filter.parse(ini);
	static_cast<std::vector<ModelStateEntry> *>(store)->push_back(e);
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "LiftObjectLinkID", INI::parseInt, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_linkId) },
		{ "LiftVelocity", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_liftVelocity) },
		{ "MaxElevation", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_maxElevation) },
		{ "MaxTimeLifted", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_maxTimeLifted) },
		{ "TimeIncrement", INI::parseDurationReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_timeIncrement) },
		{ "CrusherModifiesVelocity", INI::parseBool, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_crusherModifiesVelocity) },
		{ "MaxStructureShakeVelocity", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_maxStructureShakeVelocity) },
		{ "AirplaneCrashWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_airplaneCrashWeapon) },
		{ "SoftLandingWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_softLandingWeapon) },
		{ "ShakeIntensity", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_shakeIntensity) },
		{ "ShakeRadius", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_shakeRadius) },
		{ "RotationSpeed", INI::parseReal, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_rotationSpeed) },
		{ "ModelStateFilter", RA3LiftObjectUpdateModuleData::parseModelStateFilter, nullptr, offsetof(RA3LiftObjectUpdateModuleData, m_modelStates) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate::RA3LiftObjectUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_victim(INVALID_ID), m_until(0), m_started(0), m_lowering(INVALID_ID), m_fallSpeed(0), m_holdLeft(0), m_holds(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate::~RA3LiftObjectUpdate()
{
	setCrashingAirborneFor(this, INVALID_ID);
}

//-------------------------------------------------------------------------------------------------
Bool RA3LiftObjectUpdate::isCrashingAirborne(const Object *obj)
{
	if (!obj || s_crashingAirborne.empty() || !obj->isDisabledByType(DISABLED_HELD) || !ykAirborneKillOn())
		return FALSE;
	const ObjectID id = obj->getID();
	for (const CrashingAirbornePair &p : s_crashingAirborne)
		if (p.victimId == id)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate *RA3LiftObjectUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3LiftObjectUpdate");
	return obj ? static_cast<RA3LiftObjectUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3LiftObjectUpdate *RA3LiftObjectUpdate::ofLink(const Object *obj, Int linkId)
{
	if (!obj)
		return nullptr;
	// (Uprising 0x6E9D70: the first with that link; link 0: the first one)
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if (RA3LiftObjectUpdate *lu = dynamic_cast<RA3LiftObjectUpdate *>(*m))
			if (linkId == 0 || lu->getLinkId() == linkId)
				return lu;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::applyModelStateForVictim(const Object *victim, Bool on)
{
	if (!victim)
		return;
	Object *owner = getObject();
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	for (const RA3LiftObjectUpdateModuleData::ModelStateEntry &e : d->m_modelStates)
	{
		if (e.m_condition != MODELCONDITION_INVALID && (!e.m_filter.isSet() || e.m_filter.matches(victim, owner)))
		{
			if (on)
				owner->setModelConditionState(e.m_condition);
			else
				owner->clearModelConditionState(e.m_condition);
			break;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::addAreaLifted(Object *victim)
{
	if (!victim || victim->isEffectivelyDead())
		return;
	if (holdsMany())
	{
		hold(victim);		// (Uprising 7D9010 -> 7D5FC0: as her weapon's)
		return;
	}
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	if (isAirborneCrashTarget(victim) && victim->isAirborneTarget() && d->m_airplaneCrashWeapon)
	{
		if (liftAaFlailOld())
			TheWeaponStore->createAndFireTempWeapon(d->m_airplaneCrashWeapon, getObject(), victim);
		else
			crashLiftedAircraft(getObject(), victim, d->m_airplaneCrashWeapon);
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	// (0x7D5FC0: TimeIncrement for a new one; one held already that much more, MaxTimeLifted at most)
	const UnsignedInt more = (UnsignedInt)d->m_timeIncrement;
	const UnsignedInt until = now + more;
	for (AreaLiftedEntry &e : m_areaVictims)
	{
		if (e.id == victim->getID())
		{
			e.untilFrame = std::min(std::max(e.untilFrame, now) + more, now + d->m_maxTimeLifted);
			setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
			return;
		}
	}
	if (RA3PhysicsBehavior *physics = ballisticPhysics(victim))
		physics->ra3AbortFlight();
	victim->setDisabled(DISABLED_HELD);
	setLifted(victim, TRUE);
	if (AIUpdateInterface *ai = victim->getAI())
		RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
	applyModelStateForVictim(victim, TRUE);
	AreaLiftedEntry entry;
	entry.id = victim->getID();
	entry.untilFrame = until;
	m_areaVictims.push_back(entry);
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// 0x7EF430: that one no longer held (FlingStoredObjectsSpecialPower); drop: let go as at the end of its time (0x7E4BE0)
Bool RA3LiftObjectUpdate::takeLifted(ObjectID id, Bool drop)
{
	if (holdsMany())
		return takeHeld(id, drop);
	for (size_t i = 0; i < m_areaVictims.size(); ++i)
		if (m_areaVictims[i].id == id)
		{
			Object *v = TheGameLogic->findObjectByID(id);
			if (v && drop)
				m_areaVictims[i].untilFrame = TheGameLogic->getFrame();
			else
			{
				if (v)
				{
					applyModelStateForVictim(v, FALSE);
					v->clearDisabled(DISABLED_HELD);
					setLifted(v, FALSE);
				}
				m_areaVictims.erase(m_areaVictims.begin() + i);
			}
			return TRUE;
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** 7CD840: which of its three attacks the holder shows, by what it takes hold of: REACT_3 for a structure, REACT_1 for
	infantry, REACT_2 for the rest, none for one that crashes. They stay till the next one is taken */
//-------------------------------------------------------------------------------------------------
static void showHoldOf(Object *holder, const Object *victim, Bool crashes)
{
	if (!RA3WeaponStatuses::setsReactionStates())
		return;
	ModelConditionFlags clear, set;
	clear.set(MODELCONDITION_REACT_1);
	clear.set(MODELCONDITION_REACT_2);
	clear.set(MODELCONDITION_REACT_3);
	if (!crashes)
		set.set(victim->isKindOf(KINDOF_STRUCTURE) ? MODELCONDITION_REACT_3 :
			victim->isKindOf(KINDOF_INFANTRY) ? MODELCONDITION_REACT_1 : MODELCONDITION_REACT_2);
	holder->clearAndSetModelConditionFlags(clear, set);
}

//-------------------------------------------------------------------------------------------------
// what it holds, as 1.12 has it
//-------------------------------------------------------------------------------------------------
namespace
{
Bool isOfKind(const Object *obj, const char *kind)
{
	return RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), kind );
}

/// (7E2A90; on a bridge, its height) above what it is over
Real heightOver(const Object *obj)
{
	const Coord3D *pos = obj->getPosition();
	return obj->getLayer() <= LAYER_GROUND ? obj->getHeightAboveTerrain() :
		pos->z - TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), nullptr, true );
}

/// (7B93E0) turned where it is about the world's x, then y, then z
void turnBy(Object *obj, const Real (&angle)[3])
{
	Matrix3D m = *obj->getTransformMatrix();
	const Real cx = DetMath::cosf( angle[0] ), sx = DetMath::sinf( angle[0] ), cy = DetMath::cosf( angle[1] ), sy = DetMath::sinf( angle[1] ),
		cz = DetMath::cosf( angle[2] ), sz = DetMath::sinf( angle[2] );
	for (Int c = 0; c < 3; ++c)
	{
		const Real y = m[1][c] * cx - m[2][c] * sx, up = m[2][c] * cx + m[1][c] * sx;
		const Real x = up * sy + m[0][c] * cy;
		m[2][c] = up * cy - m[0][c] * sy;
		m[0][c] = x * cz - y * sz;
		m[1][c] = y * cz + x * sz;
	}
	obj->setTransformMatrix( &m );
}

/// (E2) Uprising's module (its update 7EF1F0) has Red Alert 3's steps with some of its own
Bool isUprising()
{
	return Sage::currentGame() == Sage::Game::Uprising;
}

/// MCV, CONSTRUCTION_YARD: 3, HELD; others: 4, PARALYZED. (Uprising, 7D5FC0: FS_BASE_DEFENSE is HELD too)
DisabledType heldAs(const Object *obj)
{
	return isOfKind( obj, "MCV" ) || isOfKind( obj, "CONSTRUCTION_YARD" ) || (isUprising() && isOfKind( obj, "FS_BASE_DEFENSE" )) ?
		DISABLED_HELD : DISABLED_PARALYZED;
}

/// (7DA2C0; Uprising 7D5FC0: a FLINGABLE_PROP too) what can go up
Bool canRise(const Object *obj)
{
	return obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE ) || isOfKind( obj, "TIME_BOMB" ) ||
		(isUprising() && isOfKind( obj, "FLINGABLE_PROP" ));
}

/// (Uprising 7D5FC0, 7E4BE0) a structure, or one of the others while it is DEPLOYED
Bool staysPut(const Object *obj)
{
	static const Int deployed = ModelConditionFlags::getSingleBitFromName( "DEPLOYED" );
	const Drawable *draw = obj->getDrawable();
	return canRise( obj ) ? deployed >= 0 && draw != nullptr && draw->getModelConditionFlags().test( deployed ) : obj->isKindOf( KINDOF_STRUCTURE );
}

/// (771420) it falls where it is; turns: to a heading drawn, on its way
void fall(Object *obj, RA3PhysicsBehavior *physics, Object *holder, Real speed, const WeaponTemplate *atLanding, Bool turns)
{
	Coord3D v = { 0.0f, 0.0f, speed };
	if (isUprising())
		physics->ra3SetReleaseHeldOnLand();		// (7C8780: LIFTED_INTO_AIR goes as its flight ends)
	obj->setDisabled( DISABLED_FREEFALL );
	physics->ra3LaunchWithVelocity( v, holder, atLanding, turns );
}
} // namespace

/// CSE_RA3_LIFT_RECORDS_OLD=1: one at a time, as before; CSE_RAU_LIFT_RECORDS_OLD=1: Uprising's as before
/*static*/ Bool RA3LiftObjectUpdate::holdsMany()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_LIFT_RECORDS_OLD") ) &&
		(Sage::currentGame() == Sage::Game::RedAlert3 || (isUprising() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RAU_LIFT_RECORDS_OLD") )));
}

/// (Uprising 7D5FC0, 7EF1F0) its holder shows that entry of ModelStateObjectFilters, no longer the one before; -1: none
void RA3LiftObjectUpdate::showEntry( Int entry )
{
	const std::vector<RA3LiftObjectUpdateModuleData::ModelStateEntry> &states = getRA3LiftObjectUpdateModuleData()->m_modelStates;
	ModelConditionFlags clear, set;
	if (m_shown >= 0 && m_shown < (Int)states.size())
		clear.set( states[m_shown].m_condition );
	if (entry >= 0)
		set.set( states[entry].m_condition );
	m_shown = entry;
	getObject()->clearAndSetModelConditionFlags( clear, set );
}

/** (Uprising 7EF430) that one is let down (letDown); its record goes at the next look. (CustomSageEngine) drop FALSE: another object takes its place, or its
	* dynamics move it: only let go */
Bool RA3LiftObjectUpdate::takeHeld( ObjectID id, Bool drop )
{
	const auto its = [id]( const Held &h ) { return h.id == id; };
	std::vector<Held>::iterator it = std::find_if( m_held.begin(), m_held.end(), its );
	if (it == m_held.end())
		return FALSE;
	Held h = *it;
	Object *victim = TheGameLogic->findObjectByID( id );
	if (drop)
	{
		letDown( h, victim );
		it = std::find_if( m_held.begin(), m_held.end(), its );
		if (it != m_held.end())
			*it = h;
		return TRUE;
	}
	m_held.erase( it );
	if (victim != nullptr)
	{
		victim->clearDisabled( heldAs( victim ) );
		RA3WeaponStatuses::set( victim, "LIFTED_INTO_AIR", FALSE );
		victim->clearModelConditionState( MODELCONDITION_STUNNED_FLAILING );
	}
	return TRUE;
}

/** (7CD840, E1) one more hold of one it has: TimeIncrement longer, MaxTimeLifted at most. A new one: three draws for its turning (73D270); it
	* flails; the holder shows what it took. One already in the air, and not by such a lift, is thrown down; the rest is LIFTED_INTO_AIR. (That goes by
	* the AttributeModifier of SoftLandingWeapon, as that is over: 4E8D56. The weapon does not take one that is an AIRBORNE_TARGET, 78CDE0 to 711780: let go
	* from above its AirborneTargetingHeight it keeps the status, for FREEFALL stops its AI, 7114B0.) Neither moves nor acts till it is let go, all but a TIME_BOMB */
void RA3LiftObjectUpdate::hold( Object *victim )
{
	if (victim == nullptr)
		return;
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	const UnsignedInt more = (UnsignedInt)d->m_timeIncrement;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
	for (Held &h : m_held)
		if (h.id == victim->getID())
		{
			h.left = std::min( h.left + more, d->m_maxTimeLifted );
			return;
		}
	Held h;
	h.id = victim->getID();
	h.left = more;
	const Real fastest = isUprising() ? d->m_rotationSpeed : 1.0f;
	for (Real &t : h.turn)
		t = GameLogicRandomValueReal( 0.0f, fastest );
	h.at = *victim->getPosition();
	h.thrown = victim->isAirborneTarget() && !RA3WeaponStatuses::isOn( victim, "LIFTED_INTO_AIR" );
	h.stays = isUprising() && !h.thrown && staysPut( victim );
	m_held.push_back( h );
	if (isUprising())
	{
		// (7D5FC0, E2; not its Shader on what is lifted, nor the shaking of the camera, 7D64B0) the first entry whose filter takes it; a base defense
		// does not flail; one that is thrown down neither; and what its holder rides in goes on
		const std::vector<RA3LiftObjectUpdateModuleData::ModelStateEntry> &states = d->m_modelStates;
		for (size_t i = 0; i < states.size(); ++i)
			if (!states[i].m_filter.isSet() || states[i].m_filter.matches( victim, getObject() ))
			{
				showEntry( (Int)i );
				break;
			}
		if (h.thrown)
			throwDown( victim );
		else
		{
			RA3WeaponStatuses::set( victim, "LIFTED_INTO_AIR", TRUE );
			if (!isOfKind( victim, "FS_BASE_DEFENSE" ))
				victim->setModelConditionState( MODELCONDITION_STUNNED_FLAILING );
		}
		if (!isOfKind( victim, "TIME_BOMB" ) && getObject()->getContainedBy() != victim)
			victim->setDisabled( heldAs( victim ) );
		return;
	}
	victim->setModelConditionState( MODELCONDITION_STUNNED_FLAILING );
	showHoldOf( getObject(), victim, h.thrown );
	if (h.thrown)
		throwDown( victim );
	else
		RA3WeaponStatuses::set( victim, "LIFTED_INTO_AIR", TRUE );
	if (!isOfKind( victim, "TIME_BOMB" ))
		victim->setDisabled( heldAs( victim ) );
}

/** (770810, E1 + E2) at 20 a frame to the ground 300 ahead of where it points, and it dies there, killed by the holder. (1.12 means to go on as
	* far as it has come when that is 50 or more, but measures it from itself: always 300. It never reads AirplaneCrashWeapon) */
void RA3LiftObjectUpdate::throwDown( Object *victim )
{
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( victim );
	if (physics == nullptr)
		return;
	const Real AHEAD = isUprising() ? 0.0f : 300.0f, SPEED = 20.0f, angle = victim->getOrientation();		// (Uprising 7820F0, E2: straight down)
	Coord3D to = *victim->getPosition();
	to.x += DetMath::cosf( angle ) * AHEAD;
	to.y += DetMath::sinf( angle ) * AHEAD;
	// (85B9D0) the ground or the sea's surface, whichever is higher; no bridge
	Real sea = 0.0f;
	to.z = TheTerrainLogic->getGroundHeight( to.x, to.y );
	if (TheTerrainLogic->isUnderwater( to.x, to.y, &sea ) && sea > to.z)
		to.z = sea;
	physics->ra3SetKillOnLand();
	physics->ra3LaunchCurve( to, 0.0f, SPEED, getObject(), nullptr );
}

/** (7D6100, E1) infantry, a vehicle, a TIME_BOMB: taken out of its flight; below MaxElevationFromGround up by LiftVelocity, turning the faster
	* the higher it is; its time over, it falls. Infantry with a tenth of its health or less is let go at once, to die where it lands.
	* TRUE: no longer held */
Bool RA3LiftObjectUpdate::raise( Held &held, Object *victim )
{
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( victim );
	if (physics != nullptr && physics->ra3InFlight())
	{
		physics->ra3AbortFlight();
		victim->setModelConditionState( MODELCONDITION_STUNNED_FLAILING );
	}
	Bool over = held.left == 0;
	if (!over)
	{
		if (d->m_maxElevation > heightOver( victim ))
		{
			Coord3D pos = *victim->getPosition();
			pos.z += d->m_liftVelocity;
			victim->setPosition( &pos );
		}
		// (Uprising 7E4A00, E2: a fifth of it at any height: the byte CC5791 is 1, and nothing writes it)
		const Real part = isUprising() ? 0.2f : heightOver( victim ) / d->m_maxElevation;
		const Real angle[3] = { held.turn[0] * part, held.turn[1] * part, held.turn[2] * part };
		turnBy( victim, angle );
		--held.left;
	}
	else if (physics != nullptr)
		fall( victim, physics, getObject(), 0.0f, nullptr, TRUE );
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( victim ))
		if (ai->getRA3CurLocomotor() != nullptr)
			RA3AIUpdateInterface::ra3AirborneTargetStep( victim, ai->getRA3CurLocomotor() );
	if (isUprising())
		return over;		// (7E4A00: the weak ones are held as any other)

	const Real DOOMED = 0.1f, DOWN = -15.0f;
	const BodyModuleInterface *body = victim->getBodyModule();
	if (!victim->isKindOf( KINDOF_INFANTRY ) || body == nullptr || body->getHealth() / body->getMaxHealth() > DOOMED)
		return over;
	RA3WeaponStatuses::set( victim, "UNCONTROLLABLY_SCARED", TRUE );
	victim->setModelConditionState( MODELCONDITION_IMPENDING_DOOM );
	if (physics != nullptr)
	{
		physics->ra3SetKillOnLand();
		fall( victim, physics, getObject(), DOWN, nullptr, TRUE );
	}
	return TRUE;
}

/// (7CD7B0, 7B9760, E1) a building: one draw a frame, that far off along both of its own axes. TRUE: no longer held
Bool RA3LiftObjectUpdate::shake( Held &held, Object *victim )
{
	if (held.left == 0)
		return TRUE;
	const Real most = getRA3LiftObjectUpdateModuleData()->m_maxStructureShakeVelocity, by = GameLogicRandomValueReal( -most, most );
	Matrix3D m = *victim->getTransformMatrix();
	for (Int r = 0; r < 3; ++r)
		m[r][3] += (m[r][0] + m[r][1]) * by;
	victim->setTransformMatrix( &m );
	--held.left;
	return FALSE;
}

/** (7D6370, E1) let go, unless it is dead: it can act again. One thrown down is caught and lives; a building is back in its place; any other falls
	* (once more, when its time was over: 7D6100 has dropped it already), upright over water, and SoftLandingWeapon is fired at it where it lands */
void RA3LiftObjectUpdate::letDown( Held &held, Object *victim )
{
	if (victim == nullptr || victim->isEffectivelyDead())
		return;
	victim->clearDisabled( heldAs( victim ) );
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( victim );
	const Coord3D pos = *victim->getPosition();
	if (held.thrown)
	{
		if (physics != nullptr)
		{
			physics->ra3SpareOnLand();
			physics->ra3AbortFlight();
		}
		if (AIUpdateInterface *ai = victim->getAI())
			{
				const RA3Orders::AsCommand asCommand;	// (7D6370 -> 787500)
				RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI );
			}
		return;
	}
	if (isUprising() ? staysPut( victim ) : victim->isKindOf( KINDOF_STRUCTURE ))
	{
		if (isUprising())
			victim->clearModelConditionState( MODELCONDITION_STUNNED_FLAILING );
		if (pos.x != held.at.x || pos.y != held.at.y || pos.z != held.at.z)
		{
			victim->setPosition( &held.at );
			return;
		}
	}
	else if (TheTerrainLogic->isUnderwater( pos.x, pos.y ))
		victim->setOrientation( 0.0f );
	held.left = 0;
	if (physics != nullptr)
		fall( victim, physics, getObject(), 0.0f, getRA3LiftObjectUpdateModuleData()->m_softLandingWeapon, isUprising() );	// (7CDE50's sixth argument: 0; Uprising 7E4BE0: 1)
	else if (isUprising())
		held.id = INVALID_ID;
}

/// (7DA4D0) all of them, at once
void RA3LiftObjectUpdate::letAllDown()
{
	std::vector<Held> all;
	all.swap( m_held );
	for (Held &h : all)
		letDown( h, TheGameLogic->findObjectByID( h.id ) );
}

/// (7DA2C0, E1) each frame: one gone is forgotten, for one dead the time is over; one thrown down is held till it is dead
void RA3LiftObjectUpdate::stepHeld()
{
	for (size_t i = 0; i < m_held.size();)
	{
		Held h = m_held[i];
		Object *victim = TheGameLogic->findObjectByID( h.id );
		Bool over = victim == nullptr;
		if (!over)
		{
			const Bool dead = victim->isEffectivelyDead();
			if (dead)
				h.left = 0;
			if (h.thrown)
				over = dead;
			else if (!h.stays && canRise( victim ))
				over = raise( h, victim );
			else if (h.stays || victim->isKindOf( KINDOF_STRUCTURE ))
				over = shake( h, victim );
			if (over)
				letDown( h, victim );
		}
		// (what falls can hurt others, and the holder with them: all may have been let go meanwhile)
		if (i >= m_held.size() || m_held[i].id != h.id)
			return;
		if (over)
			m_held.erase( m_held.begin() + i );
		else
			m_held[i++] = h;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::onDie( const DamageInfo * )
{
	if (holdsMany())
		letAllDown();
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::onDisabledEdge( Bool nowDisabled )
{
	if (nowDisabled && holdsMany())
		letAllDown();
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::lift( Object *victim, UnsignedInt lifetime )
{
	if (holdsMany())
	{
		hold( victim );
		return;
	}
	if (victim && !victim->isEffectivelyDead() && m_victim != victim->getID())
		showHoldOf(getObject(), victim, isAirborneCrashTarget(victim));
	const Bool isCrash = !liftAaFlailOld() && isAirborneCrashTarget(victim);
	const Bool allowAirborne = !liftAaFlailOld() &&
		victim != nullptr && (isCrash || RA3WeaponStatuses::isOn(victim, "LIFTED_INTO_AIR"));
	if (!victim || victim->isEffectivelyDead() || victim->isKindOf(KINDOF_STRUCTURE) ||
	    (!allowAirborne && victim->isAirborneTarget()))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_victim != victim->getID())
	{
		setCrashingAirborneFor(this, INVALID_ID);
		m_victimIsAirborneCrash = FALSE;
		if (Object *old = TheGameLogic->findObjectByID(m_victim))
			letGo(old);
		m_victim = victim->getID();
		m_victimIsAirborneCrash = isCrash;
		if (isCrash && ykAirborneKillOn())
			setCrashingAirborneFor(this, m_victim);
		m_started = now;
		m_holdLeft = 0.0f;
		m_holds = 0;
		// (P2) one in flight (thrown, coming down) is taken out of it where it is (7BA340 (0, 1))
		if (RA3PhysicsBehavior *physics = ballisticPhysics(victim))
			physics->ra3AbortFlight();
		if (isCrash && ykAirborneKillOn())
		{
			if (PhysicsBehavior *phys = victim->getPhysics())
			{
				phys->scrubVelocity2D(0.0f);
				phys->scrubVelocityZ(0.0f);
			}
		}
		victim->setDisabled(DISABLED_HELD);
		setLifted(victim, TRUE);
		applyModelStateForVictim(victim, TRUE);
		if (AIUpdateInterface *ai = victim->getAI())
		{
			if (isCrash && ykAirborneKillOn())
				RA3AIUpdateInterface::fromAI(ai)->ra3WakeNow();
			else
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
		}
	}
	m_until = now + lifetime;
	// (P2) each hold adds TimeIncrement, MaxTimeLifted at most: whole frames (7D6100's counter is an integer; 0.5 s at 15
	// frames a second makes 7, as the original's other times: truncated)
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	m_holdLeft += (Real)(Int)d->m_timeIncrement;
	if (m_holdLeft > (Real)d->m_maxTimeLifted)
		m_holdLeft = (Real)d->m_maxTimeLifted;
	++m_holds;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** Let go: it comes down (lowering) */
//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::letGo( Object *victim )
{
	setCrashingAirborneFor(this, INVALID_ID);
	m_victimIsAirborneCrash = FALSE;
	m_victim = INVALID_ID;
	if (!victim)
		return;
	applyModelStateForVictim(victim, FALSE);
	if (const WeaponTemplate *softWpn = getRA3LiftObjectUpdateModuleData()->m_softLandingWeapon)
		if (!victim->isEffectivelyDead())
			TheWeaponStore->createAndFireTempWeapon(softWpn, getObject(), victim);
	// (P2) thrown with no velocity by its holder (771420 (0, holder, -, random heading)): straight down to the ground,
	// turning to a random heading; held till it lands
	if (RA3PhysicsBehavior *physics = ballisticPhysics(victim))
	{
		if (ballisticLog())
			fprintf(stderr, "[ra3ballistic] frame %u %u let go by %u after %u holds (held since frame %u)\n", TheGameLogic->getFrame(),
				(unsigned)victim->getID(), (unsigned)getObject()->getID(), m_holds, m_started);
		physics->ra3SetReleaseHeldOnLand();
		Coord3D none;
		none.zero();
		physics->ra3LaunchWithVelocity(none, getObject(), nullptr, TRUE);
		if (physics->ra3InFlight())
			return;
		victim->clearDisabled(DISABLED_HELD);
		setLifted(victim, FALSE);
		return;
	}
	// (the one still coming down from before: on the ground now)
	if (Object *before = TheGameLogic->findObjectByID(m_lowering))
	{
		Coord3D pos = *before->getPosition();
		pos.z = groundUnder(before);
		before->setPosition(&pos);
		before->clearDisabled(DISABLED_HELD);
		setLifted(before, FALSE);
	}
	m_lowering = victim->getID();
	m_fallSpeed = 0;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LiftObjectUpdate::update()
{
	if (holdsMany())
		stepHeld();
	if (m_shown >= 0 && m_held.empty())
		showEntry( -1 );		// (7EF36E)
	const RA3LiftObjectUpdateModuleData *d = getRA3LiftObjectUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (P2) LiftVelocity a logic frame (the original's; half of it when ours ran at 30 frames a second)
	const Bool ballistic = ballisticPhysics(TheGameLogic->findObjectByID(m_victim)) != nullptr;
	const Real step = ballistic ? d->m_liftVelocity : d->m_liftVelocity * 0.5f;
	const Real top = liftOld() ? (d->m_maxElevation < MAX_HEIGHT ? d->m_maxElevation : MAX_HEIGHT) : d->m_maxElevation;
	// coming down, held till it is on the ground
	if (Object *down = TheGameLogic->findObjectByID(m_lowering))
	{
		Coord3D pos = *down->getPosition();
		const Real ground = groundUnder(down);
		Real drop = step;
		if (!liftOld())
		{
			const Real fps = (Real)LOGICFRAMES_PER_SECOND;
			m_fallSpeed += 225.0f / (fps * fps);
			drop = m_fallSpeed;
		}
		pos.z = pos.z - drop > ground ? pos.z - drop : ground;
		down->setPosition(&pos);
		if (pos.z <= ground)
		{
			down->clearDisabled(DISABLED_HELD);
			setLifted(down, FALSE);
			m_lowering = INVALID_ID;
			m_fallSpeed = 0;
		}
	}
	else
		m_lowering = INVALID_ID;
	Object *victim = TheGameLogic->findObjectByID(m_victim);
	const Bool isAircraftCrash = victim != nullptr && !liftAaFlailOld() &&
		(ykAirborneKillOn() ? m_victimIsAirborneCrash : victim->isKindOf(KINDOF_AIRCRAFT));
	// (P2) held while its holds last (the original's counter), not while she shoots
	const Bool over = isAircraftCrash ? FALSE : (ballistic ? m_holdLeft <= 0.0f : (now > m_until || now > m_started + d->m_maxTimeLifted));
	if (victim && (victim->isEffectivelyDead() || obj->isEffectivelyDead() || over))
	{
		if (victim->isEffectivelyDead() || (isAircraftCrash && ykAirborneKillOn() && obj->isEffectivelyDead()))
		{
			applyModelStateForVictim(victim, FALSE);
			victim->clearDisabled(DISABLED_HELD);
			setLifted(victim, FALSE);
			setCrashingAirborneFor(this, INVALID_ID);
			m_victimIsAirborneCrash = FALSE;
			m_victim = INVALID_ID;
		}
		else
			letGo(victim);
		victim = nullptr;
	}
	if (victim)
	{
		updateImpendingDoom(victim);
		Coord3D pos = *victim->getPosition();
		const Real ground = groundUnder(victim);
		if (isAircraftCrash)
		{
			if (ykAirborneKillOn())
			{
				if (PhysicsBehavior *phys = victim->getPhysics())
				{
					phys->scrubVelocity2D(0.0f);
					phys->scrubVelocityZ(0.0f);
				}
			}
			const Real crashStep = 15.0f > step ? 15.0f : step;
			pos.z = pos.z - crashStep > ground ? pos.z - crashStep : ground;
			victim->setPosition(&pos);
			if (pos.z <= ground + 0.5f)
			{
				applyModelStateForVictim(victim, FALSE);
				victim->clearDisabled(DISABLED_HELD);
				setLifted(victim, FALSE);
				setCrashingAirborneFor(this, INVALID_ID);
				m_victimIsAirborneCrash = FALSE;
				m_victim = INVALID_ID;
				crashLiftedAircraft(obj, victim, d->m_airplaneCrashWeapon);
			}
		}
		else if (ballistic)
		{
			// (7D6100: below the top, up LiftVelocity; one hold frame less)
			if (top > pos.z - ground)
			{
				pos.z += step;
				victim->setPosition(&pos);
			}
			m_holdLeft -= 1.0f;
		}
		else if (pos.z < ground + top)
		{
			pos.z = pos.z + step < ground + top ? pos.z + step : ground + top;
			victim->setPosition(&pos);
		}
	}
	else
	{
		setCrashingAirborneFor(this, INVALID_ID);
		m_victimIsAirborneCrash = FALSE;
		m_victim = INVALID_ID;
	}

	for (size_t i = 0; i < m_areaVictims.size();)
	{
		Object *av = TheGameLogic->findObjectByID(m_areaVictims[i].id);
		if (!av || av->isEffectivelyDead() || obj->isEffectivelyDead() || now >= m_areaVictims[i].untilFrame)
		{
			if (av)
			{
				applyModelStateForVictim(av, FALSE);
				if (av->isEffectivelyDead())
				{
					av->clearDisabled(DISABLED_HELD);
					setLifted(av, FALSE);
				}
				else
				{
					if (const WeaponTemplate *softWpn = d->m_softLandingWeapon)
						TheWeaponStore->createAndFireTempWeapon(softWpn, obj, av);
					if (RA3PhysicsBehavior *phys = ballisticPhysics(av))
					{
						phys->ra3SetReleaseHeldOnLand();
						Coord3D none;
						none.zero();
						phys->ra3LaunchWithVelocity(none, obj, nullptr, TRUE);
						if (!phys->ra3InFlight())	// (771420: an aircraft alive is not thrown; letGo looks as well)
						{
							av->clearDisabled(DISABLED_HELD);
							setLifted(av, FALSE);
						}
					}
					else
					{
						Coord3D p = *av->getPosition();
						p.z = groundUnder(av);
						av->setPosition(&p);
						av->clearDisabled(DISABLED_HELD);
						setLifted(av, FALSE);
						if (TheAI && !av->isEffectivelyDead())
							RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(av, obj->getID(), TRUE);
					}
				}
			}
			m_areaVictims.erase(m_areaVictims.begin() + i);
		}
		else
		{
			Coord3D pos = *av->getPosition();
			const Real ground = groundUnder(av);
			if (pos.z < ground + top)
			{
				// (0x7D6100: below the top, up LiftVelocity a frame)
				pos.z += d->m_liftVelocity;
				av->setPosition(&pos);
			}
			++i;
		}
	}
	return (m_victim == INVALID_ID && m_lowering == INVALID_ID && m_areaVictims.empty() && m_held.empty()) ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::onDelete()
{
	letAllDown();
	const Bool wasCrash = m_victimIsAirborneCrash;
	setCrashingAirborneFor(this, INVALID_ID);
	m_victimIsAirborneCrash = FALSE;
	// (P2) the one it holds is let go (thrown down)
	if (Object *held = TheGameLogic->findObjectByID(m_victim))
	{
		if (wasCrash && ykAirborneKillOn())
		{
			applyModelStateForVictim(held, FALSE);
			held->clearDisabled(DISABLED_HELD);
			setLifted(held, FALSE);
			m_victim = INVALID_ID;
		}
		else if (ballisticPhysics(held) && !held->isEffectivelyDead())
		{
			letGo(held);
			m_victim = INVALID_ID;
		}
	}
	for (ObjectID id : { m_victim, m_lowering })
		if (Object *o = TheGameLogic->findObjectByID(id))
		{
			Coord3D pos = *o->getPosition();
			pos.z = groundUnder(o);
			o->setPosition(&pos);
			o->clearDisabled(DISABLED_HELD);
			setLifted(o, FALSE);
			if (TheAI && !o->isEffectivelyDead())
				RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(o, getObject()->getID(), TRUE);
		}
	for (const AreaLiftedEntry &e : m_areaVictims)
		if (Object *o = TheGameLogic->findObjectByID(e.id))
		{
			applyModelStateForVictim(o, FALSE);
			Coord3D pos = *o->getPosition();
			pos.z = groundUnder(o);
			o->setPosition(&pos);
			o->clearDisabled(DISABLED_HELD);
			setLifted(o, FALSE);
			if (TheAI && !o->isEffectivelyDead())
				RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(o, getObject()->getID(), TRUE);
		}
	m_areaVictims.clear();
	m_victim = m_lowering = INVALID_ID;
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_victim );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the one it holds, till when, since when, the one coming down
	* 2: (2026-10-30) how fast that one falls
	* 3: (P2) how long it is held still, the holds
	* 4: those it holds
	* 5: (Uprising) those that are shaken, what its holder shows */
//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 5;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_victim );
	xfer->xferUnsignedInt( &m_until );
	xfer->xferUnsignedInt( &m_started );
	xfer->xferObjectID( &m_lowering );
	if (version >= 2)
		xfer->xferReal( &m_fallSpeed );
	if (version >= 3)
	{
		xfer->xferReal( &m_holdLeft );
		xfer->xferUnsignedInt( &m_holds );
	}
	if (version >= 4)
	{
		UnsignedShort count = (UnsignedShort)m_held.size();
		xfer->xferUnsignedShort( &count );
		m_held.resize( count );
		for (Held &h : m_held)
		{
			xfer->xferObjectID( &h.id );
			xfer->xferUnsignedInt( &h.left );
			for (Real &t : h.turn)
				xfer->xferReal( &t );
			xfer->xferCoord3D( &h.at );
			xfer->xferBool( &h.thrown );
			if (version >= 5)
				xfer->xferBool( &h.stays );
		}
	}
	if (version >= 5)
		xfer->xferInt( &m_shown );
}

//-------------------------------------------------------------------------------------------------
void RA3LiftObjectUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
