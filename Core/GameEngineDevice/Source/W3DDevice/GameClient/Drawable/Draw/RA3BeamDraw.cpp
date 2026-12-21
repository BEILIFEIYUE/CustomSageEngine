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

// RA3BeamDraw.cpp -- see RA3BeamDraw.h.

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
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "W3DDevice/GameClient/Module/RA3BeamDraw.h"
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

namespace
{
RA3LaserDraw *s_firstLaser = nullptr;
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
	const Int barrel = firstOnly || !draw ? 0 : draw->getLastFiredBarrel(wslot);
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

struct ShaderFloat
{
	std::string name;
	float values[4] = {0, 0, 0, 0};
	unsigned count = 0;
	bool isDefine = false;
};

struct LaserLook
{
	std::string moduleId;
	bool valid = false;             // with the statuses it starts with
	bool isUprising = false;        // Uprising GameObject draw (1:1 RAU 1.0 E2 sweep & status rules)
	StatusRule rule;                // (test4) W3DLaserDraw ObjectStatusValidation (0x00889B10)
	StatusRule stateRule;           // RAU 1.0 E2: LaserState ObjectStatusValidation (0x007CE360 / 0x007CE4E0)
	Int laserStateId = 0;
	std::string effect = "Laser";
	std::string techniqueName;
	Int techniqueIndex = 0;
	bool useDistortionShader = false;
	float width = 5;
	float uTile[2] = {1, 1}, vTile[2] = {1, 1}, uScroll[2] = {0, 0}, vScroll[2] = {0, 0};
	int numFrames[2] = {1, 1};
	float frameRate[2] = {30.0f, 30.0f};
	float fadeIn = 0, fadeOut = 0;          // seconds
	const Sage::Asset *texture[2] = {nullptr, nullptr};
	std::vector<ShaderFloat> floats;        // the FXShader's Float/Int/Bool constants (ColorEmissive...)
	// the LaserState of that id
	std::string originBone;
	std::vector<const RA3Particles::Template *> endSystems, startSystems;
	// (R10.18, the user's issue 23) a ConvergingLaserState: lit by itself while the object shows its ModelConditions,
	// for Lifetime; its end goes from Radius off the target (at ConvergingAngle from the line to it, turning by
	// AngleRotation) to the target
	bool converging = false;
	ModelConditionFlags conditions;
	float radius = 0, angle = 0, rotation = 0, lifetime = 0;    // angles in radians, the lifetime in seconds
	// (2026-10-28) WeaponSlotID (the Javelin soldier's): lit all the time the object attacks with a weapon that has an
	// ActivateLaserNugget of this id (its lock-on), not only for the nugget's Lifetime at each shot
	Int weaponSlotId = -1;
	// (2026-10-29, test4) a SweepingLaserState (the Terror Drone's arc): its end goes round within Radius of the target, and
	// its SweepFXList (the blue sparks, FX_SOV_ElectroRay) goes off there every SweepFXTimeout
	bool sweeping = false;
	float sweepRadius = 0, sweepTimeout = 0;    // the timeout in seconds
	float sweepAngle = 0;                       // Uprising SWEEP_FROM_SOURCE_ON_ANGLE angle (radians)
	uint32_t sweepOptions = 1;                  // SweepingLaserOptions: 1=HORIZONTAL, 2=VERTICAL, 4=MOVE_BACK_AND_FORTH, 8=FROM_SOURCE_ON_ANGLE
	uint32_t sweepFX = 0;                       // the FXList's instance id
	// Uprising / RA3 W3DStreamDraw / StreamDraw (Desolator toxin stream: Stream.fx parabolic 3D tube)
	bool isStream = false;
	bool streamAdditive = false;
	float streamVelocity = 100.0f;
	float streamArcHeight = 0.0625f;
	float streamUVWorldSize = 100.0f;
	int streamTubeSides = 4;
	int streamMaxSegments = 16;
	float streamTubeRadius = 1.5f;
	float streamOffsetMult = 1.0f;
	uint32_t streamHitFX = 0;
	bool hasEndOffset = false;
	float endOffset[3] = {0.0f, 0.0f, 0.0f};
};

struct Beam
{
	bool on = false;
	bool systemsMade = false;
	bool hitFXPlayed = false;
	bool hasPrevFrom = false;
	Coord3D prevFrom = {0, 0, 0};
	float streamOffset[3] = {0, 0, 0};
	WeaponSlotType wslot = PRIMARY_WEAPON;
	ObjectID victim = INVALID_ID;
	Coord3D target;
	UnsignedInt start = 0, end = 0;         // logic frames
	Real overShoot = 0;
	Real widthScalar = 1.0f;                // Retail 0x008E8CE0: LaserStateModule+120 m_laserWidthScalar (PrematureDischargeSpecialPower)
	bool converging = false;                // (R10.18) a ConvergingLaserState's
	UnsignedInt convergeFrames = 0;         // (2026-10-29) its turn onto the target: Lifetime (logic frames)
	std::vector<RA3Particles::SystemId> endSystems, startSystems;
	UnsignedInt nextSweepFX = 0;            // (test4) a sweeping one's next SweepFXList, a logic frame
	bool sweepBack = false;                 // (IDA round 9, 9.5.1) a sweeping one's way across this time (at random)
	bool hasSweepLine = false;              // RAU 1.0 E2 (0x007A7BC0): world-space sweepStart/sweepEnd frozen at activation
	Coord3D sweepStart = {0, 0, 0};         // SweepingLaserStateModule +164..172
	Coord3D sweepEnd = {0, 0, 0};           // SweepingLaserStateModule +176..184
	std::string targetBone;                 // Retail 0x747810 -> 0x725D90 PreferredTargetBone (e.g. FX_WeaponA)
	bool hasLocalTarget = false;            // Retail 0x77C3C0 -> 0x6FEDD0 Float_xform3 victim-local aim point
	Coord3D localTarget = {0, 0, 0};
};

bool laserTargetBoneOrderingOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

void resolveBeamVictimTarget(const Beam &b, const Object *victim, const Coord3D *from, Coord3D &to)
{
	if (!victim)
		return;
	if (laserTargetBoneOrderingOn())
	{
		if (!b.targetBone.empty())
		{
			Matrix3D bm;
			if (victim->getDrawable() && RA3ModelDraw::boneWorld(victim->getDrawable(), b.targetBone.c_str(), bm))
			{
				to.x = bm.Get_X_Translation();
				to.y = bm.Get_Y_Translation();
				to.z = bm.Get_Z_Translation();
				return;
			}
			if (victim->getSingleLogicalBonePosition(b.targetBone.c_str(), &to, nullptr))
				return;
		}
		if (b.hasLocalTarget)
		{
			const Matrix3D *tm = victim->getTransformMatrix();
			Vector3 w;
			Matrix3D::Transform_Vector(*tm, Vector3(b.localTarget.x, b.localTarget.y, b.localTarget.z), &w);
			to.x = w.X;
			to.y = w.Y;
			to.z = w.Z;
			return;
		}
	}
	const GeometryInfo &geom = victim->getGeometryInfo();
	geom.getCenterPosition(*victim->getPosition(), to);
	// OpenCNC (Soviet Playtest-20 S3): when no TargetBone or LocalTarget was provided (e.g. Apocalypse Magnetic Harpoon beam on
	// structures/vehicles), project the laser impact point onto the outer front hull surface facing `from` so LaserEndParticleSystem
	// (Sov_Apoc_TB_End/End02/End03/Light/EndDust/Glow) renders visibly on the target armor instead of buried inside opaque meshes!
	const char *apocOld = GGC_LOGIC_ENV("GGC_RA3_APOC_HARPOON_REWRITE_OLD");
	if (from != nullptr && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
	    !(apocOld != nullptr && apocOld[0] == '1'))
	{
		const Real dx = from->x - to.x, dy = from->y - to.y;
		const Real flat = sqrtf(dx * dx + dy * dy);
		Real r = 0.0f;
		if (geom.getGeomType() == GEOMETRY_BOX)
		{
			const Real ux = flat > 1e-3f ? dx / flat : 1.0f, uy = flat > 1e-3f ? dy / flat : 0.0f;
			const Real c = Cos(victim->getOrientation()), sn = Sin(victim->getOrientation());
			const Real lx = fabsf(ux * c + uy * sn);
			const Real ly = fabsf(-ux * sn + uy * c);
			const Real tx = lx > 1e-4f ? geom.getMajorRadius() / lx : 1e9f;
			const Real ty = ly > 1e-4f ? geom.getMinorRadius() / ly : 1e9f;
			r = (tx < ty ? tx : ty);
		}
		else
		{
			r = geom.getMajorRadius();
		}
		if (flat > r && r > 1.0f)
		{
			const Real push = r * 0.92f;
			to.x += (dx / flat) * push;
			to.y += (dy / flat) * push;
		}
	}
}

struct LaserRuntime
{
	bool resolved = false;
	bool conditionsShown = false;           // (R10.18) a converging one: the object showed its conditions last frame
	LaserLook look;
	std::vector<Beam> beams;    // a weapon's one; a Prism node's several (RA3ScatterUpdate)
};

void readLaser(const RA3ModelDrawModuleData *d, LaserLook &look)
{
	look.isUprising = isUprisingDraw(d->m_gameObject);
	Sage::ScopedGame sg(look.isUprising ? Sage::Game::Uprising : Sage::currentGame());
	const Sage::Asset *go = nullptr;
	const Sage::TokenObject m = drawModuleOf(d, go);
	if (!m.valid())
		return;
	look.moduleId = m.getString("Tag");
	if (look.moduleId.empty())
		look.moduleId = m.getString("id");
	look.valid = statusAllows(Sage::TokenObject::root(*go), m);
	readRule(m, look.rule);
	look.isStream = m.isType("W3DStreamDraw") || m.isType("StreamDraw");
	look.useDistortionShader = m.getBool("UseDistortionShader", false);
	look.laserStateId = m.getInt(look.isStream ? "StreamStateID" : "LaserStateID", 0);
	look.weaponSlotId = m.has("WeaponSlotID") ? m.getInt("WeaponSlotID", -1) : -1;
	look.width = m.getFloat("LaserWidth", 5);
	if (look.isStream)
	{
		look.effect = "Stream";
		look.streamVelocity = m.getFloat("Velocity", 100.0f);
		look.streamArcHeight = m.getFloat("ArcHeightFactor", 0.0625f);
		look.streamUVWorldSize = m.getFloat("UVWorldSize", 100.0f);
		look.streamTubeSides = std::max(3, std::min(24, (int)m.getInt("NumTubeSides", 4)));
		look.streamMaxSegments = std::max(4, std::min(64, (int)m.getInt("MaxSegments", (int)m.getInt("NumSegments", 16))));
		look.streamTubeRadius = std::max(0.25f, m.getFloat("TubeRadius", 1.5f));
		look.streamOffsetMult = m.getFloat("OffsetMult", 1.0f);
		if (const Sage::Asset *hfx = referenceOf(m, "HitFx", "FXList"))
			look.streamHitFX = hfx->instanceId;
		const Sage::TokenObject ps = m.object("ParticleSystems");
		if (ps.valid())
			particleList(ps, "ParticleSys", look.endSystems);
		else
			particleList(m, "ParticleSys", look.endSystems);
	}
	static const char *const TILE[2][6] = {
		{"Texture1_UTile", "Texture1_VTile", "Texture1_UScrollRate", "Texture1_VScrollRate", "Texture1_NumFrames", "Texture1_FrameRate"},
		{"Texture2_UTile", "Texture2_VTile", "Texture2_UScrollRate", "Texture2_VScrollRate", "Texture2_NumFrames", "Texture2_FrameRate"}};
	for (int k = 0; k < 2; ++k)
	{
		look.uTile[k] = m.getFloat(TILE[k][0], 1);
		look.vTile[k] = m.getFloat(TILE[k][1], 1);
		look.uScroll[k] = m.getFloat(TILE[k][2], 0);
		look.vScroll[k] = m.getFloat(TILE[k][3], 0);
		look.numFrames[k] = std::max(1, (int)m.getInt(TILE[k][4], 1));
		look.frameRate[k] = m.getFloat(TILE[k][5], 30.0f);
	}
	look.fadeIn = m.getFloat("FadeInTime", 0);
	look.fadeOut = m.getFloat("FadeOutTime", 0);
	// the material: Laser.fx / Stream.fx with its textures and constants
	const Sage::TokenObject fx = m.object("FXShader");
	if (fx.valid())
	{
		look.techniqueName = fx.getString("TechniqueName");
		look.techniqueIndex = (Int)fx.getInt("TechniqueIndex", 0);
		if (look.isStream)
			look.streamAdditive = (look.techniqueIndex & 1) != 0;
		std::string shader = fx.getString("ShaderName");
		const size_t dot = shader.rfind('.');
		if (dot != std::string::npos)
			shader = shader.substr(0, dot);
		if (!shader.empty())
			look.effect = shader;
		std::vector<Sage::TokenObject> constants = fx.list("Constants");
		if (constants.empty())
		{
			const Sage::TokenObject cs = fx.object("Constants");
			for (const char *kind : {"Texture", "Float", "Int", "Bool"})
				for (const Sage::TokenObject &c : cs.list(kind))
					constants.push_back(c);
		}
		for (const Sage::TokenObject &c : constants)
		{
			const std::string name = c.getString("Name");
			if (c.isType("FXShaderConstantTexture"))
			{
				const Sage::Asset *t = referenceOf(c, "Value", "Texture");
				if (!t)
					for (uint32_t off : c.valueList("Value"))
						if ((t = c.asset()->reference(off)) != nullptr)
							break;
				if (name == "Texture1")
					look.texture[0] = t;
				else if (name == "Texture2")
					look.texture[1] = t;
			}
			else if (c.isType("FXShaderConstantFloat"))
			{
				ShaderFloat f;
				f.name = name;
				for (uint32_t off : c.valueList("Value"))
					if (f.count < 4)
						f.values[f.count++] = c.floatAt(off);
				if (!f.count && c.has("Value"))
					f.values[f.count++] = c.getFloat("Value");
				if (f.count)
					look.floats.push_back(f);
			}
			else if (c.isType("FXShaderConstantInt"))
			{
				ShaderFloat f;
				f.name = name;
				f.isDefine = true;
				if (c.has("Value"))
				{
					f.values[f.count++] = (float)c.getInt("Value", 0);
					look.floats.push_back(f);
				}
			}
			else if (c.isType("FXShaderConstantBool"))
			{
				ShaderFloat f;
				f.name = name;
				f.isDefine = true;
				if (c.has("Value"))
				{
					f.values[f.count++] = c.getBool("Value", false) ? 1.0f : 0.0f;
					look.floats.push_back(f);
				}
			}
		}
	}
	// the LaserState / StreamState of the same id: where the beam starts, what burns at its ends
	for (const Sage::TokenObject &b : Sage::TokenObject::root(*go).list("Behaviors"))
	{
		if (look.isStream)
		{
			if (!(b.isType("StreamState") || b.isType("StreamStateModule")) || b.getInt("StreamId", 0) != look.laserStateId)
				continue;
			look.originBone = nameOrHash(b, "OriginBoneName");
			if (!look.streamHitFX)
				if (const Sage::Asset *hfx = referenceOf(b, "HitFx", "FXList"))
					look.streamHitFX = hfx->instanceId;
			break;
		}
		if (!(b.isType("LaserState") || b.isType("ConvergingLaserState") || b.isType("SweepingLaserState")) ||
		    b.getInt("LaserId", 0) != look.laserStateId)
			continue;
		look.originBone = nameOrHash(b, "OriginBoneName");
		const Sage::TokenObject eo = b.object("EndOffset");
		if (eo.valid())
		{
			look.endOffset[0] = eo.getFloat("x", 0.0f);
			look.endOffset[1] = eo.getFloat("y", 0.0f);
			look.endOffset[2] = eo.getFloat("z", 0.0f);
			look.hasEndOffset = (look.endOffset[0] != 0.0f || look.endOffset[1] != 0.0f || look.endOffset[2] != 0.0f);
		}
		if (look.isUprising)
			readRule(b, look.stateRule);
		particleList(b, "LaserEndParticleSystem", look.endSystems);
		particleList(b, "LaserStartParticleSystem", look.startSystems);
		if (b.isType("SweepingLaserState"))
		{
			look.sweeping = true;
			look.sweepRadius = b.getFloat("Radius", 10);
			look.sweepAngle = b.getFloat("Angle", 0);
			look.sweepTimeout = b.getFloat("SweepFXTimeout", 0);
			const std::vector<uint32_t> optBits = b.getFlags("SweepingLaserOptions", 1);
			look.sweepOptions = !optBits.empty() && optBits[0] != 0 ? optBits[0] : 5u; // default HORIZONTAL | BACK_AND_FORTH if unset
			if (const Sage::Asset *fx = referenceOf(b, "SweepFXList", "FXList"))
				look.sweepFX = fx->instanceId;
		}
		if (b.isType("ConvergingLaserState"))
		{
			look.converging = true;
			look.radius = b.getFloat("Radius");
			look.angle = b.getFloat("ConvergingAngle");
			look.rotation = b.getFloat("AngleRotation");
			look.lifetime = b.getFloat("Lifetime", 1);
			const std::vector<uint32_t> bits = b.getFlags("ModelConditions", Sage::ModelConditionWords);
			for (const Sage::EnumName *e = Sage::ModelConditionNames; e->name; ++e)
				if (e->value >= 0 && (unsigned)e->value / 32 < bits.size() && (bits[e->value / 32] >> (e->value % 32)) & 1)
				{
					const Int bit = ModelConditionFlags::getSingleBitFromName(e->name);
					if (bit >= 0)
						look.conditions.set(bit);
				}
		}
		break;
	}
	// GGC_RA3_TEXTURE_DUMP=<folder>: the beams' textures written there as .dds (to look at them)
	if (const char *dir = getenv("GGC_RA3_TEXTURE_DUMP"))
		for (const Sage::Asset *t : look.texture)
		{
			const uint8_t *dds = nullptr;
			uint32_t size = 0;
			if (t && Sage::textureDDS(*t, dds, size))
			{
				const std::string path = std::string(dir) + "/" + t->instanceName() + ".dds";
				if (FILE *f = fopen(path.c_str(), "wb"))
				{
					fwrite(dds, 1, size, f);
					fclose(f);
				}
			}
		}
	if (logBeams())
	{
		for (const ShaderFloat &f : look.floats)
			fprintf(stderr, "[ra3beams]   %s = %g %g %g %g (%u)\n", f.name.c_str(), f.values[0], f.values[1], f.values[2], f.values[3], f.count);
		fprintf(stderr, "[ra3beams] %s/%d: laser %d%s, %s, width %.0f, textures %s %s, %u floats, origin %s, %u end systems, %u start systems\n",
		        go->instanceName(), d->m_drawModule, look.laserStateId, look.valid ? "" : " (not with the statuses it starts with)", look.effect.c_str(), look.width,
		        look.texture[0] ? look.texture[0]->instanceName() : "-", look.texture[1] ? look.texture[1]->instanceName() : "-",
		        (unsigned)look.floats.size(), look.originBone.empty() ? "(weapon bone)" : look.originBone.c_str(),
		        (unsigned)look.endSystems.size(), (unsigned)look.startSystems.size());
		fflush(stderr);
	}
}

/// (2026-10-28) whether an engine weapon (RA3_<WeaponTemplate>) has an ActivateLaserNugget of that id
bool weaponLights(const WeaponTemplate *w, Int laserId)
{
	if (!w || !TheSageAssetManager)
		return false;
	static std::map<std::pair<const WeaponTemplate *, Int>, bool> known;
	const auto key = std::make_pair(w, laserId);
	const auto it = known.find(key);
	if (it != known.end())
		return it->second;
	bool lights = false;
	SageAssetManager *mgr = SageAssetManager::forEngineName(w->getName().str());
	Sage::ScopedGame sg(mgr ? mgr->game() : Sage::currentGame());
	const char *raw = Sage::stripDefinitionPrefix(w->getName().str());
	const Sage::Asset *a = mgr ? mgr->find("WeaponTemplate", raw) : nullptr;
	if (!a && mgr)
	{
		std::string name = w->getName().str();
		const size_t bar = name.find('_');
		if (bar != std::string::npos)
			a = mgr->find("WeaponTemplate", name.substr(bar + 1).c_str());
	}
	if (a)
		for (const Sage::TokenObject &n : Sage::TokenObject::root(*a).list("Nuggets"))
			if ((n.isType("ActivateLaserNugget") && n.getInt("LaserId", 0) == laserId) ||
			    (n.isType("ActivateStreamNugget") && n.getInt("StreamId", 0) == laserId))
				lights = true;
	known[key] = lights;
	return lights;
}

void stopBeamSystems(Beam &b)
{
	for (RA3Particles::SystemId id : b.endSystems)
		RA3Particles::stop(id);
	for (RA3Particles::SystemId id : b.startSystems)
		RA3Particles::stop(id);
	b.endSystems.clear();
	b.startSystems.clear();
	b.systemsMade = false;
}

struct LaserVertex
{
	float position[3];
	float uv0[2];
	float uv1[2];
	float opacity;
};

struct StreamVertex
{
	float position[3];
	float uv[2];
	float normal[3];
};

bool drawStream(const LaserLook &look, const float from[3], const float to[3], const float midOffset[3], float age, const RA3Render::View &view)
{
	RA3Render::EffectDraw fx;
	const char *tech = look.streamAdditive ? "Additive" : "Multiply";
	const char *techM = look.streamAdditive ? "Additive_M" : "Multiply_M";
	const bool begun = (!look.techniqueName.empty() && fx.begin(look.effect.c_str(), look.techniqueName.c_str(), view)) ||
	                   fx.begin(look.effect.c_str(), tech, view) ||
	                   fx.begin(look.effect.c_str(), techM, view);
	if (!begun)
		return false;
	fx.setMatrix("World", RA3Render::Mat::identity(), 3);
	const float scrollTime = -age * (look.streamVelocity / std::max(1.0f, look.streamUVWorldSize));
	fx.set("Time", &scrollTime, 1);
	for (const ShaderFloat &f : look.floats)
	{
		if (f.isDefine)
			fx.define(f.name.c_str(), f.values[0]);
		fx.set(f.name.c_str(), f.values, f.count);
	}
	for (int k = 0; k < 2; ++k)
		if (look.texture[k])
			fx.texture(k == 0 ? "Texture1" : "Texture2", RA3Render::assetTexture(look.texture[k]));
	const float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
	const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
	if (dist < 1e-3f)
		return false;
	const float arcPeak = dist * look.streamArcHeight * 4.0f;
	const int segs = std::max(4, std::min(64, look.streamMaxSegments));
	const int sides = std::max(3, std::min(24, look.streamTubeSides));
	const int ringVerts = sides + 1;
	static std::vector<StreamVertex> verts;
	static std::vector<uint16_t> inds;
	verts.resize((size_t)(segs + 1) * (size_t)ringVerts);
	inds.resize((size_t)segs * (size_t)sides * 6u);
	float accumLen = 0.0f;
	float prevPt[3] = {from[0], from[1], from[2]};
	const float bowX = midOffset ? midOffset[0] * 4.0f : 0.0f;
	const float bowY = midOffset ? midOffset[1] * 4.0f : 0.0f;
	const float bowZ = arcPeak + (midOffset ? midOffset[2] * 4.0f : 0.0f);
	for (int i = 0; i <= segs; ++i)
	{
		const float s = (float)i / (float)segs;
		const float arch = s * (1.0f - s);
		const float pt[3] = {
			from[0] + dx * s + bowX * arch,
			from[1] + dy * s + bowY * arch,
			from[2] + dz * s + bowZ * arch
		};
		if (i > 0)
		{
			const float sx = pt[0] - prevPt[0], sy = pt[1] - prevPt[1], sz = pt[2] - prevPt[2];
			accumLen += sqrtf(sx * sx + sy * sy + sz * sz);
			prevPt[0] = pt[0];
			prevPt[1] = pt[1];
			prevPt[2] = pt[2];
		}
		float tx = dx + bowX * (1.0f - 2.0f * s), ty = dy + bowY * (1.0f - 2.0f * s), tz = dz + bowZ * (1.0f - 2.0f * s);
		float tlen = sqrtf(tx * tx + ty * ty + tz * tz);
		if (tlen < 1e-5f)
		{
			tx = 1.0f;
			ty = 0.0f;
			tz = 0.0f;
			tlen = 1.0f;
		}
		tx /= tlen;
		ty /= tlen;
		tz /= tlen;
		// Orthonormal basis (bx, by, bz) and (nx, ny, nz) perpendicular to tangent
		float ux = 0.0f, uy = 0.0f, uz = 1.0f;
		if (fabsf(tz) > 0.95f)
		{
			ux = 1.0f;
			uz = 0.0f;
		}
		float bx = ty * uz - tz * uy, by = tz * ux - tx * uz, bz = tx * uy - ty * ux;
		float blen = sqrtf(bx * bx + by * by + bz * bz);
		if (blen < 1e-5f)
			blen = 1.0f;
		bx /= blen;
		by /= blen;
		bz /= blen;
		const float nx = by * tz - bz * ty, ny = bz * tx - bx * tz, nz = bx * ty - by * tx;
		// Taper slightly near muzzle so the stream emerges cleanly from FX_Squirt_01
		const float rad = look.streamTubeRadius * (0.35f + 0.65f * std::min(1.0f, s * 4.0f));
		const float uCoord = accumLen / std::max(1.0f, look.streamUVWorldSize);
		for (int j = 0; j <= sides; ++j)
		{
			const float ang = (2.0f * 3.14159265f * (float)(j % sides)) / (float)sides;
			const float ca = cosf(ang), sa = sinf(ang);
			const float rnx = bx * ca + nx * sa;
			const float rny = by * ca + ny * sa;
			const float rnz = bz * ca + nz * sa;
			StreamVertex &sv = verts[(size_t)i * (size_t)ringVerts + (size_t)j];
			sv.position[0] = pt[0] + rnx * rad;
			sv.position[1] = pt[1] + rny * rad;
			sv.position[2] = pt[2] + rnz * rad;
			sv.uv[0] = uCoord;
			sv.uv[1] = (float)j / (float)sides;
			sv.normal[0] = rnx;
			sv.normal[1] = rny;
			sv.normal[2] = rnz;
		}
	}
	size_t idx = 0;
	for (int i = 0; i < segs; ++i)
	{
		for (int j = 0; j < sides; ++j)
		{
			const uint16_t a = (uint16_t)(i * ringVerts + j);
			const uint16_t b = (uint16_t)(a + 1);
			const uint16_t c = (uint16_t)((i + 1) * ringVerts + j);
			const uint16_t d = (uint16_t)(c + 1);
			inds[idx++] = a;
			inds[idx++] = c;
			inds[idx++] = b;
			inds[idx++] = b;
			inds[idx++] = c;
			inds[idx++] = d;
		}
	}
	static const RA3Render::Attribute STREAM_ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(StreamVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(StreamVertex, uv)},
		{"NORMAL0", VK8_ATTR_FLOAT3, offsetof(StreamVertex, normal)},
	};
	return fx.drawClient(STREAM_ATTRIBUTES, 3, sizeof(StreamVertex), verts.data(), (unsigned)verts.size(),
	                     inds.data(), (unsigned)inds.size(), 2);
}

