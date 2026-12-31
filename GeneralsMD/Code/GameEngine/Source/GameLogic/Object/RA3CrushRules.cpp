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

// RA3CrushRules.cpp -- see RA3CrushRules.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/SageGame.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "Common/SageAssetManager.h"	// (the victim's ToppleUpdate, from its GameObject)
#include "Common/SageEnums.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"

#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3CrushRules.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include <map>
#include <vector>

namespace RA3Crush
{

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (R11.5 (6)): Red Alert 3's logic runs at 15 frames a second and a crusher goes twice as far in a frame: it
	may step over the small window round the point (an infantryman's: about 4.5 across) without ever being in it; it has
	passed the point when it was not past it before this frame's move (its velocity) and its way went that near it.
	*/
//-------------------------------------------------------------------------------------------------
Bool pointPassed(Real dot, Real distanceSquared, Real distanceTooFarSquared,
	const Coord3D& dir, const Coord3D& point, const Coord3D& crusherPos, const Coord3D& velocity)
{
	if ((dot < 0) && (distanceSquared < distanceTooFarSquared))
		return TRUE;
	if (dot >= 0)
		return FALSE;
	const Real dotBefore = dir.x * (point.x - (crusherPos.x - velocity.x)) + dir.y * (point.y - (crusherPos.y - velocity.y));
	if (dotBefore < 0)
		return FALSE;
	const Real perpSquared = distanceSquared - dot * dot;
	return perpSquared < distanceTooFarSquared;
}

//-------------------------------------------------------------------------------------------------
// (2026-11-08) CSE_RA3_SQUISH_DATA_OLD=1: the SquishCollide data not used (ours: 1.5 s, VEHICLE victims only for
// the vehicle-style crush, the direction check for all)
static Bool squishDataOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_SQUISH_DATA_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_SQUISH_DATA_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, E138 12-01, NBM-2 / R44C-3: 7A34E0 LABEL_67, 7A3AD0, 79EA50, E1 + E2; claude_docs/dmgpkg1_1201.md) the crush's kill
// as the original's two branches: the delayed (vehicle-style) one kills with the kill flag (79EA50: a PropBody dies too), the one at
// once is 999999 CRUSH without it (a PropBody does not die), its CrushWeapon not held back from a SIMPLE_OBJECT_PROP (only 7A3AD0 tests
// 180); a vehicle-style victim without physics crushed the delayed way (startPending). CSE_RA3_CRUSH_KILLFLAG_OLD=1: as before
static Bool killFlagOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_KILLFLAG_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

// (7BCC70, 7AE580, 7BC990, E1) what has a ToppleUpdate (the trees, the street lights, the signs) is told of the contact itself: it falls, by the
// crusher's level alone, and is dead when it lies, or as it starts to fall with KillWhenStartToppled (RA3ToppleUpdate). The crush (7A34E0) is
// the SquishCollide's: one without it is not crushed. CSE_RA3_TOPPLE_MODULE_OLD=1, and Uprising (its own is not read): it is killed here
// at the contact, lying or not
static Bool ra3ToppleAlone()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TOPPLE_MODULE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !Sage::isUprisingData() && !(old != nullptr && old[0] == '1');
}

// (that old way: E138 12-01) a crush at once of such a one kills it TOPPLED with the kill flag. CSE_RA3_TOPPLE_OLD=1: not even that
static Bool ra3ToppleOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TOPPLE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool ra3GameObjectXsdOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old1 = CSE_LOGIC_ENV("CSE_RA3_GAMEOBJECT_XSD_OLD");
	const char *old2 = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	return !(old1 && old1[0] == '1') && !(old2 && old2[0] == '1');
}

struct RA3CrusherXsdInfo
{
	AsciiString name;
	Bool crushEqualLevelProps = FALSE;
	Bool crushOnlyWhileCharging = FALSE;
	Real crushDecelPct = 0.0f;
};

static const RA3CrusherXsdInfo &ra3CrusherXsdInfoOf(const ThingTemplate *t)
{
	static std::map<const ThingTemplate *, RA3CrusherXsdInfo> s_known;
	static const RA3CrusherXsdInfo s_default;
	if (t == nullptr || TheSageAssetManager == nullptr)
		return s_default;
	std::map<const ThingTemplate *, RA3CrusherXsdInfo>::const_iterator it = s_known.find(t);
	if (it != s_known.end() && it->second.name == t->getName())
		return it->second;
	RA3CrusherXsdInfo info;
	info.name = t->getName();
	if (SageAssetManager *mgr = SageAssetManager::forEngineName(t->getName().str()))
	{
		Sage::ScopedGame sg(mgr->game());
		Sage::AssetDatabase &db = mgr->database();
		const Sage::Asset *listed = mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str());
		const Sage::Asset *go = listed != nullptr ? db.find(listed->typeId, listed->instanceId) : nullptr;
		if (go != nullptr && db.ensureData(go))
		{
			const Sage::TokenObject ci = Sage::TokenObject::root(*go).object("CrusherInfo");
			if (ci.valid())
			{
				info.crushEqualLevelProps = ci.getBool("CrushEqualLevelProps", false) ? TRUE : FALSE;
				info.crushOnlyWhileCharging = ci.getBool("CrushOnlyWhileCharging", false) ? TRUE : FALSE;
				info.crushDecelPct = ci.getFloat("CrushDecelerationPercent", 0.0f);
			}
		}
	}
	RA3CrusherXsdInfo &slot = s_known[t];
	slot = info;
	return slot;
}

