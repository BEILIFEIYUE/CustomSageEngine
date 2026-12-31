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

#include "PreRTS.h"

#include "GameLogic/Module/RA3SqueezeFlingUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageAssetManager.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>	// CustomSageEngine (rules 4, E203 12-07, 8c BOMBARD_DRAW) its [drawenter] log
#include <set>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// CustomSageEngine (rules 4, E146 12-04) the curve's switch
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ShapeTest.h"	// CustomSageEngine (rules 4, E212 12-08, 9-5) the chooser's SPHERE
#include "Common/StateMachine.h"	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) the victim's machine reset when it is let go
#include "Common/ThingFactory.h"	// (E224) the arm objects
#include "GameLogic/RA3Locomotor.h"	// (E224) the pull's speed factor
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include <algorithm>	// (E224) the waiting list's sort
#include "Common/Player.h"	// CustomSageEngine (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the player's store
#include "Common/GameState.h"	// CustomSageEngine (rules 4, E257 12-14, STORE_CONSUME) no store taken while a save is loaded
#include "GameLogic/Module/RA3AttachUpdate.h"	// (E257, SUCK_DESTROY) what is attached to a lifted object goes with it

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real groundUnder(const Coord3D &p)
{
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

/// (85B9D0, E1) the ground, or the sea where that is higher. CSE_RA3_SQUEEZE_SEA_OLD=1: the ground, the sea's floor too
Real floorUnder(const Coord3D &p)
{
	const Real ground = groundUnder(p);
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_SEA_OLD");
	Real sea = 0.0f;
	return !(old != nullptr && old[0] == '1') && TheTerrainLogic->isUnderwater(p.x, p.y, &sea) && sea > ground ? sea : ground;
}
} // namespace

// ================================================================================================
// RA3SqueezeFlingUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
static void parseSqueezeParticleBone(INI *ini, void *instance, void *, const void *)
{
	RA3SqueezeFlingUpdateModuleData *d = static_cast<RA3SqueezeFlingUpdateModuleData *>(instance);
	const char *sb = ini->getNextTokenOrNull();
	const char *db = ini->getNextTokenOrNull();
	const char *ps = ini->getNextTokenOrNull();
	if (sb && db && ps)
	{
		RA3SqueezeFlingUpdateModuleData::RA3ParticleBonePair p;
		p.srcBone = sb;
		p.dstBone = db;
		p.particleSys = ps;
		d->m_ra3Particles.push_back(std::move(p));
	}
}

