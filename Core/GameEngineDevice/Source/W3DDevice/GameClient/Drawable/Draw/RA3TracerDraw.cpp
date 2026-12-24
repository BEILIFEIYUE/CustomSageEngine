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

#include <windows.h>
#include <stdlib.h>
#include "Common/GameCommon.h"
#include "Common/Geometry.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SageW3D.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "WW3D2/camera.h"
#include "gfxprogram.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include "W3DDevice/GameClient/Module/RA3TracerDraw.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameClient/RA3DrawableExtension.h"

namespace
{
RA3TracerDraw *s_firstTracer = nullptr;

const float CLIENT_FPS = 30.0f;         // the tracers' frames (FrameLifeTime, MinSpeed...)

bool logBeams()
{
	// GGC_RA3_BEAMS=1: what the beams and tracers read, and each beam lit
	static const bool on = getenv("GGC_RA3_BEAMS") && getenv("GGC_RA3_BEAMS")[0] == '1';
	return on;
}

bool isRauDraw(const AsciiString &s)
{
	return TheRauAssetManager != nullptr && _strnicmp(s.str(), "RAU:", 4) == 0;
}

bool isUprisingDraw(const AsciiString &s)
{
	return isRauDraw(s) || (TheSageAssetManager != nullptr && TheSageAssetManager->game() == Sage::Game::Uprising);
}

uint32_t idOf(const AsciiString &s)
{
	if (s.isEmpty())
		return 0;
	const char *p = _strnicmp(s.str(), "RAU:", 4) == 0 ? s.str() + 4 : s.str();
	if (p[0] == '#')
		return (uint32_t)strtoul(p + 1, nullptr, 16);
	return Sage::instanceHash(p);
}

/// the RA3 GameObject's draw module this module stands for (invalid when it is not there)
Sage::TokenObject drawModuleOf(const RA3ModelDrawModuleData *d, const Sage::Asset *&go)
{
	SageAssetManager *mgr = isRauDraw(d->m_gameObject) ? TheRauAssetManager : TheSageAssetManager;
	go = mgr && d->m_gameObject.isNotEmpty() ?
	     mgr->find(Sage::hash("GameObject"), idOf(d->m_gameObject)) : nullptr;
	if (!go || d->m_drawModule < 0)
		return Sage::TokenObject();
	Sage::ScopedGame sg(mgr->game());
	const std::vector<Sage::TokenObject> draws = Sage::TokenObject::root(*go).list("Draws");
	return d->m_drawModule < (Int)draws.size() ? draws[d->m_drawModule] : Sage::TokenObject();
}

const Sage::Asset *referenceOf(const Sage::TokenObject &o, const char *field, const char *type)
{
	if (const Sage::Asset *a = o.getRef(field))
		return a;
	const uint32_t h = o.getU32(field);
	return h ? SageAssetManager::findAny(Sage::hash(type), h) : nullptr;
}

/// the particle systems of a list of FXParticleSystemTemplate references
void particleList(const Sage::TokenObject &o, const char *field, std::vector<const RA3Particles::Template *> &out)
{
	for (uint32_t off : o.valueList(field))
	{
		const Sage::Asset *a = o.asset()->reference(off);
		const RA3Particles::Template *t = RA3Particles::findTemplate(a ? a->instanceId : o.u32At(off));
		if (t)
			out.push_back(t);
	}
}

/// a name stored either as a string or as its hash ("#XXXXXXXX")
std::string nameOrHash(const Sage::TokenObject &o, const char *field)
{
	std::string s = o.getString(field);
	bool printable = !s.empty();
	for (char c : s)
		if ((unsigned char)c < 32 || (unsigned char)c > 126)
			printable = false;
	if (printable)
		return s;
	const uint32_t h = o.getU32(field);
	char b[16] = "";
	if (h)
		snprintf(b, sizeof(b), "#%08X", h);
	return b;
}

/// whether a draw module's ObjectStatusValidation lets it draw (RequiredStatus all set, ForbiddenStatus none),
/// with the statuses the object starts with: its toggle abilities' default states, as the import reads the
/// weapons (the statuses the engine does not have yet, WEAPON_UPGRADED_01 and the like, stay as they start)
bool statusAllows(const Sage::TokenObject &root, const Sage::TokenObject &module)
{
	const Sage::TokenObject v = module.object("ObjectStatusValidation");
	if (!v.valid())
		return true;
	std::vector<uint32_t> status(Sage::ObjectStatusWords, 0);
	for (const Sage::TokenObject &b : root.list("Behaviors"))
	{
		if (!b.isType("ToggleStatusSpecialAbilityUpdate"))
			continue;
		const std::vector<Sage::TokenObject> states = b.list("ToggleState");
		if (states.empty())
			continue;
		const std::vector<uint32_t> st = states[0].getFlags("ObjectStatus", Sage::ObjectStatusWords);
		for (size_t i = 0; i < status.size() && i < st.size(); ++i)
			status[i] |= st[i];
	}
	const std::vector<uint32_t> need = v.getFlags("RequiredStatus", Sage::ObjectStatusWords);
	const std::vector<uint32_t> forbid = v.getFlags("ForbiddenStatus", Sage::ObjectStatusWords);
	for (size_t i = 0; i < status.size(); ++i)
		if ((i < need.size() && (need[i] & ~status[i]) != 0) || (i < forbid.size() && (forbid[i] & status[i]) != 0))
			return false;
	return true;
}

/// (test4) a draw module's ObjectStatusValidation as Red Alert 3's status indices, to look at the object's statuses as
/// they are each time (RA3WeaponStatuses): the Hammer tank's leech beam needs SWITCHED_WEAPONS, its toggle's second
/// state; the Terror Drone's normal beam is forbidden WEAPON_UPGRADED_01
struct StatusRule
{
	std::vector<Int> need, forbid;
	bool any = false;
};

void readRule(const Sage::TokenObject &module, StatusRule &rule)
{
	const Sage::TokenObject v = module.object("ObjectStatusValidation");
	if (!v.valid())
		return;
	const std::vector<uint32_t> need = v.getFlags("RequiredStatus", Sage::ObjectStatusWords);
	const std::vector<uint32_t> forbid = v.getFlags("ForbiddenStatus", Sage::ObjectStatusWords);
	for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
		if (e->value >= 0)
		{
			const size_t w = (size_t)e->value / 32;
			const uint32_t bit = 1u << (e->value % 32);
			const Int canon = RA3WeaponStatuses::statusIndex(e->name);
			if (canon < 0)
				continue;
			if (w < need.size() && (need[w] & bit))
				rule.need.push_back(canon);
			if (w < forbid.size() && (forbid[w] & bit))
				rule.forbid.push_back(canon);
		}
	rule.any = !rule.need.empty() || !rule.forbid.empty();
}

/// whether the module may draw now: the object's statuses now; without an object (or GGC_RA3_BEAM_STATUS_ONCE=1) the
/// statuses it starts with (statusAllows)
bool statusNow(const StatusRule &rule, bool atStart, const Object *obj, bool strictFiring = false)
{
	static const bool once = getenv("GGC_RA3_BEAM_STATUS_ONCE") && getenv("GGC_RA3_BEAM_STATUS_ONCE")[0] == '1';
	static const Int isFiringIdx = RA3WeaponStatuses::statusIndex("IS_FIRING_WEAPON");
	if (!rule.any)
		return true;
	if (once || !obj || !TheGlobalData->m_ra3Only)
		return atStart;
	// RAU 1.0 E2: ObjectStatusValidation::check (0x006FA8B0, called by 0x007CE360 and 0x00889B10) tests the
	// exact IS_FIRING_WEAPON bit (not IS_ATTACKING, which remains set while a unit walks/chases).
	for (Int i : rule.need)
		if (!RA3WeaponStatuses::isOn(obj, i) &&
		    !(i == isFiringIdx && (obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || (!strictFiring && obj->testStatus(OBJECT_STATUS_IS_ATTACKING)))))
			return false;
	for (Int i : rule.forbid)
		if (RA3WeaponStatuses::isOn(obj, i) ||
		    (i == isFiringIdx && obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON)))
			return false;
	return true;
}

