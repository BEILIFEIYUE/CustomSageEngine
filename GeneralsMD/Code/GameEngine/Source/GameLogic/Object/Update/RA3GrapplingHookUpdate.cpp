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
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameClient/RA3DrawableExtension.h"

static void parseGrappleFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

static Bool ra3HarpoonKeepAliveOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HARPOON_KEEPALIVE_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

static Bool ra3ApocHarpoonRewriteOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_APOC_HARPOON_REWRITE_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

// 2D OBB / circle SAT overlap test matching retail 0x007CD250 + 0x006FBE70 front-hull collision
static Bool ra3ShapesOverlap2D(const Object *a, const Object *b)
{
	if (!a || !b)
		return FALSE;
	const GeometryInfo &ga = a->getGeometryInfo();
	const GeometryInfo &gb = b->getGeometryInfo();
	Coord3D ca, cb;
	ga.getCenterPosition(*a->getPosition(), ca);
	gb.getCenterPosition(*b->getPosition(), cb);
	const Bool boxA = (ga.getGeomType() == GEOMETRY_BOX);
	const Bool boxB = (gb.getGeomType() == GEOMETRY_BOX);
	const Real hxA = ga.getMajorRadius(), hyA = boxA ? ga.getMinorRadius() : ga.getMajorRadius();
	const Real hxB = gb.getMajorRadius(), hyB = boxB ? gb.getMinorRadius() : gb.getMajorRadius();
	if (!boxA && !boxB)
	{
		const Real dx = cb.x - ca.x, dy = cb.y - ca.y;
		const Real r = hxA + hxB + 1.0f;
		return (dx * dx + dy * dy) <= r * r;
	}
	const Real angA = a->getOrientation(), angB = b->getOrientation();
	const Real cA = Cos(angA), sA = Sin(angA);
	const Real cB = Cos(angB), sB = Sin(angB);
	const Real dx = cb.x - ca.x, dy = cb.y - ca.y;
	auto axisOverlap = [&](Real ax, Real ay) -> Bool
	{
		const Real dist = fabsf(dx * ax + dy * ay);
		const Real projA = boxA ? (hxA * fabsf(cA * ax + sA * ay) + hyA * fabsf(-sA * ax + cA * ay)) : hxA;
		const Real projB = boxB ? (hxB * fabsf(cB * ax + sB * ay) + hyB * fabsf(-sB * ax + cB * ay)) : hxB;
		return dist <= (projA + projB + 1.0f);
	};
	if (boxA && (!axisOverlap(cA, sA) || !axisOverlap(-sA, cA)))
		return FALSE;
	if (boxB && (!axisOverlap(cB, sB) || !axisOverlap(-sB, cB)))
		return FALSE;
	return TRUE;
}

static Bool ra3PosValidForObject(const Object *who, const Coord3D &p)
{
	if (!who || !TheTerrainLogic)
		return TRUE;
	Real waterZ = 0.0f, groundZ = TheTerrainLogic->getGroundHeight(p.x, p.y);
	const Bool uw = TheTerrainLogic->isUnderwater(p.x, p.y, &waterZ, &groundZ);
	const AIUpdateInterface *ai = who->getAI();
	if (!ai)
		return TRUE;
	const LocomotorSurfaceTypeMask surf = ai->getLocomotorSetValidSurfaces();
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	const UnsignedInt ra3Surf = ra3Ai ? ra3Ai->getRA3LocomotorSet().getValidRA3Surfaces() : 0;
	if ((surf & LOCOMOTORSURFACE_AIR) != 0 || (ra3Surf & 0x08u) != 0)
		return TRUE;
	if (uw && (waterZ - groundZ) > 5.0f)
		return (surf & LOCOMOTORSURFACE_WATER) != 0 || (ra3Surf & 0x32u) != 0;
	return (surf & (LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_CLIFF | LOCOMOTORSURFACE_RUBBLE)) != 0 || (ra3Surf & 0x05u) != 0;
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
/// (7D5BD0 E2; the bits by the executable's own names) it lets go of what comes under the iron curtain, and when the one with the hook
/// moves or turns itself. (7788C0, 7D8120 E1: the turn is that of its mover's last step, gone when it stands. Ours come from the mover, not
/// from the drawable's TURN_* conditions: those are only made to draw.) CSE_RA3_GRAPPLE_LETGO_OLD=1: neither is looked at, but whether
/// the victim is in something or off the map and whether the one with the hook is disabled, as before
static Bool ra3HookLetGoOld()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_GRAPPLE_LETGO_OLD");
	return old != nullptr && old[0] == '1';
}