void RA3SqueezeFlingUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DelayBetweenVictims", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_delayBetweenVictims) },
		{ "EffectDistance", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_effectDistance) },
		{ "GatherAcceleration", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_gatherAcceleration) },
		{ "HeightOffGround", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_heightOffGround) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_filter) },
		// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) the importer's keys, read under rules 4 only (ra3SqueezeOn)
		{ "RA3ScanTime", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3ScanTime) },
		{ "RA3DelayTime", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3DelayTime) },
		{ "RA3KillFilter", parseFilter, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3KillFilter) },
		{ "RA3ArmTemplate", INI::parseAsciiString, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3ArmTemplate) },
		{ "RA3ModelLength", INI::parseReal, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3ModelLength) },
		{ "RA3VictimShader", INI::parseAsciiString, nullptr, offsetof(RA3SqueezeFlingUpdateModuleData, m_ra3VictimShader) },
		{ "RA3ParticleBone", parseSqueezeParticleBone, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SqueezeFlingUpdate::RA3SqueezeFlingUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_nextVictim(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3SqueezeFlingUpdate::~RA3SqueezeFlingUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SqueezeFlingUpdate::update()
{
	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08) the original's way (ra3Update, below); =1 and rules 3: as before
	if (ra3SqueezeOn())
		return ra3Update();
	const RA3SqueezeFlingUpdateModuleData *d = getRA3SqueezeFlingUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (obj->isEffectivelyDead())
	{
		onDelete();
		return UPDATE_SLEEP_FOREVER;
	}
	// the next one: the nearest it takes that it has not got (a structure stays where it is)
	if (now >= m_nextVictim)
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_effectDistance, FROM_BOUNDINGSPHERE_2D,
		                                                                       nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead() || o->isKindOf(KINDOF_STRUCTURE) || !d->m_filter.matches(o, obj))
				continue;
			Bool have = FALSE;
			for (const Victim &v : m_victims)
				have |= v.id == o->getID();
			if (have)
				continue;
			Victim v;
			v.id = o->getID();
			m_victims.push_back(v);
			o->setDisabled(DISABLED_HELD);
			if (AIUpdateInterface *ai = o->getAI())
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_POWER, CMD_FROM_AI);
			m_nextVictim = now + (d->m_delayBetweenVictims ? d->m_delayBetweenVictims : 1);
			break;
		}
	}
	// drawn in, faster and faster, to the middle, where it is crushed
	Coord3D middle = *obj->getPosition();
	middle.z = groundUnder(middle) + d->m_heightOffGround;
	for (size_t i = 0; i < m_victims.size();)
	{
		Victim &v = m_victims[i];
		Object *o = TheGameLogic->findObjectByID(v.id);
		if (!o || o->isEffectivelyDead())
		{
			if (o)
				o->clearDisabled(DISABLED_HELD);
			m_victims.erase(m_victims.begin() + i);
			continue;
		}
		v.speed += d->m_gatherAcceleration;
		Coord3D pos = *o->getPosition();
		const Real dx = middle.x - pos.x, dy = middle.y - pos.y, dz = middle.z - pos.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		if (dist <= v.speed)
		{
			// crushed in the middle; what is left of it (a slow death) lies on the ground under it
			const ObjectID victimID = v.id;
			o->setPosition(&middle);
			o->clearDisabled(DISABLED_HELD);
			o->kill();
			if (!o->isDestroyed())
			{
				Coord3D down = middle;
				down.z = groundUnder(middle);
				o->setPosition(&down);
			}
			// (Q1) the death can come back here: when it kills this object too, onDelete empties m_victims (the 12
			// computers' baseline game crashed in erase at frame 20038). So the victim is taken out by its ID, if still
			// there; the same as before when nothing came back
			for (size_t k = 0; k < m_victims.size(); ++k)
			{
				if (m_victims[k].id == victimID)
				{
					m_victims.erase(m_victims.begin() + k);
					break;
				}
			}
			continue;
		}
		pos.x += dx / dist * v.speed;
		pos.y += dy / dist * v.speed;
		pos.z += dz / dist * v.speed;
		o->setPosition(&pos);
		++i;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::onDelete()
{
	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08, R49A-31; 7DDDE0 -> 7BC460 -> 758E60, E2) the effect gone: each record let go
	if (ra3SqueezeOn())
	{
		ra3ReleaseAll();
		UpdateModule::onDelete();
		return;
	}
	// what it held when it went away falls
	for (const Victim &v : m_victims)
		if (Object *o = TheGameLogic->findObjectByID(v.id))
		{
			o->clearDisabled(DISABLED_HELD);
			if (!o->isEffectivelyDead())
			{
				Coord3D pos = *o->getPosition();
				pos.z = groundUnder(pos);
				o->setPosition(&pos);
			}
		}
	m_victims.clear();
	UpdateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::xfer( Xfer *xfer )
{
	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) 2: the original's records, its waiting list, interval and next scan (below)
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_nextVictim );
	UnsignedShort n = (UnsignedShort)m_victims.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_victims.resize(n);
	for (Victim &v : m_victims)
	{
		xfer->xferObjectID( &v.id );
		xfer->xferReal( &v.speed );
	}
	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) version 2: the rules-4 way's state (empty under =1 and rules 3)
	if (version >= 2)
	{
		xfer->xferInt( &m_ra3Interval );
		xfer->xferUnsignedInt( &m_ra3NextScan );
		UnsignedShort np = (UnsignedShort)m_ra3Pending.size();
		xfer->xferUnsignedShort( &np );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Pending.resize(np);
		for (ObjectID &id : m_ra3Pending)
			xfer->xferObjectID( &id );
		UnsignedShort nr = (UnsignedShort)m_ra3Records.size();
		xfer->xferUnsignedShort( &nr );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Records.resize(nr);
		for (Ra3Record &r : m_ra3Records)
		{
			xfer->xferObjectID( &r.victim );
			xfer->xferObjectID( &r.arm );
			xfer->xferInt( &r.mode );
			xfer->xferInt( &r.count );
			xfer->xferReal( &r.speed );
			xfer->xferCoord3D( &r.pos );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SqueezeFlingUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E224 12-11, the third cycle's L1 SQUEEZE_KILL = the 12-07 order's 9-7: R49-08, claude_docs/r49_result_A-cont 7-2 /
	7-5, DEFERRED R49A-26..33) the magnetic singularity as the original's SqueezeFlingUpdate. Rules 4, a Red Alert 3 game;
	CSE_RA3_SQUEEZE_KILL_OLD=1: the HEAD's (update / onDelete above). Prints (CSE_RA3_SQUEEZE_LOG=1): [ra3squeeze] */
//-------------------------------------------------------------------------------------------------
Bool RA3SqueezeFlingUpdate::ra3SqueezeOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_KILL_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Bool ra3SqueezeLog()
{
	static const Bool on = getenv("CSE_RA3_SQUEEZE_LOG") != nullptr && getenv("CSE_RA3_SQUEEZE_LOG")[0] == '1';
	return on;
}

/// (E224) trunc(15 x seconds) as the original's (the float times 15 cut, not rounded: 0.2 s 3 frames, 0.3 s 4)
static Int ra3Frames15(Real seconds)
{
	const Int n = (Int)((double)seconds * 15.0);
	return n > 0 ? n : 0;
}

/// CustomSageEngine (rules 4, E238 12-12, the third cycle's group 2 no. 11 L5b SQUEEZE_SCAN: t50a s2 = r50_t50a_result_C 5-3 / 5-4 (R50TC-13), E3:
/// each of 14 dead infantrymen let go in the next frame, frames 50319 / 50320 / 50321 in a row; E2: 7DAA2E-7DAAB6, fld ScanTime, fistp
/// (truncating), imul [CAF9D0] = 15, x G, fistp, + now -> +0x48) the next scan = now + trunc(trunc(ScanTime) x 15 x G): the seconds cut
/// FIRST, so the singularity's 0.2 s gives 0, a scan every frame (the original's quirk, rule 10: kept; r49's "every 3 frames" a misreading).
/// Asked only under SQUEEZE_KILL's way (ra3Update). CSE_RA3_SQUEEZE_SCAN_OLD=1: trunc(15 x ScanTime) (3 frames), as before
static Bool ra3SqueezeScanOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_SCAN_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// CustomSageEngine (rules 4, E257 12-14, the fourth cycle's no. 7: R51-13 / -14 / -15 / -44, E2) the four parts of SQUEEZE_KILL's way the 51st round
/// settled, each a switch of its own, asked under SQUEEZE_KILL's way only (ra3Update / ra3ReleaseAll: rules 4); =1: E224's stand-in, as before.
/// SQUEEZE_RELEASE_RESET (R51-13 = R51B-44 / -45: 758E60 resets the machine of any victim found, 823630 then 6EF560): ra3Release
static Bool ra3SqueezeReleaseResetOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_RELEASE_RESET_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (E257) SQUEEZE_BASESPEED (R51-14 = R51B-46 / -47: 758AE0's v = the current locomotor's +8 = the LocomotorSet's Speed, a second): ra3Pull
static Bool ra3SqueezeBaseSpeedOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_BASESPEED_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (E257) SQUEEZE_STEP_TEST (R51-15 = R51B-49 / -50: 740A10 = 690C20 and 6A7380): ra3Pull (RA3Pathfinder::ra3SqueezeStepFits)
static Bool ra3SqueezeStepTestOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_STEP_TEST_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (E257) SQUEEZE_QUERY (R51-44 = R51D-12: 7DAA10's Query_arg0 kind 0, Span_sort28's 7408E0: the plane distance of the centres): ra3Scan
static Bool ra3SqueezeQueryOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_QUERY_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// how it looks (not a loaded game's own: looked at each frame, so it has it back). CSE_RA3_SQUEEZE_LOOK_OLD=1: neither
static Bool ra3SqueezeLooks()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_LOOK_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (7CF1B0, 758E60: the drawable's +388 list) what is drawn in looks as VictimShader says till it is let go
static void ra3SqueezeShader(const RA3SqueezeFlingUpdateModuleData *d, Object *victim, Bool on)
{
	Drawable *draw = ra3SqueezeLooks() && d->m_ra3VictimShader.isNotEmpty() && TheSageAssetManager != nullptr ? victim->getDrawable() : nullptr;
	if (draw == nullptr)
		return;
	const Sage::Asset *look = TheSageAssetManager->find("ShaderOverride", d->m_ra3VictimShader.str());
	const Sage::Asset *has = RA3DrawableExtension::riftShader(draw);
	if (on ? has == nullptr && look != nullptr : has == look && look != nullptr)
		RA3DrawableExtension::setRiftShader(draw, on ? look : nullptr);
}

/// (E224) as the original's 79EA50(o, type, death, 0): damage of its whole health that kills (the kill flag), from no one
static void ra3SqueezeKill(Object *o, DamageType type, DeathType death)
{
	BodyModuleInterface *body = o != nullptr ? o->getBodyModule() : nullptr;
	if (body == nullptr || o->isEffectivelyDead())
		return;
	DamageInfo di;
	di.in.m_damageType = type;
	di.in.m_deathType = death;
	di.in.m_sourceID = INVALID_ID;
	di.in.m_amount = body->getMaxHealth();
	di.in.m_kill = TRUE;
	o->attemptDamage(&di);
}

std::vector<AsciiString> RA3SqueezeFlingUpdate::armObjectsOf(const ThingTemplate *t)
{
	std::vector<AsciiString> out;
	if (!t)
		return out;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (const RA3SqueezeFlingUpdateModuleData *d = dynamic_cast<const RA3SqueezeFlingUpdateModuleData *>(mi.getNthData(i)))
			if (d->m_ra3ArmTemplate.isNotEmpty())
				out.push_back(d->m_ra3ArmTemplate);
	return out;
}

/// (E224) 7DE9F0 (sm27, E1; returns 1: every frame): the effect at HeightOffGround over the ground or the sea (7E3D00), the scan when due (7DAA10),
/// the interval (7DE8E0, E2: its counter at +68 taken down when not 0; at 0 the waiting list's head gets a record (7DDB60) when its object
/// is found, the head dropped either way, then Rand(1, trunc(15 x DelayBetweenVictimsTime)) drawn (600A80, the list empty or not: the
/// original's quirk, kept), then each record (7CF270; a new one in its own frame: its count 14 there, 0 at k + 14)
UpdateSleepTime RA3SqueezeFlingUpdate::ra3Update()
{
	const RA3SqueezeFlingUpdateModuleData *d = getRA3SqueezeFlingUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
	{
		ra3ReleaseAll();
		return UPDATE_SLEEP_FOREVER;
	}
	Coord3D at = *obj->getPosition();
	at.z = floorUnder(at) + d->m_heightOffGround;
	obj->setPosition(&at);
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= m_ra3NextScan)
		ra3Scan(d, now);
	if (m_ra3Interval > 0)
		--m_ra3Interval;
	if (m_ra3Interval == 0)
	{
		const size_t waiting = m_ra3Pending.size();
		if (!m_ra3Pending.empty())
		{
			const ObjectID id = m_ra3Pending.front();
			m_ra3Pending.erase(m_ra3Pending.begin());
			if (Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr)
				ra3MakeRecord(d, o);
		}
		m_ra3Interval = GameLogicRandomValue(1, ra3Frames15(d->m_ra3DelayTime));
		if (ra3SqueezeLog())
			fprintf(stderr, "[ra3squeeze] f%u fx %u: next in %d (%u were waiting)\n", now, (unsigned)obj->getID(), (int)m_ra3Interval,
				(unsigned)waiting);
	}
	for (size_t i = 0; i < m_ra3Records.size(); ++i)
		ra3Dispatch(d, i);
	return UPDATE_SLEEP_NONE;
}

/// (E224) 7DAA10 (sm27, E1 + E2): next = now + trunc(trunc(15 x ScanTime) x G) (CAF9D0 = 15; G = 1 here); Query_arg0 within EffectDistance,
/// sorted, with Filter (relationships from the effect's player) and BE8FDC (6DE850: the same +0x471 bit 3 as the effect: it is off the map,
/// 6FC1A0), BE8FCC (6DE800: not dying), BE8FEC (6DEB20: not itself); 774A80: the found ones neither recorded nor waiting to the
/// end of the waiting list; 7DA8B0: a record whose victim is not found let go (7BC460) and dropped, a waiting one not found dropped;
/// Span_sort28: the list by the distance from the effect's place. How far: E257 below
/// (E257 12-14, SQUEEZE_QUERY: R51-44 = R51D-9 / -10 / -12, E2) the original's: kind 0 = 994690, the plane distance of the centres, within
/// EffectDistance; 7AFA80 with 7408E0, the plane distance of the centres from the effect's place: up to 28 an insertion sort, which keeps the order
/// of those as far as each other, as here (of more, two exactly as far could change places: not done). CSE_RA3_SQUEEZE_QUERY_OLD=1:
/// by the bounding circles, sorted in 3D
void RA3SqueezeFlingUpdate::ra3Scan(const RA3SqueezeFlingUpdateModuleData *d, UnsignedInt now)
{
	Object *obj = getObject();
	m_ra3NextScan = now + (UnsignedInt)ra3Frames15(d->m_ra3ScanTime);
	// CustomSageEngine (rules 4, E238 12-12, L5b SQUEEZE_SCAN: R50TC-13) the seconds cut first (0.2 s: the next scan this frame's next)
	if (ra3SqueezeScanOn())
		m_ra3NextScan = now + (UnsignedInt)ra3Frames15((Real)(Int)d->m_ra3ScanTime);
	std::vector<ObjectID> found;
	{
		// CustomSageEngine (rules 4, E257 12-14, SQUEEZE_QUERY: 7DAA10's Query_arg0(.., kind 0, .., sorted 1), E2) by the centre's plane distance;
		// CSE_RA3_SQUEEZE_QUERY_OLD=1: the bounding circles (E224's)
		const DistanceCalculationType ra3Kind = ra3SqueezeQueryOn() ? FROM_CENTER_2D : FROM_BOUNDINGSPHERE_2D;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_effectDistance, ra3Kind,
																			   nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
			if (o != obj && !o->isEffectivelyDead() && o->isOffMap() == obj->isOffMap() && d->m_filter.matches(o, obj))
				found.push_back(o->getID());
	}
	auto has = [](const std::vector<ObjectID> &v, ObjectID id) { return std::find(v.begin(), v.end(), id) != v.end(); };
	for (ObjectID id : found)
	{
		Bool recorded = FALSE;
		for (const Ra3Record &r : m_ra3Records)
			recorded |= r.victim == id;
		if (!recorded && !has(m_ra3Pending, id))
			m_ra3Pending.push_back(id);
	}
	for (size_t i = 0; i < m_ra3Records.size();)
	{
		if (has(found, m_ra3Records[i].victim))
		{
			++i;
			continue;
		}
		const Ra3Record r = m_ra3Records[i];
		m_ra3Records.erase(m_ra3Records.begin() + i);
		ra3Release(r);
	}
	for (size_t i = 0; i < m_ra3Pending.size();)
	{
		if (has(found, m_ra3Pending[i]))
			++i;
		else
			m_ra3Pending.erase(m_ra3Pending.begin() + i);
	}
	if (m_ra3Pending.size() > 1)
	{
		const Coord3D at = *obj->getPosition();
		std::vector<std::pair<Real, ObjectID>> keyed;
		for (ObjectID id : m_ra3Pending)
		{
			const Object *o = TheGameLogic->findObjectByID(id);
			Real dd = 0;
			if (o)
			{
				const Real dx = o->getPosition()->x - at.x, dy = o->getPosition()->y - at.y, dz = o->getPosition()->z - at.z;
				dd = ra3SqueezeQueryOn() ? dx * dx + dy * dy : dx * dx + dy * dy + dz * dz;	// (E257, SQUEEZE_QUERY: 7408E0, the plane)
			}
			keyed.push_back(std::make_pair(dd, id));
		}
		std::stable_sort(keyed.begin(), keyed.end(),
						 [](const std::pair<Real, ObjectID> &a, const std::pair<Real, ObjectID> &b) { return a.first < b.first; });
		for (size_t k = 0; k < keyed.size(); ++k)
			m_ra3Pending[k] = keyed[k].second;
	}
}

/// (E224) 7DDB60 (E1 + E2): the record (its count 15: CB1580, E2; mode 0, the pull's speed 0, the victim's place) and, with ArmTemplate, its arm:
/// a real object (Object_create: object ids, the CRC) at the effect's place, facing the victim, the effect's team. Its drawn scale (+604) and its
/// ParticleData's systems: ra3ArmStep, in this very frame
void RA3SqueezeFlingUpdate::ra3MakeRecord(const RA3SqueezeFlingUpdateModuleData *d, Object *victim)
{
	Object *obj = getObject();
	Ra3Record r;
	r.victim = victim->getID();
	r.pos = *victim->getPosition();
	const Coord3D at = *obj->getPosition();
	if (d->m_ra3ArmTemplate.isNotEmpty())
		if (const ThingTemplate *tt = TheThingFactory->findTemplate(d->m_ra3ArmTemplate, FALSE))
			if (Object *arm = TheThingFactory->newObject(tt, obj->getTeam()))
			{
				arm->setPosition(&at);
				arm->setOrientation(DETMATH_atan2f(r.pos.y - at.y, r.pos.x - at.x));
				r.arm = arm->getID();
			}
	m_ra3Records.push_back(r);
	if (ra3SqueezeLog())
		fprintf(stderr, "[ra3squeeze] f%u fx %u: record %u (%s) at %.1f %.1f, arm %u, %u records\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), (unsigned)r.victim, victim->getTemplate()->getName().str(), r.pos.x, r.pos.y, (unsigned)r.arm,
			(unsigned)m_ra3Records.size());
}

/// (E224) 7CF270 (E1): its victim by id; mode 1: 7AC130 (its count down, at 0 its arm killed); found, mode 0: 7CF1B0 (E2: the place, the
/// count down; at 0: KillFilter takes it (4E39C0 with the effect's player) -> 79EA50(it, 35 TESLA, 11 ELECTROCUTED, 0), mode 2, its id
/// cleared; else mode 2, its AI's command 45 (71B640(AI+0x24, 0, 2): frame 0 -> 6F0310: the machine reset, the source AI, state 42 for
/// good: our AICMD_BUSY through RA3Orders, the command entry 787500 as any module's) THEN 7AE860(it, 2 EMP, 0x3FFFFFFF); the shader with
/// the first pull); found, mode 2: 758B60 (ra3Pull); not found: mode 1, the count 15; then 7BC230 (the arm). A kill may come back to this module
/// (onDelete: the records emptied, the HEAD's Q1): nothing of the record used after it but through its index
void RA3SqueezeFlingUpdate::ra3Dispatch(const RA3SqueezeFlingUpdateModuleData *d, size_t i)
{
	Object *obj = getObject();
	Ra3Record &r = m_ra3Records[i];
	Object *v = r.victim != INVALID_ID ? TheGameLogic->findObjectByID(r.victim) : nullptr;
	if (r.mode == 1)
	{
		if (r.count > 0 && --r.count == 0 && r.arm != INVALID_ID)
		{
			Object *arm = TheGameLogic->findObjectByID(r.arm);
			r.arm = INVALID_ID;
			ra3SqueezeKill(arm, DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		}
	}
	else if (v != nullptr && r.mode == 0)
	{
		r.pos = *v->getPosition();
		if (r.count > 0 && --r.count == 0)
		{
			r.mode = 2;
			const ObjectID vid = r.victim;
			if (d->m_ra3KillFilter.isSet() && d->m_ra3KillFilter.matches(v, obj))
			{
				r.victim = INVALID_ID;
				if (ra3SqueezeLog())
					fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) electrocuted (TESLA, ELECTROCUTED) at %.1f %.1f\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), (unsigned)vid, v->getTemplate()->getName().str(), v->getPosition()->x, v->getPosition()->y);
				ra3SqueezeKill(v, DAMAGE_TESLA, DEATH_ELECTROCUTED);
			}
			else
			{
				if (AIUpdateInterface *ai = v->getAI())
					{
						const RA3Orders::AsCommand asCommand;	// (7CF1B0 -> 787500)
						RA3Orders::aiBusy(ai, RA3Orders::ORIGIN_POWER, CMD_FROM_AI);
					}
				v->setDisabled(DISABLED_EMP);	// FOREVER = 0x3FFFFFFF, as 7AE860's
				if (ra3SqueezeLog())
					fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) EMPed for good, busy (AI state %d)\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), (unsigned)vid, v->getTemplate()->getName().str(), v->getAI() ? (int)v->getAI()->getAIStateType() : -1);
			}
			if (i >= m_ra3Records.size())
				return;
		}
	}
	else if (v != nullptr && r.mode == 2)
		ra3Pull(d, r, v);
	else if (v == nullptr)
	{
		r.mode = 1;
		r.count = 15;
	}
	ra3ArmStep(i);
}