RA3Render::Xform xformOf(const Matrix3D &m)
{
	RA3Render::Xform x;
	float rows[3][3];
	for (int i = 0; i < 3; ++i)
	{
		float len = 0;
		for (int k = 0; k < 3; ++k)
		{
			rows[i][k] = m[k][i];
			len += rows[i][k] * rows[i][k];
		}
		len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
		for (int k = 0; k < 3; ++k)
			rows[i][k] *= len;
	}
	RA3Render::quatFromRows(rows, x.q);
	x.t[0] = m[0][3];
	x.t[1] = m[1][3];
	x.t[2] = m[2][3];
	return x;
}

RA3Render::Xform xformAt(const Coord3D &p)
{
	RA3Render::Xform x;
	x.t[0] = p.x;
	x.t[1] = p.y;
	x.t[2] = p.z;
	return x;
}

RA3Render::Xform xformAtDir(const Coord3D &p, const Coord3D &dirToFace)
{
	RA3Render::Xform x = xformAt(p);
	const float dx = dirToFace.x, dy = dirToFace.y, dz = dirToFace.z;
	const float flat = sqrtf(dx * dx + dy * dy);
	if (flat > 1e-4f || fabsf(dz) > 1e-4f)
	{
		float qYaw[4], qPitch[4];
		RA3Render::qaxis(0, 0, 1, atan2f(dy, dx), qYaw);
		RA3Render::qaxis(0, 1, 0, -atan2f(dz, flat), qPitch);
		RA3Render::qmul(qYaw, qPitch, x.q);
	}
	return x;
}