/// 6FB430, 77E4C0 (E1): its CrusherInfo's own (the template's +779). An ExtraCrushLevels has levels only
static Bool ra3GetCrushEqualLevelProps(const Object *crusher, const RA3CrusherXsdInfo &info)
{
	return crusher != nullptr && info.crushEqualLevelProps;
}

// the victim's ToppleUpdate, read from its GameObject once a template (as RA3AI's DamageTracking, E132: not imported, no module, no
// pooled class): 2 KillWhenStartToppled, 1 KillWhenToppled, 0 neither or none; 0 when the topple is off
static Int ra3ToppleKillOf(const Object *victim)
{
	if (victim == nullptr || TheSageAssetManager == nullptr || !ra3ToppleOn())
		return 0;
	if (ra3ToppleAlone() && RA3ToppleUpdate::of(const_cast<Object *>(victim)) != nullptr)
		return 0;
	struct Known
	{
		AsciiString name;
		Int kill;
	};
	static std::map<const ThingTemplate *, Known> s_known;
	const ThingTemplate *t = victim->getTemplate();
	const std::map<const ThingTemplate *, Known>::const_iterator it = s_known.find(t);
	if (it != s_known.end() && it->second.name == t->getName())
		return it->second.kill;
	Int kill = 0;
	SageAssetManager *mgr = SageAssetManager::forEngineName(t->getName().str());
	if (mgr != nullptr)
	{
		Sage::ScopedGame sg(mgr->game());
		Sage::AssetDatabase &db = mgr->database();
		const Sage::Asset *listed = mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str());
		const Sage::Asset *go = listed != nullptr ? db.find(listed->typeId, listed->instanceId) : nullptr;
		if (go != nullptr && db.ensureData(go))
			for (const Sage::TokenObject &m : Sage::TokenObject::root(*go).list("Behaviors"))
				if (m.isType("ToppleUpdate"))
				{
					kill = m.getBool("KillWhenStartToppled") ? 2 : m.getBool("KillWhenToppled") ? 1 : 0;
					break;
				}
	}
	Known &k = s_known[t];
	k.name = t->getName();
	k.kill = kill;
	return kill;
}

// the topple's kill (7AC690 / 79EA50: UNRESISTABLE, TOPPLED, the kill flag: Object::kill)
static void ra3Topple(Object *victim)
{
	if (victim != nullptr && !victim->isEffectivelyDead())
		victim->kill(DAMAGE_UNRESISTABLE, DEATH_TOPPLED);
}

// (7A34E0's branch: the victim a VEHICLE or its SquishCollide's UseVehicleStyleCrush) a victim for the vehicle-style crush;
// one by the flag only with physics (ours keeps the kill's timer there: PhysicsBehavior::ra3StartVehicleCrush)
static Bool vehicleStyleVictim(const Object *victim)
{
	if (victim->isKindOf(KINDOF_VEHICLE))
		return TRUE;
	// CustomSageEngine (rules 4, E138 12-01, NBM-2 / R44C-3) one without physics too: its kill's timer kept by startPending
	// (CSE_RA3_CRUSH_KILLFLAG_OLD=1: with physics only, as before)
	return !squishDataOld() && RA3CrusherInfo::of(victim->getTemplate()).getVehicleStyleCrush() && (victim->getPhysics() != nullptr || killFlagOn());
}

//-------------------------------------------------------------------------------------------------
Bool crushesOnContact(const Object *crusher, const Object *victim)
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_CONTACT_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_CRUSH_CONTACT_OLD")[0] == '1';
	if (old || crusher == nullptr || victim == nullptr || !CustomSageRules::physicsPart(CustomSageRules::PHYS_PUSH, crusher))
		return FALSE;
	// (the original's vehicle-style crush, 7A34E0: not done; these keep the passed-point test)
	return !(crusher->isKindOf(KINDOF_VEHICLE) && vehicleStyleVictim(victim));
}

//-------------------------------------------------------------------------------------------------
Bool vehicleStyleCrush(const Object *crusher, const Object *victim)
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_VEHICLE_CRUSH_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_VEHICLE_CRUSH_OLD")[0] == '1';
	if (old || crusher == nullptr || victim == nullptr || !CustomSageRules::physicsPart(CustomSageRules::PHYS_PUSH, crusher))
		return FALSE;
	// (crushesOnContact's own switch too: CSE_RA3_CRUSH_CONTACT_OLD=1 is the whole crush as before)
	const Bool contactOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_CONTACT_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_CRUSH_CONTACT_OLD")[0] == '1';
	return !contactOld && crusher->isKindOf(KINDOF_VEHICLE) && vehicleStyleVictim(victim);
}