/// (E224) 758B60 (E1; the data's fields E2): the victim's place; not IMMOBILE (template +192 0x10): d = the centre (the effect's place, its z the
/// ground + HeightOffGround) - the place, 3-D unit; speed += GatherAcceleration; k = clamp(v x 0.01, 0.1, 1.0) (758AE0); p = the place +
/// d x speed x k; (centre - p) . d <= 0 (past the centre): not moved; else p if it may step there (740A10), else the side step place + (d.y,
/// -d.x, 0) (one unit, not times the speed), else the speed 0. Put there on the ground (its z the ground's). v and "may step there": E257 below. No damage, no death, nothing outward, no draw
/// (E257 12-14, the 51st round, E2) v (R51-14 = R51B-46 / -47): 758AE0's +8 is the current locomotor's LocomotorSet Speed a second (715100's
/// second argument, 78DB10's entry), undamaged, no modifier, no cap (Loc36): SQUEEZE_BASESPEED takes our current locomotor's template's
/// getActualMaxSpeed x 15 (the importer's Speed / 15 back; a float's last bit aside); =1 the damaged / modified / capped one. The group's
/// 7435B0 (way 3) is no stand-in (R51B-48, E1 + E2 data): only an aircraft that circles (CirclingRadius > 0) is in such a group and the
/// singularity's Filter leaves the airborne out, so "not done" is the original's. "May it step there" (R51-15 = R51B-49 / -50, E2 + E1):
/// SQUEEZE_STEP_TEST asks RA3Pathfinder::ra3SqueezeStepFits (690C20's footprint test and 6A7380's 0x3E line query; 740A10's second half returns 0
/// both ways: never "yes", not done), and after the step its goal claim follows (6B1B40, R49-08 E1; its place's claims are setPosition's);
/// =1 validMovementPosition, as before
void RA3SqueezeFlingUpdate::ra3Pull(const RA3SqueezeFlingUpdateModuleData *d, Ra3Record &r, Object *victim)
{
	r.pos = *victim->getPosition();
	ra3SqueezeShader(d, victim, TRUE);
	if (victim->isKindOf(KINDOF_IMMOBILE))
		return;
	const Coord3D c = *getObject()->getPosition();
	Coord3D dir;
	dir.x = c.x - r.pos.x;
	dir.y = c.y - r.pos.y;
	dir.z = c.z - r.pos.z;
	const Real len = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
	if (len > 0)
	{
		dir.x /= len;
		dir.y /= len;
		dir.z /= len;
	}
	r.speed += d->m_gatherAcceleration;
	Real v = 0;
	AIUpdateInterface *ai = victim->getAI();
	const RA3Locomotor *loco = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() : nullptr;
	if (loco != nullptr)
		v = loco->getMaxSpeedForCondition(victim->getBodyModule() ? victim->getBodyModule()->getDamageState() : BODY_PRISTINE) *
			LOGICFRAMES_PER_SECOND;
	// CustomSageEngine (rules 4, E257 12-14, SQUEEZE_BASESPEED: 758AE0's +8, R51-14, E2) the template's undamaged Speed a second (no modifier, no cap)
	if (ra3SqueezeBaseSpeedOn() && loco != nullptr)
		v = loco->ra3BaseSpeed() * LOGICFRAMES_PER_SECOND;
	Real k = v * 0.01f;
	if (k < 0.1f)
		k = 0.1f;
	if (k > 1.0f)
		k = 1.0f;
	Coord3D p = r.pos;
	p.x += dir.x * r.speed * k;
	p.y += dir.y * r.speed * k;
	p.z += dir.z * r.speed * k;
	if ((c.x - p.x) * dir.x + (c.y - p.y) * dir.y + (c.z - p.z) * dir.z <= 0)
		return;
	auto mayStep = [&](const Coord3D &at) -> Bool
	{
		if (ai == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr)
			return TRUE;
		// CustomSageEngine (rules 4, E257 12-14, SQUEEZE_STEP_TEST: 740A10 = 690C20 && 6A7380(0x3E), R51-15, E2 + E1) the footprint and the line
		if (ra3SqueezeStepTestOn())
			return RA3Pathfinder::get()->ra3SqueezeStepFits(victim, at);
		return TheAI->pathfinder()->validMovementPosition(victim->getCrusherLevel() > 0, victim->getLayer(), ai->getPathfindLocoProps(), &at);
	};
	Coord3D side = r.pos;
	side.x += dir.y;
	side.y -= dir.x;
	const Coord3D *to = mayStep(p) ? &p : mayStep(side) ? &side : nullptr;
	if (to == nullptr)
	{
		if (ra3SqueezeLog())
			fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) no step (740A10: %s), its speed 0\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
				(unsigned)victim->getID(), victim->getTemplate()->getName().str(), ra3SqueezeStepTestOn() ? "690C20 / 6A7380" : "the cell");
		r.speed = 0;
		return;
	}
	Coord3D put = *to;
	put.z = floorUnder(put);
	victim->setPosition(&put);
	// CustomSageEngine (rules 4, E257 12-14, SQUEEZE_STEP_TEST: 6B1B40 after 758B60's step, R49-08 E1) its goal claim where it is now, so that the next
	// one's footprint test meets it (its place's claim: setPosition's Pathfinder::updatePos)
	if (ra3SqueezeStepTestOn() && TheAI != nullptr && TheAI->pathfinder() != nullptr)
		TheAI->pathfinder()->updateGoal(victim, &put, victim->getLayer());
}