/// the engine slot of an RA3 weapon (slot ID, WeaponSlotType), -1 when the object has not got it
Int engineSlotOf(const RA3ModelDrawModuleData *d, Int slotId, Int ordering)
{
	for (Int i = 0; i < d->m_weaponSlotCount; ++i)
		if (d->m_weaponSlotId[i] == slotId && (ordering < 0 || d->m_weaponOrdering[i] == ordering))
			return i;
	return -1;
}

/// where a weapon's shots start: its bone, else the middle of the object. (2026-10-29) Of its barrels (WeaponFireFXBone
/// BONE_MUZZLE_: BONE_MUZZLE_01, 02...) the one its last shot came from, as the fire effects (before: always the first; the
/// tracers did not go from barrel to barrel with the flashes). GGC_RA3_TRACER_BARREL_OLD=1: always the first
Coord3D weaponOrigin(const Drawable *draw, WeaponSlotType wslot, const std::string &bone)
{
	static const bool firstOnly = getenv("GGC_RA3_TRACER_BARREL_OLD") && getenv("GGC_RA3_TRACER_BARREL_OLD")[0] == '1';
	const Int barrel = firstOnly || !draw ? 0 : RA3DrawableExtension::lastFiredBarrel(draw, wslot);
	Matrix3D m;
	if ((!bone.empty() && RA3ModelDraw::boneWorld(draw, bone.c_str(), m)) || RA3ModelDraw::weaponBoneWorld(draw, wslot, barrel, m) ||
	    (barrel != 0 && RA3ModelDraw::weaponBoneWorld(draw, wslot, 0, m)))
	{
		Coord3D p;
		p.x = m.Get_X_Translation();
		p.y = m.Get_Y_Translation();
		p.z = m.Get_Z_Translation();
		return p;
	}
	Coord3D p = *draw->getPosition();
	if (const Object *obj = draw->getObject())
		p.z += obj->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
	return p;
}

/// a strip from `a` to `b`, `width` wide, turned to the eye: corners a-, a+, b+, b-
void stripCorners(const float a[3], const float b[3], float width, const float eye[3], float out[4][3])
{
	const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
	const float m[3] = {(a[0] + b[0]) / 2 - eye[0], (a[1] + b[1]) / 2 - eye[1], (a[2] + b[2]) / 2 - eye[2]};
	float s[3] = {d[1] * m[2] - d[2] * m[1], d[2] * m[0] - d[0] * m[2], d[0] * m[1] - d[1] * m[0]};
	float len = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
	if (len < 1e-6f)
	{
		s[0] = 0;
		s[1] = 0;
		s[2] = 1;
		len = 1;
	}
	for (int k = 0; k < 3; ++k)
	{
		s[k] *= width * 0.5f / len;
		out[0][k] = a[k] - s[k];
		out[1][k] = a[k] + s[k];
		out[2][k] = b[k] + s[k];
		out[3][k] = b[k] - s[k];
	}
}

// --- beams -----------------------------------------------------------------------------------------


// --- tracers ---------------------------------------------------------------------------------------

struct TracerLook
{
	std::string moduleId;
	bool valid = false;
	StatusRule rule;                // (test4) as LaserLook's
	float minLength = 25, maxLength = 25, width = 8, minSpeed = 25, maxSpeed = 25, spread = 0;
	float minRate = 0, maxRate = 0, life = 25;
	bool hasSweepSpeed = false;
	float sweepSpeed = 1.0f;
	unsigned textureIndex = 0;
	uint32_t emitFX = 0;
	uint32_t hitFX = 0;
	int combatChainCounter = 0;
	Int ordering = 0, slotId = 1, engineSlot = -1;
	const Sage::Asset *texture = nullptr;
	bool additive = false;
	float head[4] = {1, 1, 1, 1}, tail[4] = {1, 1, 1, 1};
};

