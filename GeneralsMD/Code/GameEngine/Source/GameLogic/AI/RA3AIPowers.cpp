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

// RA3AIPowers.cpp -- CustomSageEngine (R8.8): Red Alert 3's skirmish AI, its secret protocols, its player's powers and its red
// alert:
//   - The protocols (the personality's PowerChoices): every PROTOCOL_FRAMES, while it has the points for one of them it
//     may buy now (Player::isCapableOfPurchasingScience: the protocols before it, its rank), it buys one of those at
//     random by their weights (one listed more than once: the weights added).
//   - The player's powers (UsePlayerPowersAtDifficulty), each second (8C34E0, 8B8ED0): usePlayerPowers. Those of the SKIRMISH_AI manager in the command
//     sets of all it owns, what has the power itself uses it; a rank that a higher one forbids (ForbiddenPlayerTech) is not to be had.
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
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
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
#include <set>
#include <string>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/LogicSwitch.h"    // (E132 12-01) CSE_LOGIC_ENV
#include "GameLogic/RA3Pathfinder.h"    // (E132 12-01) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Visibility.h"    // (E132 12-01) the stealthed
#include "GameLogic/PartitionManager.h"    // (E230 12-12) the beam's nearest target (FROM_BOUNDINGSPHERE_2D)
#include "GameLogic/RA3Locomotor.h"    // (E257 12-14, NOPHYS_LOCO) the beam's way as its velocity
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3CampaignData5.h"
#include "GameNetwork/GameInfo.h"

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

