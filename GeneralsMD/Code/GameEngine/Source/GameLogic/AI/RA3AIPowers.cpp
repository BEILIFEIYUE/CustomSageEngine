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

// RA3AIPowers.cpp -- OpenCNC (R8.8): Red Alert 3's skirmish AI, its secret protocols, its player's powers and its red
// alert (our own rules, from the data's parameters):
//   - The protocols (the personality's PowerChoices): every PROTOCOL_FRAMES, while it has the points for one of them it
//     may buy now (Player::isCapableOfPurchasingScience: the protocols before it, its rank), it buys one of those at
//     random by their weights (one listed more than once: the weights added).
//   - The player's powers (UsePlayerPowersAtDifficulty): the LogicCommands with AISpecialPowerInfo for the SKIRMISH_AI
//     manager in the command sets of its spell book and of its buildings (the protocols' powers, the superweapons'),
//     carried out by what has the power (the spell book; a superweapon: its building) when it is ready and may be used
//     (SpecialPowerStore::canUseSpecialPower: its protocol bought, the building it needs). A power of several ranks
//     ("...Lvl2", "..._L2", "...Rank_2", "..._Level2"): only the highest it may use. Every POWER_FRAMES, where:
//       PLAYER_AOE_ATTACK: round the enemy (one it may aim at: TargetObjectInclude, all of them, TargetObjectExclude, its
//         Location, not faster than MaxTargetSpeed) with the most of the enemies' worth within its reach (reachOf: its
//         weapon's damage radius; SearchRadius when the data gives a larger one): with RequireKillTargets the worth of
//         what its weapon would kill (one shot: its damage against their armor, their health) at least MinKillValue and
//         MinTargetsHit of them; without, MinTargetsHit of them hit. A weapon that harms its own (AffectsFriendlies): not
//         where its and its allies' worth is more than a quarter of that.
//       PLAYER_AOE_DEBUFF, PLAYER_POWER_MAGNETIC_SATELLITE: the same, what is hit counting (MinKillValue: its worth).
//       PLAYER_AOE_BUFF: round its own units (those it may aim at) that fight: MinTargetsHit of them within its reach, at
//         least MinEnemiesNearby enemies that can attack within BUFF_FIGHT of there.
//       PLAYER_AOE_SHROUD_CLEAR: at the base of the enemy it goes for first.
//       PLAYER_POSITION_SWAP (the Chrono Swap, two commands): not used.
//     A power at an object (the Irradiate Target): at the target worth most there. Another power in the same look does
//     not go within the first one's reach.
//   - The enemies' powers (RA3AI::noticePower, from SpecialPowerModule, any player's): where a player's power that harms
//     (PLAYER_AOE_ATTACK, PLAYER_AOE_DEBUFF, PLAYER_POWER_MAGNETIC_SATELLITE) comes down, its units within its reach (and
//     DODGE_MARGIN) get out of the way and are held out for STRIKE_FRAMES (RA3AIMicro.cpp: updateDodge).
//   - The red alert (AIRedAlertManager): updateRedAlert.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "GameLogic/RA3AIBuild.h"
#include "GameLogic/RA3AIPlayer.h"

#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/LogicSwitch.h"    // (E132 12-01) GGC_LOGIC_ENV
#include "GameLogic/RA3Pathfinder.h"    // (E132 12-01) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Visibility.h"    // (E132 12-01) the stealthed
#include "GameLogic/PartitionManager.h"    // (E230 12-12) the beam's nearest target (FROM_BOUNDINGSPHERE_2D)
#include "GameLogic/RA3Locomotor.h"    // (E257 12-14, NOPHYS_LOCO) the beam's way as its velocity
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "Common/RA3GlobalSettings1C.h"

using RA3AI::reportFrames;
using RA3AI::say;
using RA3AI::distance2;
using RA3AI::worthOf;

namespace
{

#define POWER_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 2))		///< how often the player's powers are looked at
#define PROTOCOL_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 5))		///< ... the protocols
#define RED_ALERT_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 5))	///< ... the red alert
#define STRIKE_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 12))		///< its units keep out of where an enemy's power came down this long
const Real BUFF_FIGHT = 400.0f;		///< a buff's units fight the enemies this near
const Real DODGE_MARGIN = 80.0f;	///< its units keep this much farther out than an enemy's power reaches

/// a power of several ranks: its name without the rank; the rank (0: none)
Int rankOf(const char *name, std::string &base)
{
	base = name ? name : "";
	size_t d = base.size();
	while (d > 0 && isdigit(static_cast<unsigned char>(base[d - 1])))
		--d;
	if (d == base.size())
		return 0;
	const Int rank = atoi(base.c_str() + d);
	base.erase(d);
	static const char *const MARKS[] = {"Lvl", "LVl", "Level", "Rank", "_L"};
	for (const char *m : MARKS)
	{
		const size_t n = strlen(m);
		if (base.size() >= n && base.compare(base.size() - n, n, m) == 0)
		{
			base.erase(base.size() - n);
			break;
		}
	}
	while (!base.empty() && base.back() == '_')
		base.pop_back();
	return rank;
}

Bool onWater(const Coord3D &at)
{
	return TheTerrainLogic && TheTerrainLogic->isUnderwater(at.x, at.y);
}

Real speedOf(const Object *o)
{
	const PhysicsBehavior *p = o->getPhysics();
	return p ? p->getVelocityMagnitude() : 0.0f;
}

/// one a player's power may be aimed at (its kinds: all of the included, none of the excluded; where it is; how fast)
Bool aimable(const RA3AI::AbilityDef &a, const Object *o)
{
	if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE) || o->getContainedBy() || !o->isKindOf(KINDOF_SELECTABLE))
		return FALSE;
	// (rules 4, KO-1) by Red Alert 3's bits (a template with RA3KindOf); else the engine's, as before
	if (RA3AI::ra3KindsFor(o->getTemplate()))
	{
		if (!a.includeRA3.allOf(o->getTemplate()) || a.excludeRA3.anyOf(o->getTemplate()))
			return FALSE;
	}
	else if (!o->getTemplate()->isKindOfMulti(a.include, a.exclude))
		return FALSE;
	if (!(a.location & (onWater(*o->getPosition()) ? RA3AI::LOCATION_WATER : RA3AI::LOCATION_LAND)))
		return FALSE;
	return a.maxTargetSpeed >= 99999.0f || speedOf(o) <= a.maxTargetSpeed + 0.01f;
}

const char *nameOf(const Player *p)
{
	return TheNameKeyGenerator->keyToName(p->getPlayerNameKey()).str();
}