struct Streak
{
	float pos[3];
	float dir[3];
	float speed, length, age, life, travel, maxTravel;
	bool hitPlayed = false;
};

struct TracerRuntime
{
	bool resolved = false;
	TracerLook look;
	std::vector<Streak> streaks;
	UnsignedInt lastShot = 0;
	float pending = 0;
	uint32_t random = 1;
	DWORD lastTick = 0;
	Int slotNow = -1;           // (2026-10-28) the engine slot its weapon is in now (RA3ModelDraw::engineSlotNow)
	Coord3D lastTargetPos = {0.0f, 0.0f, 0.0f};
	bool hasLastTarget = false;

	float rand01()
	{
		random = random * 1664525u + 1013904223u;
		return (random >> 8) / 16777216.0f;
	}
};

void readColor(const Sage::TokenObject &m, const char *field, float out[4])
{
	const Sage::TokenObject c = m.object(field);
	if (c.valid() && c.has("r"))
	{
		out[0] = c.getFloat("r", 1);
		out[1] = c.getFloat("g", 1);
		out[2] = c.getFloat("b", 1);
		out[3] = c.getFloat("a", 1);
		return;
	}
	if (const uint32_t off = m.offset(field))
		for (int k = 0; k < 4; ++k)
			out[k] = m.floatAt(off + 4 * k);
}

void readTracer(const RA3ModelDrawModuleData *d, TracerLook &look)
{
	Sage::ScopedGame sg(isRauDraw(d->m_gameObject) ? Sage::Game::Uprising : Sage::currentGame());
	const Sage::Asset *go = nullptr;
	const Sage::TokenObject m = drawModuleOf(d, go);
	if (!m.valid())
		return;
	look.moduleId = m.getString("Tag");
	if (look.moduleId.empty())
		look.moduleId = m.getString("id");
	look.valid = statusAllows(Sage::TokenObject::root(*go), m);
	readRule(m, look.rule);
	look.minLength = m.getFloat("MinLength", 25);
	look.maxLength = m.getFloat("MaxLength", look.minLength);
	look.width = m.getFloat("Width", 8);
	look.minSpeed = m.getFloat("MinSpeed", 25);
	look.maxSpeed = m.getFloat("MaxSpeed", look.minSpeed);
	look.spread = m.getFloat("SpreadAngle", 0);
	look.minRate = m.getFloat("MinTracersPerFrame", 0);
	look.maxRate = m.getFloat("MaxTracersPerFrame", look.minRate);
	look.life = m.getFloat("FrameLifeTime", 25);
	look.hasSweepSpeed = m.has("SweepSpeed");
	look.sweepSpeed = m.getFloat("SweepSpeed", 1.0f);
	look.textureIndex = (unsigned)std::max<int64_t>(0, m.getInt("TextureIndex", 0));
	if (const Sage::Asset *efx = referenceOf(m, "TracerEmitFx", "FXList"))
		look.emitFX = efx->instanceId;
	if (const Sage::Asset *hfx = referenceOf(m, "TracerHitFx", "FXList"))
		look.hitFX = hfx->instanceId;
	look.combatChainCounter = (int)m.getInt("CombatChainCounter", 0);
	look.ordering = m.getInt("WeaponSlotType", 0);
	look.slotId = m.getInt("WeaponSlotID", 1);
	look.engineSlot = engineSlotOf(d, look.slotId, look.ordering);
	look.texture = referenceOf(m, "Texture", "Texture");
	look.additive = m.getBool("UseAdditiveBlending", false);
	readColor(m, "HeadColor", look.head);
	readColor(m, "TailColor", look.tail);
	if (logBeams())
	{
		fprintf(stderr, "[ra3beams] %s/%d: tracers%s of RA3 weapon %d slot %d (engine slot %d), %.1f..%.1f a frame at %.0f..%.0f, %.0f..%.0f long, %s%s\n",
		        go->instanceName(), d->m_drawModule, look.valid ? "" : " (not with the statuses it starts with)", look.ordering, look.slotId, look.engineSlot, look.minRate, look.maxRate,
		        look.minSpeed, look.maxSpeed, look.minLength, look.maxLength, look.texture ? look.texture->instanceName() : "no texture",
		        look.additive ? ", additive" : "");
		fflush(stderr);
	}
}