/// CustomSageEngine (rules 4, E132 12-01, the computer's powers package: claude_docs/aipwrpkg_1201.md) the package's switches here (unset: the
/// original's way, under rules 4 only)
Bool r4On(const char *v)
{
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
/// (STP-19 / STP-21, R44B-4 / R44B-11) the player's powers every second, the original's choice of where
Bool playerPowerSpotNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_PLAYERPOWER_SPOT_OLD")); }
/// (LCM-4 / R44B-8) MaxUpdatables
Bool maxUpdatablesNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_MAXUPDATABLES_OLD")); }
/// (R43A-15) a player power's source
Bool powerSourceNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_POWER_SOURCE_OLD")); }
/// CustomSageEngine (rules 4, E149 12-05, the computer package: claude_docs/aipkg_1205.md) the package's switches here (unset: the original's
/// way, under rules 4 only). (spec E, R46A-16: 8A5B10 / 896F50 / 87FDD0 / 8A5AA0, E1) its magnetic satellites' records go with their
/// beam (found once there), never found: once more than 90 frames went by; not when their target dies (CSE_RA3_AI_UPDATABLE_LIFE_OLD)
Bool updatableLifeNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_UPDATABLE_LIFE_OLD")); }
/// (899060, E1) the sweep's two places as the original pairs them (CSE_RA3_AI_SWEEP_PAIR_OLD)
Bool sweepPairNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_SWEEP_PAIR_OLD")); }
/// CustomSageEngine (rules 4, E198 12-07, the AI small package 8a of the 12-07 order) its switches (unset: the original's way, under rules 4
/// only). (R47B-30: 898BF0, E1 + E2) the magnetic satellite aimed as 898BF0 does (CSE_RA3_AI_MAGSAT_OLD)
Bool magsatNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_MAGSAT_OLD")); }
/// (R47B-31: 891390 / 899060, E1 + E2) the sweep's places, four or more: shuffled, not sorted (CSE_RA3_AI_PAIR_SHUFFLE_OLD)
Bool pairShuffleNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_PAIR_SHUFFLE_OLD")); }
/// CustomSageEngine (rules 4, E220 12-08, the 10' leftovers 10'-e WEAPON_NONUGGET: WPN-NONUGGET-1; 898BF0, E1; the +160 SpecialPowerWeapon, E2) the
/// records' weapons no object made are imported (RA3Game::prepareMap): the magnetic satellite asks for its weapon (CSE_RA3_WEAPON_NONUGGET_OLD)
Bool weaponNonuggetNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_WEAPON_NONUGGET_OLD")); }
/// CustomSageEngine (rules 4, E230 12-12, the third cycle's L4, the computer's second small package) its switches (unset: the original's way,
/// under rules 4 only). (R49-09: 8A5AA0 / 8A58D0 / 888DD0 / 883210 / 896DC0, E1 + E2) its magnetic satellites' beams steered on the beat
/// as a player steers one: selected, moved to a point (CSE_RA3_AI_MAGSAT_STEER_OLD)
Bool magsatSteerNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_MAGSAT_STEER_OLD")); }
/// (R49-27 (1) = R46A-17, R50-41: 8C34E0 -> 8B8ED0 -> 8AD9F0, E1 + E2) the records updated on every beat, after its powers
/// (CSE_RA3_AI_UPDATABLE_BEAT_OLD)
Bool updatableBeatNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_UPDATABLE_BEAT_OLD")); }
/// CustomSageEngine (rules 4, E259 12-14, the fourth cycle's no. 9 AI_PAIR_ORDER: R51-01 = R51A-1..-5, E2; proposed 482, drafted by E230 and held
/// for round 51's 88FE40) AIEnemyManager's table made and walked as the original's (CSE_RA3_AI_PAIR_ORDER_OLD)
Bool pairOrderNew() { return r4On(CSE_LOGIC_ENV("CSE_RA3_AI_PAIR_ORDER_OLD")); }
#define UPDATABLE_LIFE_FRAMES ((UnsignedInt)90)	///< (882FF0 +0x28: (int64)(G x 15 x 6.0), G 1) an updatable that never found its object
#define PLAYER_POWER_FRAMES_R4 ((UnsignedInt)(LOGICFRAMES_PER_SECOND))	///< (8C34E0) how often then
#define MAGSAT_FIND_RADIUS 10000.0f	///< (rules 4, E230 12-12; 8A58D0: Query_mid0(beam, 10000.0, 1, ...), E1) where a beam looks for a target

/// (rules 4, E230 12-12, L4 AI_MAGSAT_STEER; 6FD340, E1) an object's velocity (its physics'; none: zero)
Coord3D velocityOf(const Object *o)
{
	Coord3D v;
	v.zero();
	if (RA3ObjectExtension::speedToNext(o, v))
		return v;
	const PhysicsBehavior *p = o->getPhysics();
	if (p != nullptr)
		v = *p->getVelocity();
	// CustomSageEngine (rules 4, E257 12-14, NOPHYS_LOCO: R51-30 = R51C-30-3, 6FD340 the moved place over the frames, E1 + E2; E274 12-18,
	// NOPHYS_MOVER: R52-21 = R52A-35, 78E560 saves pose each frame so 6FD340 returns 0 at S+2 after stopping at S, at most 1 frame from
	// ours -- E257-D2 promoted final, E2) one with no physics its locomotor moves (the magnetic satellite's beam): its mover speed (or top
	// speed under CSE_RA3_NOPHYS_MOVER_OLD=1) toward its path's end while its AI moves, none while it stands. =1: zero, as before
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

/// (rules 4, E132 12-01, 8970C0; CSE_RA3_AI_PLAYERPOWER_SPOT_OLD) a player's power sent as its TargetType says: LOCATION (and
/// OBJECT_OR_LOCATION: its point first) at its point (two for a power with NumTargets 2), LOCATION_AND_
/// ANGLE there turned a drawn angle (87FD20), OBJECT (NumTargets 1) at the object, NONE none
void sendPlayerPowerR4(Object *source, RA3SpecialPowerModule *spm, const RA3AI::AbilityDef &a, Coord3D at, Object *target,
					   const Coord3D *second = nullptr)
{
	const char *zOld = CSE_LOGIC_ENV("CSE_RA3_AI_POWER_Z_OLD");
	const Bool snapGround = !Sage::isRedAlert3Family() || !RA3Pathfinder::ra3Rules4Game() || (zOld != nullptr && zOld[0] == '1');
	if (snapGround)
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
	switch (a.targetType)
	{
		case 0:
		case 3:
			// CustomSageEngine (rules 4, E149 12-05; 8A5670: NumTargets > 1, one 562 with all its places, E1; CSE_RA3_AI_SWEEP_TWOPOINT_OLD) the
			// sweep's two places (aimPowerR4's pair) in one order (RA3Orders::aiPlayerPowerAtLocations; SWP12's exception gone)
			if (second != nullptr && a.numTargets > 1 && RA3Orders::aiSweepTwoPointOn())
			{
				Coord3D pts[2] = {at, *second};
				if (snapGround)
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
	if (teamMovesAsOriginal())
		return;
	m_strikes.push_back({at, radius + DODGE_MARGIN, TheGameLogic->getFrame() + STRIKE_FRAMES});
	// (at once: before the next look)
	m_nextDodge = 0;
}

/// CSE_RA3_AI_RED_ALERT_OLD=1, and the other games: RA3AIPowersOld.inl
static Bool redAlertAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_RED_ALERT_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (8825E0, 8826C0, 8826B0, E1) the first look its player's index after the computer began, then one second after each.
/// CSE_RA3_AI_RED_ALERT_PHASE_OLD=1: in the frames where the frame and the index together are whole seconds, as before
static Bool redAlertClock112()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_RED_ALERT_PHASE_OLD");
	return redAlertAsOriginal() && !(old != nullptr && old[0] == '1');
}

/// CSE_RA3_AI_PROTOCOL_OLD=1, and the other games: a look every five seconds, a protocol the data have twice is one with both weights
static Bool protocolsAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_PROTOCOL_OLD");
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
	const char *pauseOld = CSE_LOGIC_ENV("CSE_RA3_AI_POWERS_PAUSE_OLD");
	const Bool pauseHoldsTimer = Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(pauseOld != nullptr && pauseOld[0] == '1');
	if (now >= m_nextPowers && (!pauseHoldsTimer || !RA3Scripts::computerPowersPaused()))
	{
		m_nextPowers = now + (playerPowerSpotNew() ? PLAYER_POWER_FRAMES_R4 : POWER_FRAMES);    // (8C34E0, E1)
		if (m_personality->usePlayerPowers && !RA3Scripts::computerPowersPaused())
			usePlayerPowers();
		if (!playerPowersAsOriginal())
			steerBeamsOld();		// (the new way: in usePlayerPowers)
	}
	// (8D5650, 8CC130, E1/E2) SkirmishAI never constructs or calls AIRedAlertManager (895D70 is dead code in 1.12).
	// CSE_RA3_AI_CUT_RED_ALERT_OLD=1: ticks updateRedAlert()
	const char *cutRedOld = CSE_LOGIC_ENV("CSE_RA3_AI_CUT_RED_ALERT_OLD");
	if (Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(cutRedOld != nullptr && cutRedOld[0] == '1'))
		return;
	if (m_nextRedAlert == 0 && redAlertClock112())
		m_nextRedAlert = m_startFrame + m_player->getPlayerIndex();
	if (now >= m_nextRedAlert)
	{
		m_nextRedAlert = redAlertClock112() ? now + LOGICFRAMES_PER_SECOND : redAlertAsOriginal() ? nextTick(now, LOGICFRAMES_PER_SECOND) : now + RED_ALERT_FRAMES;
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
/// CustomSageEngine (rules 4, E259 12-14, AI_PAIR_ORDER) a player's start (its "Player_%d_Start" waypoint by its start index + 1), FALSE: none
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

/// CSE_RA3_AI_START_CENTER_OLD=1, and the other games: a computer's centre is its main base, and its start is looked for by the start index alone
static Bool startAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_START_CENTER_OLD");
	return !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/** (88DC30, 887CD0, E1) the start waypoint of a player that has a slot, on the ground; (0, 0, 0) without a slot or a waypoint. A mission has two at
	* most (A89080, 613160, 6051C0, E1): the first is Player_1, the player; the second Player_2, when there is a commander to go with him. The map's
	* other players have none */
static void ra3CentreOf( Player *p, Coord3D &at )
{
	at.zero();
	if (p == nullptr)
		return;
	if (TheGameInfo != nullptr)
	{
		if (!ra3StartOf(p, at))
			return;
	}
	else
	{
		const AsciiString his = TheNameKeyGenerator->keyToName(p->getPlayerNameKey());
		if (!RA3CampaignData5::isMissionActive() || TheTerrainLogic == nullptr ||
			!(his == "Player_1" || (his == "Player_2" && !RA3CampaignData5::activeMission().commanderPersonality.empty())))
			return;
		AsciiString name;
		name.format("%s_Start", his.str());
		const Waypoint *w = TheTerrainLogic->getWaypointByName(name);
		if (w == nullptr)
			return;
		at = *w->getLocation();
	}
	at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
}

/** (882010 of the base manager's +60, E1: written by 892EC0 when it is made, from 88DC30, and by nothing else) its start, wherever its bases are by now */
void RA3AIPlayer::startCenter( Coord3D &pos ) const
{
	pos.zero();
	if (startAsOriginal())
		ra3CentreOf(m_player, pos);
	else
		baseCenter(pos);
}

/// (E259, AI_PAIR_ORDER; 88FE40's modes 3 / 4: 844DD0(it, 88A750)) an object's build cost added when its template is a STRUCTURE or a unit
/// (56E220, 56E220-56E2A6, E2: INFANTRY, VEHICLE, CAVALRY, SHIP, MONSTER, MACHINE, AIRCRAFT or HUGE_VEHICLE, and none of HORDE, STRUCTURE,
/// INERT); by Red Alert 3's KindOfs when it has them, else by the engine's (BOAT for SHIP)
static void ra3AddWorth( const Object *o, void *userData )
{
	if (o == nullptr)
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
/** CustomSageEngine (rules 4, E259 12-14, the fourth cycle's no. 9 AI_PAIR_ORDER: R50-40 = R50B-32, 8BD690, E2) not itself, in play (838E70: ours
	* isPlayerActive), not the neutral player (838E50), not "PlyrCreeps", an enemy (839170's relation 4, and 844680: enemies).
	* (Its +0x107, 855C2C, is an observer's: 838E70 has left him out already) */
Bool RA3AIPlayer::ra3EnemyValid( const Player *p ) const
{
	if (p == nullptr || p == m_player || !p->isPlayerActive() || p == ThePlayerList->getNeutralPlayer())
		return FALSE;
	if (strcmp(TheNameKeyGenerator->keyToName(p->getPlayerNameKey()).str(), "PlyrCreeps") == 0)
		return FALSE;
	return m_player->getRelationship(const_cast<Player *>(p)->getDefaultTeam()) == ENEMIES;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E259 12-14, AI_PAIR_ORDER: R51-01 = R51A-1, 88FE40-88FFE7 with its table 88FFEC, E2) 88FE40: 0 / 1: 0xFFFFFFEB -
	* trunc(the 3-D distance squared of the two players' centres / 1e6) (single precision; unsigned: the nearer the higher, a whole
	* million's band one score); the centres are "Player_%d_Start" (88DC30), a computer's too: 892EC0 begins with it.
	* each player's start waypoint (its yard is put there at the start; these modes' table is made then and kept); none: 1e12 (C5A170).
	* 2: 1. 3 / 4: the build cost of its structures and units (ra3AddWorth) summed, >> 10. A score of 0: 1 (88FFDA) */
UnsignedInt RA3AIPlayer::ra3EnemyScore( Player *p, Int mode ) const
{
	UnsignedInt score = 1;
	if (mode == 0 || mode == 1)
	{
		Coord3D a, b;
		Real d2 = 1.0e12f;
		Bool known;
		if (startAsOriginal())
		{
			// (88FE40, E1) a computer's centre as it is, (0, 0, 0) too; only another player's has to be one
			ra3CentreOf(m_player, a);
			ra3CentreOf(p, b);
			known = of(p) != nullptr || b.x != 0.0f || b.y != 0.0f || b.z != 0.0f;
		}
		else
			known = ra3StartOf(m_player, a) && ra3StartOf(p, b);
		if (known)
		{
			const Real dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
			d2 = dz * dz + dy * dy + dx * dx;
		}
		score = 0xFFFFFFEBu - static_cast<UnsignedInt>(d2 / 1.0e6f);
	}
	else if (mode == 3 || mode == 4)
	{
		UnsignedInt worth = 0;
		// (844DD0) those of his set of units and structures
		for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(p->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES))
			ra3AddWorth(TheGameLogic->findObjectByID(id), &worth);
		score = worth >> 10;
	}
	return score == 0 ? 1 : score;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E259 12-14, AI_PAIR_ORDER: R51-01 = R51A-3, 8BD690-8BD84E, E2) 8BD690: emptied; the enemy players in their slots'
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
/// CSE_RA3_SCRIPT_ENEMY_JOIN_OLD=1: the table is not told when a script changes who is whose enemy
Bool RA3AI::enemyJoinOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SCRIPT_ENEMY_JOIN_OLD");
	return !Sage::tiberiumGame() && enemyPrioNew() && !(old != nullptr && old[0] == '1');
}

/** 0x8BF2A0, 0x8BF290: a new enemy (0x8BD580) joins the target players at once, with his score by the table's way (0x88FE40), before the first whose
	* score is not less (0x88CFB0). Where ties are broken (1, 4) his own goes one up or down, by a draw each time, till nobody has the same; 1 goes to
	* 2 and -1 to -2 without one. Who is no enemy any more is taken out, and is not built against */
void RA3AIPlayer::ra3RelationChanged( Player *other, Bool enemyNow )
{
	if (!pairOrderNew() || m_personality == nullptr || (m_ra3EnemyMode < 0 && !m_ra3ScriptedEnemyOverride))		// (not made yet)
		return;
	const Int who = other->getPlayerIndex();
	const auto ranked = [this](UnsignedInt score)
	{
		return std::any_of(m_ra3EnemyTable.begin(), m_ra3EnemyTable.end(), [score](const RA3EnemyRank &e) { return e.score == score; });
	};
	if (!enemyNow)
	{
		const auto his = std::find_if(m_ra3EnemyTable.begin(), m_ra3EnemyTable.end(), [who](const RA3EnemyRank &e) { return e.player == who; });
		if (his != m_ra3EnemyTable.end())
			m_ra3EnemyTable.erase(his);
		m_buildEnemyMask &= ~(1u << who);
	}
	else if (ra3EnemyValid(other))
	{
		if ((m_buildEnemyMask & BUILD_ALL_ENEMIES) != 0)
			m_buildEnemyMask |= 1u << who;
		UnsignedInt score = ra3EnemyScore(other, m_ra3EnemyMode);
		if (m_ra3EnemyMode == 1 || m_ra3EnemyMode == 4)
			while (ranked(score))
			{
				if (score == 1)
					score = 2;
				else if (score == 0xFFFFFFFFu)
					score = 0xFFFFFFFEu;
				else
					score += GameLogicRandomValue(0, 1) != 0 ? 1 : -1;
			}
		const auto at = std::find_if(m_ra3EnemyTable.begin(), m_ra3EnemyTable.end(), [score](const RA3EnemyRank &e) { return e.score >= score; });
		m_ra3EnemyTable.insert(at, RA3EnemyRank{score, who});
	}
	if (m_ra3ScriptedEnemyOverride)
		ra3SyncScriptedPriorities();
	m_nextEnemySort = 0;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E259 12-14, AI_PAIR_ORDER: R51-01 = R51A-2 / -4, 880720 / 8C9F10 / 8BD910, E2; CSE_RA3_AI_PAIR_ORDER_OLD) first (its
	* start): the mode by its difficulty (880720: easy / medium / hard / brutal = the personality's EnemySortingEasyDifficulty +0x98 /
	* Medium +0x94 / Hard +0x90 / Brutal +0x8C, read by RA3AILayout.inl; beyond brutal: hard; BasePersonality: brutal / hard 1, medium 2,
	* easy 3), the table made at once. Else (each update, 8BD910): the players no longer valid taken out; made again only when (its mode
	* not 0 / 1 / 2, or the table empty) and its time has come: the nearest / flat ones once, the strongest every EnemyResortingTime.
	* 880720: Flat for a mission; the scripts' table (8BDB50: +0x24): m_ra3ScriptedEnemyOverride */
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
	// (8BD910) who is out of the game; who is no enemy any more left it at once (ra3RelationChanged)
	m_ra3EnemyTable.erase(std::remove_if(m_ra3EnemyTable.begin(), m_ra3EnemyTable.end(),
										 [this](const RA3EnemyRank &e) {
											 const Player *p = ThePlayerList->getNthPlayer(e.player);
											 return RA3AI::enemyJoinOn() ? p == nullptr || !p->isPlayerActive() : !ra3EnemyValid(p);
										 }),
						  m_ra3EnemyTable.end());
	if ((m_ra3EnemyMode > 2 || m_ra3EnemyTable.empty()) && m_ra3EnemyRemake <= TheGameLogic->getFrame())
		ra3MakeEnemyTable();
}

//-------------------------------------------------------------------------------------------------
//--- the player's powers (AISpecialPowerManager, 8B8ED0, each second: 8C34E0)
//-------------------------------------------------------------------------------------------------

/// CSE_RA3_AI_PLAYER_POWERS_OLD=1, one of the switches that RA3AIPowersOld.inl alone still tells apart at 1, and the other games: that file's
Bool RA3AIPlayer::playerPowersAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_PLAYER_POWERS_OLD");
	return tacticsAsOriginal() && !(old != nullptr && old[0] == '1') && magsatNew() && magsatSteerNew() && maxUpdatablesNew() && updatableLifeNew() &&
		updatableBeatNew() && sweepPairNew() && pairShuffleNew() && pairOrderNew() && RA3Orders::aiSweepTwoPointOn();
}

/// (9946B0) how far off its edge is, on the map
static Real toEdge( const Object *o, const Coord3D &at )
{
	return std::sqrt(distance2(*o->getPosition(), at)) - o->getGeometryInfo().getBoundingCircleRadius();
}

static Int costOf( const Object *o )
{
	return RA3ObjectResourceInfo::of(o->getTemplate()).getBuildCost();
}

/// (6DD1C0) how fast it goes now
static Real pace( const Object *o )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(o);
	return ai != nullptr && ai->getRA3Mover() != nullptr ? std::max(ai->getRA3Mover()->getLoco().speed, 0.0f) : 0.0f;
}