//-------------------------------------------------------------------------------------------------
UnsignedInt killDelay(const Object *crusher, const Object *victim)
{
	if (crusher != nullptr && RA3WeaponStatuses::isOn(crusher, "NO_SQUISHCOLLIDE_DELAY"))
		return 1;
	// (2026-11-08) the victim's CrushKillDelay (its SquishCollide's, or Uprising's CrusherInfo ExtraCrushKillDelays / DefaultCrushKillDelay: 0x006D7F40)
	const Int ms = victim != nullptr && !squishDataOld() ? RA3ObjectExtension::crushKillDelayMs(victim, crusher) : -1;
	// (round 24 C 24.6.3, E1: 4D45D0 truncates: frames a second x seconds, to an int; 1.5 s = 22.5 -> 22)
	const Bool truncOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_TRUNC_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_CRUSH_TRUNC_OLD")[0] == '1';
	if (!truncOld)
	{
		const Real seconds = ms >= 0 ? (Real)ms / 1000.0f : 1.5f;
		const UnsignedInt cut = (UnsignedInt)((Real)LOGICFRAMES_PER_SECOND * seconds);
		return cut > 0 ? cut : 1;
	}
	const UnsignedInt frames = ms >= 0 ? (UnsignedInt)ceilf((Real)ms * LOGICFRAMES_PER_MSEC_REAL)
		: (UnsignedInt)ceilf(1.5f * (Real)LOGICFRAMES_PER_SECOND);
	return frames > 0 ? frames : 1;
}

//-------------------------------------------------------------------------------------------------
// (round 24 C 24.6.2) the ally rule applies: rules 4's push part on the crusher, not CSE_RA3_CRUSH_ALLY_OLD=1
static Bool ra3AllyRuleOn(const Object *crusher)
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_ALLY_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_CRUSH_ALLY_OLD")[0] == '1';
	return !old && crusher != nullptr && CustomSageRules::physicsPart(CustomSageRules::PHYS_PUSH, crusher);
}

//-------------------------------------------------------------------------------------------------
// (713950, E1) whom the crush weapon takes: as any weapon (RA3WeaponEffectNugget::weaponTakes): a standing mine, a TARGETABLE thing and, with
// IGNORE_WALL_RELATIONSHIP (SovietCrushWeapon), a wall, whosever they are; no projectile. CSE_RA3_CRUSH_AFFECTS_OLD=1: the test below, with
// neither the mine nor the TARGETABLE one; in it CSE_RA3_CRUSH_ALLYWALL_OLD=1: an ally's wall stays
static Bool ra3AllyWallOld()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_ALLYWALL_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_CRUSH_ALLYWALL_OLD")[0] == '1';
	return old;
}

static Bool ra3WeaponAffectsVictim(const WeaponTemplate *w, const Object *crusher, const Object *victim)
{
	const char *affectsOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_AFFECTS_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !ra3AllyWallOld() && !(affectsOld != nullptr && affectsOld[0] == '1'))
		return RA3WeaponEffectNugget::weaponTakes(RA3WeaponTemplate::of(w), crusher, victim, FALSE);
	const Int m = w->getAffectsMask();
	if (crusher == victim)
		return (m & WEAPON_AFFECTS_SELF) != 0;
	const Relationship rel = crusher->getRelationship(victim);
	if ((m & WEAPON_DOESNT_AFFECT_SIMILAR) && rel == ALLIES && crusher->getTemplate()->isEquivalentTo(victim->getTemplate()))
		return FALSE;
	if ((m & WEAPON_DOESNT_AFFECT_AIRBORNE) && RA3ObjectExtension::isAirborne( victim ))		// (713950)
		return FALSE;
	if (RA3WeaponTemplate::of(w).isRA3IgnoreWallRelationship() && !ra3AllyWallOld()
			&& (RA3GameObjectTemplate::of(victim->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_WALL_PIECE)
				|| RA3GameObjectTemplate::of(victim->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_WALL_HUB)))
		return TRUE;
	return (m & (rel == ALLIES ? WEAPON_AFFECTS_ALLIES : rel == NEUTRAL ? WEAPON_AFFECTS_NEUTRALS : WEAPON_AFFECTS_ENEMIES)) != 0;
}