/// `age`: seconds since the beam lit; its textures scroll from there (U is clamped: an offset from the
/// start of the game would leave the strip at the texture's edge)
bool drawBeam(const LaserLook &look, const float from[3], const float to[3], const float *streamOffset, float opacity, float age, const RA3Render::View &view, float widthScalar = 1.0f)
{
	if (look.isStream)
		return drawStream(look, from, to, streamOffset, age, view);
	RA3Render::EffectDraw fx;
	const bool begun = (!look.techniqueName.empty() && fx.begin(look.effect.c_str(), look.techniqueName.c_str(), view)) ||
	                   fx.begin(look.effect.c_str(), "Default", view) ||
	                   fx.begin(look.effect.c_str(), "Default_M", view);
	if (!begun)
		return false;
	fx.setMatrix("World", RA3Render::Mat::identity(), 4);
	fx.setMatrix("WorldViewProjection", view.viewProj, 4);
	for (const ShaderFloat &f : look.floats)
	{
		if (f.isDefine)
			fx.define(f.name.c_str(), f.values[0]);
		fx.set(f.name.c_str(), f.values, f.count);
	}
	for (int k = 0; k < 2; ++k)
		if (look.texture[k])
			fx.texture(k == 0 ? "Texture1" : "Texture2", RA3Render::assetTexture(look.texture[k]));
	float corners[4][3];
	stripCorners(from, to, look.width * widthScalar, view.eye, corners);
	const float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
	const float length = sqrtf(dx * dx + dy * dy + dz * dz);
	// across the beam: 0 .. UTile (clamped); along it: VTile repeats every 100 units; both scrolling. (2026-10-30, test6
	// and the user's second look) V runs the other way along the beam: it goes down from the shooter to the target, and
	// a positive ScrollRate (adding with time) moves the texture toward the target with its sharp edge in front (the
	// Hydrofoil's scrambler: the mask's band cut off at its head, fading at its tail, as the original's). Before
	// (GGC_RA3_LASER_SCROLL_OLD=1) V went up from the shooter and the texture ran back to it; dd034bd0a turned the
	// scroll only, which ran it the right way but back to front
	static const bool scrollOld = getenv("GGC_RA3_LASER_SCROLL_OLD") && getenv("GGC_RA3_LASER_SCROLL_OLD")[0] == '1';
	const float alongSign = scrollOld ? 1.0f : -1.0f;
	float frameBase[2] = {0.0f, 0.0f};
	float frameScale[2] = {1.0f, 1.0f};
	for (int k = 0; k < 2; ++k)
		if (look.numFrames[k] > 1)
		{
			const int nf = look.numFrames[k];
			const int curFrame = std::max(0, (int)(age * std::max(0.0f, look.frameRate[k]))) % nf;
			frameScale[k] = 1.0f / (float)nf;
			frameBase[k] = (float)curFrame * frameScale[k];
		}
	const char *laserUvOld = GGC_LOGIC_ENV("GGC_RA3_ANIM_FIRSTMATCH_LASER_UV_OLD");
	const bool retailLaserV = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(laserUvOld != nullptr && laserUvOld[0] == '1');
	LaserVertex v[4];
	for (int c = 0; c < 4; ++c)
	{
		memcpy(v[c].position, corners[c], sizeof(v[c].position));
		const float across = c == 0 || c == 3 ? 0.0f : 1.0f;
		v[c].uv0[0] = frameBase[0] + (across * look.uTile[0] + look.uScroll[0] * age) * frameScale[0];
		v[c].uv1[0] = frameBase[1] + (across * look.uTile[1] + look.uScroll[1] * age) * frameScale[1];
		if (retailLaserV)
		{
			// IDA 0x005CC400 (W3DLaserManager::fillVertexBuffer): V spans [vTile + vScroll*age -> vScroll*age]
			// independent of beam world length so pulse/core overlays never sample random spots on short/medium shots.
			v[c].uv0[1] = (c < 2 ? look.vTile[0] : 0.0f) + look.vScroll[0] * age;
			v[c].uv1[1] = (c < 2 ? look.vTile[1] : 0.0f) + look.vScroll[1] * age;
		}
		else
		{
			const float along = alongSign * (c < 2 ? 0.0f : length / 100.0f);
			v[c].uv0[1] = along * look.vTile[0] + look.vScroll[0] * age;
			v[c].uv1[1] = along * look.vTile[1] + look.vScroll[1] * age;
		}
		v[c].opacity = opacity;
	}
	static const uint16_t QUAD[6] = {0, 1, 2, 0, 2, 3};
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(LaserVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(LaserVertex, uv0)},
		{"TEXCOORD1", VK8_ATTR_FLOAT2, offsetof(LaserVertex, uv1)},
		{"COLOR0", VK8_ATTR_FLOAT1, offsetof(LaserVertex, opacity)},
	};
	return fx.drawClient(ATTRIBUTES, 4, sizeof(LaserVertex), v, 4, QUAD, 6, 2);
}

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
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