bool tracerTargetLossOn()
{
	const char *v = getenv("GGC_RA3_TRACER_TARGET_LOSS_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

bool resolveTracerTarget(const Object *obj, const Weapon *w, Coord3D &to, float &targetSweepRadius)
{
	targetSweepRadius = 8.0f;
	if (!obj || obj->isEffectivelyDead() || obj->isDestroyed())
		return false;
	if (obj->isDisabled() && !obj->isDisabledByType(DISABLED_HELD))
		return false;
	if (w && !RA3Weapon::orNone(w).ra3TargetLost())
	{
		const ObjectID aimedID = RA3Weapon::orNone(w).ra3AimedTargetID();
		if (aimedID != INVALID_ID && TheGameLogic)
		{
			if (const Object *victim = TheGameLogic->findObjectByID(aimedID))
			{
				if (!victim->isEffectivelyDead() && !victim->isDestroyed())
				{
					victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), to);
					targetSweepRadius = std::max(4.0f, victim->getGeometryInfo().getMajorRadius() * 0.5f);
					return true;
				}
			}
		}
	}
	const AIUpdateInterface *ai = obj->getAI();
	if (const Object *victim = ai ? ai->getCurrentVictim() : nullptr)
	{
		if (!victim->isEffectivelyDead() && !victim->isDestroyed())
		{
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), to);
			targetSweepRadius = std::max(4.0f, victim->getGeometryInfo().getMajorRadius() * 0.5f);
			return true;
		}
	}
	if (ai)
	{
		ObjectID syncID = INVALID_ID;
		Coord3D syncPos = {0.0f, 0.0f, 0.0f};
		const Int kind = RA3AIUpdateInterface::fromAI(ai)->ra3SyncTarget(syncID, syncPos);
		if (kind == 1 && syncID != INVALID_ID && TheGameLogic)
		{
			if (const Object *victim = TheGameLogic->findObjectByID(syncID))
			{
				if (!victim->isEffectivelyDead() && !victim->isDestroyed())
				{
					victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), to);
					targetSweepRadius = std::max(4.0f, victim->getGeometryInfo().getMajorRadius() * 0.5f);
					return true;
				}
			}
		}
		else if (kind == 2)
		{
			to = syncPos;
			return true;
		}
		if (const Coord3D *p = ai->getCurrentVictimPos())
		{
			to = *p;
			return true;
		}
	}
	if (w && (RA3Weapon::orNone(w).ra3MachineStateNow() == 2 || obj->testStatus(OBJECT_STATUS_IS_ATTACKING)))
	{
		Coord3D pt = {0.0f, 0.0f, 0.0f};
		if (RA3Weapon::orNone(w).ra3AimedTargetPoint(pt))
		{
			to = pt;
			return true;
		}
	}
	return false;
}