/// (83C7B0, 7141F0, +140) how wide it is looked round a target: the power's own radius, its weapon's, SearchRadius
static Real widthOf( const RA3AI::AbilityDef &a )
{
	const Real weapon = a.weapon ? std::max(a.weapon->getPrimaryDamageRadius(WeaponBonus()), a.weapon->getSecondaryDamageRadius(WeaponBonus())) : 0.0f;
	return std::max(std::max(a.powerRadius, weapon), a.searchRadius);
}

/// CSE_RA3_AI_UNCOVER_SEEN_OLD=1: only what it does not see is uncovered
static Bool uncoversSeen()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_UNCOVER_SEEN_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (87FDD0) CSE_RA3_AI_BEAM_LOST_OLD=1: a record without its beam is always given up after UPDATABLE_LIFE_FRAMES
static Bool lostBeamStays()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_BEAM_LOST_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (4D8D60) it may be used on that one, or there, as its command asks for the one or the other
static Bool allowedAt( const RA3AI::AbilityDef &a, const Object *source, Object *target )
{
	const char *why = nullptr;
	return RA3SpecialPowerModule::ra3TargetValid(source, a.power, a.atPosition && !a.atObject ? target->getPosition() : nullptr,
		a.atObject ? target : nullptr, &why);
}

/** (898220) PLAYER_AOE_ATTACK: of the units and buildings of the enemies it goes for, not faster than MaxTargetSpeed, the one with the most that is worth it
	* round it: by their cost, at least MinKillValue and MinTargetsHit of them; with RequireKillTargets only what one shot kills. Neither garrisons nor walls
	* count */