bool resolveTracerTarget(const Object *obj, const Weapon *w, Coord3D &to, float &targetSweepRadius)
{
	targetSweepRadius = 8.0f;
	if (!obj || obj->isEffectivelyDead() || obj->isDestroyed())
		return false;
	if (obj->isDisabled() && !obj->isDisabledByType(DISABLED_HELD))
		return false;
	if (w && !w->ra3TargetLost())
	{
		const ObjectID aimedID = w->ra3AimedTargetID();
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
		const Int kind = ai->ra3SyncTarget(syncID, syncPos);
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
	if (w && (w->ra3MachineStateNow() == 2 || obj->testStatus(OBJECT_STATUS_IS_ATTACKING)))
	{
		Coord3D pt = {0.0f, 0.0f, 0.0f};
		if (w->ra3AimedTargetPoint(pt))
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
			        draw->getTemplate()->getName().str(), from.x, from.y, from.z, draw->getLastFiredBarrel(slot));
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
RA3LaserDraw::RA3LaserDraw( Thing *thing, const ModuleData *moduleData ) : DrawModule( thing, moduleData )
{
	m_obscured = FALSE;
	m_state = nullptr;
	m_prev = nullptr;
	m_next = s_firstLaser;
	if (s_firstLaser)
		s_firstLaser->m_prev = this;
	s_firstLaser = this;
}

//-------------------------------------------------------------------------------------------------
RA3LaserDraw::~RA3LaserDraw()
{
	if (LaserRuntime *r = static_cast<LaserRuntime *>(m_state))
	{
		for (Beam &b : r->beams)
			stopBeamSystems(b);
		delete r;
	}
	m_state = nullptr;
	if (m_prev)
		m_prev->m_next = m_next;
	else if (s_firstLaser == this)
		s_firstLaser = m_next;
	if (m_next)
		m_next->m_prev = m_prev;
}

//-------------------------------------------------------------------------------------------------
void RA3LaserDraw::doDrawModule(const Matrix3D *transformMtx)
{
}

//-------------------------------------------------------------------------------------------------
void RA3LaserDraw::activateLaser(Int laserId, WeaponSlotType wslot, ObjectID victim, const Coord3D& target, UnsignedInt frames, Real overShoot, Bool onlyIfInactive, const char* targetBone, const Coord3D* localTarget, Real widthScalar)
{
	if (!m_state)
		m_state = new LaserRuntime;
	LaserRuntime &r = *static_cast<LaserRuntime *>(m_state);
	if (!r.resolved)
	{
		r.resolved = true;
		readLaser(getRA3ModelDrawModuleData(), r.look);
	}
	const Object *owner = getDrawable() ? getDrawable()->getObject() : nullptr;
	static const bool rauCompatOld = getenv("GGC_RAU_COMPAT_OLD") && getenv("GGC_RAU_COMPAT_OLD")[0] == '1';
	const bool rauStrict = r.look.isUprising && !rauCompatOld;
	if (frames == 0 && laserId >= 0)
	{
		if (laserId == r.look.laserStateId)
		{
			for (Beam &old : r.beams)
				stopBeamSystems(old);
			r.beams.clear();
		}
		return;
	}
	// RAU 1.0 E2: ActivateLaserNugget::fire (0x007D7790) activates LaserState before OpenCNC Weapon::privateFireWeapon
	// calls ra3NoteFiring (Weapon.cpp:5003), so only LaserState's own stateRule enforces strictFiring here while
	// W3DLaserDraw::updateLaser (0x00889B10) enforces strictFiring in renderAll on every render frame.
	if (!statusNow(r.look.rule, r.look.valid, owner, false) ||
	    (rauStrict && !statusNow(r.look.stateRule, true, owner, true)) ||
	    (laserId >= 0 && laserId != r.look.laserStateId))
		return;
	// a weapon's beam (its LaserId) refreshes an active beam in place when already lit (unless OnlyIfInactive is true:
	// Uprising Cryo Legionnaire's 0.1s spray keeps a 1.9s sweep running to completion without extending end), or replaces
	// an expired one; a node's (-1: RA3ScatterUpdate, one to each target) appends
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	auto snapshotSweepLine = [&](Beam &bm)
	{
		if (!rauStrict || !r.look.sweeping || !owner)
			return;
		// RAU 1.0 E2: LaserStateModule::activate (0x007A7A00) sets m_sourcePos (+48..56) = owner->m_position
		// and m_targetPos (+60..68) = victim center or target; SweepingLaserStateModule::activate (0x007A7BC0)
		// computes and freezes m_sweepStart (+164..172) and m_sweepEnd (+176..184) in world space once at activation.
		const Coord3D srcPos = *owner->getPosition();
		Coord3D tgtPos = bm.target;
		if (const Object *vic = bm.victim != INVALID_ID ? TheGameLogic->findObjectByID(bm.victim) : nullptr)
			vic->getGeometryInfo().getCenterPosition(*vic->getPosition(), tgtPos);
		const float dx = tgtPos.x - srcPos.x, dy = tgtPos.y - srcPos.y, dz = tgtPos.z - srcPos.z;
		const float len = sqrtf(dx * dx + dy * dy + dz * dz);
		const float ux = len > 1e-4f ? dx / len : cosf(owner->getOrientation());
		const float uy = len > 1e-4f ? dy / len : sinf(owner->getOrientation());
		if ((r.look.sweepOptions & 2u) != 0)
		{
			// SWEEP_VERTICAL (0x007A7BC0 bit 2): target - dir2D*Radius -> target + dir2D*Radius
			bm.sweepStart = {tgtPos.x - ux * r.look.sweepRadius, tgtPos.y - uy * r.look.sweepRadius, tgtPos.z};
			bm.sweepEnd = {tgtPos.x + ux * r.look.sweepRadius, tgtPos.y + uy * r.look.sweepRadius, tgtPos.z};
		}
		else if ((r.look.sweepOptions & 1u) != 0)
		{
			// SWEEP_HORIZONTAL (0x007A7BC0 bit 1): target - perp*Radius -> target + perp*Radius, perp = (uy, -ux, 0)
			bm.sweepStart = {tgtPos.x - uy * r.look.sweepRadius, tgtPos.y + ux * r.look.sweepRadius, tgtPos.z};
			bm.sweepEnd = {tgtPos.x + uy * r.look.sweepRadius, tgtPos.y - ux * r.look.sweepRadius, tgtPos.z};
		}
		else
		{
			// SWEEP_FROM_SOURCE_ON_ANGLE (0x007A7BC0 else -> 0x006D79F0 getUnitDirectionVector2D):
			// unit facing vector scaled by Radius (+48) and rotated in 2D by Angle (+52) from owner->m_position.
			const float a = owner->getOrientation() + r.look.sweepAngle;
			bm.sweepStart = srcPos;
			bm.sweepEnd = {srcPos.x + cosf(a) * r.look.sweepRadius, srcPos.y + sinf(a) * r.look.sweepRadius, srcPos.z};
		}
		bm.hasSweepLine = true;
	};
	if (laserId >= 0)
	{
		const char *laserFrameOld = GGC_LOGIC_ENV("GGC_RA3_LASER_CLIENT_FRAME_OLD");
		const bool seamlessRenew = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(laserFrameOld != nullptr && laserFrameOld[0] == '1');
		if (!r.beams.empty() && r.beams.back().on &&
		    (seamlessRenew && !onlyIfInactive ? (now <= r.beams.back().end) : (now < r.beams.back().end)))
		{
			if (onlyIfInactive)
				return;
			Beam &b = r.beams.back();
			b.wslot = wslot;
			b.victim = victim;
			b.target = target;
			b.targetBone = targetBone ? targetBone : "";
			b.hasLocalTarget = localTarget != nullptr;
			if (localTarget)
				b.localTarget = *localTarget;
			b.end = now + (frames ? frames : 1);
			b.overShoot = overShoot;
			b.widthScalar = widthScalar;
			snapshotSweepLine(b);
			return;
		}
		for (Beam &old : r.beams)
			stopBeamSystems(old);
		r.beams.clear();
	}
	r.beams.push_back(Beam());
	Beam &b = r.beams.back();
	b.on = true;
	b.wslot = wslot;
	b.victim = victim;
	b.target = target;
	b.targetBone = targetBone ? targetBone : "";
	b.hasLocalTarget = localTarget != nullptr;
	if (localTarget)
		b.localTarget = *localTarget;
	b.start = now;
	b.end = b.start + (frames ? frames : 1);
	b.overShoot = overShoot;
	b.widthScalar = widthScalar;
	b.sweepBack = (r.look.sweepOptions & 4u) != 0 &&
	              ((((uint32_t)b.start * 2654435761u) ^ (owner ? (uint32_t)owner->getID() * 40503u : 0u)) >> 31 != 0);
	snapshotSweepLine(b);
	if (logBeams())
	{
		fprintf(stderr, "[ra3beams] laser %d of %s (slot %d) lit for %u frames to %.0f %.0f %.0f\n", laserId,
		        getDrawable() ? getDrawable()->getTemplate()->getName().str() : "?", (int)wslot, frames, target.x, target.y, target.z);
		fflush(stderr);
	}
}

Bool RA3LaserDraw::getActiveLaserTarget(Int laserId, Coord3D& outTarget) const
{
	const LaserRuntime *r = static_cast<const LaserRuntime *>(m_state);
	if (!r || !TheGameLogic)
		return FALSE;
	if (laserId >= 0 && r->look.laserStateId != laserId)
		return FALSE;
	const Object *owner = getDrawable() ? getDrawable()->getObject() : nullptr;
	static const bool rauCompatOld = getenv("GGC_RAU_COMPAT_OLD") && getenv("GGC_RAU_COMPAT_OLD")[0] == '1';
	const bool rauStrict = r->look.isUprising && !rauCompatOld;
	if (!statusNow(r->look.rule, r->look.valid, owner, rauStrict))
		return FALSE;
	const char *laserFrameOld = GGC_LOGIC_ENV("GGC_RA3_LASER_CLIENT_FRAME_OLD");
	const bool useClientFrame = TheGameClient != nullptr && TheGlobalData && TheGlobalData->m_ra3Only &&
		Pathfinder::ra3Rules4Game() && !(laserFrameOld != nullptr && laserFrameOld[0] == '1');
	const UnsignedInt now = useClientFrame ? TheGameClient->getFrame() : TheGameLogic->getFrame();
	for (const Beam &b : r->beams)
	{
		if (!b.on || now >= b.end)
			continue;
		Coord3D to = b.target;
		const Object *victim = b.victim != INVALID_ID ? TheGameLogic->findObjectByID(b.victim) : nullptr;
		if (victim)
			resolveBeamVictimTarget(b, victim, nullptr, to);
		outTarget = to;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3LaserDraw::renderAll(CameraClass *camera)
{
	if (!camera || !s_firstLaser || !RA3Render::ready() || !TheGameLogic)
		return;
	RA3Render::View view;
	bool viewMade = false;
	// OpenCNC (Empire Playtest-2 E2, IDA 0x00761D30 / 0x007C3A40 / 0x005CC400): GameLogic::update post-increments m_frame at the end of
	// each tick after setting TheGameClient->setFrame(now), so a 2-frame (0.1s) continuous beam like JapanAntiVehicleInfantryTech3LockDownGun
	// (shot at F=100 -> b.end=102, next shot due on logic tick 102) must test against TheGameClient->getFrame() (101 after tick 101) rather
	// than post-incremented TheGameLogic->getFrame() (already 102 before tick 102 runs), preventing 50%-duty-cycle 7.5 Hz strobe flicker.
	const char *laserFrameOld = GGC_LOGIC_ENV("GGC_RA3_LASER_CLIENT_FRAME_OLD");
	const bool useClientFrame = TheGameClient != nullptr && TheGlobalData && TheGlobalData->m_ra3Only &&
		Pathfinder::ra3Rules4Game() && !(laserFrameOld != nullptr && laserFrameOld[0] == '1');
	const UnsignedInt now = useClientFrame ? TheGameClient->getFrame() : TheGameLogic->getFrame();
	for (RA3LaserDraw *d = s_firstLaser; d; d = d->m_next)
	{
		// (R10.18) a converging beam lights by itself: read what it is first
		if (!d->m_state && d->getDrawable() && d->getDrawable()->getObject())
		{
			LaserRuntime *nr = new LaserRuntime;
			nr->resolved = true;
			readLaser(d->getRA3ModelDrawModuleData(), nr->look);
			d->m_state = nr;
		}
		LaserRuntime *r = static_cast<LaserRuntime *>(d->m_state);
		if (!r)
			continue;
		const Object *owner = d->getDrawable() ? d->getDrawable()->getObject() : nullptr;
		static const bool rauCompatOld = getenv("GGC_RAU_COMPAT_OLD") && getenv("GGC_RAU_COMPAT_OLD")[0] == '1';
		const bool rauStrict = r->look.isUprising && !rauCompatOld;
		const bool allowed = statusNow(r->look.rule, r->look.valid, owner, rauStrict);
		if (allowed && r->look.converging)
		{
			const Drawable *draw = d->getDrawable();
			const Object *obj = draw ? draw->getObject() : nullptr;
			const Bool shown = obj && r->look.conditions.any() &&
			                   draw->getDrawConditions().testSetAndClear(r->look.conditions, ModelConditionFlags());
			if (shown && !r->conditionsShown)
			{
				// at what it attacks
				const AIUpdateInterface *ai = obj->getAI();
				const Object *victim = ai ? ai->getCurrentVictim() : nullptr;
				const Coord3D *at = victim ? victim->getPosition() : ai ? ai->getCurrentVictimPos() : nullptr;
				if (at)
				{
					for (Beam &old : r->beams)
						stopBeamSystems(old);
					r->beams.clear();
					r->beams.push_back(Beam());
					Beam &b = r->beams.back();
					b.on = true;
					b.converging = true;
					b.wslot = PRIMARY_WEAPON;
					b.victim = victim ? victim->getID() : INVALID_ID;
					b.target = *at;
					b.start = now;
					b.convergeFrames = std::max(1u, (UnsignedInt)(r->look.lifetime * LOGICFRAMES_PER_SECOND + 0.5f));
					b.end = now + b.convergeFrames;
					if (logBeams())
					{
						fprintf(stderr, "[ra3beams] converging laser %d of %s lit for %.1f s at %.0f %.0f %.0f\n", r->look.laserStateId,
						        draw->getTemplate()->getName().str(), r->look.lifetime, at->x, at->y, at->z);
						fflush(stderr);
					}
				}
			}
			// (2026-10-29, test2 f7992-8043) turned onto the target over its Lifetime, it stays lit on it while the object
			// still shows its ModelConditions and while its shot still fires (the Athena's FIRING_OR_PREATTACK_A: 2 s aiming,
			// then the weapon's FiringDuration, 2 s; the engine's FIRING_A is only the frame of the shot), then fades out.
			// The original's red line until f8043; ours went at the end of the turn, f8006. GGC_RA3_CONVERGE_OLD=1: only for
			// its Lifetime, as before
			static const bool convergeOld = getenv("GGC_RA3_CONVERGE_OLD") && getenv("GGC_RA3_CONVERGE_OLD")[0] == '1';
			bool firing = false;
			if (obj)
				if (const Weapon *w = obj->getCurrentWeapon())
					firing = w->getLastShotFrame() > 0 && w->getTemplate()->getRA3FiringDuration() > 0 &&
					         now < w->getLastShotFrame() + w->getTemplate()->getRA3FiringDuration();
			if (logBeams() && r->look.laserStateId == 301 && (shown != r->conditionsShown || (firing && !shown)))
			{
				static UnsignedInt toldFiring = 0;
				if (shown != r->conditionsShown || toldFiring + 15 <= now)
				{
					toldFiring = now;
					fprintf(stderr, "[ra3beams] frame %u: converging laser %d of %s: its conditions %s%s\n", now, r->look.laserStateId,
					        draw->getTemplate()->getName().str(), shown ? "shown" : "gone", firing ? ", its shot still firing" : "");
					fflush(stderr);
				}
			}
			if (((shown && r->conditionsShown) || firing) && !convergeOld)
			{
				const UnsignedInt fade = (UnsignedInt)(r->look.fadeOut * LOGICFRAMES_PER_SECOND + 0.5f);
				for (Beam &b : r->beams)
					if (b.converging)
						b.end = std::max(b.end, now + 1 + fade);
			}
			r->conditionsShown = shown;
		}
		// (2026-10-28) a beam lit while the object attacks with a weapon that lights it (WeaponSlotID: the Javelin's
		// laser on what it locks on to, the original test2 f8248-8392, all the time it attacks the ground there)
		const bool rauStreamSlave = !(getenv("GGC_RAU_COMPAT_OLD") && getenv("GGC_RAU_COMPAT_OLD")[0] == '1') &&
			!(getenv("GGC_RAU_STREAM_SLAVE_OLD") && getenv("GGC_RAU_STREAM_SLAVE_OLD")[0] == '1');
		const bool laserRangeGate = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(getenv("GGC_RA3_MODEL_RECOIL_TREAD_FX_OLD") && getenv("GGC_RA3_MODEL_RECOIL_TREAD_FX_OLD")[0] == '1');
		// Retail LaserStateModule (0x7C3A40 / 0x7C3B30) only lights when activated by ActivateLaserNugget (or Sweeping/Converging);
		// never pre-light during PreAttackDelay (e.g. Javelin RadarLock 3.5s lock-on or Spectrum Tower 1.0s charge).
		if (!laserTargetBoneOrderingOn() && allowed && !r->look.converging && r->look.weaponSlotId >= 0 && !(r->look.isStream && rauStreamSlave))
		{
			const Drawable *draw = d->getDrawable();
			const Object *obj = draw ? draw->getObject() : nullptr;
			const AIUpdateInterface *ai = obj ? obj->getAI() : nullptr;
			WeaponSlotType slot = PRIMARY_WEAPON;
			const Weapon *w = obj ? obj->getCurrentWeapon(&slot) : nullptr;
			const Object *victim = ai ? ai->getCurrentVictim() : nullptr;
			const Coord3D *at = victim ? victim->getPosition() : ai ? ai->getCurrentVictimPos() : nullptr;
			bool mayLight = at && !obj->isEffectivelyDead() && obj->testStatus(OBJECT_STATUS_IS_ATTACKING) && w &&
			                weaponLights(w->getTemplate(), r->look.laserStateId);
			if (mayLight && laserRangeGate)
			{
				const bool slotMatch = (r->look.weaponSlotId <= 0) || ((Int)slot + 1 == r->look.weaponSlotId);
				const bool inRange = victim ? (w->isWithinAttackRange(obj, victim) != FALSE) : (w->isWithinAttackRange(obj, at) != FALSE);
				const ModelConditionFlags &dc = draw->getDrawConditions();
				const bool activeEngage =
					obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) ||
					dc.test(MODELCONDITION_PREATTACK_A) || dc.test(MODELCONDITION_PREATTACK_B) || dc.test(MODELCONDITION_PREATTACK_C) ||
					dc.test(MODELCONDITION_FIRING_A) || dc.test(MODELCONDITION_FIRING_B) || dc.test(MODELCONDITION_FIRING_C) ||
					dc.test(MODELCONDITION_USING_WEAPON_A) || dc.test(MODELCONDITION_USING_WEAPON_B) || dc.test(MODELCONDITION_USING_WEAPON_C) ||
					(w->getLastShotFrame() > 0 && now <= w->getLastShotFrame() + w->getClipReloadTime(obj) + 2u);
				mayLight = slotMatch && inRange && activeEngage;
			}
			if (mayLight)
			{
				if (r->beams.empty())
				{
					r->beams.push_back(Beam());
					r->beams.back().on = true;
					r->beams.back().start = now;
				}
				Beam &b = r->beams.back();
				b.wslot = slot;
				b.victim = victim ? victim->getID() : INVALID_ID;
				b.target = *at;
				b.end = std::max(b.end, now + 2);
			}
		}
		for (size_t bi = 0; bi < r->beams.size();)
		{
			Beam &b = r->beams[bi];
			const Drawable *draw = d->getDrawable();
			if (now >= b.end || !draw)
			{
				stopBeamSystems(b);
				r->beams.erase(r->beams.begin() + bi);
				continue;
			}
			if (rauStrict && !statusNow(r->look.stateRule, true, owner, true))
			{
				stopBeamSystems(b);
				r->beams.erase(r->beams.begin() + bi);
				continue;
			}
			// RAU 1.0 E2: W3DLaserDraw::updateLaser (0x00889B10 -> 0x006FA8B0) checks ObjectStatusValidation every
			// frame; when RequiredStatus (e.g. IS_FIRING_WEAPON) clears, it destroys start/end particle systems and
			// hides the beam immediately so an active sweep never drags along when the unit walks/jumps away.
			const char *laserUvOld = GGC_LOGIC_ENV("GGC_RA3_ANIM_FIRSTMATCH_LASER_UV_OLD");
			const bool ra3LaserGate = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(laserUvOld != nullptr && laserUvOld[0] == '1');
			if ((rauStrict || ra3LaserGate) && !allowed)
			{
				stopBeamSystems(b);
				b.systemsMade = false;
				++bi;
				continue;
			}
			++bi;
			// the ends: the bone; the target (where it is now while it lives), and OverShoot beyond
			const Coord3D from = weaponOrigin(draw, b.wslot, r->look.originBone);
			Coord3D to = b.target;
			const Object *victim = b.victim != INVALID_ID ? TheGameLogic->findObjectByID(b.victim) : nullptr;
			if (r->look.isStream && rauStreamSlave && b.victim != INVALID_ID && (!victim || victim->isEffectivelyDead()))
			{
				stopBeamSystems(b);
				r->beams.erase(r->beams.begin() + (bi - 1));
				--bi;
				continue;
			}
			if (victim)
				resolveBeamVictimTarget(b, victim, &from, to);
			// OpenCNC (rules 4, Phase 1B-2: LaserState::EndOffset 0x72C790, client-only 0-CRC)
			if (r->look.hasEndOffset && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(GGC_LOGIC_ENV("GGC_RA3_CLIENT_VISUAL_1B2_OLD") && GGC_LOGIC_ENV("GGC_RA3_CLIENT_VISUAL_1B2_OLD")[0] == '1'))
			{
				const float edx = to.x - from.x, edy = to.y - from.y, edz = to.z - from.z;
				const float elen = sqrtf(edx * edx + edy * edy + edz * edz);
				if (elen > 1.0f)
				{
					const float fx = edx / elen, fy = edy / elen, fz = edz / elen;
					// Orthonormal basis: fwd = (fx, fy, fz), side = normalize(cross((0,0,1), fwd)) = (-fy, fx, 0)/hlen
					float sx = -fy, sy = fx, sz = 0.0f;
					const float slen = sqrtf(sx * sx + sy * sy);
					if (slen > 1e-4f) { sx /= slen; sy /= slen; }
					else { sx = 0.0f; sy = 1.0f; }
					const float ux = sy * fz - sz * fy;
					const float uy = sz * fx - sx * fz;
					const float uz = sx * fy - sy * fx;
					to.x += fx * r->look.endOffset[0] + sx * r->look.endOffset[1] + ux * r->look.endOffset[2];
					to.y += fy * r->look.endOffset[0] + sy * r->look.endOffset[1] + uy * r->look.endOffset[2];
					to.z += fz * r->look.endOffset[0] + sz * r->look.endOffset[1] + uz * r->look.endOffset[2];
				}
			}
			// (R10.18) a converging beam: Radius off it at first, at its angle from the line to it, turning, to it at the end
			if (b.converging)
			{
				const float turn = b.convergeFrames ? (float)b.convergeFrames : (float)(b.end - b.start);
				const float frac = std::min(1.0f, (now - b.start) / std::max(1.0f, turn));
				const float base = atan2f(to.y - from.y, to.x - from.x);
				const float a = base + r->look.angle + r->look.rotation * frac, off = r->look.radius * (1.0f - frac);
				to.x += cosf(a) * off;
				to.y += sinf(a) * off;
			}
			// (2026-10-29, test4 f3660-3690) a sweeping beam: its end goes round the target within Radius, and its SweepFXList
			// goes off there every SweepFXTimeout (the original's blue sparks on what the Terror Drone shocks; ours had none).
			// GGC_RA3_SWEEP_LASER_OLD=1: straight at the target, no sparks, as before
			static const bool sweepOld = getenv("GGC_RA3_SWEEP_LASER_OLD") && getenv("GGC_RA3_SWEEP_LASER_OLD")[0] == '1';
			if (r->look.sweeping && !sweepOld)
			{
				// (IDA round 9, 9.5.1: 0x7C3E80) across the target, not round it: from the target + Radius x side to the target
				// - Radius x side (or the other way, at random each time it is lit) over the time it is lit (the Terror Drone's
				// zap: 0.3 s), side = (d.y, -d.x, 0) of the unit direction to the target (not normalised).
				// GGC_RA3_SWEEP_ROUND=1: round the target 1.5 times a second, as before round 9
				static const bool sweepRound = getenv("GGC_RA3_SWEEP_ROUND") && getenv("GGC_RA3_SWEEP_ROUND")[0] == '1';
				if (sweepRound)
				{
					const float age = (now - b.start) / (float)LOGICFRAMES_PER_SECOND;
					const float a = age * 2.0f * 3.14159265f * 1.5f;
					to.x += cosf(a) * r->look.sweepRadius;
					to.y += sinf(a) * r->look.sweepRadius;
				}
				else
				{
					const float span = (float)(b.end > b.start ? b.end - b.start : 1);
					float q = (float)(b.end > now ? b.end - now : 0) / span;
					if (b.sweepBack)
						q = 1.0f - q;
					if (b.hasSweepLine)
					{
						// RAU 1.0 E2: SweepingLaserStateModule::computeCurrentTargetPos (0x006F3880):
						// interpolates strictly between world-space frozen m_sweepStart (+164) and m_sweepEnd (+176)
						// (never re-evaluated from live firing bone 'from'), then clamps Z to surface height.
						to.x = b.sweepEnd.x + (b.sweepStart.x - b.sweepEnd.x) * q;
						to.y = b.sweepEnd.y + (b.sweepStart.y - b.sweepEnd.y) * q;
						to.z = b.sweepEnd.z + (b.sweepStart.z - b.sweepEnd.z) * q;
						if (TheTerrainLogic)
						{
							Real seaZ = 0.0f;
							to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
							if (TheTerrainLogic->isUnderwater(to.x, to.y, &seaZ) && seaZ > to.z)
								to.z = seaZ;
						}
					}
					else if ((r->look.sweepOptions & 8u) != 0)
					{
						const Object *ownerObj = draw->getObject();
						const float base = ownerObj ? ownerObj->getOrientation() : 0.0f;
						const float a = base + r->look.sweepAngle;
						const float frac = 1.0f - q;
						to.x = from.x + cosf(a) * (r->look.sweepRadius * frac);
						to.y = from.y + sinf(a) * (r->look.sweepRadius * frac);
						if (TheTerrainLogic)
							to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
					}
					else if ((r->look.sweepOptions & 2u) != 0)
					{
						// Uprising SWEEP_VERTICAL (RU1-09: 0x7A7BC0 / 0x6F3880, E2): sweeps along horizontal line from target - dir*Radius to target + dir*Radius
						const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
						const float len = sqrtf(dx * dx + dy * dy + dz * dz);
						const float ux = len > 1e-4f ? dx / len : 1.0f, uy = len > 1e-4f ? dy / len : 0.0f;
						const float k = r->look.sweepRadius * (1.0f - 2.0f * q);
						to.x += ux * k;
						to.y += uy * k;
						if (TheTerrainLogic)
							to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
					}
					else
					{
						const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
						const float len = sqrtf(dx * dx + dy * dy + dz * dz);
						const float ux = len > 1e-4f ? dx / len : 1.0f, uy = len > 1e-4f ? dy / len : 0.0f;
						const float k = r->look.sweepRadius * (2.0f * q - 1.0f);
						to.x += uy * k;
						to.y -= ux * k;
					}
				}
				// (9.5.2: 0x7C3B30) its SweepFXList at the end now, on the first update and then every trunc(SweepFXTimeout x
				// 15) + 1 of the original's (0.25 s: every 4, 8 of ours)
				if (r->look.sweepFX && now >= b.nextSweepFX)
				{
					const Object *owner = draw->getObject();
					RA3Particles::HouseColorScope house(owner ? (int)((unsigned)owner->getIndicatorColor() & 0xFFFFFFu) : -1);
					RA3Particles::playFXList(r->look.sweepFX, xformAt(to));
					const UnsignedInt perOriginal = std::max(1, LOGICFRAMES_PER_SECOND / 15);
					b.nextSweepFX = now + ((UnsignedInt)(r->look.sweepTimeout * 15.0f) + 1u) * perOriginal;
				}
			}
			float f[3] = {from.x, from.y, from.z}, t[3] = {to.x, to.y, to.z};
			const float dx = t[0] - f[0], dy = t[1] - f[1], dz = t[2] - f[2];
			const float length = sqrtf(dx * dx + dy * dy + dz * dz);
			if (length > 1e-3f && b.overShoot != 0)
			{
				t[0] += dx / length * b.overShoot;
				t[1] += dy / length * b.overShoot;
				t[2] += dz / length * b.overShoot;
			}
			Coord3D end;
			end.x = t[0];
			end.y = t[1];
			end.z = t[2];
			const char *apocOld = GGC_LOGIC_ENV("GGC_RA3_APOC_HARPOON_REWRITE_OLD");
			const bool orientBeamEnds = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(apocOld != nullptr && apocOld[0] == '1');
			const Coord3D toFrom = {from.x - end.x, from.y - end.y, from.z - end.z};
			const Coord3D toEnd = {end.x - from.x, end.y - from.y, end.z - from.z};
			const RA3Render::Xform endXf = orientBeamEnds ? xformAtDir(end, toFrom) : xformAt(end);
			const RA3Render::Xform startXf = orientBeamEnds ? xformAtDir(from, toEnd) : xformAt(from);
			if (!b.systemsMade)
			{
				b.systemsMade = true;
				// (test4) UseHouseColor systems at its ends (Natasha's beacon): its player colour
				const Object *owner = draw->getObject();
				RA3Particles::HouseColorScope house(owner ? (int)((unsigned)owner->getIndicatorColor() & 0xFFFFFFu) : -1);
				for (const RA3Particles::Template *s : r->look.endSystems)
					if (RA3Particles::SystemId id = RA3Particles::create(s, endXf))
						b.endSystems.push_back(id);
				for (const RA3Particles::Template *s : r->look.startSystems)
					if (RA3Particles::SystemId id = RA3Particles::create(s, startXf))
						b.startSystems.push_back(id);
			}
			for (RA3Particles::SystemId id : b.endSystems)
				RA3Particles::move(id, endXf);
			for (RA3Particles::SystemId id : b.startSystems)
				RA3Particles::move(id, startXf);
			if (r->look.isStream)
			{
				if (b.hasPrevFrom)
				{
					const float ddx = from.x - b.prevFrom.x, ddy = from.y - b.prevFrom.y, ddz = from.z - b.prevFrom.z;
					b.streamOffset[0] = b.streamOffset[0] * 0.85f - ddx * (0.35f * r->look.streamOffsetMult);
					b.streamOffset[1] = b.streamOffset[1] * 0.85f - ddy * (0.35f * r->look.streamOffsetMult);
					b.streamOffset[2] = b.streamOffset[2] * 0.85f - ddz * (0.35f * r->look.streamOffsetMult);
				}
				b.prevFrom = from;
				b.hasPrevFrom = true;
				const float streamAge = (now - b.start) / (float)LOGICFRAMES_PER_SECOND;
				if (r->look.streamHitFX && !b.hitFXPlayed && streamAge * std::max(1.0f, r->look.streamVelocity) >= length)
				{
					b.hitFXPlayed = true;
					const Object *ownerObj = draw->getObject();
					RA3Particles::HouseColorScope house(ownerObj ? (int)((unsigned)ownerObj->getIndicatorColor() & 0xFFFFFFu) : -1);
					RA3Particles::playFXList(r->look.streamHitFX, xformAt(end));
				}
			}
			if (draw->isDrawableEffectivelyHidden() || d->m_obscured || length < 1e-3f)
				continue;
			// fading in after it lights and out before it goes
			const float age = (now - b.start) / (float)LOGICFRAMES_PER_SECOND, left = (b.end - now) / (float)LOGICFRAMES_PER_SECOND;
			float opacity = 1;
			// (IDA round 8, 8.8.4) the fade in times the fade out
			if (r->look.fadeIn > 0 && age < r->look.fadeIn)
				opacity = age / r->look.fadeIn;
			if (r->look.fadeOut > 0 && left < r->look.fadeOut)
				opacity *= std::max(0.0f, left / r->look.fadeOut);
			if (!viewMade)
			{
				viewMade = true;
				RA3TerrainRender::makeView(camera, view);
			}
			const bool drawn = drawBeam(r->look, f, t, b.streamOffset, opacity, age, view, b.widthScalar);
			static int logged = 0;
			if (logBeams() && logged < 30)
			{
				++logged;
				fprintf(stderr, "[ra3beams] frame %u: laser %d of %s from %.0f %.0f %.0f to %.0f %.0f %.0f, opacity %.2f%s\n", now,
				        r->look.laserStateId, draw->getTemplate()->getName().str(), f[0], f[1], f[2], t[0], t[1], t[2], opacity,
				        drawn ? "" : " (cannot be drawn)");
				fflush(stderr);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LaserDraw::crc( Xfer *xfer )
{
	DrawModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LaserDraw::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	DrawModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3LaserDraw::loadPostProcess()
{
	DrawModule::loadPostProcess();
}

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
		const bool strictRa3Slot = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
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
				TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game();
			const bool stillFiring = !strictLoss ||
				(hasLiveTarget && !w->ra3TargetLost() && !(gateReload && w->ra3MachineStateNow() == 5) &&
				 (w->ra3MachineStateNow() == 2 || obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || obj->testStatus(OBJECT_STATUS_IS_ATTACKING)));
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