void spawnStreak(TracerRuntime &r, const Drawable *draw, const Object *obj, const Weapon *w = nullptr, bool onShotFrame = false)
{
	const TracerLook &L = r.look;
	const WeaponSlotType slot = (WeaponSlotType)(r.slotNow >= 0 ? r.slotNow : L.engineSlot);
	const Coord3D from = weaponOrigin(draw, slot, std::string());
	if (logBeams())
	{
		static int told = 0;
		if (told++ < 200)
			fprintf(stderr, "[ra3beams] frame %u: a tracer of %s from %.1f %.1f %.1f (barrel %d)\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
			        draw->getTemplate()->getName().str(), from.x, from.y, from.z, RA3DrawableExtension::lastFiredBarrel(draw, slot));
	}
	Coord3D to;
	bool hasTarget = false;
	float targetSweepRadius = 8.0f;
	const bool strictLoss = tracerTargetLossOn();
	if (strictLoss)
	{
		hasTarget = resolveTracerTarget(obj, w, to, targetSweepRadius);
		if (hasTarget)
		{
			r.lastTargetPos = to;
			r.hasLastTarget = true;
		}
		else if (onShotFrame && r.hasLastTarget)
		{
			to = r.lastTargetPos;
			hasTarget = true;
		}
		else
		{
			// 0x8EFAA0 / 0x8EFCF0: never blind-fire tracers along hull root X-axis to 1e9f when target is lost
			return;
		}
	}
	else
	{
		const AIUpdateInterface *ai = obj->getAI();
		if (const Object *victim = ai ? ai->getCurrentVictim() : nullptr)
		{
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), to);
			targetSweepRadius = std::max(4.0f, victim->getGeometryInfo().getMajorRadius() * 0.5f);
			hasTarget = true;
		}
		else if (const Coord3D *p = ai ? ai->getCurrentVictimPos() : nullptr)
		{
			to = *p;
			hasTarget = true;
		}
	}
	if (hasTarget && L.hasSweepSpeed && L.sweepSpeed != 0.0f)
	{
		const float tdx = to.x - from.x, tdy = to.y - from.y;
		const float tlen2D = sqrtf(tdx * tdx + tdy * tdy);
		if (tlen2D > 1e-3f)
		{
			const float phase = (r.lastTick / 1000.0f) * L.sweepSpeed * 3.14159265f + (float)(uint32_t)draw->getID();
			const float lat = sinf(phase) * targetSweepRadius;
			to.x += (-tdy / tlen2D) * lat;
			to.y += (tdx / tlen2D) * lat;
		}
	}
	float dir[3];
	float distance = 1e9f;
	if (hasTarget)
	{
		dir[0] = to.x - from.x;
		dir[1] = to.y - from.y;
		dir[2] = to.z - from.z;
		distance = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
	}
	else
	{
		const Matrix3D *t = draw->getTransformMatrix();
		dir[0] = (*t)[0][0];
		dir[1] = (*t)[1][0];
		dir[2] = (*t)[2][0];
	}
	float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
	if (len < 1e-4f)
		return;
	for (float &c : dir)
		c /= len;
	// within SpreadAngle degrees of the line to the target
	if (L.spread > 0)
	{
		const float t = tanf(L.spread * 3.14159265f / 180.0f);
		for (float &c : dir)
			c += (r.rand01() * 2 - 1) * t;
		len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
		for (float &c : dir)
			c /= len;
	}
	Streak s;
	s.pos[0] = from.x;
	s.pos[1] = from.y;
	s.pos[2] = from.z;
	memcpy(s.dir, dir, sizeof(dir));
	s.speed = L.minSpeed + (L.maxSpeed - L.minSpeed) * r.rand01();
	s.length = L.minLength + (L.maxLength - L.minLength) * r.rand01();
	s.age = 0;
	s.life = L.life > 1 ? L.life : 1;
	s.travel = 0;
	s.maxTravel = distance;
	// GGC_RA3_TRACER_TEST=1: tracers stay where they stop, for pictures of them
	static const bool keep = getenv("GGC_RA3_TRACER_TEST") && getenv("GGC_RA3_TRACER_TEST")[0] == '1';
	if (keep)
		s.life = 1e9f;
	if (r.streaks.size() < 256)
	{
		r.streaks.push_back(s);
		if (L.emitFX)
		{
			RA3Particles::HouseColorScope house(obj ? (int)((unsigned)obj->getIndicatorColor() & 0xFFFFFFu) : -1);
			RA3Particles::playFXList(L.emitFX, xformAt(from));
		}
	}
}

struct TracerVertex
{
	float position[3];
	float uv[2];
	float color[4];
};

} // namespace

//-------------------------------------------------------------------------------------------------
RA3TracerDraw::RA3TracerDraw( Thing *thing, const ModuleData *moduleData ) : DrawModule( thing, moduleData )
{
	m_obscured = FALSE;
	m_state = nullptr;
	m_prev = nullptr;
	m_next = s_firstTracer;
	if (s_firstTracer)
		s_firstTracer->m_prev = this;
	s_firstTracer = this;
}

//-------------------------------------------------------------------------------------------------
RA3TracerDraw::~RA3TracerDraw()
{
	delete static_cast<TracerRuntime *>(m_state);
	m_state = nullptr;
	if (m_prev)
		m_prev->m_next = m_next;
	else if (s_firstTracer == this)
		s_firstTracer = m_next;
	if (m_next)
		m_next->m_prev = m_prev;
}

//-------------------------------------------------------------------------------------------------
void RA3TracerDraw::doDrawModule(const Matrix3D *transformMtx)
{
}