Object *RA3AIPlayer::whereToStrike( const RA3AI::AbilityDef &a, const Object *source ) const
{
	static const Int left[] = {RA3GameObjectTemplate::kindOfBit("GARRISON"), RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT"),
		RA3GameObjectTemplate::kindOfBit("WALL_HUB"), RA3GameObjectTemplate::kindOfBit("WALL_PIECE")};
	if (a.weapon == nullptr)
		return nullptr;
	const Real width = widthOf(a);
	Object *best = nullptr;
	Int most = 0;
	for (const std::vector<Int> &group : enemyGroups())
		for (const Int player : group)
			for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(player, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES))
			{
				Object *o = TheGameLogic->findObjectByID(id);
				if (o == nullptr || o->isEffectivelyDead() || hiddenFromUs(o, m_player) || pace(o) > a.maxTargetSpeed || !allowedAt(a, source, o))
					continue;
				Int worth = 0, hit = 0;
				for (const Seen *s : m_foes)
				{
					const Object *h = s->obj;
					const RA3GameObjectTemplate &kind = RA3GameObjectTemplate::of(h->getTemplate());
					if (h->isEffectivelyDead() || !RA3AI::isAbout(h) || toEdge(h, *o->getPosition()) > width || !kindsAllow(a, h) ||
					    std::any_of(std::begin(left), std::end(left), [&kind](Int bit) { return kind.hasKindOfBit(bit); }))
						continue;
					if (a.requireKill && (h->getBodyModule() == nullptr ||
						h->getBodyModule()->getHealth() > RA3ConquerMetrics::shotDamage(RA3WeaponTemplate::cast(a.weapon), nullptr, h->getTemplate())))
						continue;
					if (pace(h) > a.maxTargetSpeed)
						continue;
					worth += costOf(h);
					++hit;
				}
				if (worth <= most || static_cast<Real>(worth) < a.minKillValue || hit < a.minTargetsHit)
					continue;
				best = o;
				most = worth;
			}
	return best;
}