Bool kill(Object *crusher, ObjectID crusherId, Object *victim, Bool atOnce)
{
	if (victim == nullptr || victim->isEffectivelyDead())
		return TRUE;
	// the gate: rules 4's push part (the crusher's, or with it gone the victim's)
	const Object *gateObj = crusher != nullptr ? crusher : victim;
	if (!CustomSageRules::physicsPart(CustomSageRules::PHYS_PUSH, gateObj))
		return FALSE;
	const Bool weaponOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_WEAPON_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_CRUSH_WEAPON_OLD")[0] == '1';
	const Bool maxOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_MAXHEALTH_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_CRUSH_MAXHEALTH_OLD")[0] == '1';
	// CustomSageEngine (rules 4, E138 12-01, NBM-2 / R44C-3 / R44C-4) the kill flag (CSE_RA3_CRUSH_KILLFLAG_OLD) and the topple
	// (CSE_RA3_TOPPLE_OLD): a toppling victim without a SquishCollide has its ToppleUpdate's collide alone (7BCC70)
	const Bool killFlag = killFlagOn();
	const Int topple = atOnce ? ra3ToppleKillOf(victim) : 0;
	if (topple != 0 && RA3CrusherInfo::of(victim->getTemplate()).getKillDelayMs() < 0)
	{
		ra3Topple(victim);
		return TRUE;
	}
	const WeaponTemplate *w = crusher != nullptr ? RA3CrusherInfo::of(crusher->getTemplate()).getCrushWeapon() : nullptr;
	const Bool prop = RA3GameObjectTemplate::of(victim->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP);
	const Bool horde = crusher != nullptr && RA3GameObjectTemplate::of(crusher->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_HORDE);
	// (diagnosis, reads only) CSE_RA3_CRUSH_LOG=1: each kill's way
	if (getenv("CSE_RA3_CRUSH_LOG") != nullptr)
		fprintf(stderr, "[crushkill] f%u %s %u -> %s %u: %s, weapon %s%s\n", TheGameLogic->getFrame(),
			crusher != nullptr ? crusher->getTemplate()->getName().str() : "(gone)", (unsigned)crusherId,
			victim->getTemplate()->getName().str(), (unsigned)victim->getID(), atOnce ? "at once" : "delayed",
			w != nullptr ? w->getName().str() : "none",
			w != nullptr && crusher != nullptr && !prop ? (ra3WeaponAffectsVictim(w, crusher, victim) ? " (affects)" : " (filtered out)") : "");
	// (E138 12-01) the prop test only for the delayed kill (7A3AD0), not at once (LABEL_67), with the kill flag's switch
	if (!weaponOld && w != nullptr && crusher != nullptr && !crusher->isEffectivelyDead() && !(prop && !(killFlag && atOnce)) && !(atOnce && horde))
	{
		if (ra3WeaponAffectsVictim(w, crusher, victim))
			TheWeaponStore->createAndFireTempWeapon(w, crusher, victim);
		if (topple != 0)
			ra3Topple(victim);
		return TRUE;
	}
	BodyModuleInterface *body = victim->getBodyModule();
	DamageInfo damageInfo;
	damageInfo.in.m_damageType = DAMAGE_CRUSH;
	damageInfo.in.m_deathType = DEATH_CRUSHED;
	damageInfo.in.m_sourceID = crusherId;
	// (E138 12-01) at once 999999 without the kill flag (7A3A92 [C1C748]); the delayed kill 79EA50's: the max health with it
	damageInfo.in.m_amount = maxOld || (killFlag && atOnce) ? HUGE_DAMAGE_AMOUNT : (body != nullptr ? body->getMaxHealth() : 0.0f);
	if (killFlag && !atOnce)
		damageInfo.in.m_kill = TRUE;
	victim->attemptDamage(&damageInfo);
	if (topple != 0)
		ra3Topple(victim);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, E138 12-01, NBM-2 / R44C-3) the vehicle-style crushes of victims without physics, by the victim's ID
namespace
{
struct RA3PendingCrush
{
	UnsignedInt frame;		///< the kill's frame
	ObjectID crusher;
};
std::map<ObjectID, RA3PendingCrush> s_ra3PendingCrushes;

struct RA3CrushBump
{
	ObjectID crusher;
	ObjectID victim;
	Real radius;
	Real height;
	Coord3D pos;
};
std::vector<RA3CrushBump> s_ra3Bumps;
}

//-------------------------------------------------------------------------------------------------
void addBump(const Object *crusher, const Object *victim)
{
	RA3CrushBump b;
	b.crusher = crusher->getID();
	b.victim = victim->getID();
	b.radius = victim->getGeometryInfo().getBoundingCircleRadius();
	b.height = victim->getGeometryInfo().getMaxHeightAbovePosition();
	b.pos = *victim->getPosition();
	s_ra3Bumps.push_back(b);
}

//-------------------------------------------------------------------------------------------------
void dropBumps(const Object *victim)
{
	for (size_t i = s_ra3Bumps.size(); i-- > 0;)
		if (s_ra3Bumps[i].victim == victim->getID())
			s_ra3Bumps.erase(s_ra3Bumps.begin() + i);
}

//-------------------------------------------------------------------------------------------------
static Bool crushVehicleFlag(const WeaponTemplate *weapon)
{
	static std::map<std::string, Bool> s_known;
	const std::string name = weapon->getName().str();
	const std::map<std::string, Bool>::const_iterator it = s_known.find(name);
	if (it != s_known.end())
		return it->second;
	const unsigned CRUSH_VEHICLE = 8;		// (WeaponFlagsType)
	Bool has = FALSE;
	if (SageAssetManager *mgr = TheSageAssetManager != nullptr ? SageAssetManager::forEngineName(name.c_str()) : nullptr)
	{
		Sage::ScopedGame sg(mgr->game());
		Sage::AssetDatabase &db = mgr->database();
		// (a weapon has its game's prefix even where the objects have none). CSE_RA3_CRUSH_VEHICLE_FLAG_OLD=1: looked for with it, never found
		const char *flagOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_VEHICLE_FLAG_OLD");
		const std::string dataName = flagOld != nullptr && flagOld[0] == '1' ? Sage::dataObjectName(name.c_str()) : std::string(Sage::stripDefinitionPrefix(name.c_str()));
		const Sage::Asset *listed = mgr->find("WeaponTemplate", dataName.c_str());
		const Sage::Asset *own = listed != nullptr ? db.find(listed->typeId, listed->instanceId) : nullptr;
		if (own != nullptr && db.ensureData(own))
			has = (Sage::TokenObject::root(*own).getFlags("Flags", 1)[0] >> CRUSH_VEHICLE) & 1;
	}
	s_known[name] = has;
	return has;
}

