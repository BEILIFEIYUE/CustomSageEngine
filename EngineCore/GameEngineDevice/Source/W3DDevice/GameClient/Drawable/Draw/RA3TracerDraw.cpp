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
#include "GameClient/ClientRandomValue.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "WW3D2/camera.h"
#include "gfxprogram.h"
#include <algorithm>
#include <cfloat>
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

void ra3ContactLocalToWorld( const Object *victim, const Coord3D &local, Coord3D &world );	// RA3WeaponTemplate.cpp

namespace
{
RA3TracerDraw *s_firstTracer = nullptr;

const float CLIENT_FPS = 30.0f;         // the tracers' frames (FrameLifeTime, MinSpeed...)

bool logBeams()
{
	// CSE_RA3_BEAMS=1: what the beams and tracers read, and each beam lit
	static const bool on = getenv("CSE_RA3_BEAMS") && getenv("CSE_RA3_BEAMS")[0] == '1';
	return on;
}

bool isRauDraw(const AsciiString &s)
{
	return TheRauAssetManager != nullptr && Sage::isDualDrawTag(s.str());
}

bool isUprisingDraw(const AsciiString &s)
{
	return (isRauDraw(s) && Sage::isDualRauMode()) || (TheSageAssetManager != nullptr && TheSageAssetManager->game() == Sage::Game::Uprising);
}

uint32_t idOf(const AsciiString &s)
{
	if (s.isEmpty())
		return 0;
	const char *p = Sage::drawObjectName(s.str());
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
	return h ? Sage::hashName(h) : std::string();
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

/// whether the module may draw now: the object's statuses now; without an object (or CSE_RA3_BEAM_STATUS_ONCE=1) the
/// statuses it starts with (statusAllows)
bool statusNow(const StatusRule &rule, bool atStart, const Object *obj, bool strictFiring = false)
{
	static const bool once = getenv("CSE_RA3_BEAM_STATUS_ONCE") && getenv("CSE_RA3_BEAM_STATUS_ONCE")[0] == '1';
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
/// tracers did not go from barrel to barrel with the flashes). CSE_RA3_TRACER_BARREL_OLD=1: always the first
Coord3D weaponOrigin(const Drawable *draw, WeaponSlotType wslot, const std::string &bone)
{
	static const bool firstOnly = getenv("CSE_RA3_TRACER_BARREL_OLD") && getenv("CSE_RA3_TRACER_BARREL_OLD")[0] == '1';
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
	float tail[3], from[3], to[3], home[3];		// (5D2AD0) its end; its gun; its target; the black hole armor it bends to (0 0 0: none)
	UnsignedInt until;		// (5D2AD0) the client frame it is gone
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
	// its emitter (5C2790, 5D2970, 5D3870)
	bool emitting = false, shotSince = false, aimed = false;
	float clock = 0, progress = 0, sweepPart = 0;
	UnsignedInt clientFrame = 0, until = 0;
	ObjectID homeTo = INVALID_ID;
	Vector3 from = Vector3(0, 0, 0), aim = Vector3(0, 0, 0), sweepFrom = Vector3(0, 0, 0), sweepTo = Vector3(0, 0, 0), sweep = Vector3(0, 0, 0);
	Vector3 axis = Vector3(0, 0, 0), side[2] = {Vector3(0, 0, 0), Vector3(0, 0, 0)};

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
	// (perf) getenv is slow on Windows: read once; env vars are start-up settings
	static const char *v = getenv("CSE_RA3_TRACER_TARGET_LOSS_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

#include "RA3TracerDrawOld.inl"

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_TRACER_EMITTER_OLD=1 (and Command & Conquer 3, Kane's Wrath): a tracer a shot and more while it attacks, swept by a sine, at the
/// target's middle, as before
bool tracerEmitterOn()
{
	static const bool old = getenv("CSE_RA3_TRACER_EMITTER_OLD") && getenv("CSE_RA3_TRACER_EMITTER_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

/// (5F2090, 5F1C00) as many emitters and tracers there are at most
const unsigned MOST_EMITTERS = 200, MOST_STREAKS = 1000;
unsigned s_emitters = 0, s_streaks = 0;

float lengthOf(const Vector3 &v) { return sqrtf(v.X * v.X + v.Y * v.Y + v.Z * v.Z); }
Vector3 unitOf(const Vector3 &v)
{
	const float l = lengthOf(v);
	return l == 0.0f ? Vector3(0, 0, 0) : v * (1.0f / l);
}
Coord3D coordOf(const Vector3 &v)
{
	Coord3D c;
	c.x = v.X;
	c.y = v.Y;
	c.z = v.Z;
	return c;
}

//-------------------------------------------------------------------------------------------------
/** 986130 (E1): where the way p -> p + v meets one shape, as a part of it below the best so far; of a cylinder it takes the cap it comes
	* through, then the side. A way that starts in a box "meets" it with nothing written: the caller's zero place, the object's own */
bool wayMeets(const RA3GeometryShape &s, const Vector3 &p, const Vector3 &v, float &best, Vector3 &at)
{
	if (s.type == GEOMETRY_SPHERE)
	{
		const float len = lengthOf(v);
		if (len == 0.0f)
			return false;
		const Vector3 to(s.x - p.X, s.y - p.Y, s.z - p.Z), dir = v * (1.0f / len);
		const float along = to.X * dir.X + to.Y * dir.Y + to.Z * dir.Z;
		const float under = s.majorRadius * s.majorRadius - (to.X * to.X + to.Y * to.Y + to.Z * to.Z - along * along);
		if (under < 0.0f)
			return false;
		const float half = sqrtf(under);
		float t = (along - half) / len;
		if (t < 0.0f)
			t = (along + half) / len;
		if (t < 0.0f || best <= t)
			return false;
		best = t;
		at = p + v * t;
		return true;
	}
	if (s.type == GEOMETRY_BOX)
	{
		const float half[3] = {s.majorRadius, s.minorRadius, s.height * 0.5f}, mid[3] = {s.x, s.y, s.z + s.height * 0.5f};
		float in = 0.0f, out = 1.0f;
		bool inside = true;
		for (int k = 0; k < 3; ++k)
		{
			const float lo = mid[k] - half[k] - p[k], hi = mid[k] + half[k] - p[k];
			inside = inside && lo <= 0.0f && hi >= 0.0f;
			if (v[k] == 0.0f)
			{
				if (lo > 0.0f || hi < 0.0f)
					return false;
				continue;
			}
			const float t0 = std::min(lo / v[k], hi / v[k]), t1 = std::max(lo / v[k], hi / v[k]);
			in = std::max(in, t0);
			out = std::min(out, t1);
		}
		if (inside)
		{
			at = Vector3(0, 0, 0);
			return true;
		}
		if (in > out || best <= in)
			return false;
		best = in;
		at = p + v * in;
		return true;
	}
	const Vector3 q(p.X - s.x, p.Y - s.y, p.Z - s.z);
	const float r2 = s.majorRadius * s.majorRadius;
	float t = -1.0f;
	if (q.Z > s.height && v.Z < -0.001f)
		t = -(q.Z - s.height) / v.Z;
	else if (q.Z < 0.0f && v.Z > 0.001f)
		t = -q.Z / v.Z;
	if (t >= 0.0f && t <= 1.0f)
	{
		// (986130 measures the caps' circle round the object's place, not the shape's: the original's bug, kept)
		const float x = p.X + v.X * t, y = p.Y + v.Y * t;
		if (r2 > x * x + y * y)
		{
			best = t;
			at = p + v * t;
			return true;
		}
	}
	const float a = v.X * v.X + v.Y * v.Y, b = q.X * v.X + q.Y * v.Y;
	const float under = b * b - (q.X * q.X + q.Y * q.Y - r2) * a;
	if (under < 0.0f || a == 0.0f)
		return false;
	const float root = sqrtf(under);
	float far_ = (root - b) / a, near_ = (-b - root) / a;
	auto high = [&](float k) { const float z = q.Z + v.Z * k; return z >= 0.0f && z <= s.height; };
	if (!(far_ > 0.0f && high(far_)))
		far_ = -1.0f;
	t = near_ > 0.0f && high(near_) && (far_ > near_ || far_ < 0.0f) ? near_ : far_;
	if (t < 0.0f || t > 1.0f)
		return false;
	best = t;
	at = p + v * t;
	return true;
}

//-------------------------------------------------------------------------------------------------
/** 988D40, 986670 (E1): the way from -> to ends on the target's shapes where it meets the nearest of them */
void endOnTarget(const Object *target, const Vector3 &from, Vector3 &to)
{
	const Matrix3D &m = *target->getTransformMatrix();
	auto local = [&](const Vector3 &w)
	{
		const float d[3] = {w.X - m[0][3], w.Y - m[1][3], w.Z - m[2][3]};
		return Vector3(m[0][0] * d[0] + m[1][0] * d[1] + m[2][0] * d[2], m[0][1] * d[0] + m[1][1] * d[1] + m[2][1] * d[2],
		               m[0][2] * d[0] + m[1][2] * d[1] + m[2][2] * d[2]);
	};
	const Vector3 p = local(from), v = local(to) - p;
	const GeometryInfo &g = target->getGeometryInfo();
	std::vector<RA3GeometryShape> one;
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	if (shapes == nullptr || shapes->empty())
	{
		RA3GeometryShape s;
		s.type = g.getGeomType();
		s.height = g.getMaxHeightAbovePosition();
		s.majorRadius = g.getMajorRadius();
		s.minorRadius = g.getMinorRadius();
		s.x = s.y = s.z = 0.0f;
		one.push_back(s);
		shapes = &one;
	}
	bool met = false;
	float least = FLT_MAX, best = 1.0f;
	Vector3 at(0, 0, 0);
	for (const RA3GeometryShape &s : *shapes)
	{
		Vector3 here(0, 0, 0);
		if (wayMeets(s, p, v, best, here))
		{
			met = true;
			if (least > best)
			{
				least = best;
				at = here;
			}
		}
	}
	if (met)
		to = Vector3(m[0][0] * at.X + m[0][1] * at.Y + m[0][2] * at.Z + m[0][3], m[1][0] * at.X + m[1][1] * at.Y + m[1][2] * at.Z + m[1][3],
		             m[2][0] * at.X + m[2][1] * at.Y + m[2][2] * at.Z + m[2][3]);
}

//-------------------------------------------------------------------------------------------------
/** 5D2970, 5D3870 (E1): the emitter's gun at from, its target at to. A target that moved 1.4 or more begins a new sweep, from where the last
	* one's aim was, to it */
void aimEmitter(TracerRuntime &r, const Vector3 &from, const Vector3 &to)
{
	r.from = from;
	bool anew = true;
	if (!r.aimed)
	{
		r.sweepFrom = to;
		r.aimed = true;
	}
	else
	{
		const Vector3 moved = to - r.sweepTo;
		if (moved.X * moved.X + moved.Y * moved.Y + moved.Z * moved.Z < 2.0f)
			anew = false;
		else
			r.sweepFrom = r.sweepFrom + r.sweep * r.sweepPart;
	}
	if (anew)
	{
		r.sweepTo = to;
		r.sweep = to - r.sweepFrom;
		r.progress = 0.0f;
	}
	r.sweepPart = r.progress;
	r.aim = r.sweepFrom + r.sweep * r.progress;
	const Vector3 way = r.aim - r.from;
	if (fabsf(way.X) <= 1.1920929e-7f && fabsf(way.Y) <= 1.1920929e-7f && fabsf(way.Z) <= 1.1920929e-7f)
		return;
	r.axis = unitOf(way);
	const float x = fabsf(r.axis.X), y = fabsf(r.axis.Y), z = fabsf(r.axis.Z);
	const int most = x <= y ? (y > z ? 1 : 0) : (x > z ? 2 : 0);
	r.side[0] = unitOf(most == 2 ? Vector3(-r.axis.Z, 0, r.axis.X) : Vector3(0, r.axis.Z, -r.axis.Y));
	r.side[1] = unitOf(most == 0 ? Vector3(-r.axis.Z, 0, r.axis.X) : Vector3(r.axis.Y, -r.axis.X, 0));
}

//-------------------------------------------------------------------------------------------------
/** 8EFAA0, 8EFCF0 (E1), each client frame: its emitter is on while its weapon's FIRING or BETWEEN_FIRING_SHOTS condition is, from the first shot
	* fired under it on. It aims from the weapon's launch bone at the point the weapon has chosen on its target; without one at the
	* target's surface on the way to where the weapon fires; at the shield round it */
void aimTracer(TracerRuntime &r, const RA3ModelDrawModuleData *data, const Drawable *draw, const Object *obj, UnsignedInt clientFrame)
{
	static const ModelConditionFlagType FIRING[5] = {MODELCONDITION_FIRING_A, MODELCONDITION_FIRING_B, MODELCONDITION_FIRING_C,
		MODELCONDITION_FIRING_D, MODELCONDITION_FIRING_E};
	static const ModelConditionFlagType BETWEEN[5] = {MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
		MODELCONDITION_BETWEEN_FIRING_SHOTS_C, MODELCONDITION_BETWEEN_FIRING_SHOTS_D, MODELCONDITION_BETWEEN_FIRING_SHOTS_E};
	const TracerLook &L = r.look;
	const Int slot = L.ordering >= 0 && L.ordering < 5 && statusNow(L.rule, L.valid, obj, true) ? RA3ModelDraw::engineSlotNow(data, obj, L.slotId, L.ordering) : -1;
	r.slotNow = slot;
	const Weapon *w = slot >= 0 ? obj->getWeaponInWeaponSlot((WeaponSlotType)slot) : nullptr;
	bool firing = false;
	if (w)
	{
		DisabledMaskType disabled = obj->getDisabledFlags();
		disabled.set(DISABLED_HELD, FALSE);
		const ModelConditionFlags &now = draw->getModelConditionFlags();
		firing = !disabled.any() && (now.test(FIRING[L.ordering]) || now.test(BETWEEN[L.ordering]));
		if (w->getLastShotFrame() != r.lastShot)
		{
			r.lastShot = w->getLastShotFrame();
			r.shotSince = true;
		}
	}
	if (!firing)
	{
		if (w)
			r.shotSince = false;
		r.emitting = false;
		return;
	}
	if (!r.shotSince)
	{
		r.emitting = false;
		return;
	}
	const Int barrel = std::max(0, RA3Weapon::orNone(w).ra3NextBarrel());
	Vector3 from(obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z), to;
	Matrix3D m;
	if (RA3ModelDraw::launchBoneWorld(draw, (WeaponSlotType)slot, barrel, m) ||
	    (barrel > 0 && RA3ModelDraw::launchBoneWorld(draw, (WeaponSlotType)slot, 0, m)))
		from = m.Get_Translation();
	// 747130, 6FC780: the weapon's target, else its AI's; 6FEDD0: the point on it
	const RA3Weapon &own = RA3Weapon::orNone(w);
	const Object *target = own.ra3AimedTargetID() != INVALID_ID ? TheGameLogic->findObjectByID(own.ra3AimedTargetID()) : nullptr;
	if (!target && !obj->isEffectivelyDead() && obj->getAI())
		target = obj->getAI()->getCurrentVictim();
	Coord3D place, local;
	Bool missed = FALSE, fixed = FALSE;
	if (target && own.ra3KeptMiss(target, missed, place) && missed)
		to = Vector3(place.x, place.y, place.z);
	else if (target && own.ra3TakeAim(target, local, fixed))
	{
		ra3ContactLocalToWorld(target, local, place);
		to = Vector3(place.x, place.y, place.z);
	}
	else
	{
		if (target)
			place = *target->getPosition();
		else if (!own.ra3AimedTargetPoint(place))
		{
			const Coord3D *p = obj->getAI() ? obj->getAI()->getCurrentVictimPos() : nullptr;
			if (!p)
				return;
			place = *p;
		}
		to = Vector3(place.x, place.y, place.z);
		if (target)
			endOnTarget(target, from, to);
	}
	Coord3D hit;
	if (target && RA3WeaponStatuses::isOn(target, "IN_SHIELD_SPHERE") &&
	    RA3ShieldSphereUpdate::ra3EndsOnShield(target, coordOf(from), coordOf(to), hit))
		to = Vector3(hit.x, hit.y, hit.z);
	if (!r.emitting)
	{
		// 5F2090, 5C2790: a new one gives a tracer at once; the black hole armor its unit's weapon is turned to is its for good
		if (s_emitters >= MOST_EMITTERS)
			return;
		++s_emitters;
		r.emitting = true;
		r.aimed = false;
		r.from = r.aim = Vector3(0, 0, 0);
		r.pending = L.minRate + 1.0f;
		r.progress = 0.0f;
		const Weapon *current = obj->getCurrentWeapon();
		r.homeTo = RA3Weapon::orNone(current ? current : obj->getWeaponInWeaponSlot(PRIMARY_WEAPON)).ra3MarkTo(nullptr);
	}
	r.until = clientFrame + (UnsignedInt)L.life;
	if (from.X != to.X || from.Y != to.Y || from.Z != to.Z)
		aimEmitter(r, from, to);
}

//-------------------------------------------------------------------------------------------------
/** 5F1D30, 5F1C00, 5D2AD0 (E1), each client frame of an emitter: MinTracersPerFrame to MaxTracersPerFrame more, those that are whole go out
	* together; its aim goes SweepSpeed of the way on; a tracer flies up to SpreadAngle hundredths off on each side. (Its head starts its
	* length ahead of the gun, its tail as far as its place among them says: the original's) */
void emitTracers(TracerRuntime &r, const Object *obj, UnsignedInt clientFrame)
{
	const TracerLook &L = r.look;
	const float all = GameClientRandomValueReal(L.minRate, L.maxRate) + r.pending;
	const unsigned count = (unsigned)all;
	r.pending = all - count;
	r.progress = std::min(1.0f, r.progress + L.sweepSpeed);
	if (count == 0)
		return;
	r.sweepPart = r.progress;
	r.aim = r.sweepFrom + r.sweep * r.progress;
	if (r.from.X == r.aim.X && r.from.Y == r.aim.Y && r.from.Z == r.aim.Z)
		return;
	const Object *home = r.homeTo != INVALID_ID ? TheGameLogic->findObjectByID(r.homeTo) : nullptr;
	for (unsigned i = 0; i < count && s_streaks < MOST_STREAKS; ++i)
	{
		Streak s;
		memset(&s, 0, sizeof(s));
		s.speed = GameClientRandomValueReal(L.minSpeed, L.maxSpeed);
		s.length = GameClientRandomValueReal(L.minLength, L.maxLength);
		const float off = L.spread * 0.01f;
		const float one = GameClientRandomValueReal(-off, off), two = GameClientRandomValueReal(-off, off);
		const Vector3 dir = unitOf(r.axis + r.side[0] * one + r.side[1] * two);
		const float ahead = s.speed * i / count;
		for (int k = 0; k < 3; ++k)
		{
			s.dir[k] = dir[k];
			s.from[k] = r.from[k];
			s.to[k] = r.aim[k];
			s.pos[k] = r.from[k] + dir[k] * s.length;
			s.tail[k] = r.from[k] + dir[k] * ahead;
		}
		if (home)
		{
			s.home[0] = home->getPosition()->x;
			s.home[1] = home->getPosition()->y;
			s.home[2] = home->getPosition()->z;
		}
		s.until = clientFrame + (UnsignedInt)L.life;
		r.streaks.push_back(s);
		++s_streaks;
	}
	if (L.emitFX)
	{
		RA3Particles::HouseColorScope house((int)((unsigned)obj->getIndicatorColor() & 0xFFFFFFu));
		Coord3D way = coordOf(r.aim - r.from);
		way.z = 0.0f;
		const float at[3] = {r.aim.X, r.aim.Y, r.aim.Z};
		RA3Particles::playFXList(L.emitFX, xformAtDir(coordOf(r.from), way), 0, at);
	}
}

//-------------------------------------------------------------------------------------------------
/** 5D2FA0 (E1): a client frame of a tracer; false: it is over. It goes straight to the plane through its target across its way; one whose gun
	* a black hole armor has turned bends to that, faster and faster up to 200 a frame. Its TracerHitFx where it arrives */
bool flyTracer(const TracerLook &L, Streak &s, const Object *obj, UnsignedInt clientFrame)
{
	if (clientFrame >= s.until)
		return false;
	bool there;
	if (s.home[0] * s.home[0] + s.home[1] * s.home[1] + s.home[2] * s.home[2] <= 0.0001f)
	{
		float past = 0.0f;
		for (int k = 0; k < 3; ++k)
		{
			s.pos[k] += s.dir[k] * s.speed;
			s.tail[k] += s.dir[k] * s.speed;
			past += (s.pos[k] - s.to[k]) * s.dir[k];
		}
		there = past >= 0.0f;
	}
	else
	{
		const Vector3 p(s.pos[0], s.pos[1], s.pos[2]), way = Vector3(s.home[0], s.home[1], s.home[2]) - p, dir = unitOf(way);
		const float left = lengthOf(way), old = left * 0.004f;
		const float fast = std::min(200.0f, (1.0f - old) * 10.0f + s.speed);
		there = fast > left;
		if (there)
			memcpy(s.to, s.home, sizeof(s.to));
		else
			for (int k = 0; k < 3; ++k)
			{
				s.tail[k] = p[k];
				s.pos[k] = p[k] + (s.dir[k] * old + dir[k] * (1.0f - old)) * fast;
			}
	}
	if (there && L.hitFX)
	{
		RA3Particles::HouseColorScope house((int)((unsigned)obj->getIndicatorColor() & 0xFFFFFFu));
		const Coord3D at = {s.to[0], s.to[1], s.to[2]}, way = {s.to[0] - s.from[0], s.to[1] - s.from[1], 0.0f};
		RA3Particles::playFXList(L.hitFX, xformAtDir(at, way), 0, s.from);
	}
	return !there;
}

//-------------------------------------------------------------------------------------------------
/// (5F4960: the tracers in flight first, then the emitters) its client frames since the last time
void stepTracers(TracerRuntime &r, const RA3ModelDrawModuleData *data, const Drawable *draw, const Object *obj, DWORD tick)
{
	r.clock += r.lastTick ? std::min(0.25f, (tick - r.lastTick) / 1000.0f) * CLIENT_FPS : 1.0f;
	r.lastTick = tick;
	for (; r.clock >= 1.0f; r.clock -= 1.0f)
	{
		const UnsignedInt frame = ++r.clientFrame;
		const bool before = r.emitting;
		aimTracer(r, data, draw, obj, frame);
		if (before && !r.emitting)
			--s_emitters;
		size_t keep = 0;
		for (size_t i = 0; i < r.streaks.size(); ++i)
		{
			if (flyTracer(r.look, r.streaks[i], obj, frame))
				r.streaks[keep++] = r.streaks[i];
			else
				--s_streaks;
		}
		r.streaks.resize(keep);
		if (r.emitting && frame >= r.until)
		{
			r.emitting = false;
			--s_emitters;
		}
		if (r.emitting)
			emitTracers(r, obj, frame);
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
	if (const TracerRuntime *r = static_cast<TracerRuntime *>(m_state))
	{
		if (tracerEmitterOn())
		{
			s_emitters -= r->emitting ? 1 : 0;
			s_streaks -= (unsigned)r->streaks.size();
		}
	}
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
		const bool emitters = tracerEmitterOn();
		if (emitters)
			stepTracers(r, d->getRA3ModelDrawModuleData(), draw, obj, tick);
		else if (!stepOld(r, d->getRA3ModelDrawModuleData(), draw, obj, now, tick))
			continue;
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
			if (!emitters && back <= 0.5f)
				continue;
			const float tail[3] = {emitters ? s.tail[0] : s.pos[0] - s.dir[0] * back, emitters ? s.tail[1] : s.pos[1] - s.dir[1] * back,
			                       emitters ? s.tail[2] : s.pos[2] - s.dir[2] * back};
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