/// (898930) PLAYER_AOE_DEBUFF: where one of its units goes for something in a fight and the most enemies are, MinTargetsHit at least
Object *RA3AIPlayer::whereToHinder( const RA3AI::AbilityDef &a ) const
{
	if (a.weapon == nullptr)
		return nullptr;
	const Real width = widthOf(a);
	Object *best = nullptr;
	Int most = 0;
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_player->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS))
		for (const Operation &op : m_ops)
			for (const Team &team : op.teams)
			{
				const Object *unit = team.micro.state == 2 && std::find(team.members.begin(), team.members.end(), id) != team.members.end() ?
					TheGameLogic->findObjectByID(id) : nullptr;
				Object *target = unit ? targetIn(team.micro, unit) : nullptr;
				if (target == nullptr)
					continue;
				Int n = 0;
				for (const Seen *s : m_foes)
					n += !s->obj->isEffectivelyDead() && RA3AI::isAbout(s->obj) && kindsAllow(a, s->obj) && toEdge(s->obj, *target->getPosition()) <= width ? 1 : 0;
				if (n > most && n >= a.minTargetsHit)
				{
					best = target;
					most = n;
				}
			}
	return best;
}

/// (8986C0) PLAYER_AOE_BUFF: round one of its units in a fight against MinEnemiesNearby, with the most of its side about it, MinTargetsHit at least
Object *RA3AIPlayer::whereToHelp( const RA3AI::AbilityDef &a ) const
{
	Object *best = nullptr;
	Int most = 0;
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_player->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS))
		for (const Operation &op : m_ops)
			for (const Team &team : op.teams)
			{
				if (team.micro.state != 2 || static_cast<Int>(team.micro.hostileIds.size()) < a.minEnemiesNearby ||
				    std::find(team.members.begin(), team.members.end(), id) == team.members.end())
					continue;
				Object *unit = TheGameLogic->findObjectByID(id);
				if (unit == nullptr)
					continue;
				Int n = 0;
				for (const Seen &s : m_seen)
					n += (s.relation == 8 || s.relation == 1) && !s.obj->isEffectivelyDead() && RA3AI::isAbout(s.obj) && kindsAllow(a, s.obj) &&
						toEdge(s.obj, *unit->getPosition()) <= a.powerRadius ? 1 : 0;
				if (n > most && n >= a.minTargetsHit)
				{
					best = unit;
					most = n;
				}
			}
	return best;
}