Bool weaponLetsGo(const Object *crusher, const Object *victim)
{
	const WeaponTemplate *w = crusher != nullptr && !crusher->isEffectivelyDead() ? RA3CrusherInfo::of(crusher->getTemplate()).getCrushWeapon() : nullptr;
	if (w == nullptr || RA3GameObjectTemplate::of(victim->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP) ||
		!ra3WeaponAffectsVictim(w, crusher, victim) || !crushVehicleFlag(w))	// (7A3AD0, E1: at a prop it is not fired)
		return FALSE;
	RA3WeaponHitContext hit;
	hit.weapon = &RA3WeaponTemplate::of(w);
	hit.sourceID = crusher->getID();
	hit.primaryVictimID = victim->getID();
	hit.impactPos = victim->getPosition();
	for (const RA3WeaponEffectNugget *nugget : hit.weapon->getNuggets())
		if (!nugget->takes(hit, victim))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Real bumpAt(const Object *crusher, const Coord3D &point)
{
	Real sum = 0.0f;
	for (size_t i = 0; i < s_ra3Bumps.size();)
	{
		const RA3CrushBump &b = s_ra3Bumps[i];
		const Object *victim = TheGameLogic->findObjectByID(b.victim);
		if (victim == nullptr || victim->isEffectivelyDead())
		{
			s_ra3Bumps.erase(s_ra3Bumps.begin() + i);
			continue;
		}
		++i;
		if (b.crusher != crusher->getID() || b.radius == 0.0f)
			continue;
		const Real dx = point.x - b.pos.x, dy = point.y - b.pos.y, dz = point.z - b.pos.z;
		const Real d2 = dz * dz + dx * dx + dy * dy;
		if (d2 <= b.radius * b.radius)
			sum += (sqrtf(d2) / b.radius) * b.height;	// (highest at its edge: as the original has it)
	}
	return sum;
}

Bool startPending(Object *crusher, Object *victim, const Coord3D &velocity, Bool backwards)
{
	if (!killFlagOn() || crusher == nullptr || victim == nullptr || victim->isEffectivelyDead()
		|| s_ra3PendingCrushes.count(victim->getID()) != 0 || !directionPasses(crusher, victim, velocity, backwards))
		return FALSE;
	// (as ra3StartVehicleCrush) IMMOBILE (status 51: the engine's and Red Alert 3's)
	victim->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IMMOBILE));
	RA3WeaponStatuses::setByEngine(victim, "IMMOBILE", TRUE);
	RA3PendingCrush p;
	p.frame = TheGameLogic->getFrame() + killDelay(crusher, victim);
	p.crusher = crusher->getID();
	s_ra3PendingCrushes[victim->getID()] = p;
	addBump(crusher, victim);
	return TRUE;
}

void runPending()
{
	if (s_ra3PendingCrushes.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (std::map<ObjectID, RA3PendingCrush>::iterator it = s_ra3PendingCrushes.begin(); it != s_ra3PendingCrushes.end();)
	{
		if (now < it->second.frame)
		{
			++it;
			continue;
		}
		const ObjectID victimId = it->first, crusherId = it->second.crusher;
		it = s_ra3PendingCrushes.erase(it);
		Object *victim = TheGameLogic->findObjectByID(victimId);
		if (victim != nullptr && !victim->isEffectivelyDead())
			kill(TheGameLogic->findObjectByID(crusherId), crusherId, victim, FALSE);
	}
}

Bool pendingOf(ObjectID victim, UnsignedInt &frame, ObjectID &crusher)
{
	const std::map<ObjectID, RA3PendingCrush>::const_iterator it = s_ra3PendingCrushes.find(victim);
	if (it == s_ra3PendingCrushes.end())
		return FALSE;
	frame = it->second.frame;
	crusher = it->second.crusher;
	return TRUE;
}

void putPending(ObjectID victim, UnsignedInt frame, ObjectID crusher)
{
	RA3PendingCrush p;
	p.frame = frame;
	p.crusher = crusher;
	s_ra3PendingCrushes[victim] = p;
}

void resetPending()
{
	s_ra3PendingCrushes.clear();
	s_ra3Bumps.clear();
}

//-------------------------------------------------------------------------------------------------
Bool crushesEqualLevelProps(const Object *crusher)
{
	return crusher && ra3GetCrushEqualLevelProps(crusher, ra3CrusherXsdInfoOf(crusher->getTemplate()));
}

//-------------------------------------------------------------------------------------------------
Bool waitsForItsCharge(const Object *crusher)
{
	static const Int s_charging = ModelConditionFlags::getSingleBitFromName("CHARGING");
	if (crusher == nullptr || !ra3CrusherXsdInfoOf(crusher->getTemplate()).crushOnlyWhileCharging)
		return FALSE;
	const Drawable *draw = crusher->getDrawable();
	return s_charging < 0 || draw == nullptr || !draw->getModelConditionFlags().test((ModelConditionFlagType)s_charging);
}

//-------------------------------------------------------------------------------------------------
/// (7A3749, E2: Object+176 bit 21, the look CHARGING) one in its charge crushes whatever is in its way, its own side's too.
/// CSE_RA3_CRUSH_CHARGING_OLD=1: its enemies only
static Bool charges(const Object *crusher)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_CHARGING_OLD");
	static const Int s_charging = ModelConditionFlags::getSingleBitFromName("CHARGING");
	const Drawable *draw = crusher->getDrawable();
	return !(old != nullptr && old[0] == '1') && !Sage::tiberiumGame() && s_charging >= 0 && draw != nullptr &&
		draw->getModelConditionFlags().test((ModelConditionFlagType)s_charging);
}