/// (7CCEA0, 7CD100 E1) what is hooked cannot drive, by its IMMOBILE status alone: it still shoots and keeps its orders. Only a dead one is
/// not taken. CSE_RA3_GRAPPLE_HELD_OLD=1: disabled (HELD) and made idle, and only when the hook is free and allowed, as before
static Bool ra3HookOnlyStops()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_GRAPPLE_HELD_OLD");
	return ra3ApocHarpoonRewriteOn() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// CSE_RA3_GRAPPLE_STEPS_OLD=1: whether it is there worked out here (flat boxes with 1 to spare), never past its target, at most half each
static Bool stepsAsOriginal()
{
	return ra3ApocHarpoonRewriteOn() && !ra3HookLetGoOld() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_GRAPPLE_STEPS_OLD"));
}

static Bool ra3HookLetsGo( const Object *hooker, const Object *victim )
{
	if (ra3HookLetGoOld())
		return victim->isContained() || RA3WeaponStatuses::isOn(victim, "NOT_IN_WORLD") || hooker->isDisabled();
	if (RA3WeaponStatuses::isOn(victim, "UNDER_IRON_CURTAIN"))
		return TRUE;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(hooker);
	if (ai == nullptr)
		return FALSE;
	if (ai->isMoving())
		return TRUE;
	const RA3Mover *mover = ai->getRA3Mover();
	return mover != nullptr && mover->steppedBefore(TheGameLogic->getFrame()) && mover->getLoco().turnDir != 0;
}

//-------------------------------------------------------------------------------------------------
/// (7061C0 E2: 0x808) held or infiltrated it goes on; under any other disabling it waits, the hook kept
DisabledMaskType RA3GrapplingHookUpdate::getDisabledTypesToProcess() const
{
	return ra3ApocHarpoonRewriteOn() && !ra3HookLetGoOld() ? MAKE_DISABLED_MASK2(DISABLED_HELD, DISABLED_HACKED)
		: UpdateModule::getDisabledTypesToProcess();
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
	* GrapplingHookUpdate keeps it), out when it lets go. Draw only. CSE_RA3_HARPOON_BEAM=0: none */
static WeaponSlotType harpoonWeaponSlot( const Object *obj )
{
	if (obj != nullptr)
		for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
			if (RA3WeaponSet::of(obj).getRA3SlotIdOf((WeaponSlotType)i) == 2)
				return (WeaponSlotType)i;
	return SECONDARY_WEAPON;
}

static void harpoonBeam( Object *obj, Object *victim, Bool on )
{
	static const Bool beam = !getenv("CSE_RA3_HARPOON_BEAM") || getenv("CSE_RA3_HARPOON_BEAM")[0] != '0';
	Drawable *draw = obj ? obj->getDrawable() : nullptr;
	if (!beam || !draw)
		return;
	const char *harpoonOld = CSE_LOGIC_ENV("CSE_RA3_HARPOON_FX_OLD");
	const Bool harpoonFix = !(harpoonOld != nullptr && harpoonOld[0] == '1') &&
		TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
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
	const char *harpoonOld = CSE_LOGIC_ENV("CSE_RA3_HARPOON_FX_OLD");
	const Bool harpoonFix = !(harpoonOld != nullptr && harpoonOld[0] == '1') &&
		TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
	Int *firing = RA3DrawableExtension::firingSlot();
	if (harpoonFix)
	{
		firing[0] = 2; // SECONDARY_WEAPON (FX_Harpoon grinder mouth bone)
		firing[1] = 0;
		firing[2] = (Int)obj->getID();
	}
	TheRA3WeaponStore->createAndForceFireTempWeapon(wt, obj, victim);
	if (harpoonFix)
		firing[0] = -1;
}