/// (E224) 7BC230 (E1): the arm at the effect's place, pointing at its victim's last place, down to it too (999A80), as long as that is far (distance /
/// ModelLength; nearer than a ten-thousandth of that it stays as it points), with ParticleData's lightnings between its bones (7248E0).
/// CSE_RA3_SQUEEZE_ARM_OLD=1: level
void RA3SqueezeFlingUpdate::ra3ArmStep(size_t i)
{
	const Ra3Record &r = m_ra3Records[i];
	Object *arm = r.arm != INVALID_ID ? TheGameLogic->findObjectByID(r.arm) : nullptr;
	if (arm == nullptr || arm->isEffectivelyDead())
		return;
	const Coord3D at = *getObject()->getPosition();
	const std::vector<RA3SqueezeFlingUpdateModuleData::RA3ParticleBonePair> &pairs = getRA3SqueezeFlingUpdateModuleData()->m_ra3Particles;
	Drawable *look = arm->getDrawable();
	if (look != nullptr && !pairs.empty() && ra3SqueezeLooks() && RA3DrawableExtension::boneArcs(look) == nullptr)
	{
		std::vector<RA3DrawableExtension::BoneArc> arcs;
		for (const RA3SqueezeFlingUpdateModuleData::RA3ParticleBonePair &pair : pairs)
			arcs.push_back({ pair.srcBone, pair.dstBone, pair.particleSys });
		RA3DrawableExtension::setBoneArcs(look, arcs);
	}
	const char *armOld = CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_ARM_OLD");
	if (armOld != nullptr && armOld[0] == '1')
	{
		arm->setPosition(&at);
		arm->setOrientation(DETMATH_atan2f(r.pos.y - at.y, r.pos.x - at.x));
	}
	else
	{
		Coord3D way = { r.pos.x - at.x, r.pos.y - at.y, r.pos.z - at.z };
		const Real away = way.length();
		if (away > 0.000099999997f * getRA3SqueezeFlingUpdateModuleData()->m_ra3ModelLength)
		{
			way.scale(1.0f / away);
			Matrix3D m;
			m.buildTransformMatrix(Vector3(at.x, at.y, at.z), Vector3(way.x, way.y, way.z));
			arm->setTransformMatrix(&m);
		}
	}
	const char *visOld = CSE_LOGIC_ENV("CSE_RA3_CLIENT_VISUAL_1B2_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(visOld && visOld[0] == '1'))
	{
		const RA3SqueezeFlingUpdateModuleData *d = getRA3SqueezeFlingUpdateModuleData();
		if (Drawable *armDraw = arm->getDrawable())
		{
			if (d->m_ra3ModelLength > 0.01f)
			{
				const Real dx = r.pos.x - at.x, dy = r.pos.y - at.y, dz = r.pos.z - at.z;
				const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
				armDraw->setInstanceScale(std::max(0.01f, dist / d->m_ra3ModelLength));
			}
		}
	}
}

/// (E224) 7BC460 -> 758E60 (E2): its victim still there: 745A50(it, 2) (EMP cleared, whatever its mode), the shader off, its
/// machine's vt+0x1C (E257 below; CSE_RA3_SQUEEZE_RELEASE_RESET_OLD=1: a mode-2 victim's machine, in AI_BUSY, reset to its default state: not a command, so a command kept while
/// it was EMPed is given back as after any EMP); its arm killed (79EA50(arm, 6 UNRESISTABLE, 1 NORMAL)), its lightnings gone with its drawable
/// (E257 12-14, the 51st round: R51-13 = R51B-43 / -44, E2) the EMP cleared whatever its mode is the original's, not a reading (758E65 push 2,
/// call 745A50 with no read of the mode; 7DA8B0 / 7BC460 read none either: E224-EMP-MODE0). The machine: 758EA3 calls vt+0x1C = 823630,
/// resetToDefaultState (an unending temporary state kept, a locked machine not reset; the AI woken for the next frame, 6EF560), for every
/// victim found, whatever its mode or AI state: SQUEEZE_RELEASE_RESET (so one that left the squeeze's reach in its 15 frames stops, its
/// command gone: the original's quirk, kept). One effectively dead is not reset (its AI has locked its machine,
/// 7A9A4E, and 6149D0 does nothing to a locked one, E2); no unending temporary
/// state of ours. =1: a mode-2 victim in AI_BUSY only, as before
void RA3SqueezeFlingUpdate::ra3Release(const Ra3Record &r)
{
	if (Object *v = r.victim != INVALID_ID ? TheGameLogic->findObjectByID(r.victim) : nullptr)
	{
		v->clearDisabled(DISABLED_EMP);
		ra3SqueezeShader(getRA3SqueezeFlingUpdateModuleData(), v, FALSE);
		// CustomSageEngine (rules 4, E257 12-14, SQUEEZE_RELEASE_RESET: 758E60 -> 823630 -> 6EF560, R51-13, E2) any victim found
		if (ra3SqueezeReleaseResetOn())
		{
			if (!v->isEffectivelyDead())
				if (AIUpdateInterface *ai = v->getAI())
					if (ai->getRootStateMachine() != nullptr)
					{
						ai->getRootStateMachine()->resetToDefaultState();
						ai->wakeAIUpNow();
						if (ra3SqueezeLog())
							fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) its machine reset (758E60 vt+0x1C, mode %d)\n", TheGameLogic->getFrame(),
								(unsigned)getObject()->getID(), (unsigned)r.victim, v->getTemplate()->getName().str(), (int)r.mode);
					}
		}
		else
		if (r.mode == 2 && !v->isEffectivelyDead())
			if (AIUpdateInterface *ai = v->getAI())
				if (ai->getAIStateType() == AI_BUSY && ai->getRootStateMachine() != nullptr)
					ai->getRootStateMachine()->resetToDefaultState();
		if (ra3SqueezeLog())
			fprintf(stderr, "[ra3squeeze] f%u fx %u: %u (%s) let go (mode %d), EMP cleared\n", TheGameLogic->getFrame(),
				(unsigned)getObject()->getID(), (unsigned)r.victim, v->getTemplate()->getName().str(), (int)r.mode);
	}
	if (r.arm != INVALID_ID)
		ra3SqueezeKill(TheGameLogic->findObjectByID(r.arm), DAMAGE_UNRESISTABLE, DEATH_NORMAL);
}

void RA3SqueezeFlingUpdate::ra3ReleaseAll()
{
	std::vector<Ra3Record> all;
	all.swap(m_ra3Records);
	m_ra3Pending.clear();
	for (const Ra3Record &r : all)
		ra3Release(r);
}