/// (898BF0) PLAYER_POWER_MAGNETIC_SATELLITE: where what it sees of the enemies within SearchRadius is worth the most, MinKillValue at least: the dearest there
Object *RA3AIPlayer::whereToPull( const RA3AI::AbilityDef &a, const Object *source ) const
{
	if (a.weapon == nullptr)
		return nullptr;
	const auto counts = [&](const Object *o) { return !o->isEffectivelyDead() && !hiddenFromUs(o, m_player) && kindsAllow(a, o); };
	Object *best = nullptr;
	Int most = 0;
	for (const std::vector<Int> &group : enemyGroups())
		for (const Int player : group)
			for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(player, RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES))
			{
				Object *o = TheGameLogic->findObjectByID(id);
				if (o == nullptr || !counts(o) || !allowedAt(a, source, o))
					continue;
				Object *dearest = o;
				Int worth = 0;
				for (const Seen *s : m_foes)
				{
					if (!counts(s->obj) || !RA3AI::isAbout(s->obj) || toEdge(s->obj, *o->getPosition()) > a.searchRadius)
						continue;
					worth += costOf(s->obj);
					if (costOf(s->obj) > costOf(dearest))
						dearest = s->obj;
				}
				if (worth <= most || static_cast<Real>(worth) < a.minKillValue)
					continue;
				best = dearest;
				most = worth;
			}
	return best;
}

/** (8B9630, 8ADC90, 899060) PLAYER_AOE_SHROUD_CLEAR: two of the buildings of the enemies it goes for, seen or not (8ADE4C, E2: any shroud status but 0,
	* the one that is not worked out yet), else of the ore mines that are
	* theirs (none is). Three: the first and another; more: two that follow each other once they are shuffled (891390) */
Bool RA3AIPlayer::whatToUncover( Coord3D places[2] ) const
{
	std::vector<const Object *> all;
	for (const Int set : {RA3GlobalSettings1C::SET_STRUCTURES, RA3GlobalSettings1C::SET_ORE_MINES})
	{
		if (all.size() > 1)
			break;
		all.clear();
		for (const std::vector<Int> &group : enemyGroups())
			for (const Int player : group)
				for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(player, set))
				{
					const Object *o = TheGameLogic->findObjectByID(id);
					if (o != nullptr && !o->isEffectivelyDead() && !hiddenFromUs(o, m_player) &&
					    (uncoversSeen() || o->getShroudedStatus(m_player->getPlayerIndex()) != OBJECTSHROUD_CLEAR))
						all.push_back(o);
				}
	}
	if (all.size() < 2)
		return FALSE;
	const Int n = static_cast<Int>(all.size());
	Int first = 0, second = n == 3 ? GameLogicRandomValue(1, 2) : 1;
	if (n > 3)
	{
		for (Int i = 1; i < n; ++i)
			std::swap(all[i], all[GameLogicRandomValue(0, i)]);
		first = GameLogicRandomValue(0, n - 2);
		second = first + 1;
	}
	places[0] = *all[first]->getPosition();
	places[1] = *all[second]->getPosition();
	return TRUE;
}

/** (8B9280, 8C7880, 898FA0) PLAYER_POSITION_SWAP: of the enemies' units it sees that cost more than MinKillValue one that only swims and one that only
	* drives: each comes to where it cannot be. First those that hit something of its in the last four seconds, then the dearest */