//-------------------------------------------------------------------------------------------------
/// CRUSH_EQUAL (6FB430, E1) what is of the crusher's own level: only a SIMPLE_OBJECT_PROP that is a CRUSHABLE_OBSTACLE, by one with
/// CrushEqualLevelProps, and, where the crusher has an AI, only with a set of locomotors that goes over CRUSHABLE_OBSTACLE (its surfaces, bit 9).
/// CSE_RA3_CRUSH_EQUAL_OLD=1: any SIMPLE_OBJECT_PROP, whatever its locomotors go over
static Bool equalLevelNew()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_EQUAL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

static Bool overItsOwnLevel(const Object *crusher, const Object *victim)
{
	const RA3GameObjectTemplate &kind = RA3GameObjectTemplate::of(victim->getTemplate());
	if (!crushesEqualLevelProps(crusher) || !kind.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP) ||
		!kind.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_OBSTACLE))
		return FALSE;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(crusher);
	return ai == nullptr || (ai->getRA3LocomotorSet().getValidRA3Surfaces() & (1u << 9)) != 0;
}

//-------------------------------------------------------------------------------------------------
Int relation(const Object *crusher, const Object *victim)
{
	if (victim == nullptr || !ra3AllyRuleOn(crusher))
		return -1;
	static const Int s_rampage = RA3WeaponStatuses::statusIndex("RAMPAGING");
	static const Int s_flee = RA3WeaponStatuses::statusIndex("FLEE_OFF_MAP");
	if ((s_rampage >= 0 && RA3WeaponStatuses::isOn(crusher, s_rampage)) || (s_flee >= 0 && RA3WeaponStatuses::isOn(crusher, s_flee)))
		return 1;
	const ThingTemplate *ct = crusher->getTemplate(), *vt = victim->getTemplate();
	if (charges(crusher))
		return 1;
	// CustomSageEngine (rules 4, E138 12-01, NBM-2 / R44C-4: ToppleUpdate's collide 7BCC70, E1) a victim with a ToppleUpdate (the trees, the
	// signs, the oil drums: neutral, not CRUSHABLE_OBSTACLE) topples for any crusher of the level (no ally rule there).
	// CSE_RA3_TOPPLE_OLD=1: by the rule below, as before (a neutral tree not crushed)
	if (ra3ToppleKillOf(victim) != 0)
		return 1;
	if (RA3GameObjectTemplate::of(vt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_OBSTACLE) || RA3CrusherInfo::of(ct).getCrushAllies() || RA3CrusherInfo::of(vt).getAllowAllyCrush())
		return 1;
	if (!equalLevelNew() && ra3GameObjectXsdOn() && RA3GameObjectTemplate::of(vt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP) &&
	    ra3GetCrushEqualLevelProps(crusher, ra3CrusherXsdInfoOf(ct)))
		return 1;
	if (crusher->getRelationship(victim) == ENEMIES)
		return 1;
	if (RA3GameObjectTemplate::of(vt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_BUILDING))
		return 1;
	if (victim->isDisabledByType(DISABLED_UNMANNED) && victim->isKindOf(KINDOF_VEHICLE))
		return 1;
	return 0;
}

//-------------------------------------------------------------------------------------------------
/// (7A34E0, E2: 7A361B) one its own grapple moves (status 219) crushes, held in its place or not. CSE_RA3_CRUSH_GRAPPLE_OLD=1: as any other
static Bool pullsItself(const Object *crusher)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_GRAPPLE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') &&
		RA3WeaponStatuses::isOn(crusher, "GRAPPLE_UPDATE_BEING_MOVED");
}