//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::hook( Object *victim )
{
	const Bool onlyStops = ra3HookOnlyStops();
	if (!victim || victim == getObject() || victim->isEffectivelyDead())
		return;
	if (!onlyStops && (!allowed() || m_victim != INVALID_ID))
		return;
	const Bool rewriteOn = ra3ApocHarpoonRewriteOn();
	if (!rewriteOn && (victim->isKindOf(KINDOF_STRUCTURE) || victim->isKindOf(KINDOF_IMMOBILE)))
		return;
	if (rewriteOn && ra3HookLetGoOld() && ra3HookLetsGo(getObject(), victim))
		return;
	m_victim = victim->getID();
	m_arrived = FALSE;
	m_nextGrind = 0;
	m_nextVisualBounce = 0;
	const Bool isStructure = victim->isKindOf(KINDOF_STRUCTURE);
	if (onlyStops)
		RA3WeaponStatuses::setByEngine(victim, "IMMOBILE", TRUE);
	else if (!rewriteOn || !isStructure)
		victim->setDisabled(DISABLED_HELD);
	// (R11.1 (2)) Red Alert 3's statuses for it: the vehicle IS_BEING_DRAGGED (it cannot pack or unpack), the tank
	// GRAPPLE_UPDATE_ACTIVE
	RA3WeaponStatuses::setByEngine(victim, "IS_BEING_DRAGGED", TRUE);
	RA3WeaponStatuses::setByEngine(getObject(), "GRAPPLE_UPDATE_ACTIVE", TRUE);
	const char *harpoonOld = CSE_LOGIC_ENV("CSE_RA3_HARPOON_FX_OLD");
	if (!(harpoonOld != nullptr && harpoonOld[0] == '1') && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
		getObject()->setModelConditionState(MODELCONDITION_WEAPONSTATE_ONE);
	if (!onlyStops && (!rewriteOn || !isStructure))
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
		// (7CD100, E1) its two statuses and its way, nothing else: whoever else holds it goes on. CSE_RA3_GRAPPLE_FREE_OLD=1: it is not HELD any more
		if ((!ra3ApocHarpoonRewriteOn() || !victim->isKindOf(KINDOF_STRUCTURE)) &&
				!(ra3HookOnlyStops() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_GRAPPLE_FREE_OLD"))))
			victim->clearDisabled(DISABLED_HELD);
		if (ra3HookOnlyStops())
			RA3WeaponStatuses::setByEngine(victim, "IMMOBILE", FALSE);
		RA3WeaponStatuses::setByEngine(victim, "IS_BEING_DRAGGED", FALSE);
		// (7CD100 E1) let go alive it has no way any more: where it was going from is not where it is
		if (!ra3HookLetGoOld() && !victim->isEffectivelyDead())
			if (AIUpdateInterface *ai = victim->getAI())
				ai->destroyPath();
	}
	if (m_victim != INVALID_ID)
	{
		RA3WeaponStatuses::setByEngine(getObject(), "GRAPPLE_UPDATE_ACTIVE", FALSE);
		if (stepsAsOriginal())
			RA3WeaponStatuses::setByEngine(getObject(), "GRAPPLE_UPDATE_BEING_MOVED", FALSE);
		const char *harpoonOld = CSE_LOGIC_ENV("CSE_RA3_HARPOON_FX_OLD");
		if (!(harpoonOld != nullptr && harpoonOld[0] == '1') && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
		{
			// Keep WEAPONSTATE_ONE (FX_Harpoon grinder spark/glow) while Apocalypse stays in Harpoon toggle mode
			if (!ra3ApocHarpoonRewriteOn() || !RA3WeaponStatuses::isOn(getObject(), "GENERIC_TOGGLE_STATE"))
				getObject()->clearModelConditionState(MODELCONDITION_WEAPONSTATE_ONE);
		}
		harpoonBeam(getObject(), victim, FALSE);
	}
	m_victim = INVALID_ID;
	m_arrived = FALSE;
	m_nextGrind = 0;
}

//-------------------------------------------------------------------------------------------------
/// 7CD790 (E2; by 6DD630 from 7AE860, as a kind of disabling comes on): it lets go, unless that is HELD (3). CSE_RA3_DISABLED_TELLS_OLD=1: it holds on
void RA3GrapplingHookUpdate::ra3NoteDisabled( Object *obj, DisabledType type )
{
	RA3GrapplingHookUpdate *hook = type != DISABLED_HELD ? of(obj) : nullptr;
	if (hook != nullptr && hook->m_victim != INVALID_ID && ra3HookOnlyStops() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DISABLED_TELLS_OLD")))
		hook->release(TheGameLogic->findObjectByID(hook->m_victim));
}

//-------------------------------------------------------------------------------------------------
/// (6FC160, 7E3B80) put there, down on the ground, the water, or the bridge it is on
static void putDown( Object *obj, const Coord3D &at )
{
	obj->setPosition(&at);
	const Real over = obj->getLayer() > LAYER_GROUND ? at.z - TheTerrainLogic->getLayerHeight(at.x, at.y, obj->getLayer()) : obj->getHeightAboveTerrainOrWater();
	if (over != 0.0f)
	{
		Coord3D down = at;
		down.z -= over;
		obj->setPosition(&down);
	}
}

/// 73CA90 (E1): each MinBounceDelay to MaxBounceDelay (a draw of the logic's) it is shaken by BouncePercentage of how their CrushableLevels compare
void RA3GrapplingHookUpdate::shakeVictim( Object *victim )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_nextVisualBounce > now || victim->isEffectivelyDead())
		return;
	const RA3GrapplingHookUpdateModuleData *d = getRA3GrapplingHookUpdateModuleData();
	const Object *obj = getObject();
	const Real theirs = (Real)victim->getCrushableLevel();
	const Coord3D &at = *victim->getPosition(), &from = *obj->getPosition();
	if (victim->getDrawable() != nullptr && theirs != 0.0f)
		RA3DrawableExtension::applyBounce(victim->getDrawable(), (Real)obj->getCrushableLevel() / theirs * d->m_bouncePercentage, DETMATH_atan2f(at.y - from.y, at.x - from.x));
	m_nextVisualBounce = now + (UnsignedInt)(GameLogicRandomValueReal(d->m_minBounceDelay, d->m_maxBounceDelay) * LOGICFRAMES_PER_SECOND);
}

/// 7CD500 (E1): the one hooked to there; where none of its locomotors goes on it is crushed, and the hook is free. FALSE: it is
Bool RA3GrapplingHookUpdate::pullIn( Object *victim, const Coord3D &to )
{
	putDown(victim, to);
	if (victim->getAI() != nullptr && !RA3Pathfinder::get()->ra3HasLocomotorForSurfaceAt(victim, nullptr, FALSE))
	{
		DamageInfo crushed;
		crushed.in.m_damageType = DAMAGE_CRUSH;
		crushed.in.m_deathType = DEATH_CRUSHED;
		crushed.in.m_sourceID = getObject()->getID();
		crushed.in.m_amount = victim->getBodyModule()->getMaxHealth();
		crushed.in.m_kill = TRUE;
		victim->attemptDamage(&crushed);
		release(victim);
		return FALSE;
	}
	shakeVictim(victim);
	return TRUE;
}

/// 7CD620 (E1): itself to there, unless it is IMMOBILE. Where none of its locomotors goes it stays, and at an IMMOBILE one it lets go. FALSE: it has
Bool RA3GrapplingHookUpdate::pullItself( Object *victim, const Coord3D &to )
{
	Object *obj = getObject();
	if (RA3WeaponStatuses::isOn(obj, "IMMOBILE") || RA3WeaponStatuses::isOn(obj, "IMMOBILE_ALLOW_ROTATE"))
		return TRUE;
	const Coord3D was = *obj->getPosition();
	putDown(obj, to);
	if (obj->getAI() == nullptr || RA3Pathfinder::get()->ra3HasLocomotorForSurfaceAt(obj, nullptr, FALSE))
		return TRUE;
	obj->setPosition(&was);
	if (!victim->isKindOf(KINDOF_IMMOBILE))
		return TRUE;
	release(victim);
	return FALSE;
}

/** 7D5BD0's second half (E1): while it touches what it is at (6FBE70 with 0) nobody moves. Else the one of the lower crush level goes PullRate / 15 to
	* the other, straight and however near: the tank to a building, or to one whose CrushableLevel is over its CrusherLevel; at equal
	* levels each half of it. The tank is GRAPPLE_UPDATE_BEING_MOVED while it is the one that goes */
UpdateSleepTime RA3GrapplingHookUpdate::pull( Object *victim )
{
	Object *obj = getObject();
	if (m_arrived)
	{
		const Object *at = TheGameLogic->findObjectByID(m_at);
		if (at != nullptr && ThePartitionManager->isColliding(obj, at))
			return UPDATE_SLEEP_NONE;
		m_arrived = FALSE;
		m_at = INVALID_ID;
	}
	const Int crusher = obj->getCrusherLevel(), crushable = victim->getCrushableLevel();
	const Bool building = victim->isKindOf(KINDOF_STRUCTURE);
	const Bool equal = !building && crusher == crushable, itself = building || crushable > crusher;
	const Coord3D me = *obj->getPosition(), there = *victim->getPosition();
	Coord3D way = there;		// (from the tank to the one hooked)
	way.sub(me);
	way.normalize();
	const Real step = getRA3GrapplingHookUpdateModuleData()->m_pullRate * (equal ? 0.5f : 1.0f) / LOGICFRAMES_PER_SECONDS_REAL;
	const Coord3D meTo = { me.x + way.x * step, me.y + way.y * step, me.z + way.z * step };
	const Coord3D itTo = { there.x - way.x * step, there.y - way.y * step, there.z - way.z * step };
	RA3WeaponStatuses::setByEngine(obj, "GRAPPLE_UPDATE_BEING_MOVED", itself || equal);
	if (!itself && !pullIn(victim, itTo))
		return UPDATE_SLEEP_FOREVER;
	if ((itself || equal) && !pullItself(victim, meTo))
		return UPDATE_SLEEP_FOREVER;
	return UPDATE_SLEEP_NONE;
}

/** 7CD250 (E1): it has run into the one hooked, or a building (no prop) in its way, in front of it. The first time: what the KeepAliveObjectFilter does not
	* take is let go of; at one with a CrushableLevel below its CrusherLevel SingleFireWeapon is fired, once. Every time after that
	* ContinuousFireWeapon, each ContinuousFireWeaponDelay. A dome they are both in is no building in its way */
void RA3GrapplingHookUpdate::onCollide( Object *other, const Coord3D *, const Coord3D * )
{
	if (other == nullptr || m_victim == INVALID_ID || !stepsAsOriginal())
		return;
	Object *obj = getObject();
	const RA3GameObjectTemplate &kinds = RA3GameObjectTemplate::of(other->getTemplate());
	static const Int s_optimized = RA3GameObjectTemplate::kindOfBit("OPTIMIZED_PROP"), s_simple = RA3GameObjectTemplate::kindOfBit("SIMPLE_OBJECT_PROP");
	const Bool inTheWay = other->isKindOf(KINDOF_STRUCTURE) && !kinds.hasKindOfBit(s_optimized) && !kinds.hasKindOfBit(s_simple);
	if (!inTheWay && other->getID() != m_victim)
		return;
	const Coord3D *way = obj->getUnitDirectionVector2D();
	if (way->x * (other->getPosition()->x - obj->getPosition()->x) + way->y * (other->getPosition()->y - obj->getPosition()->y) < 0.0f)
		return;
	const Object *victim = TheGameLogic->findObjectByID(m_victim);
	if (RA3EncloseUpdate::of(other) != nullptr && RA3EncloseUpdate::zoneOf(obj) == RA3EncloseUpdate::zoneOf(victim))
		return;
	const RA3GrapplingHookUpdateModuleData *d = getRA3GrapplingHookUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_arrived)
	{
		if (Object *hooked = TheGameLogic->findObjectByID(m_victim))
			shakeVictim(hooked);
		if (m_nextGrind <= now && d->m_continuousFire != nullptr)
		{
			fireHarpoonGrindWeapon(d->m_continuousFire, obj, other);
			m_nextGrind = now + d->m_continuousDelay;
		}
		return;
	}
	if (!d->m_keepAliveFilter.isSet() || !d->m_keepAliveFilter.matches(other, obj))
	{
		release(TheGameLogic->findObjectByID(m_victim));
		setWakeFrame(obj, UPDATE_SLEEP_FOREVER);
		return;
	}
	const ObjectID at = other->getID();
	if (obj->getCrusherLevel() > other->getCrushableLevel() && d->m_singleFire != nullptr)
		fireHarpoonGrindWeapon(d->m_singleFire, obj, other);
	else
		m_nextGrind = 0;
	m_arrived = TRUE;
	m_at = at;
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
	if (ra3ApocHarpoonRewriteOn())
	{
		// Retail 0x007D5BD0 keep-alive checks: contained/NOT_IN_WORLD, disabled Apocalypse, or AI retargeted/stopped
		if (ra3HookLetsGo(obj, victim))
		{
			release(victim);
			return UPDATE_SLEEP_FOREVER;
		}
		if (AIUpdateInterface *ai = obj->getAI())
		{
			const Object *curVictim = ai->getCurrentVictim();
			// (7D5BD0: only whom it fights; the object it was ordered to does not count)
			const Object *goalObj = stepsAsOriginal() ? nullptr : ai->getGoalObject();
			if (curVictim != victim && goalObj != victim)
			{
				release(victim);
				return UPDATE_SLEEP_FOREVER;
			}
		}
		if (stepsAsOriginal())
			return pull(victim);
		const Coord3D *me = obj->getPosition();
		const Coord3D *vp = victim->getPosition();
		const Real vx = vp->x - me->x, vy = vp->y - me->y;
		const Coord3D *fwd = obj->getUnitDirectionVector2D();
		const Bool inFront = (fwd->x * vx + fwd->y * vy) >= 0.0f;
		const Bool overlapping = inFront && ra3ShapesOverlap2D(obj, victim);
		if (overlapping)
		{
			// Retail 0x007CD250 (GrapplingHookUpdate::onCollide) + CollidingPullRateFactor="0%":
			// stop winch pull while hulls overlap in front; fire SingleFireWeapon (1.0s delayed crush) once if crusher > crushable,
			// and fire ContinuousFireWeapon (25 EXPLOSIVE every 0.25s = ceil(0.25*FPS) frames) while grinding.
			if (!m_arrived)
			{
				if (d->m_keepAliveFilter.isSet() && !d->m_keepAliveFilter.matches(victim, obj))
				{
					release(victim);
					return UPDATE_SLEEP_FOREVER;
				}
				m_arrived = TRUE;
				const Bool canCrush = !victim->isKindOf(KINDOF_STRUCTURE) && obj->getCrusherLevel() > victim->getCrushableLevel();
				if (canCrush && d->m_singleFire)
				{
					fireHarpoonGrindWeapon(d->m_singleFire, obj, victim);
					m_nextGrind = now + 1;
				}
				else
				{
					m_nextGrind = now;
				}
			}
			if (d->m_bouncePercentage > 0.0f && d->m_maxBounceDelay > 0.0f &&
			    victim->getDrawable() != nullptr && now >= m_nextVisualBounce)
			{
				const Real delaySec = GameClientRandomValueReal(d->m_minBounceDelay, d->m_maxBounceDelay);
				const UnsignedInt delayFrames = (UnsignedInt)(delaySec * LOGICFRAMES_PER_SECOND);
				m_nextVisualBounce = now + (delayFrames > 0 ? delayFrames : 1u);
				const Real sc = victim->getCrushableLevel() > 0 ? ((Real)obj->getCrusherLevel() / (Real)victim->getCrushableLevel()) : 1.0f;
				RA3DrawableExtension::applyBounce(victim->getDrawable(), sc * d->m_bouncePercentage, DETMATH_atan2f(vy, vx));
			}
			if (d->m_continuousFire && now >= m_nextGrind)
			{
				fireHarpoonGrindWeapon(d->m_continuousFire, obj, victim);
				m_nextGrind = now + (d->m_continuousDelay > 0 ? d->m_continuousDelay : 1);
			}
			return UPDATE_SLEEP_NONE;
		}
		// Separated: clear front-collision state and winch at PullRate (3-way crush-level comparison, 0x007D5BD0)
		m_arrived = FALSE;
		const Real dist = sqrtf(vx * vx + vy * vy);
		if (dist > 0.01f)
		{
			const Real step = d->m_pullRate / LOGICFRAMES_PER_SECOND;
			const Real ux = vx / dist, uy = vy / dist;
			const Bool victimIsStruct = victim->isKindOf(KINDOF_STRUCTURE) || victim->isKindOf(KINDOF_IMMOBILE);
			const Int selfCrusher = obj->getCrusherLevel();
			const Int vicCrushable = victim->getCrushableLevel();
			if (victimIsStruct || vicCrushable > selfCrusher)
			{
				// Pull Apocalypse toward structure / heavier target (0x007CD620)
				const Real s = (step < dist) ? step : dist;
				Coord3D newMe = *me;
				newMe.x += ux * s;
				newMe.y += uy * s;
				Real waterZ = 0.0f;
				newMe.z = TheTerrainLogic->getGroundHeight(newMe.x, newMe.y);
				if (TheTerrainLogic->isUnderwater(newMe.x, newMe.y, &waterZ) && obj->getLayer() != LAYER_GROUND && waterZ > newMe.z)
					newMe.z = waterZ;
				if (ra3PosValidForObject(obj, newMe))
				{
					obj->setPosition(&newMe);
				}
				else if (!ra3PosValidForObject(obj, *vp))
				{
					release(victim);
					return UPDATE_SLEEP_FOREVER;
				}
			}
			else if (selfCrusher > vicCrushable)
			{
				// Pull lighter victim toward Apocalypse (0x007CD500)
				const Real s = (step < dist) ? step : dist;
				Coord3D newVic = *vp;
				newVic.x -= ux * s;
				newVic.y -= uy * s;
				Real waterZ = 0.0f;
				newVic.z = TheTerrainLogic->getGroundHeight(newVic.x, newVic.y);
				if (TheTerrainLogic->isUnderwater(newVic.x, newVic.y, &waterZ) && waterZ > newVic.z)
					newVic.z = waterZ;
				if (!ra3PosValidForObject(victim, newVic))
				{
					victim->setPosition(&newVic);
					victim->kill();
					release(victim);
					return UPDATE_SLEEP_FOREVER;
				}
				victim->setPosition(&newVic);
			}
			else
			{
				// Equal crush tier (e.g. Apocalypse vs Apocalypse): pull both toward midpoint at 0.5 * PullRate
				const Real halfStep = 0.5f * ((step < dist) ? step : dist);
				Coord3D newMe = *me, newVic = *vp;
				newMe.x += ux * halfStep;
				newMe.y += uy * halfStep;
				newMe.z = TheTerrainLogic->getGroundHeight(newMe.x, newMe.y);
				newVic.x -= ux * halfStep;
				newVic.y -= uy * halfStep;
				newVic.z = TheTerrainLogic->getGroundHeight(newVic.x, newVic.y);
				if (ra3PosValidForObject(obj, newMe))
					obj->setPosition(&newMe);
				if (ra3PosValidForObject(victim, newVic))
					victim->setPosition(&newVic);
			}
		}
		if (d->m_bouncePercentage > 0.0f && d->m_maxBounceDelay > 0.0f &&
		    victim->getDrawable() != nullptr && now >= m_nextVisualBounce)
		{
			const Real delaySec = GameClientRandomValueReal(d->m_minBounceDelay, d->m_maxBounceDelay);
			const UnsignedInt delayFrames = (UnsignedInt)(delaySec * LOGICFRAMES_PER_SECOND);
			m_nextVisualBounce = now + (delayFrames > 0 ? delayFrames : 1u);
		}
		return UPDATE_SLEEP_NONE;
	}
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
			// CustomSageEngine (rules 4, Phase 1B-2: GrapplingHookUpdate visual bounce timer 0x73CA90, client-only 0-CRC)
			if (ra3HarpoonKeepAliveOn() && d->m_bouncePercentage > 0.0f && d->m_maxBounceDelay > 0.0f &&
				victim->getDrawable() != nullptr && now >= m_nextVisualBounce)
			{
				const Real delaySec = GameClientRandomValueReal(d->m_minBounceDelay, d->m_maxBounceDelay);
				const UnsignedInt delayFrames = (UnsignedInt)(delaySec * LOGICFRAMES_PER_SECOND);
				m_nextVisualBounce = now + (delayFrames > 0 ? delayFrames : 1u);
			}
			return UPDATE_SLEEP_NONE;
		}
		// CustomSageEngine (rules 4, Phase 1B-2: GrapplingHookUpdate arrival 0x7CD250, E1/E2)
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
	* 1: Initial version: the one hooked, whether it is in, the next grind
	* 2: what it is at, the next shake (a draw of the logic's) */
//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_victim );
	xfer->xferBool( &m_arrived );
	xfer->xferUnsignedInt( &m_nextGrind );
	if (version >= 2)
	{
		xfer->xferObjectID( &m_at );
		xfer->xferUnsignedInt( &m_nextVisualBounce );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GrapplingHookUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