Bool RA3AIPlayer::whatToSwap( const RA3AI::AbilityDef &a, Object *&first, Object *&second ) const
{
	enum { ON_GROUND = 1, ON_WATER = 2 | 0x80, IN_AIR = 8 };
	std::vector<Object *> swims, drives;
	for (const std::vector<Int> &group : enemyGroups())
		for (const Int player : group)
			for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(player, RA3GlobalSettings1C::SET_UNITS))
			{
				Object *o = TheGameLogic->findObjectByID(id);
				if (o == nullptr || o->isEffectivelyDead() || !kindsAllow(a, o) || hiddenFromUs(o, m_player) || static_cast<Real>(costOf(o)) <= a.minKillValue)
					continue;
				const UnsignedInt goes = RA3ConquerMetrics::locomotorSurfaces(o->getTemplate());
				if ((goes & (IN_AIR | ON_GROUND)) == 0)
					swims.push_back(o);
				else if ((goes & (IN_AIR | ON_WATER)) == 0)
					drives.push_back(o);
			}
	if (swims.empty() || drives.empty())
		return FALSE;
	std::set<ObjectID> hitUs;
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_player->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS_AND_STRUCTURES))
	{
		const Object *o = TheGameLogic->findObjectByID(id);
		const BodyModuleInterface *body = o ? o->getBodyModule() : nullptr;
		const UnsignedInt *when = body ? body->getLastDamageTimestamp() : nullptr;
		if (when != nullptr && *when != 0 && *when != 0xffffffff && *when + 4 * LOGICFRAMES_PER_SECOND >= TheGameLogic->getFrame() && body->getLastDamageInfo())
			hitUs.insert(body->getLastDamageInfo()->in.m_sourceID);
	}
	const auto before = [&hitUs](const Object *x, const Object *y)
	{
		const Bool xHit = hitUs.count(x->getID()) != 0, yHit = hitUs.count(y->getID()) != 0;
		return xHit != yHit ? xHit : costOf(x) > costOf(y);
	};
	std::stable_sort(swims.begin(), swims.end(), before);
	std::stable_sort(drives.begin(), drives.end(), before);
	first = swims.front();
	second = drives.front();
	return TRUE;
}

/// (883160, E1) which power, since when, at what, and its beam. One whose power or beam the data has no more is gone
void RA3AIPlayer::xferUpdatables( Xfer *xfer )
{
	const Bool loads = xfer->getXferMode() == XFER_LOAD;
	UnsignedShort count = static_cast<UnsignedShort>(m_updatables.size());
	xfer->xferUnsignedShort(&count);
	if (loads)
		m_updatables.assign(count, Updatable{nullptr, INVALID_ID, 0, nullptr, INVALID_ID, FALSE});
	for (Updatable &e : m_updatables)
	{
		AsciiString power = e.power ? e.power->getName() : AsciiString::TheEmptyString, beam = e.updateObject ? e.updateObject->getName() : AsciiString::TheEmptyString;
		xfer->xferAsciiString(&power);
		xfer->xferObjectID(&e.target);
		xfer->xferUnsignedInt(&e.made);
		xfer->xferAsciiString(&beam);
		xfer->xferObjectID(&e.controlled);
		xfer->xferBool(&e.stays);
		if (!loads)
			continue;
		e.power = power.isEmpty() ? nullptr : TheRA3SpecialPowerStore->findSpecialPowerTemplate(power);
		e.updateObject = beam.isEmpty() ? nullptr : TheThingFactory->findTemplate(beam, FALSE);
	}
	if (loads)
		m_updatables.erase(std::remove_if(m_updatables.begin(), m_updatables.end(), [](const Updatable &e) { return e.power == nullptr || e.updateObject == nullptr; }),
			m_updatables.end());
}

/** (8AD9F0, 8A5B10, 8A5AA0) its magnetic satellites' beams, each second: a record finds the first that is its kind, or is given up after 90 frames
	* (87FDD0, E2, the original's bug, kept: not when a beat falls on the 90th itself, as they all do; then it holds its place of MaxUpdatables for ever); then
	* the beam is sent at the nearest enemy it sees within 10000 (magsatLead), without one on its way (magsatOnward); it ends with its beam */
void RA3AIPlayer::steerBeams()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Object *book = TheGameLogic->findObjectByID(RA3Player::of(m_player)->getRA3SpellBook());
	for (size_t k = 0; k < m_updatables.size();)
	{
		Updatable &e = m_updatables[k];
		if (e.controlled == INVALID_ID)
			for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_player->getPlayerIndex(), RA3GlobalSettings1C::SET_AI_PLAYER_POWER_UPDATABLE))
			{
				const Object *o = TheGameLogic->findObjectByID(id);
				if (o == nullptr || !RA3AI::same(o->getTemplate(), e.updateObject))
					continue;
				e.controlled = id;
				break;
			}
		Object *beam = e.controlled != INVALID_ID ? TheGameLogic->findObjectByID(e.controlled) : nullptr;
		if (e.controlled != INVALID_ID ? beam == nullptr || beam->isEffectivelyDead() : !e.stays && now - e.made > UPDATABLE_LIFE_FRAMES)
		{
			m_updatables.erase(m_updatables.begin() + k);
			continue;
		}
		++k;
		const RA3AI::AbilityDef *a = beam && book ? RA3AI::playerPowerOf(book, e.power) : nullptr;
		if (beam == nullptr)
		{
			e.stays = e.stays || (lostBeamStays() && now - e.made == UPDATABLE_LIFE_FRAMES);
			continue;
		}
		Object *target = nullptr;
		Real nearest = 10000.0f;
		if (a != nullptr && a->weapon != nullptr)
			for (const Seen *s : m_foes)
			{
				if (s->obj->isEffectivelyDead() || !RA3AI::isAbout(s->obj) || hiddenFromUs(s->obj, m_player) || !kindsAllow(*a, s->obj))
					continue;
				const Real away = toEdge(s->obj, *beam->getPosition());
				if (away > nearest || (target != nullptr && away >= nearest))
					continue;
				target = s->obj;
				nearest = away;
			}
		if (target != nullptr)
			e.target = target->getID();
		const Coord3D to = target ? magsatLead(*beam->getPosition(), target, static_cast<Real>(m_nextPowers - now)) : magsatOnward(beam);
		RA3Orders::aiGroupMove(std::vector<ObjectID>(1, beam->getID()), to, m_player);
	}
}