static Bool mayCrushRule(const Object *crusher, const Object *victim, Int rel)
{
	if (rel == 0)
		return FALSE;
	UnsignedByte level = crusher->getCrusherLevelAgainst(victim);
	const Bool xsdOn = ra3GameObjectXsdOn();
	if (xsdOn)
	{
		const RA3CrusherXsdInfo &cx = ra3CrusherXsdInfoOf(crusher->getTemplate());
		if (cx.crushOnlyWhileCharging)
		{
			static const Int s_chargingBit = ModelConditionFlags::getSingleBitFromName("CHARGING");
			const Drawable *draw = crusher->getDrawable();
			if (s_chargingBit < 0 || !draw || !draw->getModelConditionFlags().test((ModelConditionFlagType)s_chargingBit))
				level = 0;
		}
		const UnsignedByte victimLevel = victim->getCrushableLevel();
		Bool levelOk = (level > 0 && level > victimLevel);
		if (!levelOk && level == victimLevel &&
		    (ra3ToppleKillOf(victim) != 0 || RA3GameObjectTemplate::of(victim->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP)) &&
		    ra3GetCrushEqualLevelProps(crusher, cx))
		{
			// (one that topples has its own rule: 7BCC70)
			levelOk = !equalLevelNew() || ra3ToppleKillOf(victim) != 0 || overItsOwnLevel(crusher, victim);
		}
		if (!levelOk)
			return FALSE;
	}
	else if (level == 0 || level <= victim->getCrushableLevel())
	{
		return FALSE;
	}
	static const Int s_immobile = RA3WeaponStatuses::statusIndex("IMMOBILE");
	const Bool stationaryOk = RA3CrusherInfo::of(crusher->getTemplate()).getCrushWhileStationary() ||
		(RA3CrusherInfo::of(crusher->getTemplate()).getCrushAircraftWhileStationary() && victim->isKindOf(KINDOF_AIRCRAFT)) || pullsItself(crusher);
	if (!stationaryOk && s_immobile >= 0 && RA3WeaponStatuses::isOn(crusher, s_immobile))
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool takesCrushing(const Object *victim)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SQUISH_NEEDED_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || Sage::isUprisingData() || (old != nullptr && old[0] == '1'))
		return TRUE;
	return RA3CrusherInfo::of(victim->getTemplate()).getKillDelayMs() >= 0 || ra3ToppleKillOf(victim) != 0;
}

//-------------------------------------------------------------------------------------------------
Bool statusForbids(const Object *crusher, const Object *victim)
{
	static const Int s_cloned = RA3WeaponStatuses::statusIndex("CLONED");
	static const Int s_attached = RA3WeaponStatuses::statusIndex("ATTACHED");
	static const Int s_dragged = RA3WeaponStatuses::statusIndex("IS_BEING_DRAGGED");
	static const Int s_grappling = RA3WeaponStatuses::statusIndex("GRAPPLE_UPDATE_ACTIVE");
	auto on = [](const Object *obj, Int status) { return status >= 0 && RA3WeaponStatuses::isOn(obj, status); };
	if (on(crusher, s_cloned) || on(victim, s_attached) ||
		(on(crusher, s_dragged) && !RA3PhysicsBehavior::ra3Own(CSE_LOGIC_ENV("CSE_RA3_CRUSH_DRAGGED_OLD"))))
		return TRUE;
	if (!on(crusher, s_grappling) || !on(victim, s_dragged))
		return FALSE;
	const RA3GrapplingHookUpdate *hook = RA3GrapplingHookUpdate::of(crusher);
	return hook != nullptr && hook->getHooked() == victim->getID();
}

//-------------------------------------------------------------------------------------------------
Bool mayCrush(const Object *crusher, const Object *victim, Bool generals)
{
	const Int rel = relation(crusher, victim);
	if (rel < 0)
		return generals;
	const Bool may = mayCrushRule(crusher, victim, rel);
	// (diagnosis, reads only) CSE_RA3_CRUSH_LOG=1: where the rule answers otherwise than Generals'
	static const Bool s_log = getenv("CSE_RA3_CRUSH_LOG") != nullptr && getenv("CSE_RA3_CRUSH_LOG")[0] == '1';
	if (s_log && may != generals)
		fprintf(stderr, "[crushrule] f%u %u %s -> %u %s: rel %d, generals %d, ours %d\n", TheGameLogic->getFrame(),
			(unsigned)crusher->getID(), crusher->getTemplate()->getName().str(), (unsigned)victim->getID(),
			victim->getTemplate()->getName().str(), rel, (int)generals, (int)may);
	return may;
}

//-------------------------------------------------------------------------------------------------
Bool crushesStationary(const Object *crusher)
{
	return ra3AllyRuleOn(crusher) && (RA3CrusherInfo::of(crusher->getTemplate()).getCrushWhileStationary() || pullsItself(crusher));
}

//-------------------------------------------------------------------------------------------------
/** 78E220 (E1): a crusher with no MinCrushVelocityPercent always; else its speed against that part of what its locomotor may go at now, as damaged and
	capped as it is (7861C0). None without an AI, no clone (status 76). One that its own grapple moves (status 219) goes as fast as that pulls (6DA0F0).
	(A squad's member by its squad: nothing of ours is.) CSE_RA3_CRUSH_SPEED_OLD=1: against its undamaged top speed, and one without an AI too.
	CSE_RA3_CRUSH_HOOK_SPEED_OLD=1: one its grapple moves by its locomotor's speed */
Bool fastEnough(const Object *crusher)
{
	if (!ra3AllyRuleOn(crusher))
		return TRUE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_SPEED_OLD");
	const Bool before = Sage::tiberiumGame() || (old != nullptr && old[0] == '1');
	const AIUpdateInterface *ai = crusher->getAI();
	const PhysicsBehavior *phys = crusher->getPhysics();
	const Real part = RA3CrusherInfo::of(crusher->getTemplate()).getMinCrushVelocity();
	if (before && (ai == nullptr || !ai->hasCurLocomotor() || phys == nullptr))
		return TRUE;
	if (!before)
	{
		if (ai == nullptr || RA3WeaponStatuses::isOn(crusher, "CLONED"))
			return FALSE;
		if (part <= 0.0f)
			return TRUE;
	}
	const Real top = before ? ai->getCurLocomotorMaxSpeedForCondition(BODY_PRISTINE) : ai->getCurLocomotorSpeed();
	const char *hookOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_HOOK_SPEED_OLD");
	if (!before && !(hookOld != nullptr && hookOld[0] == '1') && pullsItself(crusher))
	{
		const RA3GrapplingHookUpdate *hook = RA3GrapplingHookUpdate::of(crusher);
		return (hook != nullptr ? hook->getPullSpeed() : 0.0f) >= top * part;
	}
	const Real speed = RA3PhysicsBehavior::ra3NewUpdate() ? RA3PhysicsBehavior::ra3CarrierSpeed(crusher) :
		phys != nullptr ? phys->getVelocityMagnitude() : 0.0f;	// (6DDA50)
	return speed >= top * part;
}