/// OpenCNC (rules 4, E132 12-01, the computer's powers package: claude_docs/aipwrpkg_1201.md) the package's switches here (unset: the
/// original's way, under rules 4 only)
Bool r4On(const char *v)
{
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
/// (STP-19 / STP-21, R44B-4 / R44B-11) the player's powers every second, the original's choice of where
Bool playerPowerSpotNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_PLAYERPOWER_SPOT_OLD")); }
/// (LCM-4 / R44B-8) MaxUpdatables
Bool maxUpdatablesNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MAXUPDATABLES_OLD")); }
/// (R43A-15) a player power's source
Bool powerSourceNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_POWER_SOURCE_OLD")); }
/// OpenCNC (rules 4, E149 12-05, the computer package: claude_docs/aipkg_1205.md) the package's switches here (unset: the original's
/// way, under rules 4 only). (spec E, R46A-16: 8A5B10 / 896F50 / 87FDD0 / 8A5AA0, E1) its magnetic satellites' records go with their
/// beam (found once there), never found: once more than 90 frames went by; not when their target dies (GGC_RA3_AI_UPDATABLE_LIFE_OLD)
Bool updatableLifeNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_UPDATABLE_LIFE_OLD")); }
/// (899060, E1) the sweep's two places as the original pairs them (GGC_RA3_AI_SWEEP_PAIR_OLD)
Bool sweepPairNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_SWEEP_PAIR_OLD")); }
/// OpenCNC (rules 4, E198 12-07, the AI small package 8a of the 12-07 order) its switches (unset: the original's way, under rules 4
/// only). (R47B-30: 898BF0, E1 + E2) the magnetic satellite aimed as 898BF0 does (GGC_RA3_AI_MAGSAT_OLD)
Bool magsatNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MAGSAT_OLD")); }
/// (R47B-31: 891390 / 899060, E1 + E2) the sweep's places, four or more: shuffled, not sorted (GGC_RA3_AI_PAIR_SHUFFLE_OLD)
Bool pairShuffleNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_PAIR_SHUFFLE_OLD")); }
/// OpenCNC (rules 4, E220 12-08, the 10' leftovers 10'-e WEAPON_NONUGGET: WPN-NONUGGET-1; 898BF0, E1; the +160 SpecialPowerWeapon, E2) the
/// records' weapons no object made are imported (RA3Game::prepareMap): the magnetic satellite asks for its weapon (GGC_RA3_WEAPON_NONUGGET_OLD)
Bool weaponNonuggetNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_WEAPON_NONUGGET_OLD")); }
/// OpenCNC (rules 4, E230 12-12, the third cycle's L4, the computer's second small package) its switches (unset: the original's way,
/// under rules 4 only). (R49-09: 8A5AA0 / 8A58D0 / 888DD0 / 883210 / 896DC0, E1 + E2) its magnetic satellites' beams steered on the beat
/// as a player steers one: selected, moved to a point (GGC_RA3_AI_MAGSAT_STEER_OLD)
Bool magsatSteerNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_MAGSAT_STEER_OLD")); }
/// (R49-27 (1) = R46A-17, R50-41: 8C34E0 -> 8B8ED0 -> 8AD9F0, E1 + E2) the records updated on every beat, after its powers
/// (GGC_RA3_AI_UPDATABLE_BEAT_OLD)
Bool updatableBeatNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_UPDATABLE_BEAT_OLD")); }
/// OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 AI_PAIR_ORDER: R51-01 = R51A-1..-5, E2; proposed 482, drafted by E230 and held
/// for round 51's 88FE40) AIEnemyManager's table made and walked as the original's (GGC_RA3_AI_PAIR_ORDER_OLD)
Bool pairOrderNew() { return r4On(GGC_LOGIC_ENV("GGC_RA3_AI_PAIR_ORDER_OLD")); }
#define UPDATABLE_LIFE_FRAMES ((UnsignedInt)90)	///< (882FF0 +0x28: (int64)(G x 15 x 6.0), G 1) an updatable that never found its object
/// (E259 12-14, round 51 made it the original's, comment only: R51-53 = R51D-29, E2: 882FF0 sets +0x28 = (int64)(G x 15 x 6.0) = 90 and
/// +0x2C its making frame, 87FDD0 counts +0x28 down by the time gone at each beat, 8A5B10 drops the record once it is spent: our
/// now - made > 90, beat for beat; E1 -> E2)
/// (rules 4, E149 12-05, spec E; 896F50, E1) the first of the player's living objects of that template (the registry's set 48,
/// AI_NEEDS_PLAYER_POWER_UPDATE, whose template is the record's UpdateObject; STAND-IN: the object list's order, one another record
/// holds not left out, E0); INVALID_ID: none
ObjectID updatableObjectOf(const Player *p, const ThingTemplate *t)
{
	if (p == nullptr || t == nullptr)
		return INVALID_ID;
	for (Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
		if (o->getControllingPlayer() == p && !o->isEffectivelyDead() && RA3AI::same(o->getTemplate(), t))
			return o->getID();
	return INVALID_ID;
}
#define PLAYER_POWER_FRAMES_R4 ((UnsignedInt)(LOGICFRAMES_PER_SECOND))	///< (8C34E0: 15 x G original frames, G = 1: STAND-IN) how often then
#define MAGSAT_FIND_RADIUS 10000.0f	///< (rules 4, E230 12-12; 8A58D0: Query_mid0(beam, 10000.0, 1, ...), E1) where a beam looks for a target

/// (rules 4, E230 12-12, L4 AI_MAGSAT_STEER; 6FD340, E1) an object's velocity (its physics'; none: zero)
Coord3D velocityOf(const Object *o)
{
	Coord3D v;
	v.zero();
	const PhysicsBehavior *p = o->getPhysics();
	if (p != nullptr)
		v = *p->getVelocity();
	// OpenCNC (rules 4, E257 12-14, NOPHYS_LOCO: R51-30 = R51C-30-3, 6FD340 the moved place over the frames, E1 + E2; E274 12-18,
	// NOPHYS_MOVER: R52-21 = R52A-35, 78E560 saves pose each frame so 6FD340 returns 0 at S+2 after stopping at S, at most 1 frame from
	// ours -- E257-D2 promoted final, E2) one with no physics its locomotor moves (the magnetic satellite's beam): its mover speed (or top
	// speed under GGC_RA3_NOPHYS_MOVER_OLD=1) toward its path's end while its AI moves, none while it stands. =1: zero, as before
	else if (RA3Locomotor::ra3NoPhysicsMoveOn())
		if (AIUpdateInterface *ai = const_cast<Object *>(o)->getAI())
			if (ai->isMoving() && ai->getPath() != nullptr && ai->getPath()->getLastNode() != nullptr)
			{
				const Coord3D &at = *o->getPosition();
				const Coord3D &end = *ai->getPath()->getLastNode()->getPosition();
				const Real dx = end.x - at.x, dy = end.y - at.y;
				const Real d = sqrtf(dx * dx + dy * dy);
				const Real s = (RA3Locomotor::ra3NoPhysicsMoverOn() && RA3AIUpdateInterface::fromAI(ai) != nullptr && RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() != nullptr) ?
					RA3AIUpdateInterface::fromAI(ai)->getRA3Mover()->getLoco().speed : ai->getCurLocomotorSpeed();
				if (d > 0.0f)
				{
					v.x = dx / d * s;
					v.y = dy / d * s;
				}
			}
	return v;
}

/// (rules 4, E230 12-12, L4 AI_MAGSAT_STEER; 888DD0: ai46 E1, its machine code E2) where a beam is sent at its target: the target's place
/// plus its velocity's direction (3-D, unit; still: none) times the frames from now to the next beat (SkirmishAI +0x8A4 - now, an unsigned
/// made a float: on the beat always the beat's 15, so 15 world units whatever the target's speed: the original's quirk, kept); not when it
/// comes at the beam (that direction against the beam-to-target direction's cosine below -0.86602): its place
Coord3D magsatLead(const Coord3D &beam, const Object *target, Real frames)
{
	const Coord3D &t = *target->getPosition();
	Coord3D v = velocityOf(target);
	const Real vv = v.z * v.z + v.y * v.y + v.x * v.x;
	const Real vs = vv != 0.0f ? 1.0f / sqrtf(vv) : 0.0f;
	v.x *= vs;
	v.y *= vs;
	v.z *= vs;
	const Real dx = t.x - beam.x, dy = t.y - beam.y, dz = t.z - beam.z;
	const Real dd = dz * dz + dy * dy + dx * dx;
	const Real ds = dd != 0.0f ? 1.0f / sqrtf(dd) : 0.0f;
	Coord3D at = t;
	if ((dz * ds) * v.z + (dy * ds) * v.y + (ds * dx) * v.x >= -0.86602002f)
	{
		at.x = t.x + v.x * frames;
		at.y = t.y + v.y * frames;
		at.z = t.z + v.z * frames;
	}
	return at;
}

/// (rules 4, E230 12-12, L4 AI_MAGSAT_STEER; 896DC0: team36 E1, its machine code 896E0C..896E4A E2) where a beam with no target is sent:
/// 10000 on along its velocity's direction (3-D, unit); a still one (each part within FLT_EPSILON of 0) to the world's origin (0, 0, 0),
/// the point left as it was set up (the original's quirk, kept)
Coord3D magsatOnward(const Object *beam)
{
	const Coord3D v = velocityOf(beam);
	const Real e = 1.1920929e-07f;
	Coord3D at;
	at.zero();
	if (v.x > e || v.x < -e || v.y > e || v.y < -e || v.z > e || v.z < -e)
	{
		const Real vv = v.z * v.z + v.y * v.y + v.x * v.x;
		const Real s = vv != 0.0f ? 1.0f / sqrtf(vv) : 0.0f;
		const Coord3D &b = *beam->getPosition();
		at.x = b.x + v.x * s * 10000.0f;
		at.y = b.y + v.y * s * 10000.0f;
		at.z = b.z + v.z * s * 10000.0f;
	}
	return at;
}

/// (E132 12-01) 3D distance squared
Real dist3(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
	return dx * dx + dy * dy + dz * dz;
}

/// (E132 12-01) the kinds a player's power takes (aimable's: all of TargetObjectInclude, none of TargetObjectExclude)
Bool kindsAllow(const RA3AI::AbilityDef &a, const Object *o)
{
	if (RA3AI::ra3KindsFor(o->getTemplate()))
		return a.includeRA3.allOf(o->getTemplate()) && !a.excludeRA3.anyOf(o->getTemplate());
	return o->getTemplate()->isKindOfMulti(a.include, a.exclude);
}

/// (E132 12-01) 7185B0
Bool hiddenFromUs(const Object *target, const Player *us)
{
	return RA3Visibility::hiddenFrom(target, us);
}

/// (rules 4, E132 12-01, 8970C0; GGC_RA3_AI_PLAYERPOWER_SPOT_OLD) a player's power sent as its TargetType says: LOCATION (and
/// OBJECT_OR_LOCATION: its point first) at its point (STAND-IN: one point for NumTargets 2, the logic takes the first), LOCATION_AND_
/// ANGLE there turned a drawn angle (87FD20), OBJECT (NumTargets 1) at the object, NONE none
void sendPlayerPowerR4(Object *source, RA3SpecialPowerModule *spm, const RA3AI::AbilityDef &a, Coord3D at, Object *target,
					   const Coord3D *second = nullptr)
{
	at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
	switch (a.targetType)
	{
		case 0:
		case 3:
			// OpenCNC (rules 4, E149 12-05; 8A5670: NumTargets > 1, one 562 with all its places, E1; GGC_RA3_AI_SWEEP_TWOPOINT_OLD) the
			// sweep's two places (aimPowerR4's pair) in one order (RA3Orders::aiPlayerPowerAtLocations; SWP12's exception gone)
			if (second != nullptr && a.numTargets > 1 && RA3Orders::aiSweepTwoPointOn())
			{
				Coord3D pts[2] = {at, *second};
				pts[1].z = TheTerrainLogic->getGroundHeight(pts[1].x, pts[1].y);
				RA3Orders::aiPlayerPowerAtLocations(source, spm, pts, 2, 0);
				break;
			}
			RA3Orders::aiPlayerPowerAtLocation(source, spm, &at, INVALID_ANGLE, 0);
			break;
		case 1:
		{
			const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
			RA3Orders::aiPlayerPowerAtLocation(source, spm, &at, angle, 0);
			break;
		}
		case 2:
			if (a.numTargets == 1 && target != nullptr)
				RA3Orders::aiPlayerPowerAtObject(source, spm, target, 0);
			break;
		default:
			RA3Orders::aiPlayerPower(source, spm, 0);
			break;
	}
}

} // namespace

namespace RA3AI
{

Real reachOf(const AbilityDef &a)
{
	// its weapon's damage radius (SearchRadius when the data gives one larger: the area it takes in); without a weapon
	// (or a buff, a debuff: an area): SearchRadius
	const Real weapon = a.weapon ? a.weapon->getPrimaryDamageRadius(WeaponBonus()) : 0.0f;
	const Bool area = a.use == PU_PLAYER_AOE_DEBUFF || a.use == PU_PLAYER_AOE_BUFF || a.use == PU_PLAYER_POWER_MAGNETIC_SATELLITE;
	if (weapon < 1.0f)
		return a.searchRadius;
	if (area || (a.searchRadius != 150.0f && a.searchRadius > weapon))
		return std::max(weapon, a.searchRadius);
	return weapon;
}

const AbilityDef *playerPowerOf(const Object *source, const RA3SpecialPowerTemplate *power)
{
	if (!source || !power)
		return nullptr;
	for (const AbilityDef &a : abilitiesOf(source->getTemplate()))
		if (a.power == power)
			return &a;
	// (a superweapon's: in its player's spell book's command set)
	const Player *p = source->getControllingPlayer();
	const Object *book = p ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr;
	if (book && book != source)
		for (const AbilityDef &a : abilitiesOf(book->getTemplate()))
			if (a.power == power)
				return &a;
	return nullptr;
}

void noticePower(const Object *source, const RA3SpecialPowerTemplate *power, const Coord3D *at)
{
	if (!source || !power || !at || RA3AIPlayer::livePlayers().empty())
		return;
	const AbilityDef *a = playerPowerOf(source, power);
	if (!a || a->manager != PM_SKIRMISH_AI ||
	    (a->use != PU_PLAYER_AOE_ATTACK && a->use != PU_PLAYER_AOE_DEBUFF && a->use != PU_PLAYER_POWER_MAGNETIC_SATELLITE))
		return;
	const Player *owner = source->getControllingPlayer();
	if (!owner || !owner->getDefaultTeam())
		return;
	const Real reach = reachOf(*a);
	for (RA3AIPlayer *ai : RA3AIPlayer::livePlayers())
		if (ai->ownerPlayer() && ai->ownerPlayer() != owner &&
		    ai->ownerPlayer()->getRelationship(owner->getDefaultTeam()) == ENEMIES)
			ai->noticeStrikeFrom(*at, reach);
}

} // namespace RA3AI

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::noticeStrikeFrom( const Coord3D &at, Real radius )
{
	if (isActive())
		noticeStrike(at, radius);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::noticeStrike( const Coord3D &at, Real radius )
{
	m_strikes.push_back({at, radius + DODGE_MARGIN, TheGameLogic->getFrame() + STRIKE_FRAMES});
	// (at once: before the next look)
	m_nextDodge = 0;
}

/// GGC_RA3_AI_RED_ALERT_OLD=1, and the other games: RA3AIPowersOld.inl
static Bool redAlertAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_RED_ALERT_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// GGC_RA3_AI_PROTOCOL_OLD=1, and the other games: a look every five seconds, a protocol the data have twice is one with both weights
static Bool protocolsAsOriginal()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AI_PROTOCOL_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updatePowers()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (protocolsAsOriginal() ? now >= 10 : now >= m_nextProtocols)
	{
		m_nextProtocols = now + PROTOCOL_FRAMES;
		buyProtocols();
	}
	if (now >= m_nextPowers)
	{
		m_nextPowers = now + (playerPowerSpotNew() ? PLAYER_POWER_FRAMES_R4 : POWER_FRAMES);    // (E132 12-01)
		if (m_personality->usePlayerPowers && !RA3Scripts::computerPowersPaused())
			usePlayerPowers();
		// OpenCNC (rules 4, E230 12-12, the third cycle's L4 AI_UPDATABLE_BEAT: R49-27 (1) = R46A-17, r49_result_C 4 (1); R50-41,
		// r50_result_D (cont.): 8C34E0 sets +0x8A4 = now + trunc(15 x G) and calls 8B8ED0 (its only caller), which sends this beat's powers
		// (8B8F83 call 8970C0) and then updates the records (8B8FA6 call 8AD9F0: each one's vt+0x18 in the list's order, taken away when it
		// says no), E1 + E2) its magnetic satellites' records are updated on the powers' beat (ours m_nextPowers), every beat, after this
		// beat's powers (a record made now is updated now too); not with the magnetic satellite's next look while it is ready (the HEAD's:
		// left out there, usePlayerPowers). A record: its beam found (8A5B10's state 0: 896F50, as UPDATABLE_LIFE); gone with its beam
		// (8A5AA0's 3), never found: once more than 90 frames went by (87FDD0); GGC_RA3_AI_UPDATABLE_LIFE_OLD=1: its target gone, as there.
		// AI_MAGSAT_STEER steers each beam held here. GGC_RA3_AI_UPDATABLE_BEAT_OLD=1: as before (the records looked at with the power);
		// the steering (AI_MAGSAT_STEER unset) still here then, the records not taken away here
		if (m_personality->usePlayerPowers && maxUpdatablesNew() && !m_updatables.empty() && (updatableBeatNew() || magsatSteerNew()))
		{
			look();
			const Bool beat = updatableBeatNew();
			const Bool steer = magsatSteerNew() && updatableLifeNew();
			Object *book = TheGameLogic->findObjectByID(RA3Player::of(m_player)->getRA3SpellBook());
			for (size_t k = 0; k < m_updatables.size();)
			{
				Updatable &e = m_updatables[k];
				if (updatableLifeNew() && e.controlled == INVALID_ID)
					e.controlled = updatableObjectOf(m_player, e.updateObject);
				if (beat)
				{
					Bool gone;
					if (updatableLifeNew())
					{
						const Object *b = e.controlled != INVALID_ID ? TheGameLogic->findObjectByID(e.controlled) : nullptr;
						gone = e.controlled != INVALID_ID ? (b == nullptr || b->isEffectivelyDead()) : (now - e.made > UPDATABLE_LIFE_FRAMES);
					}
					else
					{
						const Object *o = TheGameLogic->findObjectByID(e.target);
						gone = o == nullptr || o->isEffectivelyDead();
					}
					if (gone)
					{
						if (reportFrames())
							say("%s: the record of %s (made at %u) gone on the beat (8AD9F0)", nameOf(m_player), e.power->getName().str(),
								(unsigned)e.made);
						m_updatables.erase(m_updatables.begin() + k);
						continue;
					}
				}
				Object *beam = steer && e.controlled != INVALID_ID ? TheGameLogic->findObjectByID(e.controlled) : nullptr;
				if (beam != nullptr && !beam->isEffectivelyDead() && beam->getAI() != nullptr)
				{
					// OpenCNC (rules 4, E230 12-12, the third cycle's L4 AI_MAGSAT_STEER: R49-09, r49_result_B (cont.) 8: 8A5AA0 (team36, E1):
					// 8A5A10 / 8A58D0 (sm27, E1) its target, 888DD0 (ai46, E1 + E2) the point, 883210 (r37, E1 + E2: 501 the beam selected,
					// 532 a move to the point, on the command list CE2FC0 for the next frame's first segment) or 896DC0 (no target)) the beam
					// is steered as a player steers it: its target the nearest (Query_mid0's distance kind 1 = 2-D to the outer edge: ours
					// FROM_BOUNDINGSPHERE_2D, STAND-IN which radii) within 10000 of the beam of the enemies (C1CBCC) it sees (C202E4:
					// hiddenFromUs, STAND-IN as 898BF0's), not inside another, of the record's TargetObjectInclude / Exclude (8A58D0's filter
					// from the AISpecialPowerInfo +16 / +52: kindsAllow); the first on a tie (STAND-IN the query's order: m_foes'); one
					// effectively dead is no candidate (8A5A10 says "none" for it: STAND-IN, look() leaves them out). Sent as a move from the
					// AI player (RA3Orders' list: run the next frame after the players' commands, CMD_FROM_PLAYER as 532; STAND-IN: no
					// selection made). Not checked (STAND-IN): 8A58D0's SpecialPowerWeapon (+160) and its other two pointers (3 when null)
					// (E259 12-14, round 51 made two of these the original's, comment only: R51-44 (r51_result_D 4 / D-cont, E2): Query_mid0's
					// kind 1 takes the candidate's radius only, ours the beam's as well: the same constant off every candidate, so the ranking
					// and "within 10000" alike; R51D-11 (E2): its filter BE8FCC = 6DE800 leaves the effectively dead out, as ours. The tie
					// order still E0)
					const RA3AI::AbilityDef *a = book != nullptr ? RA3AI::playerPowerOf(book, e.power) : nullptr;
					Object *target = nullptr;
					Real best = 0.0f;
					for (const Seen *s : m_foes)
					{
						Object *o = s->obj;
						if (o->isEffectivelyDead() || o->getContainedBy() != nullptr || hiddenFromUs(o, m_player) || (a != nullptr && !kindsAllow(*a, o)))
							continue;
						const Real d2 = ThePartitionManager->getDistanceSquared(beam, o, FROM_BOUNDINGSPHERE_2D);
						if (d2 > MAGSAT_FIND_RADIUS * MAGSAT_FIND_RADIUS || (target != nullptr && d2 >= best))
							continue;
						target = o;
						best = d2;
					}
					const Real frames = static_cast<Real>(m_nextPowers - now);
					const Coord3D at = target != nullptr ? magsatLead(*beam->getPosition(), target, frames) : magsatOnward(beam);
					e.target = target != nullptr ? target->getID() : INVALID_ID;
					RA3Orders::aiMoveToPosition(beam->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &at, CMD_FROM_AI);
					if (reportFrames())
					{
						const Coord3D &bp = *beam->getPosition();
						if (target != nullptr)
						{
							const Coord3D tv = velocityOf(target);
							say("%s: the beam %u at %.1f %.1f steered (8A5AA0): %s %u at %.1f %.1f %.1f moving %.2f %.2f %.2f, %.0f frames: to %.1f %.1f %.1f",
								nameOf(m_player), (unsigned)beam->getID(), bp.x, bp.y, target->getTemplate()->getName().str(),
								(unsigned)target->getID(), target->getPosition()->x, target->getPosition()->y, target->getPosition()->z, tv.x, tv.y,
								tv.z, frames, at.x, at.y, at.z);
						}
						else
							say("%s: the beam %u at %.1f %.1f sent on (896DC0): to %.1f %.1f %.1f", nameOf(m_player), (unsigned)beam->getID(), bp.x,
								bp.y, at.x, at.y, at.z);
					}
				}
				++k;
			}
		}
	}
	if (now >= m_nextRedAlert)
	{
		m_nextRedAlert = redAlertAsOriginal() ? nextTick(now, LOGICFRAMES_PER_SECOND) : now + RED_ALERT_FRAMES;
		updateRedAlert();
	}
}

/// (88BF30, 886540, E1) as soon as it can pay for one: of the PowerChoices it has not got, may have and can pay for one is drawn by their weights
void RA3AIPlayer::buyProtocols()
{
	RA3PlayerTechManager *tm = m_player ? RA3Player::techManagerOf(m_player) : nullptr;
	if (!TheRA3PlayerTechStore || !tm)
		return;
	if (!m_protocolsFound)
	{
		// its PowerChoices as standalone RA3PlayerTechs, the weights of one listed twice added
		m_protocolsFound = TRUE;
		m_protocols.clear();
		for (const RA3AI::Personality::PowerChoice &c : m_personality->powerChoices)
		{
			if (!c.power || c.weight <= 0.0f)
				continue;
			const RA3PlayerTech *tech = TheRA3PlayerTechStore->findPlayerTech(c.power->instanceName(), Sage::currentGame());
			if (!tech)
				continue;
			Bool known = FALSE;
			for (auto &p : m_protocols)
				if (p.first == tech && !protocolsAsOriginal())
				{
					p.second += c.weight;
					known = TRUE;
				}
			if (!known)
				m_protocols.push_back({tech, c.weight});
		}
	}
	// (one a look: the points for the next are there the next time)
	Real total = 0.0f;
	std::vector<std::pair<const RA3PlayerTech *, Real>> can;
	for (const auto &p : m_protocols)
	{
		if (p.first && !tm->hasTech(p.first) && tm->canPurchaseTech(p.first))
		{
			can.push_back(p);
			total += p.second;
		}
	}
	if (can.empty() || total <= 0.0f)
		return;
	Real pick = GameLogicRandomValueReal(0.0f, total);
	size_t chosen = can.size() - 1;
	for (size_t i = 0; i < can.size(); ++i)
	{
		pick -= can[i].second;
		if (protocolsAsOriginal() ? pick < 0.0f : pick <= 0.0f)
		{
			chosen = i;
			break;
		}
	}
	const RA3PlayerTech *tech = can[chosen].first;
	if (tm->purchaseTech(tech) && reportFrames())
		say("%s: buys the protocol %s", nameOf(m_player), tech->getName().str());
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::aimPower( const RA3AI::AbilityDef &a, const Object *source, const std::vector<Coord3D> &taken,
                            Coord3D &at, Object *&target, Real &value )
{
	target = nullptr;
	value = 0.0f;
	const Real reach = RA3AI::reachOf(a);
	auto away = [&](const Coord3D &c)
	{
		for (const Coord3D &t : taken)
			if (distance2(t, c) < reach * reach)
				return FALSE;
		return TRUE;
	};
	if (a.use == RA3AI::PU_PLAYER_AOE_SHROUD_CLEAR)
	{
		// (at the base of the enemy it goes for first)
		const Player *enemy = !m_enemies.empty() ? ThePlayerList->getNthPlayer(m_enemies.front()) : nullptr;
		if (!enemy || !baseOf(enemy, at) || !away(at))
			return FALSE;
		value = 1.0f;
		return TRUE;
	}
	if (a.use == RA3AI::PU_PLAYER_AOE_BUFF)
	{
		// its units that fight: enough of them within its reach, enough enemies near them
		std::vector<Object *> units;
		for (Object *u : m_mine)
			if (aimable(a, u))
				units.push_back(u);
		Real best = 0.0f;
		for (Object *c : units)
		{
			const Coord3D &cp = *c->getPosition();
			if (!away(cp))
				continue;
			Int count = 0;
			Real worth = 0.0f;
			for (Object *u : units)
				if (distance2(*u->getPosition(), cp) <= reach * reach)
				{
					++count;
					worth += worthOf(u);
				}
			if (count < a.minTargetsHit || worth <= best)
				continue;
			const Real fight = reach + BUFF_FIGHT;
			Int enemies = 0;
			for (const Seen *t : m_threats)
				if (!t->obj->isKindOf(KINDOF_STRUCTURE) || t->obj->isKindOf(KINDOF_CAN_ATTACK))
					if (distance2(*t->obj->getPosition(), cp) <= fight * fight)
						++enemies;
			if (enemies < a.minEnemiesNearby)
				continue;
			best = worth;
			at = cp;
		}
		value = best;
		return best > 0.0f;
	}
	if (a.use != RA3AI::PU_PLAYER_AOE_ATTACK && a.use != RA3AI::PU_PLAYER_AOE_DEBUFF &&
	    a.use != RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE)
		return FALSE;
	// what it may aim at, and whether its weapon would kill it (one shot)
	struct Aim
	{
		Object *obj;
		Real worth;
		Bool kills;
	};
	std::vector<Aim> aims;
	const Bool kill = a.use == RA3AI::PU_PLAYER_AOE_ATTACK && a.requireKill && a.weapon;
	for (const Seen *s : m_foes)
	{
		Object *o = s->obj;
		if (!aimable(a, o) || RA3AI::isOreNode(o))
			continue;
		Bool kills = FALSE;
		if (kill)
		{
			const BodyModuleInterface *body = o->getBodyModule();
			const Real damage = a.weapon->estimateWeaponTemplateDamage(source, o, nullptr, WeaponBonus());
			kills = body && damage >= body->getHealth();
		}
		aims.push_back({o, worthOf(o), kills});
	}
	// (at an object: the one worth most)
	if (a.atObject && !a.atPosition)
	{
		for (const Aim &t : aims)
			if (t.worth > value && t.worth >= a.minKillValue && away(*t.obj->getPosition()))
			{
				value = t.worth;
				target = t.obj;
			}
		if (target)
			at = *target->getPosition();
		return target != nullptr;
	}
	Real best = 0.0f;
	for (const Aim &c : aims)
	{
		const Coord3D &cp = *c.obj->getPosition();
		if (!away(cp))
			continue;
		Int hits = 0, kills = 0;
		Real worth = 0.0f, killed = 0.0f;
		for (const Aim &t : aims)
			if (distance2(*t.obj->getPosition(), cp) <= reach * reach)
			{
				++hits;
				worth += t.worth;
				if (t.kills)
				{
					++kills;
					killed += t.worth;
				}
			}
		Real score;
		if (kill)
		{
			if (kills < a.minTargetsHit || killed < a.minKillValue)
				continue;
			score = killed;
		}
		else
		{
			if (hits < a.minTargetsHit || (a.use != RA3AI::PU_PLAYER_AOE_ATTACK && worth < a.minKillValue))
				continue;
			score = worth;
		}
		if (score <= best)
			continue;
		if (a.affectsFriendlies)
		{
			Real ours = 0.0f;
			for (const Seen &s : m_seen)
				if ((s.relation == 8 || s.relation == 1) && distance2(*s.obj->getPosition(), cp) <= reach * reach &&
				    s.obj->isKindOf(KINDOF_SELECTABLE))
					ours += worthOf(s.obj);
			if (ours > score * 0.25f)
				continue;
		}
		best = score;
		at = cp;
	}
	value = best;
	return best > 0.0f;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E259 12-14, AI_PAIR_ORDER) a player's start (its "Player_%d_Start" waypoint by its start index + 1), FALSE: none
static Bool ra3StartOf( Player *p, Coord3D &at )
{
	if (p == nullptr || TheTerrainLogic == nullptr || p->getMpStartIndex() < 0)
		return FALSE;
	AsciiString name;
	name.format("Player_%d_Start", p->getMpStartIndex() + 1);
	const Waypoint *w = TheTerrainLogic->getWaypointByName(name);
	if (w == nullptr)
		return FALSE;
	at = *w->getLocation();
	return TRUE;
}

/// (E259, AI_PAIR_ORDER; 88FE40's modes 3 / 4: 844DD0(it, 88A750)) an object's build cost added when its template is a STRUCTURE or a unit
/// (56E220, 56E220-56E2A6, E2: INFANTRY, VEHICLE, CAVALRY, SHIP, MONSTER, MACHINE, AIRCRAFT or HUGE_VEHICLE, and none of HORDE, STRUCTURE,
/// INERT); by Red Alert 3's KindOfs when it has them, else by the engine's (BOAT for SHIP). STAND-IN: CD8D08's class 15 (E1 / E0) as all
/// its objects not dead
static void ra3AddWorth( Object *o, void *userData )
{
	if (o == nullptr || o->isEffectivelyDead())
		return;
	const ThingTemplate *t = o->getTemplate();
	Bool counts = FALSE;
	if (RA3GameObjectTemplate::of(t).hasKindOf())
	{
		static const char *const UNITS[] = {"INFANTRY", "VEHICLE", "CAVALRY", "SHIP", "MONSTER", "MACHINE", "AIRCRAFT", "HUGE_VEHICLE"};
		static const char *const NOT_UNITS[] = {"HORDE", "STRUCTURE", "INERT"};
		static const Int structure = RA3GameObjectTemplate::kindOfBit("STRUCTURE");
		Bool unit = FALSE;
		for (const char *k : UNITS)
			unit = unit || RA3GameObjectTemplate::of(t).hasKindOfBit(RA3GameObjectTemplate::kindOfBit(k));
		for (const char *k : NOT_UNITS)
			unit = unit && !RA3GameObjectTemplate::of(t).hasKindOfBit(RA3GameObjectTemplate::kindOfBit(k));
		counts = RA3GameObjectTemplate::of(t).hasKindOfBit(structure) || unit;
	}
	else
		counts = t->isKindOf(KINDOF_STRUCTURE) ||
				 ((t->isKindOf(KINDOF_INFANTRY) || t->isKindOf(KINDOF_VEHICLE) || t->isKindOf(KINDOF_AIRCRAFT) ||
				   t->isKindOf(KINDOF_HUGE_VEHICLE) || t->isKindOf(KINDOF_BOAT)) && !t->isKindOf(KINDOF_INERT));
	if (counts)
		*static_cast<UnsignedInt *>(userData) += static_cast<UnsignedInt>(RA3ObjectResourceInfo::of(t).getBuildCost()) & 0xFFFFu;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 AI_PAIR_ORDER: R50-40 = R50B-32, 8BD690, E2) not itself, in play (838E70: ours
	* isPlayerActive), not the neutral player (838E50), not "PlyrCreeps", an enemy (839170's relation 4). STAND-IN: +0x107 and 844680 (E0)
	* not asked */
Bool RA3AIPlayer::ra3EnemyValid( const Player *p ) const
{
	if (p == nullptr || p == m_player || !p->isPlayerActive() || p == ThePlayerList->getNeutralPlayer())
		return FALSE;
	if (strcmp(TheNameKeyGenerator->keyToName(p->getPlayerNameKey()).str(), "PlyrCreeps") == 0)
		return FALSE;
	return m_player->getRelationship(const_cast<Player *>(p)->getDefaultTeam()) == ENEMIES;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E259 12-14, AI_PAIR_ORDER: R51-01 = R51A-1, 88FE40-88FFE7 with its table 88FFEC, E2) 88FE40: 0 / 1: 0xFFFFFFEB -
	* trunc(the 3-D distance squared of the two players' centres / 1e6) (single precision; unsigned: the nearer the higher, a whole
	* million's band one score); the centres STAND-IN for the AI's +0x458 (its base's centre) and a human's "Player_%d_Start" (88DC30):
	* each player's start waypoint (its yard is put there at the start; these modes' table is made then and kept); none: 1e12 (C5A170).
	* 2: 1. 3 / 4: the build cost of its structures and units (ra3AddWorth) summed, >> 10. A score of 0: 1 (88FFDA) */
UnsignedInt RA3AIPlayer::ra3EnemyScore( Player *p, Int mode ) const
{
	UnsignedInt score = 1;
	if (mode == 0 || mode == 1)
	{
		Coord3D a, b;
		Real d2 = 1.0e12f;
		if (ra3StartOf(m_player, a) && ra3StartOf(p, b))
		{
			const Real dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
			d2 = dz * dz + dy * dy + dx * dx;
		}
		score = 0xFFFFFFEBu - static_cast<UnsignedInt>(d2 / 1.0e6f);
	}
	else if (mode == 3 || mode == 4)
	{
		UnsignedInt worth = 0;
		p->iterateObjects(ra3AddWorth, &worth);
		score = worth >> 10;
	}
	return score == 0 ? 1 : score;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E259 12-14, AI_PAIR_ORDER: R51-01 = R51A-3, 8BD690-8BD84E, E2) 8BD690: emptied; the enemy players in their slots'
	* order (839120), each put before the first whose score is at least its (unsigned: by the score up, a tie the later first); modes 1 / 4
	* only: from the head the first two neighbours of one score -> Rand_rangeInt(0, 1) of the logic (8BD856, 600A80): 1 the earlier, 0 the
	* later taken out, its score + 1, put back the same way, again till no tie (one draw a tie; a tie may follow from the + 1); the next
	* making at now + trunc(EnemyResortingTime x 15) (+0x1C, 15 s: 225) */
void RA3AIPlayer::ra3MakeEnemyTable()
{
	std::vector<RA3EnemyRank> &t = m_ra3EnemyTable;
	auto put = [&t](const RA3EnemyRank &e)
	{
		size_t at = 0;
		while (at < t.size() && t[at].score < e.score)
			++at;
		t.insert(t.begin() + at, e);
	};
	t.clear();
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (ra3EnemyValid(p))
			put(RA3EnemyRank{ra3EnemyScore(p, m_ra3EnemyMode), p->getPlayerIndex()});
	}
	Int draws = 0;
	if (m_ra3EnemyMode == 1 || m_ra3EnemyMode == 4)
		for (;;)
		{
			size_t k = 1;
			while (k < t.size() && t[k - 1].score != t[k].score)
				++k;
			if (k >= t.size())
				break;
			const size_t pick = GameLogicRandomValue(0, 1) == 1 ? k - 1 : k;
			++draws;
			RA3EnemyRank e = t[pick];
			t.erase(t.begin() + pick);
			++e.score;
			put(e);
		}
	m_ra3EnemyRemake = TheGameLogic->getFrame() +
					   static_cast<UnsignedInt>(m_personality->view.real("EnemyResortingTime", 15.0f) * LOGICFRAMES_PER_SECOND);
	if (reportFrames())
		for (size_t n = t.size(); n-- > 0;)
			say("%s: the target players' table (8BD690, mode %d, %d draws): %d of %d: player %d score %u", nameOf(m_player), (int)m_ra3EnemyMode,
				(int)draws, (int)(t.size() - n), (int)t.size(), (int)t[n].player, (unsigned)t[n].score);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E259 12-14, AI_PAIR_ORDER: R51-01 = R51A-2 / -4, 880720 / 8C9F10 / 8BD910, E2; GGC_RA3_AI_PAIR_ORDER_OLD) first (its
	* start): the mode by its difficulty (880720: easy / medium / hard / brutal = the personality's EnemySortingEasyDifficulty +0x98 /
	* Medium +0x94 / Hard +0x90 / Brutal +0x8C, read by RA3AILayout.inl; beyond brutal: hard; BasePersonality: brutal / hard 1, medium 2,
	* easy 3), the table made at once. Else (each update, 8BD910): the players no longer valid taken out; made again only when (its mode
	* not 0 / 1 / 2, or the table empty) and its time has come: the nearest / flat ones once, the strongest every EnemyResortingTime.
	* STAND-IN: 880720's game modes 5..8 (Flat) and the scripts' table (8BDB50: +0x24) not ours */
void RA3AIPlayer::ra3EnemyTable( Bool first )
{
	if (!pairOrderNew() || m_personality == nullptr)
		return;
	if (RA3AI::enemyPrioNew() && m_ra3ScriptedEnemyOverride)
	{
		// (8BD910) only who is out of the game leaves the scripts' table
		m_ra3EnemyTable.erase(std::remove_if(m_ra3EnemyTable.begin(), m_ra3EnemyTable.end(), [](const RA3EnemyRank &e)
											 {
												 const Player *p = ThePlayerList->getNthPlayer(e.player);
												 return p == nullptr || !p->isPlayerActive();
											 }),
							  m_ra3EnemyTable.end());
		return;
	}
	if (RA3AI::campaignSkirmishAINew() && m_ra3ScriptedEnemyOverride)
	{
		m_ra3EnemyTable.erase(std::remove_if(m_ra3EnemyTable.begin(), m_ra3EnemyTable.end(),
											 [this](const RA3EnemyRank &e) { return !ra3EnemyValid(ThePlayerList->getNthPlayer(e.player)); }),
							  m_ra3EnemyTable.end());
		return;
	}
	if (first || m_ra3EnemyMode < 0)
	{
		static const char *const FIELDS[] = {"EnemySortingEasyDifficulty", "EnemySortingMediumDifficulty", "EnemySortingHardDifficulty",
											 "EnemySortingBrutalDifficulty"};
		const Int level = m_level >= 0 && m_level < 4 ? m_level : 2;
		m_ra3EnemyMode = RA3AI::enemyPrioNew() && m_campaignMode ? 2 : m_personality->view.integer(FIELDS[level], 2);	// (880720)
		ra3MakeEnemyTable();
		return;
	}
	m_ra3EnemyTable.erase(std::remove_if(m_ra3EnemyTable.begin(), m_ra3EnemyTable.end(),
										 [this](const RA3EnemyRank &e) { return !ra3EnemyValid(ThePlayerList->getNthPlayer(e.player)); }),
						  m_ra3EnemyTable.end());
	if ((m_ra3EnemyMode > 2 || m_ra3EnemyTable.empty()) && m_ra3EnemyRemake <= TheGameLogic->getFrame())
		ra3MakeEnemyTable();
}

/** OpenCNC (rules 4, E132 12-01, STP-19 / STP-21, R44B-4 / R44B-11: r44_result_B 2-(c) / (i), E1; GGC_RA3_AI_PLAYERPOWER_SPOT_OLD)
	* where a player's power goes, as the original's computer chooses (it looks at no fog: the targets its units fight, its own
	* units, or every enemy not stealthed out of sight). R = the larger of its radius (83C7B0), its weapon's damage radius and
	* SearchRadius. The registry's sets by the layout's RegisteredObjectSetId order (E2): 13 UNITS, 15 UNITS_AND_STRUCTURES, 10
	* STRUCTURES, 4 ORE_MINES. A candidate is taken only when it passes the minimums, then the strictly largest (STAND-IN: the order of
	* those tests E0); the first on a tie:
	*   PLAYER_AOE_DEBUFF (898930): its units whose team's micromanager is in COMBAT and that attack something (their victim, else
	*     the target their team gave them): that target's place, the most enemies within R (TargetObjectInclude / Exclude), at least
	*     MinTargetsHit;
	*   PLAYER_AOE_ATTACK (898220), the magnetic satellite (898BF0: STAND-IN the same): every enemy not stealthed out of sight (7185B0,
	*     STAND-IN without "fired lately") nor faster than MaxTargetSpeed (one at an object: the per-unit check takes it, STAND-IN for
	*     4D8D60): the cost of the enemies within R (RequireKillTargets: only those its weapon would kill, not faster), at least
	*     MinKillValue and MinTargetsHit of them;
	*   PLAYER_AOE_BUFF (8986C0): its units whose team is in COMBAT with MinEnemiesNearby hostile targets: the most of its units within
	*     its radius, at least MinTargetsHit;
	*   PLAYER_AOE_SHROUD_CLEAR (8B9630 / 8ADC90 / 899060): the enemy it goes for first's structures (none: the ore mines) it does not
	*     see, not stealthed: at least two; three: Rand_rangeInt(1, 2) = k, the pair (k - 1, k); more: sorted (STAND-IN: by the distance
	*     from its base, 891390 E0), Rand_rangeInt(0, n - 2) = k, the pair (k, k + 1) (logic random); the pair's first (STAND-IN: the
	*     logic takes one point)
	*   OpenCNC (rules 4, E198 12-07, the AI small package 8a): GGC_RA3_AI_MAGSAT_OLD unset: the magnetic satellite as 898BF0 itself
	*     (its own branch below: no kill test, SearchRadius, MinKillValue, the costliest in the circle); GGC_RA3_AI_PAIR_SHUFFLE_OLD
	*     unset: four or more places shuffled (891390), not sorted
	*   OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9): GGC_RA3_AI_PAIR_ORDER_OLD unset: the sweep's places every target player's
	*     (AIEnemyManager's table from its end: ra3EnemyTable), each one's by their object ID up (8ADC90, R51-01)
	* Not PLAYER_POSITION_SWAP (as before). */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::aimPowerR4( const RA3AI::AbilityDef &a, const Object *source, Coord3D &at, Object *&target, Real &value,
							  Coord3D *second )
{
	target = nullptr;
	value = 0.0f;
	const Real weaponR = a.weapon != nullptr ? std::max(a.weapon->getPrimaryDamageRadius(WeaponBonus()),
														 a.weapon->getSecondaryDamageRadius(WeaponBonus())) : 0.0f;
	const Real R = std::max(std::max(a.powerRadius, weaponR), a.searchRadius);
	auto cost = [](const Object *o) { return static_cast<Real>(RA3ObjectResourceInfo::of(o->getTemplate()).getBuildCost()); };
	// its units' teams: the micromanager's state, the target it gave the unit, its hostile targets
	struct UnitTeam
	{
		Int state;
		ObjectID assigned;
		Int hostiles;
	};
	std::map<ObjectID, UnitTeam> teams;
	for (const Operation &op : m_ops)
		for (const Team &t : op.teams)
			for (ObjectID id : t.members)
			{
				auto as = t.micro.assigned.find(id);
				teams[id] = {t.micro.state, as != t.micro.assigned.end() ? as->second.target : INVALID_ID,
							 static_cast<Int>(t.micro.hostileIds.size())};
			}
	switch (a.use)
	{
		case RA3AI::PU_PLAYER_AOE_DEBUFF:
		{
			Object *best = nullptr;
			Int bestN = 0;
			for (Object *u : m_mine)
			{
				auto it = teams.find(u->getID());
				if (it == teams.end() || it->second.state != 2)
					continue;
				Object *t = u->getAI() != nullptr ? u->getAI()->getCurrentVictim() : nullptr;
				if (t == nullptr && it->second.assigned != INVALID_ID)
					t = TheGameLogic->findObjectByID(it->second.assigned);
				if (t == nullptr || t->isEffectivelyDead())
					continue;
				Int n = 0;
				for (const Seen *s : m_foes)
					if (!s->obj->isEffectivelyDead() && s->obj->getContainedBy() == nullptr && kindsAllow(a, s->obj) &&
						dist3(*s->obj->getPosition(), *t->getPosition()) <= R * R)
						++n;
				if (n >= a.minTargetsHit && n > bestN)
				{
					best = t;
					bestN = n;
				}
			}
			if (best == nullptr)
				return FALSE;
			target = best;
			at = *best->getPosition();
			value = static_cast<Real>(bestN);
			return TRUE;
		}
		case RA3AI::PU_PLAYER_AOE_ATTACK:
		case RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE:
		{
			// OpenCNC (rules 4, E198 12-07, the AI small package 8a of the 12-07 order; R47B-30 = r47_result_B (cont. 2) 11-6: 898BF0
			// (8B91D0's), E1, round 27; the AISpecialPowerInfo layout (+116 MinKillValue, +140 SearchRadius, +160 SpecialPowerWeapon),
			// E2; 4D8D60, E1, round 47; GGC_RA3_AI_MAGSAT_OLD) the magnetic satellite as the original's computer aims it. 898BF0 has no
			// "would its weapon kill it" (ours has none either: its weapon has no nugget and is not in our weapon store, so the
			// branch below had no kill test to make). 898BF0 asks for its SpecialPowerWeapon (+160): the data's three ranks have it (E2);
			// not asked here (STAND-IN: AbilityDef's weapon is null for it). What changes: a candidate is an enemy (C1CBCC) it sees
			// (C202E4: hiddenFromUs, STAND-IN as above), not inside another (STAND-IN as above), of TargetObjectInclude / Exclude
			// (546490; before: any enemy, a Peacekeeper too, e198ca2), the command
			// allowed (4D8D60: at an object 838500, STAND-IN the per-unit object check; at a place 838460: the per-unit place check at
			// its place). Round it within SearchRadius (9977E0; 3D, STAND-IN as 898220's) the cost (7DF7E0: STAND-IN the build cost,
			// the player's cost modifiers not applied, as 898220's) of those passing the same filters, the candidate too; the strictly
			// largest sum at least MinKillValue (898BF0's own test: no MinTargetsHit, no MaxTargetSpeed); the target is the costliest
			// in that circle (strictly costlier than the candidate, else the candidate; on a tie the first: STAND-IN our list's order
			// for 9977E0's). STAND-IN: its beam is not steered after it comes down (AIP4: 8A5AA0 / 8A58D0 / 532, E0, round 49), as
			// before. GGC_RA3_AI_MAGSAT_OLD=1: as before (as PLAYER_AOE_ATTACK below: any enemy the centre, R the largest radius, the
			// target the centre)
			if (a.use == RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE && magsatNew())
			{
				// OpenCNC (rules 4, E220 12-08, 10'-e WEAPON_NONUGGET) 898BF0 asks for its SpecialPowerWeapon (+160) first: none, not used (the
				// data's three ranks have it, E2: imported now, RA3Game::prepareMap; the STAND-IN above gone). =1: not asked, as before
				if (weaponNonuggetNew() && a.weapon == nullptr)
					return FALSE;
				auto passes = [&a, this](const Object *o)
				{
					return !o->isEffectivelyDead() && o->getContainedBy() == nullptr && !hiddenFromUs(o, m_player) && kindsAllow(a, o);
				};
				const Real r = a.searchRadius;
				Object *best = nullptr;
				Real bestV = 0.0f;
				for (const Seen *s : m_foes)
				{
					Object *o = s->obj;
					if (!passes(o))
						continue;
					const char *why = nullptr;
					if (a.atObject ? !RA3SpecialPowerModule::ra3TargetValid(source, a.power, nullptr, o, &why)
								   : a.atPosition && !RA3SpecialPowerModule::ra3TargetValid(source, a.power, o->getPosition(), nullptr, &why))
						continue;
					Object *costliest = o;
					Real top = cost(o);
					Real v = 0.0f;
					for (const Seen *s2 : m_foes)
					{
						Object *o2 = s2->obj;
						if (!passes(o2) || dist3(*o2->getPosition(), *o->getPosition()) > r * r)
							continue;
						const Real c2 = cost(o2);
						v += c2;
						if (c2 > top)
						{
							top = c2;
							costliest = o2;
						}
					}
					if (v > bestV && v >= a.minKillValue)
					{
						best = costliest;
						bestV = v;
					}
				}
				if (best == nullptr)
					return FALSE;
				target = best;
				at = *best->getPosition();
				value = bestV;
				if (reportFrames())
					say("%s: the magnetic satellite (898BF0): %s %u at %.0f %.0f, the circle worth %.0f", nameOf(m_player),
						best->getTemplate()->getName().str(), (unsigned)best->getID(), at.x, at.y, bestV);
				return TRUE;
			}
			const Bool kill = a.requireKill && a.weapon != nullptr;
			Object *best = nullptr;
			Real bestV = 0.0f;
			for (const Seen *s : m_foes)
			{
				Object *o = s->obj;
				if (o->isEffectivelyDead() || o->getContainedBy() != nullptr || hiddenFromUs(o, m_player) || speedOf(o) > a.maxTargetSpeed + 0.01f)
					continue;
				if (a.targetType == 2)
				{
					const char *why = nullptr;
					if (!RA3SpecialPowerModule::ra3TargetValid(source, a.power, nullptr, o, &why))
						continue;
				}
				Real v = 0.0f;
				Int n = 0;
				for (const Seen *s2 : m_foes)
				{
					const Object *o2 = s2->obj;
					if (o2->isEffectivelyDead() || o2->getContainedBy() != nullptr || !kindsAllow(a, o2) ||
						dist3(*o2->getPosition(), *o->getPosition()) > R * R)
						continue;
					if (kill)
					{
						if (speedOf(o2) > a.maxTargetSpeed + 0.01f)
							continue;
						const BodyModuleInterface *body = o2->getBodyModule();
						if (body == nullptr || body->getHealth() > a.weapon->estimateWeaponTemplateDamage(source, o2, nullptr, WeaponBonus()))
							continue;
					}
					v += cost(o2);
					++n;
				}
				if (v > bestV && v >= a.minKillValue && n >= a.minTargetsHit)
				{
					best = o;
					bestV = v;
				}
			}
			if (best == nullptr)
				return FALSE;
			target = best;
			at = *best->getPosition();
			value = bestV;
			return TRUE;
		}
		case RA3AI::PU_PLAYER_AOE_BUFF:
		{
			Object *best = nullptr;
			Int bestN = 0;
			for (Object *u : m_mine)
			{
				auto it = teams.find(u->getID());
				if (it == teams.end() || it->second.state != 2 || it->second.hostiles < a.minEnemiesNearby || u->getContainedBy() != nullptr)
					continue;
				Int n = 0;
				for (Object *m : m_mine)
					if (!m->isEffectivelyDead() && m->getContainedBy() == nullptr && kindsAllow(a, m) &&
						dist3(*m->getPosition(), *u->getPosition()) <= a.powerRadius * a.powerRadius)
						++n;
				if (n >= a.minTargetsHit && n > bestN)
				{
					best = u;
					bestN = n;
				}
			}
			if (best == nullptr)
				return FALSE;
			at = *best->getPosition();
			value = static_cast<Real>(bestN);
			return TRUE;
		}
		case RA3AI::PU_PLAYER_AOE_SHROUD_CLEAR:
		{
			// OpenCNC (rules 4, E259 12-14, AI_PAIR_ORDER: R51-01 = R51A-1..-5, R50-40, E2) 8ADC90's collection: the target players' table
			// (ra3EnemyTable) from its end (the highest score first; a tie: the earlier put in first), each player's structures (CD8D08's
			// set: by the object ID up) it does not see, not stealthed; none: the ore mines as before (STAND-IN). =1: the first enemy's in
			// m_seen's order (the object list's, the newest first), as before
			const Bool byTable = pairOrderNew() && m_ra3EnemyMode >= 0;
			const Player *enemy = !m_enemies.empty() ? ThePlayerList->getNthPlayer(m_enemies.front()) : nullptr;
			if (enemy == nullptr && !byTable)
				return FALSE;
			const Int me = m_player->getPlayerIndex();
			std::vector<Object *> c;
			for (const Seen &s : m_seen)
				if (s.obj->getControllingPlayer() == enemy && s.obj->isKindOf(KINDOF_STRUCTURE) && !hiddenFromUs(s.obj, m_player) &&
					s.obj->getShroudedStatus(me) != OBJECTSHROUD_CLEAR)
					c.push_back(s.obj);
			if (byTable)
			{
				c.clear();
				for (size_t n = m_ra3EnemyTable.size(); n-- > 0;)
				{
					const Player *p = ThePlayerList->getNthPlayer(m_ra3EnemyTable[n].player);
					if (p == nullptr)
						continue;
					const size_t from = c.size();
					for (const Seen &s : m_seen)
						if (s.obj->getControllingPlayer() == p && s.obj->isKindOf(KINDOF_STRUCTURE) && !hiddenFromUs(s.obj, m_player) &&
							s.obj->getShroudedStatus(me) != OBJECTSHROUD_CLEAR)
							c.push_back(s.obj);
					std::sort(c.begin() + from, c.end(), [](const Object *x, const Object *y) { return x->getID() < y->getID(); });
				}
				if (reportFrames())
					for (size_t n = 0; n < c.size(); ++n)
						say("%s: the sweep's place %d as 8ADC90 collects them: %s %u (player %d) at %.0f %.0f", nameOf(m_player), (int)n,
							c[n]->getTemplate()->getName().str(), (unsigned)c[n]->getID(),
							c[n]->getControllingPlayer() != nullptr ? (int)c[n]->getControllingPlayer()->getPlayerIndex() : -1,
							c[n]->getPosition()->x, c[n]->getPosition()->y);
			}
			if (c.empty())
				for (const Object *n : m_nodes)
					if (!n->isEffectivelyDead() && n->getShroudedStatus(me) != OBJECTSHROUD_CLEAR)
						c.push_back(const_cast<Object *>(n));
			if (c.size() < 2)
				return FALSE;
			size_t k = 0;
			size_t k2 = 1;    // OpenCNC (rules 4, E149 12-05) the pair's second (899060's place table's second; two: c1)
			if (c.size() == 3)
			{
				// (rules 4, E149 12-05; 899060, E1; GGC_RA3_AI_SWEEP_PAIR_OLD) three: the first and Rand_rangeInt(1, 2) (not
				// adjacent, not sorted); =1: E132's (j - 1, j)
				const size_t j = static_cast<size_t>(GameLogicRandomValue(1, 2));
				k = sweepPairNew() ? 0 : j - 1;
				k2 = j;
			}
			else if (c.size() >= 4)
			{
				Coord3D home;
				if (!baseCenter(home))
					home = *c.front()->getPosition();
				// OpenCNC (rules 4, E198 12-07, the AI small package 8a; R47B-31: 891390 E1 (ai47) + 899060 E1 (the pseudocode
				// package); GGC_RA3_AI_PAIR_SHUFFLE_OLD) 899060 shuffles them (891390: i = 1 .. n - 1, j = Rand_rangeInt(0, i) of the
				// logic stream, a[i] and a[j] swapped: n - 1 draws), not sorted; then k as before. STAND-IN: their order before it (the
				// original's collection by 8B9630 / 8ADC90, E0): ours (m_seen's; the ore mines'). =1: sorted by the distance from its
				// base (E132's reading of 891390), as before
				if (pairShuffleNew())
				{
					for (size_t n = 1; n < c.size(); ++n)
					{
						const size_t j = static_cast<size_t>(GameLogicRandomValue(0, static_cast<Int>(n)));
						std::swap(c[n], c[j]);
					}
					if (reportFrames())
						for (size_t n = 0; n < c.size(); ++n)
							say("%s: the sweep's place %d after the shuffle (891390): %s %u at %.0f %.0f", nameOf(m_player), (int)n,
								c[n]->getTemplate()->getName().str(), (unsigned)c[n]->getID(), c[n]->getPosition()->x, c[n]->getPosition()->y);
				}
				else    // (=1)
				std::stable_sort(c.begin(), c.end(), [&home](const Object *x, const Object *y)
								 { return distance2(*x->getPosition(), home) < distance2(*y->getPosition(), home); });
				k = static_cast<size_t>(GameLogicRandomValue(0, static_cast<Int>(c.size()) - 2));
				k2 = k + 1;    // (E149 12-05) more: the sorted neighbours (k, k + 1)
			}
			at = *c[k]->getPosition();
			if (second != nullptr)
				*second = *c[k2]->getPosition();    // (rules 4, E149 12-05) the pair's second (sent with the first: sendPlayerPowerR4)
			value = 1.0f;
			return TRUE;
		}
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::usePlayerPowers()
{
	look();
	Object *book = TheGameLogic->findObjectByID(RA3Player::of(m_player)->getRA3SpellBook());
	// what may carry out its powers: its spell book, its buildings (a superweapon's)
	std::vector<Object *> sources;
	if (book)
		sources.push_back(book);
	for (const Seen &s : m_seen)
		if (s.relation == 8 && s.obj != book && s.obj->isKindOf(KINDOF_STRUCTURE) &&
		    !s.obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			sources.push_back(s.obj);
	// the powers (the skirmish AI's), each with what has it (one that may use it)
	struct Have
	{
		const RA3AI::AbilityDef *a;
		Object *source;
		std::string base;
		Int rank;
	};
	std::vector<Have> have;
	for (Object *from : sources)
		for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(from->getTemplate()))
		{
			if (a.manager != RA3AI::PM_SKIRMISH_AI || !a.power)
				continue;
			Bool known = FALSE;
			for (const Have &h : have)
				known = known || h.a->power == a.power;
			if (known)
				continue;
			// (what has it: this one, else a building of its: the spell book's superweapons)
			Object *by = RA3ObjectExtension::specialPowerModule(from, a.power) ? from : nullptr;
			for (size_t k = 0; !by && k < sources.size(); ++k)
				if (RA3ObjectExtension::specialPowerModule(sources[k], a.power))
					by = sources[k];
			if (a.playerPower && powerSourceNew())
			{
				const Bool inBook = book != nullptr && RA3ObjectExtension::specialPowerModule(book, a.power) != nullptr;
				by = inBook ? book : nullptr;
				for (size_t k = 0; !inBook && k < m_seen.size(); ++k)
					if (m_seen[k].relation == 8 && RA3ObjectExtension::specialPowerModule(m_seen[k].obj, a.power) &&
						(by == nullptr || m_seen[k].obj->getID() < by->getID()))
						by = m_seen[k].obj;
			}
			if (!by || !TheRA3SpecialPowerStore || !TheRA3SpecialPowerStore->canUseSpecialPower(by, a.power))
				continue;
			Have h{&a, by, std::string(), 0};
			h.rank = rankOf(a.power->getName().str(), h.base);
			have.push_back(h);
		}
	if (have.empty())
		return;
	std::vector<Coord3D> taken;
	for (size_t i = 0; i < have.size(); ++i)
	{
		const Have &h = have[i];
		// (of several ranks: the highest)
		Bool higher = FALSE;
		for (const Have &o : have)
			higher = higher || (o.rank > h.rank && h.rank > 0 && o.base == h.base);
		if (higher)
			continue;
		RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(h.source, h.a->power);
		if (!spm || !spm->isReady() || h.a->use == RA3AI::PU_PLAYER_POSITION_SWAP)
			continue;
		// (a superweapon carrying out the last one: it is ready till it fires)
		if (h.source != book && RA3AI::usingPower(h.source))
			continue;
		// OpenCNC (rules 4, E132 12-01, R44B-8: 8893D0 / 889230, E1; GGC_RA3_AI_MAXUPDATABLES_OLD) the magnetic satellite: never
		// without MaxUpdatables; else fewer of its effects going than that (STAND-IN: one goes while its target lives)
		if (h.a->use == RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE && maxUpdatablesNew())
		{
			if (!h.a->hasMaxUpdatables)
				continue;
			// OpenCNC (rules 4, E149 12-05, spec E: 896F50, E1; GGC_RA3_AI_UPDATABLE_LIFE_OLD) a record not holding its beam yet (state
			// 0) takes the first of its player's living objects of its UpdateObject (MagneticSatelliteEffectLvl1..3: KindOf
			// AI_NEEDS_PLAYER_POWER_UPDATE, E2; made by the spawner's death, about 30 frames after the power)
			// OpenCNC (rules 4, E230 12-12, L4 AI_UPDATABLE_BEAT) the records are updated on every beat after its powers (updatePowers),
			// not here; GGC_RA3_AI_UPDATABLE_BEAT_OLD=1: here, as before
			if (!updatableBeatNew())
			{
			if (updatableLifeNew())
				for (Updatable &e : m_updatables)
					if (e.controlled == INVALID_ID)
						e.controlled = updatableObjectOf(m_player, e.updateObject);
			m_updatables.erase(std::remove_if(m_updatables.begin(), m_updatables.end(),
				[](const Updatable &e)
				{
					// OpenCNC (rules 4, E149 12-05, spec E: 8A5AA0 / 87FDD0, E1; GGC_RA3_AI_UPDATABLE_LIFE_OLD) holding its beam: gone with
					// it (state 3); not yet: gone once more than 90 frames went by since it was made; its target's life not asked (the
					// original asks each time it is called, E0 how often: ours when the power is next looked at)
					if (updatableLifeNew())
					{
						if (e.controlled != INVALID_ID)
						{
							const Object *b = TheGameLogic->findObjectByID(e.controlled);
							return b == nullptr || b->isEffectivelyDead();
						}
						return TheGameLogic->getFrame() - e.made > UPDATABLE_LIFE_FRAMES;
					}
					const Object *o = TheGameLogic->findObjectByID(e.target);
					return o == nullptr || o->isEffectivelyDead();
				}), m_updatables.end());
			}
			Int going = 0;
			for (const Updatable &e : m_updatables)
				going += e.power == h.a->power ? 1 : 0;
			if (going >= h.a->maxUpdatables)
				continue;
		}
		Coord3D second;    // (rules 4, E149 12-05) the sweep's second place (aimPowerR4)
		second.zero();
		const Bool r4 = playerPowerSpotNew();    // (E132 12-01)
		Coord3D at;
		Object *target = nullptr;
		Real value = 0.0f;
		if (!(r4 ? aimPowerR4(*h.a, h.source, at, target, value, &second) : aimPower(*h.a, h.source, taken, at, target, value)))
			continue;
		if (r4)
			sendPlayerPowerR4(h.source, spm, *h.a, at, target, h.a->use == RA3AI::PU_PLAYER_AOE_SHROUD_CLEAR ? &second : nullptr);
		else if (target)
			RA3Orders::aiPlayerPowerAtObject(h.source, spm, target, 0);
		else if (h.a->atPosition)
		{
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			RA3Orders::aiPlayerPowerAtLocation(h.source, spm, &at, INVALID_ANGLE, 0);
		}
		else
			RA3Orders::aiPlayerPower(h.source, spm, 0);
		taken.push_back(at);
		if (h.a->use == RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE && maxUpdatablesNew() && target != nullptr)
			m_updatables.push_back({h.a->power, target->getID(), TheGameLogic->getFrame(), h.a->updateObject, INVALID_ID});    // (E149 12-05)
		if (reportFrames())
			say("%s: uses %s (%s) at %.0f %.0f%s%s, worth %.0f", nameOf(m_player), h.a->power->getName().str(),
			    RA3AI::powerUseName(h.a->use), at.x, at.y, target ? " on " : "", target ? target->getTemplate()->getName().str() : "",
			    value);
	}
}

//-------------------------------------------------------------------------------------------------
/// what he has of a registered set, by their kinds
static void countSet( RA3ConquerMetrics::Army &army, Int player, Int set )
{
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(player, set))
		if (const Object *obj = TheGameLogic->findObjectByID(id))
			army.add(obj->getTemplate());
}

/// (893320 with the types MAIN_BASE and UNDER_ATTACK) one of its main bases is attacked: a building of it was hit in the last second when the
/// base looked (8C48A0), and that holds for BaseBuilderKeepUnderAttackFlagOnTime. A building is the nearest base's here
Bool RA3AIPlayer::mainBaseUnderAttack() const
{
	if (m_build)
		return m_build->mainBaseAttacked();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt held = LOGICFRAMES_PER_SECOND +
		static_cast<UnsignedInt>(m_personality->view.real("BaseBuilderKeepUnderAttackFlagOnTime", 4.0f) * LOGICFRAMES_PER_SECOND);
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8 || !s.obj->isKindOf(KINDOF_STRUCTURE))
			continue;
		const BodyModuleInterface *body = s.obj->getBodyModule();
		const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
		if (hit == nullptr || *hit == 0 || *hit == 0xffffffff || *hit + held < now)
			continue;
		const Object *nearest = nullptr;
		for (const Object *base : bases())
			if (nearest == nullptr || distance2(*base->getPosition(), *s.obj->getPosition()) < distance2(*nearest->getPosition(), *s.obj->getPosition()))
				nearest = base;
		if (nearest != nullptr && isYard(nearest))
			return TRUE;
	}
	return FALSE;
}

/** (895D70 from 8CC130, E1 and E2; each second) RedAlertAttackTime after it began to lose it calls the red alert. It is losing while its threat is at the red level and a main base of its
	* is under attack and, against the enemy it goes for first (his units; its own and its base defenses), it would be destroyed in less than
	* RedAlertPowerAdvantage of the time it needs, its income a second is below RedAlertIncome, and it has RedAlertProductionBuildings unit factories
	* or more. A look without: from the beginning again. Its units are given no order. m_redAlertFrame (+24): since when */
void RA3AIPlayer::updateRedAlert()
{
	if (!redAlertAsOriginal())
	{
		updateRedAlertOld();
		return;
	}
	if (m_campaignMode && RA3AI::campaignSkirmishAINew())		// (612D40's game modes 5 to 8)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Sage::XmlView &p = m_personality->view;
	look();
	const Player *enemy = firstEnemy();
	Bool losing = FALSE;
	// (83BD70: the level of threat, +20, the red one, and no alert yet, +28)
	const RA3RedAlertManager *alerts = RA3Player::of(m_player)->getRA3RedAlertManager();
	if (alerts != nullptr && alerts->getThreatLevel() == 2 && !alerts->isRedAlertActive() && mainBaseUnderAttack())
	{
		using namespace RA3GlobalSettings1C;
		if (enemy == nullptr)
			return;
		const Int me = m_player->getPlayerIndex(), UNIT_FACTORIES = 35;		// (RegisteredObjectSetId)
		RA3ConquerMetrics::Army mine, theirs;
		countSet(mine, me, SET_UNITS);
		countSet(mine, me, SET_BASE_DEFENSES);
		countSet(theirs, enemy->getPlayerIndex(), SET_UNITS);
		const Real winning = RA3ConquerMetrics::timeToKillAll(mine, theirs), destroyed = RA3ConquerMetrics::timeToKillAll(theirs, mine);
		losing = winning != 0.0f && p.real("RedAlertPowerAdvantage", 0.5f) > destroyed / winning &&
			p.real("RedAlertIncome", 50.0f) > RA3Player::of(m_player)->getIncomeOfLate() / 90.0f &&
			static_cast<Int>(playerObjectSet(me, UNIT_FACTORIES).size()) >= p.integer("RedAlertProductionBuildings", 2);
	}
	if (!losing)
		m_redAlertFrame = 0;
	else if (m_redAlertFrame == 0)
		m_redAlertFrame = now;
	else if (now - m_redAlertFrame > static_cast<UnsignedInt>(p.real("RedAlertAttackTime", 15.0f) * LOGICFRAMES_PER_SECOND))
	{
		RA3Player::of(m_player)->activateRA3RedAlert();		// (message 575)
		if (reportFrames())
			say("%s: red alert", nameOf(m_player));
	}
}

#include "RA3AIPowersOld.inl"