/** (8B8ED0, 8A5B70) everything it owns, by their numbers: each power of theirs that is the skirmish computer's, once it is ready, may be used, and its
	* special operations' account can bear what it costs, is used where its use says */
void RA3AIPlayer::usePlayerPowers()
{
	if (!playerPowersAsOriginal())
	{
		usePlayerPowersOld();
		return;
	}
	look();
	std::set<ObjectID> owners = RA3GlobalSettings1C::playerObjectSet(m_player->getPlayerIndex(), RA3GlobalSettings1C::SET_PLAYER_EVERYTHING);
	owners.insert(RA3Player::of(m_player)->getRA3SpellBook());
	for (const ObjectID id : owners)
	{
		Object *source = TheGameLogic->findObjectByID(id);
		if (source == nullptr || source->isEffectivelyDead() || source->getControllingPlayer() != m_player)		// (set 0 is everybody's)
			continue;
		for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(source->getTemplate()))
		{
			RA3SpecialPowerModule *module = a.manager == RA3AI::PM_SKIRMISH_AI && a.power ? RA3ObjectExtension::specialPowerModule(source, a.power) : nullptr;
			if (module == nullptr || !module->isReady() || !TheRA3SpecialPowerStore->canUseSpecialPower(source, a.power))
				continue;
			const Real price = -static_cast<Real>(a.power->getRA3Money());
			if (price > 0.0f && m_build && !m_build->canBear(RA3AI::ACCOUNT_SPECIAL_OPERATIONS, price, 0.0f))
				continue;
			Object *target = nullptr, *next = nullptr;
			Coord3D places[2] = {};
			Bool pair = FALSE;
			switch (a.use)
			{
				case RA3AI::PU_PLAYER_AOE_ATTACK:
					target = whereToStrike(a, source);
					break;
				case RA3AI::PU_PLAYER_AOE_DEBUFF:
					target = whereToHinder(a);
					break;
				case RA3AI::PU_PLAYER_AOE_BUFF:
					target = whereToHelp(a);
					break;
				case RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE:
				{
					// (8893D0) with MaxUpdatables, and fewer beams than that
					const auto same = [&a](const Updatable &e) { return e.power == a.power; };
					if (a.hasMaxUpdatables && std::count_if(m_updatables.begin(), m_updatables.end(), same) < a.maxUpdatables)
						target = whereToPull(a, source);
					break;
				}
				case RA3AI::PU_PLAYER_AOE_SHROUD_CLEAR:
					pair = whatToUncover(places);
					break;
				case RA3AI::PU_PLAYER_POSITION_SWAP:
					if (!whatToSwap(a, target, next))
						target = nullptr;
					break;
				default:
					break;
			}
			if (target == nullptr && !pair)
				continue;
			if (reportFrames())
				say("%s: uses %s (%s)%s%s", nameOf(m_player), a.power->getName().str(), RA3AI::powerUseName(a.use), target ? " at " : "",
					target ? target->getTemplate()->getName().str() : "");
			if (next != nullptr)		// (8CEA90) the one, then the other with the next command's power
			{
				RA3SpecialPowerModule *then = a.nextPower ? RA3ObjectExtension::specialPowerModule(source, a.nextPower) : nullptr;
				RA3Orders::aiPlayerPowerAtObject(source, module, target, 0);
				if (then != nullptr)
					RA3Orders::aiPlayerPowerAtObject(source, then, next, 0);
				continue;
			}
			sendPlayerPowerR4(source, module, a, pair ? places[0] : *target->getPosition(), target, pair ? &places[1] : nullptr);
			if (a.use == RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE)
				m_updatables.push_back({a.power, target->getID(), TheGameLogic->getFrame(), a.updateObject, INVALID_ID, FALSE});
		}
	}
	steerBeams();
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
	static const Bool diag = getenv("CSE_DIAG_REDALERT") != nullptr;	// (prints only)
	if (diag)
	{
		using namespace RA3GlobalSettings1C;
		const Int me = m_player->getPlayerIndex();
		RA3ConquerMetrics::Army mine, theirs;
		countSet(mine, me, SET_UNITS);
		countSet(mine, me, SET_BASE_DEFENSES);
		if (enemy != nullptr)
			countSet(theirs, enemy->getPlayerIndex(), SET_UNITS);
		const Real winning = RA3ConquerMetrics::timeToKillAll(mine, theirs), destroyed = RA3ConquerMetrics::timeToKillAll(theirs, mine);
		fprintf(stderr, "[redalert] f%u player %d: threat level %d (2) alert on %d (0) main base attacked %d (1) enemy %d; to beat him %g, to be beaten %g, ratio %g (< %g); "
			"income %g (< %g); factories %d (>= %d); so %d, since f%u (more than %g s)\n", now, me, alerts ? alerts->getThreatLevel() : -1,
			alerts ? (Int)alerts->isRedAlertActive() : -1, (Int)mainBaseUnderAttack(), enemy ? enemy->getPlayerIndex() : -1, winning, destroyed,
			winning != 0.0f ? destroyed / winning : 0.0f, p.real("RedAlertPowerAdvantage", 0.5f), RA3Player::of(m_player)->getIncomeOfLate() / 90.0f,
			p.real("RedAlertIncome", 50.0f), static_cast<Int>(playerObjectSet(me, 35).size()), p.integer("RedAlertProductionBuildings", 2), (Int)losing,
			m_redAlertFrame, p.real("RedAlertAttackTime", 15.0f));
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