//-------------------------------------------------------------------------------------------------
Bool directionPasses(const Object *crusher, const Object *victim, const Coord3D& velocity, Bool backwards)
{
	// (2026-11-08) the victim's SquishCollide without UseDirectionCheck (the parked cars, the crushable obstacles): any way
	if (!squishDataOld() && !RA3CrusherInfo::of(victim->getTemplate()).getUseDirectionCheck())
		return TRUE;
	Coord3D dir = *crusher->getUnitDirectionVector2D();
	if (backwards)
	{
		dir.x = -dir.x;
		dir.y = -dir.y;
	}
	const Coord3D *at = crusher->getPosition();
	const Coord3D *v = victim->getPosition();
	if ((v->x - at->x) * dir.x + (v->y - at->y) * dir.y >= 0.0f)
		return TRUE;
	return (v->x - (at->x - velocity.x)) * dir.x + (v->y - (at->y - velocity.y)) * dir.y >= 0.0f;
}

//-------------------------------------------------------------------------------------------------
Real decelerationOf(const Object *crusher)
{
	return crusher != nullptr ? ra3CrusherXsdInfoOf(crusher->getTemplate()).crushDecelPct : 0.0f;
}

//-------------------------------------------------------------------------------------------------
void applyDeceleration(Object *crusher, const Object *victim)
{
	if (!ra3GameObjectXsdOn() || crusher == nullptr || victim == nullptr || victim->isEffectivelyDead())
		return;
	if (!CustomSageRules::physicsPart(CustomSageRules::PHYS_PUSH, crusher))
		return;
	if (ra3ToppleKillOf(victim) != 0)
		return;
	if (!RA3CrusherInfo::of(crusher->getTemplate()).getDecelerateForAllCollides() && crusher->isKindOf(KINDOF_VEHICLE) &&
	    !victim->isKindOf(KINDOF_VEHICLE) && !victim->isKindOf(KINDOF_INFANTRY))
		return;
	Real decelPct = -1.0f;
	const char *crushOld = CSE_LOGIC_ENV("CSE_RAU_CRUSH_SCHEMA_OLD");
	if (!(crushOld && crushOld[0] == '1'))
	{
		const std::vector<RA3CrusherInfo::ExtraKillDelay> &extra = RA3CrusherInfo::of(victim->getTemplate()).getExtraKillDelays();
		for (const RA3CrusherInfo::ExtraKillDelay &e : extra)
		{
			if (e.filter.isEmpty())
				continue;
			static std::map<std::string, WeaponObjectFilter> s_decelFilters;
			std::map<std::string, WeaponObjectFilter>::iterator it = s_decelFilters.find(e.filter.str());
			if (it == s_decelFilters.end())
			{
				WeaponObjectFilter f;
				f.parseString(e.filter.str());
				it = s_decelFilters.emplace(e.filter.str(), f).first;
			}
			if (it->second.matches(crusher, victim))
			{
				decelPct = e.deceleratePct;
				break;
			}
		}
	}
	if (decelPct < 0.0f)
		decelPct = ra3CrusherXsdInfoOf(victim->getTemplate()).crushDecelPct;
	if (decelPct <= 0.0f)
		return;
	PhysicsBehavior *phys = crusher->getPhysics();
	const AIUpdateInterface *ai = crusher->getAI();
	if (phys == nullptr || ai == nullptr || !ai->hasCurLocomotor())
		return;
	const BodyDamageType dmgState = crusher->getBodyModule() ? crusher->getBodyModule()->getDamageState() : BODY_PRISTINE;
	const Real maxSpeed = ai->getCurLocomotorMaxSpeedForCondition(dmgState);
	if (RA3PhysicsBehavior::ra3NewUpdate())
	{
		// (78DE40) its locomotor's speed cut, and no faster for a second. Not done: the attribute modifiers 9, 19 and 27, a HORDE's share
		if (RA3Mover *mover = RA3AIUpdateInterface::of(crusher) != nullptr ? RA3AIUpdateInterface::of(crusher)->getRA3Mover() : nullptr)
			mover->ra3SlowTo(std::max(0.0f, mover->ra3SlowedTo(maxSpeed) - maxSpeed * decelPct), TheGameLogic->getFrame() + LOGICFRAMES_PER_SECOND);
		return;
	}
	const Real curSpeed = phys->getVelocityMagnitude();
	const Real newSpeed = std::max(0.0f, curSpeed - maxSpeed * decelPct);
	if (curSpeed > newSpeed)
		phys->scrubVelocity2D(newSpeed);
}

}