//-------------------------------------------------------------------------------------------------
void RA3TracerDraw::renderAll(CameraClass *camera)
{
	if (!camera || !s_firstTracer || !RA3Render::ready() || !TheGameLogic)
		return;
	RA3Render::View view;
	bool viewMade = false;
	const UnsignedInt now = TheGameLogic->getFrame();
	const DWORD tick = RA3Render::clientMilliseconds();
	static std::vector<TracerVertex> vertices;
	static std::vector<uint16_t> indices;
	for (RA3TracerDraw *d = s_firstTracer; d; d = d->m_next)
	{
		const Drawable *draw = d->getDrawable();
		const Object *obj = draw ? draw->getObject() : nullptr;
		if (!obj)
			continue;
		if (!d->m_state)
		{
			TracerRuntime *r = new TracerRuntime;
			r->random = 2654435761u * (uint32_t)draw->getID() + 777u;
			d->m_state = r;
		}
		TracerRuntime &r = *static_cast<TracerRuntime *>(d->m_state);
		if (!r.resolved)
		{
			r.resolved = true;
			readTracer(d->getRA3ModelDrawModuleData(), r.look);
		}
		// (2026-10-28) its weapon where the object's weapon set has it now (a weapon set for an upgrade: the IFV's spy
		// pistol, RA3 slot 4, is in no slot of the default set); else the default set's slot
		// OpenCNC (Empire Playtest-2 E6, JapanAntiAirShip.xml:696-698 TracerModelDraw WeaponSlotType="SECONDARY_WEAPON"):
		// never fall back to baked r.look.engineSlot when engineSlotNow returns -1 for an inactive weapon ordering (e.g. Sea-Wing in water).
		r.slotNow = TheGlobalData->m_ra3Only ? RA3ModelDraw::engineSlotNow(d->getRA3ModelDrawModuleData(), obj, r.look.slotId, r.look.ordering) : -1;
		const char *seawingTracerOld = GGC_LOGIC_ENV("GGC_RA3_SEAWING_TRACER_SLOT_OLD");
		const bool strictRa3Slot = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			d->getRA3ModelDrawModuleData()->m_gameObject.isNotEmpty() && !(seawingTracerOld != nullptr && seawingTracerOld[0] == '1');
		const Int slot = r.slotNow >= 0 ? r.slotNow : (strictRa3Slot ? -1 : r.look.engineSlot);
		const bool strictLoss = tracerTargetLossOn();
		const bool canEmit = statusNow(r.look.rule, r.look.valid, obj) && slot >= 0;
		if (!canEmit && !strictLoss)
			continue;
		const float frames = r.lastTick ? std::min(0.25f, (tick - r.lastTick) / 1000.0f) * CLIENT_FPS : 0.0f;
		r.lastTick = tick;
		// a streak for each shot, and more while the weapon keeps firing
		if (!canEmit)
		{
			r.pending = 0;
			r.hasLastTarget = false;
		}
		else if (const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)slot))
		{
			const UnsignedInt shot = w->getLastShotFrame();
			Coord3D liveTo;
			float liveSweep = 8.0f;
			const bool hasLiveTarget = !strictLoss || resolveTracerTarget(obj, w, liveTo, liveSweep);
			if (strictLoss && hasLiveTarget)
			{
				r.lastTargetPos = liveTo;
				r.hasLastTarget = true;
			}
			if (shot != r.lastShot && shot != 0 && now - shot < 5)
				spawnStreak(r, draw, obj, w, true);
			r.lastShot = shot;
			const char *hammerMgOld = GGC_LOGIC_ENV("GGC_RA3_HAMMER_MG_HITFX_OLD");
			const bool gateReload = !(hammerMgOld != nullptr && hammerMgOld[0] == '1') &&
				TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
			const bool stillFiring = !strictLoss ||
				(hasLiveTarget && !RA3Weapon::orNone(w).ra3TargetLost() && !(gateReload && RA3Weapon::orNone(w).ra3MachineStateNow() == 5) &&
				 (RA3Weapon::orNone(w).ra3MachineStateNow() == 2 || obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || obj->testStatus(OBJECT_STATUS_IS_ATTACKING)));
			if (shot != 0 && now - shot <= 9 && stillFiring)
			{
				r.pending += frames * (r.look.minRate + (r.look.maxRate - r.look.minRate) * r.rand01());
				for (; r.pending >= 1; r.pending -= 1)
					spawnStreak(r, draw, obj, w, false);
			}
			else
			{
				r.pending = 0;
				if (strictLoss && !hasLiveTarget)
					r.hasLastTarget = false;
			}
		}
		// flight
		size_t keep = 0;
		for (size_t i = 0; i < r.streaks.size(); ++i)
		{
			Streak &s = r.streaks[i];
			const float step = std::min(s.speed * frames, std::max(0.0f, s.maxTravel - s.travel));
			for (int k = 0; k < 3; ++k)
				s.pos[k] += s.dir[k] * step;
			s.travel += step;
			s.age += frames;
			if (!s.hitPlayed && s.travel >= s.maxTravel && s.maxTravel < 1e8f)
			{
				s.hitPlayed = true;
				if (r.look.hitFX)
				{
					Coord3D hitPos = {s.pos[0], s.pos[1], s.pos[2]};
					RA3Particles::HouseColorScope house(obj ? (int)((unsigned)obj->getIndicatorColor() & 0xFFFFFFu) : -1);
					RA3Particles::playFXList(r.look.hitFX, xformAt(hitPos));
				}
			}
			if (s.age < s.life && (s.travel < s.maxTravel || s.life > 1e8f))
				r.streaks[keep++] = s;
		}
		r.streaks.resize(keep);
		if (r.streaks.empty() || draw->isDrawableEffectivelyHidden() || d->m_obscured)
			continue;
		if (!viewMade)
		{
			viewMade = true;
			RA3TerrainRender::makeView(camera, view);
			view.time = tick / 1000.0f;
		}
		vertices.clear();
		indices.clear();
		for (const Streak &s : r.streaks)
		{
			// head where it is, tail behind it (not behind the gun)
			const float back = std::min(s.length, s.travel);
			if (back <= 0.5f)
				continue;
			const float tail[3] = {s.pos[0] - s.dir[0] * back, s.pos[1] - s.dir[1] * back, s.pos[2] - s.dir[2] * back};
			float corners[4][3];
			stripCorners(tail, s.pos, r.look.width, view.eye, corners);
			const uint16_t first = (uint16_t)vertices.size();
			for (int c = 0; c < 4; ++c)
			{
				TracerVertex v;
				memcpy(v.position, corners[c], sizeof(v.position));
				const bool head = c >= 2;
				v.uv[0] = head ? 1.0f : 0.0f;
				v.uv[1] = c == 0 || c == 3 ? 0.0f : 1.0f;
				memcpy(v.color, head ? r.look.head : r.look.tail, sizeof(v.color));
				vertices.push_back(v);
			}
			static const uint16_t QUAD[6] = {0, 1, 2, 0, 2, 3};
			for (uint16_t k : QUAD)
				indices.push_back((uint16_t)(first + k));
		}
		if (indices.empty())
			continue;
		RA3Render::EffectDraw fx;
		const bool begun = fx.begin("Tracer", r.look.additive ? "Additive" : "Alpha", view);
		static int logged = 0;
		if (logBeams() && logged < 20)
		{
			++logged;
			const Streak &s0 = r.streaks.front();
			fprintf(stderr, "[ra3beams] %s: %u tracers drawn%s; frame %u: one at %.0f %.0f %.0f going %.2f %.2f %.2f, %.0f of %.0f, colour %.2f %.2f %.2f %.2f\n",
			        draw->getTemplate()->getName().str(), (unsigned)indices.size() / 6, begun ? "" : " (Tracer.fx cannot be drawn)", now,
			        s0.pos[0], s0.pos[1], s0.pos[2], s0.dir[0], s0.dir[1], s0.dir[2], s0.travel, s0.maxTravel, r.look.head[0],
			        r.look.head[1], r.look.head[2], r.look.head[3]);
			fflush(stderr);
		}
		if (!begun)
			continue;
		fx.define("Fog.IsEnabled", 0);
		fx.set("FogEnable", 0.0f);
		if (r.look.texture)
			fx.texture("Texture_0", RA3Render::assetTexture(r.look.texture));
		static const RA3Render::Attribute ATTRIBUTES[] = {
			{"POSITION0", VK8_ATTR_FLOAT3, offsetof(TracerVertex, position)},
			{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(TracerVertex, uv)},
			{"COLOR0", VK8_ATTR_FLOAT4, offsetof(TracerVertex, color)},
		};
		fx.drawClient(ATTRIBUTES, 3, sizeof(TracerVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
		              (unsigned)indices.size(), 2);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3TracerDraw::crc( Xfer *xfer )
{
	DrawModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3TracerDraw::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	DrawModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3TracerDraw::loadPostProcess()
{
	DrawModule::loadPostProcess();
}
