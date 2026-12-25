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

// FILE: RA3PhysicsBehavior.cpp
// Standalone Red Alert 3 / Uprising PhysicsBehavior module (PhysicsBehavior.xsd).

#include "PreRTS.h"

#define NO_DEBUG_CRC

#include "Common/AudioEventRTS.h"
#include "Common/CRCDebug.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/PerfTimer.h"
#include "Common/SageGame.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/UnitTrace.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3CrushRules.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/CrushDie.h"
#include "GameLogic/Module/RA3HeightDieUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"
#include "WWMath/quat.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Weapon/RA3MetaImpactNugget.h"

#define RA3_MOTIVE_FRAMES ((Int)(LOGICFRAMES_PER_SECOND / 3))
#define SLEEPY_PHYSICS

static const Real RA3_INVALID_VEL_MAG = -1.0f;
static const Real RA3_STUN_RELIEF_EPSILON = 0.5f;

static Bool ra3StopDriftOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STOP_DRIFT_OLD");
	return v != nullptr && v[0] == '1';
}

static Bool ra3TimedHeldMoves(const Object *obj)
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_JUSTBUILT_HELD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1') && obj->getDisabledUntil(DISABLED_HELD) != FOREVER &&
		   obj->getContainedBy() == nullptr && obj->getDrawable() != nullptr &&
		   obj->getDrawable()->getModelConditionFlags().test(MODELCONDITION_JUST_BUILT);
}

static Bool ra3StopKeepOn(Object *obj)
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_STOP_KEEP_OLD");
	if (v != nullptr && v[0] == '1')
		return FALSE;
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ai->getPath() == nullptr;
}

template <int N>
static void parseRA3Reals(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	for (int i = 0; i < N; ++i)
		((Real *)store)[i] = INI::scanReal(ini->getNextToken());
}

inline Bool isRA3VerySmall3D(const Coord3D &v)
{
	const Real THRESH = 0.01f;
	return (fabs(v.x) < THRESH && fabs(v.y) < THRESH && fabs(v.z) < THRESH);
}

static Bool ra3PerpsLogicallyEqual(Real perpOne, Real perpTwo)
{
	const Real PERP_RANGE = 0.15f;
	return fabs(perpOne - perpTwo) <= PERP_RANGE;
}

//-------------------------------------------------------------------------------------------------
/// the lying's least and most and the getting up, in seconds: whole frames, cut (7CE130, 7D64E0)
static void parseRA3ShockTimes(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	for (int i = 0; i < 3; ++i)
		((UnsignedInt *)store)[i] = (UnsignedInt)(INI::scanReal(ini->getNextToken()) * (Real)LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
RA3PhysicsBehaviorModuleData::RA3PhysicsBehaviorModuleData()
{
	m_killWhenRestingOnGround = false;
	m_gravityMultiplier = 1.0f;
	m_tumbleRandomly = false;
	m_maxRotationVelocity[0] = m_maxRotationVelocity[1] = m_maxRotationVelocity[2] = 360.0f;
	m_orientToFlightPath = false;
	m_ra3AllowBouncing = false;
	m_bounceCount = 2;
	m_bounceDistance = 5.0f;
	m_groundHitFX = nullptr;
	m_groundBounceFX = nullptr;
	m_shockStunnedTimeLow = LOGICFRAMES_PER_SECOND;
	m_shockStunnedTimeHigh = LOGICFRAMES_PER_SECOND;
	m_shockStandingTime = (UnsignedInt)(LOGICFRAMES_PER_SECOND * 3 / 2);
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	p.add(RA3PhysicsOldStepsData::getFieldParse(), offsetof( RA3PhysicsBehaviorModuleData, m_old ));

	static const FieldParse dataFieldParse[] =
	{
		{ "KillWhenRestingOnGround", INI::parseBool, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_killWhenRestingOnGround ) },
		{ "ShockTimes", parseRA3ShockTimes, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shockStunnedTimeLow ) },
		{ "GravityMult", INI::parseReal, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_gravityMultiplier ) },
		{ "GravityMultiplier", INI::parseReal, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_gravityMultiplier ) },
		{ "CurveHeights", parseRA3Reals<2>, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shape.firstHeight ) },
		{ "CurveIndents", parseRA3Reals<2>, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shape.firstIndent ) },
		{ "BounceHeights", parseRA3Reals<2>, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shape.bounceFirstHeight ) },
		{ "BounceIndents", parseRA3Reals<2>, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shape.bounceFirstIndent ) },
		{ "CurvePercentHeights", parseRA3Reals<2>, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shape.firstPercentHeight ) },
		{ "CurveFlattenMinDist", INI::parseReal, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shape.flattenMinDist ) },
		{ "IgnoreTerrainHeight", INI::parseBool, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shape.ignoreTerrainHeight ) },
		{ "TumbleRandomly", INI::parseBool, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_tumbleRandomly ) },
		{ "MaxRotationVelocity", parseRA3Reals<3>, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_maxRotationVelocity ) },
		{ "OrientToFlightPath", INI::parseBool, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_orientToFlightPath ) },
		{ "BallisticAllowBouncing", INI::parseBool, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_ra3AllowBouncing ) },
		{ "BounceCount", INI::parseInt, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_bounceCount ) },
		{ "BounceDistance", INI::parseReal, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_bounceDistance ) },
		{ "GroundHitFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_groundHitFX ) },
		{ "GroundBounceFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_groundBounceFX ) },
		{ "ShockStunnedTimeLow", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shockStunnedTimeLow ) },
		{ "ShockStunnedTimeHigh", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shockStunnedTimeHigh ) },
		{ "ShockStandingTime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3PhysicsBehaviorModuleData, m_shockStandingTime ) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
struct RA3PhysicsBehavior::RA3Flight
{
	std::vector<RA3Ballistic::Vec> pts;
	Coord3D start, end;
	Real omega[3] = { 0, 0, 0 };
	Real angle[3] = { 0, 0, 0 };
	Matrix3D startMtx = Matrix3D(true);
	Matrix3D endMtx = Matrix3D(true);
	Real speed = 0;
	Real apex = 0;
	Int count = 0;
	UnsignedInt index = 0;
	Int bounces = 0;
	Bool forceBounce = FALSE;
	Bool killOnLand = FALSE;
	Bool nearEnd = FALSE;
	Bool frozen = FALSE;
	Bool matrixLerp = FALSE;
	Bool tumble = FALSE;
	Bool orient = FALSE;
	Bool releaseHeld = FALSE;
	ObjectID launcher = INVALID_ID;
	const WeaponTemplate *landWeapon = nullptr;
	UnsignedInt launchFrame = 0;

	// Native FlingObject & FALL_TO_GROUND locomotor Z-step state (replaces synthetic RA3FlungUpdate)
	Bool flungActive = FALSE;
	Bool flungWaiting = FALSE;
	UnsignedInt flungWaitUntil = 0;
	Bool flungBallistic = FALSE;
	Bool straightFlight = FALSE;
	Bool descendActive = FALSE;
	Real descendZ = 0.0f;

	RA3Flight() { start.zero(); end.zero(); }
};

namespace
{
Bool ra3BallisticLog()
{
	static const Bool on = getenv("GGC_RA3_BALLISTICLOG") != nullptr && getenv("GGC_RA3_BALLISTICLOG")[0] == '1';
	return on;
}

RA3Ballistic::Vec ra3Vec(const Coord3D &c)
{
	RA3Ballistic::Vec v;
	v.x = c.x;
	v.y = c.y;
	v.z = c.z;
	return v;
}

Coord3D ra3Coord(const RA3Ballistic::Vec &v)
{
	Coord3D c;
	c.x = v.x;
	c.y = v.y;
	c.z = v.z;
	return c;
}

Real ra3Gravity()
{
	static Real g = 0.0f;
	static Bool known = FALSE;
	if (!known)
	{
		g = RA3Ballistic::gravity(1.0f / (Real)LOGICFRAMES_PER_SECOND);
		known = TRUE;
	}
	return g;
}

void ra3RotX(Matrix3D &m, Real a) { m.Rotate_X(DETMATH_sinf(a), DETMATH_cosf(a)); }
void ra3RotY(Matrix3D &m, Real a) { m.Rotate_Y(DETMATH_sinf(a), DETMATH_cosf(a)); }
void ra3RotZ(Matrix3D &m, Real a) { m.Rotate_Z(DETMATH_sinf(a), DETMATH_cosf(a)); }

void ra3LerpMatrix(const Matrix3D &a, const Matrix3D &b, Real t, Matrix3D &out)
{
	const Vector3 pa = a.Get_Translation(), pb = b.Get_Translation();
	const Vector3 pos(pa.X + (pb.X - pa.X) * t, pa.Y + (pb.Y - pa.Y) * t, pa.Z + (pb.Z - pa.Z) * t);
	const Quaternion p = Build_Quaternion(a), q = Build_Quaternion(b);
	Real cosT = p.X * q.X + p.Y * q.Y + p.Z * q.Z + p.W * q.W;
	Bool flip = FALSE;
	if (cosT < 0.0f)
	{
		cosT = -cosT;
		flip = TRUE;
	}
	Real beta, alpha = t;
	if (1.0f - cosT < WWMATH_EPSILON * WWMATH_EPSILON)
		beta = 1.0f - alpha;
	else
	{
		const Real theta = DETMATH_acosf(cosT > 1.0f ? 1.0f : cosT);
		const Real inv = 1.0f / DETMATH_sinf(theta);
		beta = DETMATH_sinf(theta - alpha * theta) * inv;
		alpha = DETMATH_sinf(alpha * theta) * inv;
	}
	if (flip)
		alpha = -alpha;
	Quaternion r;
	r.X = beta * p.X + alpha * q.X;
	r.Y = beta * p.Y + alpha * q.Y;
	r.Z = beta * p.Z + alpha * q.Z;
	r.W = beta * p.W + alpha * q.W;
	out.Set(r, pos);
}

Real ra3LayerGround(Real x, Real y, Real z)
{
	Coord3D at;
	at.x = x;
	at.y = y;
	at.z = z;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(&at);
	return TheTerrainLogic->getLayerHeight(x, y, layer, nullptr, true);
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3PhysicsBehavior::RA3PhysicsBehavior(Thing *thing, const ModuleData *moduleData)
	: RA3PhysicsOldSteps(thing, moduleData, &static_cast<const RA3PhysicsBehaviorModuleData *>(moduleData)->m_old)
{
	m_motiveAccel.zero();
	m_motiveFrame = 0;
	m_flight = nullptr;
	m_crushKillFrame = 0;
	m_crushKiller = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
RA3PhysicsBehavior::~RA3PhysicsBehavior()
{
	delete m_flight;
	m_flight = nullptr;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3PhysicsBehavior::ra3NewUpdate()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PHYS_UPDATE_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
RA3PhysicsBehavior *RA3PhysicsBehavior::of(Object *obj)
{
	return obj ? dynamic_cast<RA3PhysicsBehavior *>(obj->getPhysics()) : nullptr;
}

const RA3PhysicsBehavior *RA3PhysicsBehavior::of(const Object *obj)
{
	return obj ? dynamic_cast<const RA3PhysicsBehavior *>(obj->getPhysics()) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (P2) Red Alert 3's ballistic flight: what is thrown (a shock wave, Yuriko's lift let go, the Magnetic Satellite, a
/// FlingObject) goes along a precomputed cubic Bezier, a sample a logic frame (ra3LaunchCurve; the spec
/// claude/P2弹道运动规格.md). Red Alert 3's objects only (C&C 3 and 4 not checked yet). GGC_RA3_BALLISTIC_OLD=1: as before
/// (straight FlingObjects, the satellite's steady lift, the 225 units/s^2 fall, the shock wave's integrated velocity)
static Bool ballisticFlight(const Object *obj)
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_BALLISTIC_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_BALLISTIC_OLD")[0] == '1';
	return !old && OpenCNCRules::ruleSetOf(obj) == OpenCNCRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3Ballistic(const Object *obj)
{
	return obj != nullptr && ballisticFlight(obj);
}

//-------------------------------------------------------------------------------------------------
RA3PhysicsBehavior::RA3Flight &RA3PhysicsBehavior::ra3Flight()
{
	if (m_flight == nullptr)
		m_flight = new RA3Flight;
	return *m_flight;
}

Bool RA3PhysicsBehavior::ra3InFlight() const { return m_flight != nullptr && !m_flight->pts.empty(); }
void RA3PhysicsBehavior::ra3SetTumble(Bool on) { ra3Flight().tumble = on; }
void RA3PhysicsBehavior::ra3SetKillOnLand() { ra3Flight().killOnLand = TRUE; }
void RA3PhysicsBehavior::ra3SetOrientToFlight(Bool on) { ra3Flight().orient = on; }
void RA3PhysicsBehavior::ra3SetReleaseHeldOnLand() { ra3Flight().releaseHeld = TRUE; }

UnsignedInt RA3PhysicsBehavior::ra3FlightFramesLeft() const
{
	if (!ra3InFlight())
		return 0;
	const UnsignedInt n = (UnsignedInt)m_flight->pts.size();
	return n >= m_flight->index ? n - m_flight->index + 1 : 1;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3InitTumble()
{
	RA3Flight &f = ra3Flight();
	const RA3PhysicsBehaviorModuleData *d = getRA3PhysicsBehaviorModuleData();
	if (!f.tumble && !d->m_tumbleRandomly)
		return;
	const UnsignedInt fpsI = (UnsignedInt)(Int64)(1.0f * (Real)LOGICFRAMES_PER_SECOND);
	const Real fps = (Real)fpsI;
	for (Int i = 0; i < 3; ++i)
	{
		const Real w = ((d->m_maxRotationVelocity[i] * 0.0055555557f) * 3.1415927f) * (1.0f / fps);
		f.omega[i] = GameLogicRandomValueReal(-w, w);
	}
	f.angle[0] = f.angle[1] = f.angle[2] = 0.0f;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3BuildCurve(Bool recount, Real apex)
{
	RA3Flight &f = ra3Flight();
	const RA3Ballistic::Shape &shape = getRA3PhysicsBehaviorModuleData()->m_shape;
	Real terrainMax = 0.0f;
	if (!shape.ignoreTerrainHeight)
	{
		Real lo = 0.0f, hi = 0.0f;
		Coord2D loAt, hiAt;
		if (ThePartitionManager && ThePartitionManager->estimateTerrainExtremesAlongLine(f.start, f.end, &lo, &hi, &loAt, &hiAt))
			terrainMax = hi;
		else
		{
			const Real a = TheTerrainLogic->getGroundHeight(f.start.x, f.start.y);
			const Real b = TheTerrainLogic->getGroundHeight(f.end.x, f.end.y);
			terrainMax = a > b ? a : b;
		}
	}
	RA3Ballistic::Vec cp[4];
	RA3Ballistic::controlPoints(shape, ra3Vec(f.start), ra3Vec(f.end), apex, f.bounces != 0, f.nearEnd != 0, terrainMax, cp,
		&f.apex);
	double length = 0.0;
	if (recount)
	{
		length = RA3Ballistic::approximateLength(cp);
		f.count = RA3Ballistic::sampleCount(length, f.speed);
	}
	else if (f.count < 3)
		f.count = 3;
	RA3Ballistic::samples(cp, f.count, f.pts);
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u %s: %s from %.1f %.1f %.1f to %.1f %.1f %.1f apex %.2f speed %.3f, P1 %.1f %.1f %.1f "
			"P2 %.1f %.1f %.1f, ground %.1f, length %.1f, %d samples\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), f.bounces ? "bounce" : "curve", f.start.x, f.start.y, f.start.z, f.end.x,
			f.end.y, f.end.z, apex, f.speed, cp[1].x, cp[1].y, cp[1].z, cp[2].x, cp[2].y, cp[2].z, terrainMax, length, f.count);
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3StartCurveInternal(const Coord3D &target, Real apex, Real speed, Object *launcher, const WeaponTemplate *landWeapon)
{
	Object *obj = getObject();
	RA3Flight &f = ra3Flight();
	f.end = target;
	f.start = *obj->getPosition();
	f.speed = speed;
	ra3BuildCurve(TRUE, apex);
	f.index = 0;
	ra3InitTumble();
	if (launcher)
		f.launcher = launcher->getID();
	if (landWeapon)
		f.landWeapon = landWeapon;
	m_vel.zero();
	m_accel.zero();
	m_prevAccel.zero();
	m_velMag = RA3_INVALID_VEL_MAG;
	m_yawRate = m_pitchRate = m_rollRate = 0.0f;
	if (ra3NewUpdate())
	{
		// (7CF340, 7D6100, 7CDE50) let go in the air: FREEFALL, no more HELD, till it lands (7BA340)
		if (f.releaseHeld && obj->isDisabledByType(DISABLED_HELD))
		{
			obj->clearDisabled(DISABLED_HELD);
			obj->setDisabled(DISABLED_FREEFALL);
		}
		// (757840) two steps at once, its pose kept between them
		ra3StepOfCurve();
		RA3ObjectExtension::savePose(obj, TheGameLogic->getFrame());
		ra3StepOfCurve();
	}
	else
	{
		ra3Step();
		ra3Step();
	}
	f.launchFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
/// (757840, 771420) in a container that is no HORDE: it is not thrown
static Bool ra3HeldInside(const Object *obj)
{
	const Object *in = obj->getContainedBy();
	return in != nullptr && !(RA3PhysicsBehavior::ra3NewUpdate() &&
		RA3GameObjectTemplate::of(in->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_HORDE));
}

//-------------------------------------------------------------------------------------------------
/// (7D64E0) a point of the curve, then 695E80: a bridge's layer left where the bridge has no cell under it
void RA3PhysicsBehavior::ra3StepOfCurve()
{
	const Bool places = ra3InFlight() && m_flight->index < (UnsignedInt)m_flight->pts.size();
	ra3Step();
	Object *obj = getObject();
	if (places && TheAI != nullptr && RA3Pathfinder::ra3Rules4Game() && !obj->isDestroyed())
		RA3Pathfinder::get()->ra3UnitLayerStep(obj, nullptr, (Int)obj->getLayer());
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3LaunchCurve(const Coord3D &target, Real apex, Real speed, Object *launcher, const WeaponTemplate *landWeapon)
{
	Object *obj = getObject();
	if (ra3HeldInside(obj))
		return FALSE;
	ra3StartCurveInternal(target, apex, speed, launcher, landWeapon);
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Real ra3Step6FAF10(Real d, Real speed, Real delta, Real time, Real easing)
{
	const Real left = fabs(d);
	Real v = speed;
	if (easing >= 0.0f)
	{
		const Real most = (easing < 1.0f ? easing : 1.0f) * left;
		if (most < v)
			v = most;
	}
	if (v == 0.0f || left <= delta)
	{
		Real frames = ceilf(time * 15.0f);
		if (frames <= 0.0001f)
			frames = 1.0f;
		return d / frames;
	}
	return d < 0.0f ? -v : v;
}

static Bool ra3HdAfterStepOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3LaunchFlung(const Coord3D &to, Real speed, UnsignedInt delayFrames, Bool straightOnly)
{
	Object *obj = getObject();
	RA3Flight &f = ra3Flight();
	f.end = to;
	f.speed = speed > 0.1f ? speed : 0.1f;
	f.flungActive = TRUE;
	f.killOnLand = TRUE;
	f.descendActive = FALSE;

	const Bool delayOld = GGC_LOGIC_ENV("GGC_RA3_FLINGDELAY_OLD") && GGC_LOGIC_ENV("GGC_RA3_FLINGDELAY_OLD")[0] == '1';
	f.flungWaitUntil = (delayFrames > 0 && !delayOld) ? (TheGameLogic->getFrame() + delayFrames) : 0;
	f.flungBallistic = !straightOnly && ra3Ballistic(obj);

	if (f.flungWaitUntil != 0)
	{
		f.flungWaiting = TRUE;
		f.straightFlight = FALSE;
		if (Drawable *draw = obj->getDrawable())
			draw->setDrawableHidden(true);
		if (f.flungBallistic)
			obj->setDisabled(DISABLED_HELD);
		setWakeFrame(obj, UPDATE_SLEEP(delayFrames));
		return;
	}

	f.flungWaiting = FALSE;
	if (f.flungBallistic)
	{
		f.straightFlight = FALSE;
		obj->clearDisabled(DISABLED_HELD);
		ra3LaunchCurve(f.end, 0.0f, f.speed, nullptr, nullptr);
	}
	else
	{
		f.straightFlight = TRUE;
		f.launchFrame = TheGameLogic->getFrame();
		setWakeFrame(obj, UPDATE_SLEEP_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3FlungTo(Coord3D &out) const
{
	if (m_flight == nullptr || !m_flight->flungActive)
		return FALSE;
	out = m_flight->end;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3CanLocomotorDescend() const
{
	if (!RA3HeightDieUpdate::ra3HeightDieOn())
		return FALSE;
	const Object *obj = getObject();
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
	return loco != nullptr && loco->hasRA3RawVerticalStep();
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3StartLocomotorDescent(const Coord3D &goal)
{
	Object *obj = getObject();
	RA3Flight &f = ra3Flight();
	f.end = goal;
	f.speed = 0.0f;
	f.flungActive = FALSE;
	f.flungWaiting = FALSE;
	f.flungWaitUntil = 0;
	f.straightFlight = FALSE;
	f.pts.clear();
	f.index = 0;
	f.descendActive = TRUE;
	f.descendZ = obj->getPosition()->z;
	f.launchFrame = TheGameLogic->getFrame();
	m_vel.zero();
	m_accel.zero();
	m_prevAccel.zero();
	m_velMag = RA3_INVALID_VEL_MAG;
	if (RA3HeightDieUpdate *hd = RA3HeightDieUpdate::of(obj))
		hd->setDrivenByDescent(TRUE);
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3PhysicsBehavior::ra3SpecialFlightUpdate()
{
	Object *obj = getObject();
	RA3Flight &f = *m_flight;
	if (obj->isEffectivelyDead())
	{
		f.flungWaiting = FALSE;
		f.straightFlight = FALSE;
		f.descendActive = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	if (f.descendActive)
	{
		if (now == f.launchFrame)
		{
			m_vel.zero();
			m_accel.zero();
			return UPDATE_SLEEP_NONE;
		}
		auto stepOnce = [&]()
		{
			const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
			const RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
			const Real fallSpeed   = loco ? loco->getRA3RawTakeOffSpeed() : 0.0f;
			const Real fallDelta   = loco ? loco->getRA3RawSlowDownDelta() : 0.0f;
			const Real fallTime    = loco ? loco->getRA3RawSlowDownTime() : 2.0f;
			const Real fallEasing  = loco ? loco->getRA3RawTakeOffEasing() : -1.0f;
			const Real fallHeight  = loco ? loco->getRA3RawPreferredHeight() : 0.0f;
			const Real fallDamping = loco ? loco->getRA3RawPreferredHeightDamping() : 1.0f;

			Real base = TheTerrainLogic->getGroundHeight(f.end.x, f.end.y);
			Real water = 0.0f;
			if (TheTerrainLogic->isUnderwater(f.end.x, f.end.y, &water) && water > base)
				base = water;
			const Real z = f.descendZ;
			const Real goal = z + (base + fallHeight - z) * fallDamping;
			const Real step = ra3Step6FAF10(goal - z, fallSpeed, fallDelta, fallTime, fallEasing);
			f.descendZ = z + step;
			Coord3D at;
			at.x = f.end.x;
			at.y = f.end.y;
			at.z = f.descendZ;
			obj->setPosition(&at);
			m_vel.zero();
			m_accel.zero();
			m_velMag = RA3_INVALID_VEL_MAG;

			static const Bool log = getenv("GGC_RA3_BALLOON_LOG") && getenv("GGC_RA3_BALLOON_LOG")[0] == '1';
			if (log)
			{
				fprintf(stderr, "[ra3balloon] f%u %s %u descend z %.4f goal %.4f step %.4f base %.4f data %g %g %g %g %g %g\n",
					now, obj->getTemplate()->getName().str(), (unsigned)obj->getID(),
					(double)f.descendZ, (double)goal, (double)step, (double)base,
					(double)fallSpeed, (double)fallDelta, (double)fallTime, (double)fallEasing,
					(double)fallHeight, (double)fallDamping);
			}
		};

		RA3HeightDieUpdate *hd = RA3HeightDieUpdate::of(obj);
		if (ra3HdAfterStepOn())
		{
			stepOnce();
			if (hd != nullptr && hd->evaluateHeightDie())
			{
				f.descendActive = FALSE;
				return UPDATE_SLEEP_FOREVER;
			}
			return UPDATE_SLEEP_NONE;
		}
		if (hd != nullptr && hd->evaluateHeightDie())
		{
			f.descendActive = FALSE;
			return UPDATE_SLEEP_FOREVER;
		}
		stepOnce();
		return UPDATE_SLEEP_NONE;
	}

	if (f.flungWaiting)
	{
		if (now < f.flungWaitUntil)
		{
			m_vel.zero();
			m_accel.zero();
			return UPDATE_SLEEP(f.flungWaitUntil - now);
		}
		f.flungWaiting = FALSE;
		f.flungWaitUntil = 0;
		if (Drawable *draw = obj->getDrawable())
			draw->setDrawableHidden(false);
		obj->clearDisabled(DISABLED_HELD);
		if (f.flungBallistic)
		{
			ra3StartCurveInternal(f.end, 0.0f, f.speed, nullptr, nullptr);
			return UPDATE_SLEEP_NONE;
		}
		f.straightFlight = TRUE;
	}

	if (f.straightFlight)
	{
		if (now == f.launchFrame)
		{
			m_vel.zero();
			m_accel.zero();
			return UPDATE_SLEEP_NONE;
		}
		m_vel.zero();
		m_accel.zero();
		const Coord3D &at = *obj->getPosition();
		const Real dx = f.end.x - at.x, dy = f.end.y - at.y, dz = f.end.z - at.z;
		const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
		if (dist <= f.speed)
		{
			obj->setPosition(&f.end);
			f.straightFlight = FALSE;
			if (!obj->isEffectivelyDead())
				obj->kill();
			return UPDATE_SLEEP_FOREVER;
		}
		Coord3D next;
		next.x = at.x + dx / dist * f.speed;
		next.y = at.y + dy / dist * f.speed;
		next.z = at.z + dz / dist * f.speed;
		obj->setPosition(&next);
		if (getRA3PhysicsBehaviorModuleData()->m_orientToFlightPath || f.orient)
		{
			Matrix3D m;
			m.buildTransformMatrix(Vector3(next.x, next.y, next.z), Vector3(dx / dist, dy / dist, dz / dist));
			obj->setTransformMatrix(&m);
		}
		else if (dx * dx + dy * dy > 1e-6f)
		{
			obj->setOrientation(DETMATH_atan2f(dy, dx));
		}
		return UPDATE_SLEEP_NONE;
	}

	return UPDATE_SLEEP_NONE;
}

static void ra3KnockCancelAbilities(Object *obj)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_KNOCK_CANCEL_ABILITY_OLD");
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return;
	const Bool sa = RA3SpecialAbilityUpdate::ra3CancelForFreeze(obj);
	const Bool tg = RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze(obj);
	static const Bool log = getenv("GGC_RA3_KNOCK_LOG") != nullptr && getenv("GGC_RA3_KNOCK_LOG")[0] == '1';
	if (log && (sa || tg))
		fprintf(stderr, "[ra3knock] frame %u %s %u: thrown: abilities called off:%s%s\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), sa ? " ability" : "", tg ? " toggle" : "");
}

//-------------------------------------------------------------------------------------------------
Coord3D RA3PhysicsBehavior::ra3LaunchWithVelocity(const Coord3D &v, Object *launcher, const WeaponTemplate *landWeapon, Bool randomYaw)
{
	Object *obj = getObject();
	const Coord3D pos = *obj->getPosition();
	if (ra3HeldInside(obj))
		return pos;
	// (771420) no aircraft alive
	if (ra3NewUpdate() && obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isEffectivelyDead())
		return pos;
	const RA3PhysicsBehaviorModuleData *d = getRA3PhysicsBehaviorModuleData();
	ra3KnockCancelAbilities(obj);
	if (AIUpdateInterface *ai = obj->getAI())
		RA3AIUpdateInterface::fromAI(ai)->ra3OnThrown();
	ra3InitTumble();
	const Real ground = TheTerrainLogic->getLayerHeight(pos.x, pos.y, obj->getLayer(), nullptr, true);
	const Int maxSteps = (Int)(Int64)(1.0f * (Real)LOGICFRAMES_PER_SECOND * 3.0f);
	const RA3Ballistic::VelocityLaunch l = RA3Ballistic::velocityLaunch(ra3Vec(v), pos.z - ground, d->m_gravityMultiplier,
		ra3Gravity(), maxSteps);
	Coord3D tgt;
	tgt.x = pos.x + l.disp.x;
	tgt.y = pos.y + l.disp.y;
	tgt.z = pos.z + l.disp.z;
	// (0x771420 -> 0x6A75A0, E1) down on a cell it may be on; its speed stays the first point's
	if (RA3Pathfinder::ra3ThrowLandCellOn() && RA3Pathfinder::get() != nullptr)
		RA3Pathfinder::get()->ra3ThrowLanding(obj, pos, tgt);
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	tgt.x = tgt.x < extent.lo.x ? extent.lo.x : (tgt.x > extent.hi.x ? extent.hi.x : tgt.x);
	tgt.y = tgt.y < extent.lo.y ? extent.lo.y : (tgt.y > extent.hi.y ? extent.hi.y : tgt.y);
	tgt.z = ra3LayerGround(tgt.x, tgt.y, tgt.z + 10.0f);
	// (771420 -> 85A780) on the water, not on its floor
	Real waterZ = 0.0f;
	if (ra3NewUpdate() && TheTerrainLogic->isUnderwater(tgt.x, tgt.y, &waterZ) && waterZ > tgt.z)
		tgt.z = waterZ;
	if (randomYaw)
	{
		RA3Flight &f = ra3Flight();
		const Real yaw = GameLogicRandomValueReal(0.0f, 6.2831855f);
		Matrix3D end(true);
		ra3RotZ(end, yaw);
		end.Set_Translation(Vector3(tgt.x, tgt.y, tgt.z));
		f.startMtx = *obj->getTransformMatrix();
		f.endMtx = end;
		f.matrixLerp = TRUE;
	}
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u: thrown v %.3f %.3f %.3f from %.1f up: down %d, up %d, T %.0f, apex %.2f, speed %.3f%s\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), v.x, v.y, v.z, pos.z - ground, l.nDown, l.up, l.T, l.H, l.speed,
			randomYaw ? ", random heading" : "");
	ra3LaunchCurve(tgt, l.H, l.speed, launcher, landWeapon);
	return tgt;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3Throw(Object *obj, const Coord3D &v)
{
	RA3PhysicsBehavior *phys = RA3PhysicsBehavior::of(obj);
	if (phys == nullptr || !ra3Ballistic(obj))
		return FALSE;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if ((*m)->getProjectileUpdateInterface() != nullptr)
			return FALSE;
	phys->ra3LaunchWithVelocity(v, nullptr, nullptr, FALSE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsBehavior::ra3CarrierSpeed(const Object *obj)
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	if (ra3Ai == nullptr || ra3Ai->getRA3CurLocomotor() == nullptr)
		return 0.0f;
	const RA3Mover *mover = ra3Ai->getRA3Mover();
	const Real speed = mover != nullptr ? mover->getLoco().speed : (obj->getPhysics() != nullptr ? obj->getPhysics()->getForwardSpeed2D() : 0.0f);
	return speed > 0.0f ? speed : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3PhysicsBehavior::ra3Moves(const Object *obj, Real above)
{
	if (ra3NewUpdate())
		return ra3CarrierSpeed(obj) > above;
	return obj->getPhysics() != nullptr && obj->getPhysics()->getVelocityMagnitude() > above;
}

//-------------------------------------------------------------------------------------------------
Coord3D RA3PhysicsBehavior::ra3Facing(const Object *obj)
{
	const Vector3 x = obj->getTransformMatrix()->Get_X_Vector();
	const Real l2 = x.X * x.X + x.Y * x.Y + x.Z * x.Z;
	const Real inv = l2 == 0.0f ? 0.0f : 1.0f / sqrtf(l2);
	Coord3D out;
	out.x = x.X * inv;
	out.y = x.Y * inv;
	out.z = x.Z * inv;
	return out;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3PhysicsBehavior::ra3FlightUpdate()
{
	RA3Flight &f = *m_flight;
	if (f.launchFrame == TheGameLogic->getFrame())
		return UPDATE_SLEEP_NONE;
	ra3Step();
	m_vel.zero();
	m_accel.zero();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3Step()
{
	RA3Flight &f = *m_flight;
	if (f.frozen)
		return;
	const UnsignedInt cnt = (UnsignedInt)f.pts.size();
	if (f.index >= cnt)
	{
		ra3CurveEnd();
		return;
	}
	Object *obj = getObject();
	const RA3PhysicsBehaviorModuleData *d = getRA3PhysicsBehaviorModuleData();
	const Coord3D p = ra3Coord(f.pts[f.index]);
	const Bool tumbling = f.tumble || d->m_tumbleRandomly;
	Bool placed = FALSE;
	if ((d->m_orientToFlightPath || f.orient) && f.index > 0)
	{
		const RA3Ballistic::Vec &q = f.pts[f.index - 1];
		Vector3 dir(p.x - q.x, p.y - q.y, p.z - q.z);
		if (f.bounces > 0)
			dir.Z = ra3Gravity() * d->m_gravityMultiplier * 100.0f;
		const Real l2 = dir.Z * dir.Z + dir.X * dir.X + dir.Y * dir.Y;
		if (l2 > 9.9999997e-5f)
		{
			const Real inv = 1.0f / sqrtf(l2);
			dir.X *= inv;
			dir.Y *= inv;
			dir.Z *= inv;
			Matrix3D m;
			m.buildTransformMatrix(Vector3(p.x, p.y, p.z), dir);
			if (tumbling)
			{
				f.angle[0] += f.omega[0];
				f.angle[1] = f.omega[1] + f.angle[1];
				f.angle[2] = f.omega[2] + f.angle[2];
				ra3RotZ(m, f.angle[2]);
				ra3RotY(m, f.angle[1]);
				ra3RotX(m, f.angle[0]);
			}
			obj->setTransformMatrix(&m);
			placed = TRUE;
		}
	}
	if (!placed)
	{
		if (tumbling)
		{
			Matrix3D m = *obj->getTransformMatrix();
			ra3RotZ(m, f.omega[2]);
			ra3RotY(m, f.omega[1]);
			ra3RotX(m, f.omega[0]);
			obj->setTransformMatrix(&m);
		}
		obj->setPosition(&p);
	}
	if (f.matrixLerp)
	{
		Matrix3D m;
		ra3LerpMatrix(f.startMtx, f.endMtx, (Real)f.index / (Real)cnt, m);
		obj->setTransformMatrix(&m);
	}
	++f.index;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3CurveEnd()
{
	RA3Flight &f = *m_flight;
	if (f.pts.empty())
		return;
	const RA3PhysicsBehaviorModuleData *d = getRA3PhysicsBehaviorModuleData();
	if (d->m_groundHitFX)
		SageFXList::doFXPos(d->m_groundHitFX, getObject()->getPosition());
	if (ra3NewUpdate())
		ra3EndFlailing();
	if ((f.forceBounce || d->m_ra3AllowBouncing) && f.bounces < d->m_bounceCount)
		ra3Bounce();
	else
		ra3Finish(FALSE);
	f.nearEnd = FALSE;
	// (ours) what listens for its landing: AudioDynamicsCollide, DamageDynamicsCollide, EnableDynamicsCollide. The old update told them in
	// the frame it was no longer above the ground
	Object *obj = getObject();
	if (ra3NewUpdate() && !obj->isDestroyed() && !obj->isKindOf(KINDOF_AIRCRAFT))
	{
		Coord3D normal;
		normal.x = normal.y = 0.0f;
		normal.z = -1.0f;
		obj->onCollide(nullptr, obj->getPosition(), &normal);
	}
}

//-------------------------------------------------------------------------------------------------
/// (7CE130) the curve's end: a falling one SPLATTED; a stunned one lies for ShockStunnedTimeLow to High, a dead one DYING and SPLATTED
void RA3PhysicsBehavior::ra3EndFlailing()
{
	Object *obj = getObject();
	const RA3PhysicsBehaviorModuleData *d = getRA3PhysicsBehaviorModuleData();
	const Drawable *draw = obj->getDrawable();
	if (draw != nullptr && draw->getModelConditionFlags().test(MODELCONDITION_FREEFALL))
	{
		obj->setModelConditionState(MODELCONDITION_SPLATTED);
		obj->clearModelConditionState(MODELCONDITION_FREEFALL);
		obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
	}
	if (!getIsStunned() || (m_ra3StunFrames > 0 && !obj->isEffectivelyDead()))
		return;
	obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
	obj->clearModelConditionState(MODELCONDITION_FREEFALL);
	if (obj->isEffectivelyDead())
	{
		obj->setModelConditionState(MODELCONDITION_DYING);
		obj->setModelConditionState(MODELCONDITION_SPLATTED);
	}
	else if (m_flight != nullptr && m_flight->nearEnd)
		setStunned(FALSE);
	else
	{
		obj->setModelConditionState(MODELCONDITION_STUNNED);
		m_ra3StunFrames = d->m_shockStunnedTimeLow == d->m_shockStunnedTimeHigh ? (Int)d->m_shockStunnedTimeLow
			: GameLogicRandomValue((Int)d->m_shockStunnedTimeLow, (Int)d->m_shockStunnedTimeHigh);
	}
}

//-------------------------------------------------------------------------------------------------
/// (7D64E0, its start) lying, then getting up for ShockStandingTime, then up; a dead one's frames do not run
void RA3PhysicsBehavior::ra3StunStep()
{
	Object *obj = getObject();
	if (!getIsStunned() || m_ra3StunFrames <= 0 || obj->isEffectivelyDead() || --m_ra3StunFrames > 0)
		return;
	const Drawable *draw = obj->getDrawable();
	if (draw != nullptr && draw->getModelConditionFlags().test(MODELCONDITION_STUNNED))
	{
		obj->clearModelConditionState(MODELCONDITION_STUNNED);
		obj->setModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
		m_ra3StunFrames = (Int)getRA3PhysicsBehaviorModuleData()->m_shockStandingTime;
		RA3ObjectExtension::setStandUpFrame(obj, 0);	// (it may fire again: RA3ObjectExtension::knockHoldsFire)
	}
	if (m_ra3StunFrames <= 0)
		setStunned(FALSE);
}

//-------------------------------------------------------------------------------------------------
/// (757950) stunned till setStunned(FALSE), not one with ShockwaveResistance 100 or in one; no more: the looks and the frames go. The
/// frames of RA3ObjectExtension only say that it is (FOREVER): this update counts
void RA3PhysicsBehavior::setStunned(Bool on)
{
	if (!ra3NewUpdate())
	{
		RA3PhysicsOldSteps::setStunned(on);
		return;
	}
	Object *obj = getObject();
	if (on && (RA3MetaImpactNugget::shockResistanceOf(obj) >= 100.0f || RA3MetaImpactNugget::shockResistanceOf(obj->getContainedBy()) >= 100.0f))
		on = FALSE;
	const Bool was = getIsStunned();
	RA3PhysicsOldSteps::setStunned(on);
	if (on)
	{
		m_ra3StunFrames = 0;
		RA3ObjectExtension::setStandUpFrame(obj, FOREVER);
		RA3ObjectExtension::setKnockdownUntil(obj, FOREVER);
		setWakeFrame(obj, UPDATE_SLEEP_NONE);
		return;
	}
	obj->clearModelConditionState(MODELCONDITION_STUNNED_STANDING_UP);
	obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
	obj->clearModelConditionState(MODELCONDITION_STUNNED);
	m_ra3StunFrames = 0;
	if (was)
	{
		RA3ObjectExtension::setStandUpFrame(obj, 0);
		RA3ObjectExtension::setKnockdownUntil(obj, 0);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3Bounce()
{
	RA3Flight &f = *m_flight;
	++f.bounces;
	const size_t cnt = f.pts.size();
	if (cnt < 2)
	{
		ra3Finish(FALSE);
		return;
	}
	Object *obj = getObject();
	Real dx = f.pts[cnt - 1].x - f.pts[cnt - 2].x, dy = f.pts[cnt - 1].y - f.pts[cnt - 2].y;
	const Real l2 = dx * dx + dy * dy;
	if (l2 > 1e-4f)
	{
		const Real inv = 1.0f / sqrtf(l2);
		dx *= inv;
		dy *= inv;
	}
	const Real ex = f.end.x - f.start.x, ey = f.end.y - f.start.y;
	const Real half = (Real)(sqrt((double)ex * ex + (double)ey * ey) * 0.5);
	const Coord3D *at = obj->getPosition();
	Coord3D to;
	to.x = half * dx + at->x;
	to.y = dy * half + at->y;
	to.z = ra3LayerGround(to.x, to.y, at->z);
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u: bounce %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), f.bounces);
	ra3LaunchCurve(to, f.apex * 0.35f, f.speed * 0.85f, nullptr, nullptr);
	if (f.tumble || getRA3PhysicsBehaviorModuleData()->m_tumbleRandomly)
		for (Int i = 0; i < 3; ++i)
			f.omega[i] *= 0.35f;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3Finish(Bool keepMatrix)
{
	RA3Flight &f = *m_flight;
	Object *obj = getObject();
	f.pts.clear();
	f.index = 0;
	if (ra3NewUpdate())
		obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
	if (f.matrixLerp)
	{
		f.matrixLerp = FALSE;
		if (!keepMatrix)
			obj->setTransformMatrix(&f.endMtx);
	}
	f.bounces = 0;
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u: landed at %.1f %.1f %.1f%s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z, keepMatrix ? " (taken out of its flight)" : "");
	if (f.releaseHeld)
	{
		f.releaseHeld = FALSE;
		obj->clearDisabled(DISABLED_HELD);
		RA3WeaponStatuses::set(obj, "LIFTED_INTO_AIR", FALSE);
		const char *flailClearOld = GGC_LOGIC_ENV("GGC_RA3_YURIKO_DROP_FLAIL_CLEAR_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(flailClearOld != nullptr && flailClearOld[0] == '1'))
		{
			obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			obj->clearModelConditionState(MODELCONDITION_IMPENDING_DOOM);
		}
	}
	if (ra3NewUpdate() && obj->isDisabledByType(DISABLED_FREEFALL))
		obj->clearDisabled(DISABLED_FREEFALL);
	if (keepMatrix)
	{
		f.launcher = INVALID_ID;
		return;
	}
	setFlag(ALLOW_TO_FALL, false);
	if (!ra3NewUpdate() && (getFlag(IS_STUNNED) ||
	    (RA3ObjectExtension::standUpFrame(obj) && RA3ObjectExtension::knockLies(obj))))
	{
		obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
		obj->setModelConditionState(MODELCONDITION_STUNNED);
	}
	if (ra3NewUpdate() && (f.killOnLand || getRA3PhysicsBehaviorModuleData()->m_killWhenRestingOnGround))
		obj->setModelConditionState(MODELCONDITION_SPLATTED);
	if ((f.killOnLand || getRA3PhysicsBehaviorModuleData()->m_killWhenRestingOnGround) && !obj->isEffectivelyDead())
		obj->kill();
	if (f.landWeapon)
	{
		const WeaponTemplate *w = f.landWeapon;
		f.landWeapon = nullptr;
		Object *from = TheGameLogic->findObjectByID(f.launcher);
		if (TheWeaponStore && !obj->isDestroyed())
			TheWeaponStore->createAndFireTempWeapon(w, from ? from : obj, obj);
	}
	if (TheAI && !obj->isDestroyed() && !obj->isEffectivelyDead())
		RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(obj, f.launcher, TRUE);
	f.launcher = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3AbortFlight()
{
	if (ra3InFlight())
		ra3Finish(TRUE);
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3XferFlight(Xfer *xfer)
{
	Bool has = m_flight != nullptr;
	xfer->xferBool(&has);
	if (!has)
		return;
	RA3Flight &f = ra3Flight();
	UnsignedInt n = (UnsignedInt)f.pts.size();
	xfer->xferUnsignedInt(&n);
	if (xfer->getXferMode() == XFER_LOAD)
		f.pts.resize(n);
	for (RA3Ballistic::Vec &v : f.pts)
	{
		xfer->xferReal(&v.x);
		xfer->xferReal(&v.y);
		xfer->xferReal(&v.z);
	}
	xfer->xferCoord3D(&f.start);
	xfer->xferCoord3D(&f.end);
	for (Int i = 0; i < 3; ++i)
	{
		xfer->xferReal(&f.omega[i]);
		xfer->xferReal(&f.angle[i]);
	}
	xfer->xferMatrix3D(&f.startMtx);
	xfer->xferMatrix3D(&f.endMtx);
	xfer->xferReal(&f.speed);
	xfer->xferReal(&f.apex);
	xfer->xferInt(&f.count);
	xfer->xferUnsignedInt(&f.index);
	xfer->xferInt(&f.bounces);
	xfer->xferBool(&f.forceBounce);
	xfer->xferBool(&f.killOnLand);
	xfer->xferBool(&f.nearEnd);
	xfer->xferBool(&f.frozen);
	xfer->xferBool(&f.matrixLerp);
	xfer->xferBool(&f.tumble);
	xfer->xferBool(&f.orient);
	xfer->xferBool(&f.releaseHeld);
	xfer->xferObjectID(&f.launcher);
	AsciiString w = f.landWeapon ? f.landWeapon->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString(&w);
	if (xfer->getXferMode() == XFER_LOAD)
		f.landWeapon = w.isEmpty() ? nullptr : TheWeaponStore->findWeaponTemplate(w);
	xfer->xferUnsignedInt(&f.launchFrame);
	xfer->xferBool(&f.flungActive);
	xfer->xferBool(&f.flungWaiting);
	xfer->xferUnsignedInt(&f.flungWaitUntil);
	xfer->xferBool(&f.flungBallistic);
	xfer->xferBool(&f.straightFlight);
	xfer->xferBool(&f.descendActive);
	xfer->xferReal(&f.descendZ);
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsBehavior::floorHeight(Object *obj, Real x, Real y, Real oldZ)
{
	// do not allow object to pass through the ground
	Real groundZ = TheTerrainLogic->getLayerHeight(x, y, obj->getLayer());
	if( obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
	{
		groundZ += obj->getCarrierDeckHeight();
	}
	// OpenCNC (Red Alert 3): a ship's floor is the sea (the submarines' under its surface); a sunk one goes down.
	// Below that height (a submarine coming up, at its locomotor's pace), the floor is where it is
	if (obj->getLayer() == LAYER_GROUND && !obj->isEffectivelyDead())
	{
		const AIUpdateInterface *ai = obj->getAI();
		const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
		const RA3Locomotor *ra3Loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
		Real seaZ;
		// OpenCNC (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744; 744630 changes z directly, t33c E's steps exact: E3) one stepping as
		// the original's (RA3Locomotor::ra3SeaStepOn) stands where it is above the sea's level too (no fall to it); else as before
		if (ra3Loco && ra3Loco->getSeaLevelZ(x, y, &seaZ) && seaZ > groundZ)
		{
			if (RA3Locomotor::ra3LocoXsdOn(obj))
				seaZ += ra3Loco->getRA3SpeedHeightOffset();
			groundZ = ra3Loco->ra3SeaStepOn() ? max(oldZ, groundZ) : min(seaZ, max(oldZ, groundZ));
		}
		// (R7.8 (2)) a building floating on the sea (RA3BuildabilityGrid::settleOnWater) stays on it
		else if (!ra3Loco && obj->isKindOf(KINDOF_STRUCTURE) && RA3WeaponStatuses::isOn(obj, "OVER_WATER") &&
		         TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > groundZ)
			groundZ = seaZ;
		// Falling aircraft wrecks (KillWhenRestingOnGround, e.g. SovietAntiGroundAircraft_Dying) impact at the water surface
		else if (!ra3Loco && RA3Pathfinder::ra3Rules4Game() &&
		         !(GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD")[0] == '1') &&
		         obj->getPhysics() != nullptr && obj->getPhysics()->getKillWhenRestingOnGround() &&
		         TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > groundZ)
			groundZ = seaZ;
		// (V3 of the comparison with the original) an aircraft down at its airfield stands on its pad: the pad's bone
		// (Runway<c>Park<r>Han, 5 over the airfield's floor). It fell to the ground under it -- on a floating airfield
		// the sea's floor, under the water: the parked aircraft were not seen, a landing one sank out of sight, one
		// taking off came up through the water 10-19 frames late (the original's test2). GGC_RA3_PAD_OLD=1: as before
		const char *kirovZOld = GGC_LOGIC_ENV("GGC_RA3_KIROV_KINEMATIC_Z_OLD");
		const LocomotorSurfaceTypeMask legalSurf = ai ? ai->getCurLocomotorLegalSurfaces() : NO_SURFACES;
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(kirovZOld != nullptr && kirovZOld[0] == '1') &&
		    ra3Loco && (legalSurf & LOCOMOTORSURFACE_AIR) != 0 &&
		    (legalSurf & LOCOMOTORSURFACE_WATER) == 0 &&
		    TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > groundZ)
			groundZ = seaZ;
		const Bool padOld = GGC_LOGIC_ENV("GGC_RA3_PAD_OLD") && GGC_LOGIC_ENV("GGC_RA3_PAD_OLD")[0] == '1';
		if (!padOld && ai && obj->isKindOf(KINDOF_AIRCRAFT) && ai->getCurLocomotorSetType() == LOCOMOTORSET_TAXIING)
			if (Object *producer = TheGameLogic->findObjectByID(obj->getProducerID()))
				for (BehaviorModule **m = producer->getBehaviorModules(); *m; ++m)
					if (ParkingPlaceBehaviorInterface *pp = (*m)->getParkingPlaceBehaviorInterface())
					{
						if (pp->hasReservedSpace(obj->getID()))
						{
							ParkingPlaceBehaviorInterface::PPInfo info;
							pp->calcPPInfo(obj->getID(), &info);
							const Real dx = info.parkingSpace.x - x, dy = info.parkingSpace.y - y;
							if (dx * dx + dy * dy < 30.0f * 30.0f && info.parkingSpace.z > groundZ)
								groundZ = info.parkingSpace.z;
						}
						break;
					}
	}
	return groundZ;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::applyMotiveForce(const Coord3D *force)
{
	if (ra3NewUpdate())
		return;
	m_motiveForceExpires = 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_motiveFrame != now)
	{
		m_accel.sub(m_motiveAccel);
		m_motiveAccel.zero();
		m_motiveFrame = now;
	}
	const Coord3D before = m_accel;
	applyForce(force);
	m_motiveAccel.x += m_accel.x - before.x;
	m_motiveAccel.y += m_accel.y - before.y;
	m_motiveAccel.z += m_accel.z - before.z;
	m_motiveForceExpires = TheGameLogic->getFrame() + RA3_MOTIVE_FRAMES;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::resetDynamicPhysics()
{
	m_motiveAccel.zero();
	RA3PhysicsOldSteps::resetDynamicPhysics();
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3HoldHeight()
{
	if (ra3NewUpdate())
		return;
	m_ra3HeightHeld = TRUE;
	m_vel.z = 0.0f;
	m_velMag = RA3_INVALID_VEL_MAG;
	const Coord3D none = { 0.0f, 0.0f, 0.0f };
	applyMotiveForce(&none);	// (awake this frame; the locomotor moves it)
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsBehavior::getGravity() const
{
	return TheGlobalData->m_gravity * getRA3PhysicsBehaviorModuleData()->m_gravityMultiplier;
}

//-------------------------------------------------------------------------------------------------
Int RA3PhysicsBehavior::getUpdatePhaseSlot() const
{
	return getObject()->isKindOf(KINDOF_PROJECTILE) ? 1 : 2;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3PhysicsBehavior::calcSleepTime() const
{
	if (m_crushKillFrame != 0)
		return UPDATE_SLEEP_NONE;
	if (m_flight != nullptr && (m_flight->flungWaiting || m_flight->straightFlight || m_flight->descendActive || !m_flight->pts.empty()))
		return UPDATE_SLEEP_NONE;
	if (ra3NewUpdate() && !ra3FallsAsBefore())
		return getIsStunned() && m_ra3StunFrames > 0 ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
	return RA3PhysicsOldSteps::calcSleepTime();
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3MoverPose(Matrix3D &mtx, const Coord3D &prevPos)
{
	const AIUpdateInterface *ai = getObject()->getAI();
	const RA3Mover *mover = ai ? RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() : nullptr;
	if (mover == nullptr)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	Coord3D pos;
	Real ax, ay;
	if (mover->takePose(frame, &pos, &ax, &ay))
	{
		const Real z = mtx.Get_Z_Translation();
		mtx.Set(ax, -ay, 0.0f, pos.x,
		        ay, ax, 0.0f, pos.y,
		        0.0f, 0.0f, 1.0f, z);
		m_vel.x = pos.x - prevPos.x;
		m_vel.y = pos.y - prevPos.y;
		m_velMag = RA3_INVALID_VEL_MAG;
	}
	else if (mover->steppedBefore(frame))
	{
		const Coord3D ra3Kept = m_vel;
		m_vel.x = 0.0f;
		m_vel.y = 0.0f;
		m_velMag = RA3_INVALID_VEL_MAG;
		if (RA3Mover::wingSpeedCarry(getObject()))
			m_vel = ra3Kept;
	}
}

//-------------------------------------------------------------------------------------------------
DECLARE_PERF_TIMER(RA3PhysicsBehavior)
/** 7D64E0: the stun's frames, then the next point of the curve or its end; it sleeps when there is neither. Red Alert 3's physics has no
	velocity, no gravity, no friction and no ground: a unit's place is its locomotor's (RA3Locomotor::ra3PlacePose, handleBehaviorZ) */
UpdateSleepTime RA3PhysicsBehavior::update()
{
	if (!ra3NewUpdate() || ra3FallsAsBefore())
		return ra3OldUpdate();
	USE_PERF_TIMER(RA3PhysicsBehavior)
	UnitTrace::PhysScope unitTraceScope(this, getObject());

	ra3CrushTimer();
	if (m_flight != nullptr && (m_flight->descendActive || m_flight->flungWaiting || m_flight->straightFlight))
		return ra3SpecialFlightUpdate();
	if (!getFlag(UPDATE_EVER_RUN))
	{
		setFlag(UPDATE_EVER_RUN, true);
		ra3RaiseToFloor();
	}
	if (ra3Halted())
		return UPDATE_SLEEP_NONE;
	ra3StunStep();
	if (ra3InFlight())
	{
		if (m_flight->launchFrame != TheGameLogic->getFrame())
			ra3StepOfCurve();
	}
	else if (getIsStunned() && m_ra3StunFrames <= 0)
		ra3EndFlailing();	// (stunned where it stands, thrown nowhere: it lies down)
	return calcSleepTime();
}

//-------------------------------------------------------------------------------------------------
/// (6F4580, 6F45D0: +240) flying or stunned and disabled by anything but PARALYZED and FREEFALL (70F090: 0x90): nothing goes on
Bool RA3PhysicsBehavior::ra3Halted() const
{
	if (!ra3InFlight() && !getIsStunned())
		return FALSE;
	const Object *obj = getObject();
	for (Int k = 0; k < DISABLED_COUNT; ++k)
	{
		if (k == DISABLED_PARALYZED || k == DISABLED_FREEFALL || !obj->isDisabledByType((DisabledType)k))
			continue;
		if (k == DISABLED_HELD && m_flight != nullptr && m_flight->releaseHeld)	// (ours: held till it lands)
			continue;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (ours, as the old update's floor) made below the ground and nothing to move it: put on it, once
void RA3PhysicsBehavior::ra3RaiseToFloor()
{
	Object *obj = getObject();
	if (m_pui != nullptr || ra3InFlight() || obj->getContainedBy() != nullptr || obj->isDisabledByType(DISABLED_HELD))
		return;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	if (ai != nullptr && ai->getRA3CurLocomotor() != nullptr)
		return;
	const Coord3D at = *obj->getPosition();
	const Real floorZ = floorHeight(obj, at.x, at.y, at.z);
	if (at.z < floorZ)
		obj->setPositionZ(floorZ);
}

//-------------------------------------------------------------------------------------------------
/// Command & Conquer 3's dead in the air fall by the GameData's gravity (1.9: 639550, not all read): the old update does it as before.
/// Red Alert 3's stay where they are: what falls is thrown (771420)
Bool RA3PhysicsBehavior::ra3FallsAsBefore() const
{
	const Object *obj = getObject();
	return Sage::tiberiumGame() && obj->isEffectivelyDead() && m_pui == nullptr && !ra3InFlight() && m_crushKillFrame == 0 &&
		!(m_flight != nullptr && (m_flight->descendActive || m_flight->flungWaiting || m_flight->straightFlight)) && obj->isAboveTerrain();
}

void RA3PhysicsBehavior::ra3WakeToFall()
{
	if (ra3NewUpdate() && ra3FallsAsBefore())
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3MovesItself() const
{
	return ra3InFlight() || getIsStunned() ||
		(m_flight != nullptr && (m_flight->descendActive || m_flight->flungWaiting || m_flight->straightFlight));
}

//-------------------------------------------------------------------------------------------------
/// (6FD200) from its pose at this frame's start to where it is
Coord3D RA3PhysicsBehavior::ra3MovedNow() const
{
	const Object *obj = getObject();
	Coord3D v = *obj->getPosition();
	v.sub(RA3ObjectExtension::poseSaved(obj));
	return v;
}

//-------------------------------------------------------------------------------------------------
const Coord3D *RA3PhysicsBehavior::getVelocity() const
{
	if (!ra3NewUpdate())
		return RA3PhysicsOldSteps::getVelocity();
	const Coord3D moved = ra3MovedNow();
	RA3ObjectExtension::poseVelocity(getObject(), m_ra3PoseVel, moved.x != 0.0f || moved.y != 0.0f || moved.z != 0.0f);
	return &m_ra3PoseVel;
}

//-------------------------------------------------------------------------------------------------
Real RA3PhysicsBehavior::getVelocityMagnitude() const
{
	return ra3NewUpdate() ? getVelocity()->length() : RA3PhysicsOldSteps::getVelocityMagnitude();
}

//-------------------------------------------------------------------------------------------------
/// its mover, when it stepped in this frame or the last
static const RA3Mover *ra3SteppingMover(const Object *obj)
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const RA3Mover *mover = ai != nullptr ? ai->getRA3Mover() : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	return mover != nullptr && (mover->steppedBefore(now) || mover->steppedBefore(now + 1)) ? mover : nullptr;
}

Real RA3PhysicsBehavior::getForwardSpeed2D() const
{
	if (!ra3NewUpdate())
		return RA3PhysicsOldSteps::getForwardSpeed2D();
	if (const RA3Mover *mover = ra3SteppingMover(getObject()))
		return mover->getLoco().reverse ? -mover->getLoco().speed : mover->getLoco().speed;
	const Coord3D *v = getVelocity(), *dir = getObject()->getUnitDirectionVector2D();
	return v->x * dir->x + v->y * dir->y;
}

Real RA3PhysicsBehavior::getForwardSpeed3D() const
{
	if (!ra3NewUpdate())
		return RA3PhysicsOldSteps::getForwardSpeed3D();
	const Coord3D *v = getVelocity();
	const Vector3 dir = getObject()->getTransformMatrix()->Get_X_Vector();
	return v->x * dir.X + v->y * dir.Y + v->z * dir.Z;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::isMotive() const
{
	if (!ra3NewUpdate())
		return RA3PhysicsOldSteps::isMotive();
	const RA3Mover *mover = ra3SteppingMover(getObject());
	return mover != nullptr && mover->getLoco().speed > 0.0f;
}

//-------------------------------------------------------------------------------------------------
/// (ours) what it is over, by the frame: no update clears it
void RA3PhysicsBehavior::ra3AddOverlap(Object *obj)
{
	if (!ra3NewUpdate())
	{
		addOverlap(obj);
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3OverlapFrame != now)
	{
		m_previousOverlap = m_ra3OverlapFrame + 1 == now ? m_currentOverlap : INVALID_ID;
		m_ra3OverlapFrame = now;
	}
	m_currentOverlap = obj->getID();
}

Bool RA3PhysicsBehavior::ra3WasOverlapped(Object *obj) const
{
	return ra3NewUpdate() ? m_ra3OverlapFrame == TheGameLogic->getFrame() && obj->getID() == m_previousOverlap : wasPreviouslyOverlapped(obj);
}

ObjectID RA3PhysicsBehavior::getCurrentOverlap() const
{
	return ra3NewUpdate() && m_ra3OverlapFrame + 1 < TheGameLogic->getFrame() ? INVALID_ID : m_currentOverlap;
}

ObjectID RA3PhysicsBehavior::getPreviousOverlap() const
{
	return ra3NewUpdate() && m_ra3OverlapFrame + 1 < TheGameLogic->getFrame() ? INVALID_ID : m_previousOverlap;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3CrushTimer()
{
	if (m_crushKillFrame != 0 && TheGameLogic->getFrame() >= m_crushKillFrame)
	{
		m_crushKillFrame = 0;
		Object *victim = getObject();
		if (!victim->isEffectivelyDead()
			&& !RA3Crush::kill(TheGameLogic->findObjectByID(m_crushKiller), m_crushKiller, victim, FALSE))
		{
			DamageInfo damageInfo;
			damageInfo.in.m_damageType = DAMAGE_CRUSH;
			damageInfo.in.m_deathType = DEATH_CRUSHED;
			damageInfo.in.m_sourceID = m_crushKiller;
			damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
			victim->attemptDamage(&damageInfo);
		}
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3PhysicsBehavior::ra3OldUpdate()
{
	USE_PERF_TIMER(RA3PhysicsBehavior)
	UnitTrace::PhysScope unitTraceScope(this, getObject());

	ra3CrushTimer();
	if (m_flight != nullptr && (m_flight->descendActive || m_flight->flungWaiting || m_flight->straightFlight))
		return ra3SpecialFlightUpdate();
	if (m_flight != nullptr && !m_flight->pts.empty())
		return ra3FlightUpdate();

	Object *obj = getObject();
	const RA3PhysicsBehaviorModuleData *d = getRA3PhysicsBehaviorModuleData();
	Bool airborneAtStart = obj->isAboveTerrain();
	Real activeVelZ = 0;
	Coord3D bounceForce;
	Bool gotBounceForce = false;

	DEBUG_ASSERTCRASH(!getFlag(IS_IN_UPDATE), ("impossible"));
	setFlag(IS_IN_UPDATE, true);

	if (!getFlag(UPDATE_EVER_RUN))
		setFlag(WAS_AIRBORNE_LAST_FRAME, airborneAtStart);

	Coord3D prevPos = *obj->getPosition();
	m_prevAccel = m_accel;
	m_motiveAccel.zero();
	static const Bool projLog = getenv("GGC_RA3_PROJLOG") != nullptr;
	if (projLog && obj->isKindOf(KINDOF_PROJECTILE))
		fprintf(stderr, "[ra3proj] frame %u %u %s at %.1f %.1f %.1f vel %.2f %.2f %.2f\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), prevPos.x, prevPos.y, prevPos.z, m_vel.x, m_vel.y, m_vel.z);

	if (!obj->isDisabledByType(DISABLED_HELD) || ra3TimedHeldMoves(obj))
	{
		Matrix3D mtx = *obj->getTransformMatrix();

		Bool ra3KeepXY = FALSE;
		const Real ra3KeepX = mtx.Get_X_Translation(), ra3KeepY = mtx.Get_Y_Translation();
		if (!ra3StopDriftOld())
		{
			const AIUpdateInterface *ai = obj->getAI();
			const RA3Mover *mover = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() : nullptr;
			if (mover != nullptr && RA3Mover::wingSpeedCarry(obj))
				mover = nullptr;
			if (mover != nullptr && mover->steppedBefore(TheGameLogic->getFrame()))
			{
				m_vel.x = 0.0f;
				m_vel.y = 0.0f;
				m_velMag = RA3_INVALID_VEL_MAG;
				ra3KeepXY = ra3StopKeepOn(obj);
			}
		}

		const Bool heightHeld = m_ra3HeightHeld;
		m_ra3HeightHeld = FALSE;
		const Real oldPosZ = integrateMotion(mtx);
		if (heightHeld)
		{
			mtx.Set_Z_Translation(oldPosZ);
			m_vel.z = 0.0f;
			m_velMag = RA3_INVALID_VEL_MAG;
		}
		if (ra3KeepXY)
		{
			mtx.Set_X_Translation(ra3KeepX);
			mtx.Set_Y_Translation(ra3KeepY);
			m_vel.x = 0.0f;
			m_vel.y = 0.0f;
			m_velMag = RA3_INVALID_VEL_MAG;
		}

		if (_isnan(mtx.Get_X_Translation()) || _isnan(mtx.Get_Y_Translation()) || _isnan(mtx.Get_Z_Translation()))
		{
			DEBUG_CRASH(("Object position is NAN, deleting."));
			TheGameLogic->destroyObject(obj);
		}

		if (getIsStunned())
		{
			if ((fabs(m_vel.x) < RA3_STUN_RELIEF_EPSILON &&
			     fabs(m_vel.y) < RA3_STUN_RELIEF_EPSILON &&
			     fabs(m_vel.z) < RA3_STUN_RELIEF_EPSILON) ||
			    obj->isSignificantlyAboveTerrain() == FALSE)
			{
				setStunned(false);
				if (!RA3ObjectExtension::knockLies(getObject()))
					getObject()->clearModelConditionState(MODELCONDITION_STUNNED);
			}
		}

		if (getFlag(HAS_PITCHROLLYAW))
		{
			Real yawRateToUse = m_yawRate * d->m_old.m_pitchRollYawFactor;
			Real pitchRateToUse = m_pitchRate * d->m_old.m_pitchRollYawFactor;
			Real rollRateToUse = m_rollRate * d->m_old.m_pitchRollYawFactor;
			Real offset = getCenterOfMassOffset();
			if (offset != 0.0f)
			{
				Vector3 xvec = mtx.Get_X_Vector();
				Real xy = sqrtf(sqr(xvec.X) + sqr(xvec.Y));
				Real pitchAngle = DETMATH_atan2(xvec.Z, xy);
				Real remainingAngle = (offset > 0) ? ((PI / 2) - pitchAngle) : (-(PI / 2) + pitchAngle);
				Real s = Sin(remainingAngle);
				pitchRateToUse *= s;
			}
			mtx.Rotate_X(rollRateToUse);
			mtx.Rotate_Y(pitchRateToUse);
			mtx.Rotate_Z(yawRateToUse);
		}

		ra3MoverPose(mtx, prevPos);

		const Real groundZ = floorHeight(obj, mtx.Get_X_Translation(), mtx.Get_Y_Translation(), oldPosZ);
		gotBounceForce = handleBounce(oldPosZ, mtx.Get_Z_Translation(), groundZ, &bounceForce);

		activeVelZ = m_vel.z;
		if (mtx.Get_Z_Translation() <= groundZ)
		{
			Real dz = groundZ - mtx.Get_Z_Translation();
			m_vel.z += dz;
			if (m_vel.z > 0.0f)
				m_vel.z = 0.0f;
			m_velMag = RA3_INVALID_VEL_MAG;
			mtx.Set_Z_Translation(groundZ);

			if (d->m_killWhenRestingOnGround && RA3Pathfinder::ra3Rules4Game() &&
			    !(GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD")[0] == '1'))
			{
				Real seaZ = 0.0f;
				if (TheTerrainLogic->isUnderwater(mtx.Get_X_Translation(), mtx.Get_Y_Translation(), &seaZ) && groundZ >= seaZ - 0.1f)
				{
					m_vel.x = 0.0f;
					m_vel.y = 0.0f;
					m_vel.z = 0.0f;
					m_velMag = RA3_INVALID_VEL_MAG;
				}
			}

			setFlag(ALLOW_TO_FALL, false);

			if (getFlag(IS_STUNNED))
			{
				obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
				obj->setModelConditionState(MODELCONDITION_STUNNED);
			}
			else if (RA3ObjectExtension::standUpFrame(obj) && RA3ObjectExtension::knockLies(obj))
			{
				obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
				obj->setModelConditionState(MODELCONDITION_STUNNED);
			}
		}
		else if (mtx.Get_Z_Translation() > groundZ)
		{
			if (getFlag(IS_IN_FREEFALL))
			{
				obj->setDisabled(DISABLED_FREEFALL);
				obj->setModelConditionState(MODELCONDITION_FREEFALL);
			}
			else if (getFlag(STICK_TO_GROUND) && !getFlag(ALLOW_TO_FALL))
			{
				mtx.Set_Z_Translation(groundZ);
				if (d->m_killWhenRestingOnGround && RA3Pathfinder::ra3Rules4Game() &&
				    !(GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD") && GGC_LOGIC_ENV("GGC_RA3_FALLING_WRECK_WATER_OLD")[0] == '1'))
				{
					Real seaZ = 0.0f;
					if (TheTerrainLogic->isUnderwater(mtx.Get_X_Translation(), mtx.Get_Y_Translation(), &seaZ) && groundZ >= seaZ - 0.1f)
					{
						m_vel.x = 0.0f;
						m_vel.y = 0.0f;
						m_vel.z = 0.0f;
						m_velMag = RA3_INVALID_VEL_MAG;
					}
				}
			}
		}

		if (gotBounceForce)
		{
			Real yawAngle = getObject()->getTransformMatrix()->Get_Z_Rotation();
			setAngles(yawAngle, 0.0f, 0.0f);
			Matrix3D afterBounceMatrix = *getObject()->getTransformMatrix();
			afterBounceMatrix.Set_Translation(mtx.Get_Translation());
			obj->setTransformMatrix(&afterBounceMatrix);
		}
		else
		{
			obj->setTransformMatrix(&mtx);
		}
	}
	else if (RA3Pathfinder::ra3Rules4Game() &&
	         !(GGC_LOGIC_ENV("GGC_RA3_STASIS_VEL_SCRUB_OLD") && GGC_LOGIC_ENV("GGC_RA3_STASIS_VEL_SCRUB_OLD")[0] == '1') &&
	         !RA3Mover::wingSpeedCarry(obj))
	{
		m_vel.x = 0.0f;
		m_vel.y = 0.0f;
		m_velMag = RA3_INVALID_VEL_MAG;
	}

	m_accel.zero();
	m_previousOverlap = m_currentOverlap;
	m_currentOverlap = INVALID_ID;

	if (gotBounceForce && getFlag(ALLOW_BOUNCE))
		applyForce(&bounceForce);

	Bool airborneAtEnd = obj->isAboveTerrain();
	const Bool ra3Flyer = obj->isKindOf(KINDOF_AIRCRAFT);
	if (getFlag(WAS_AIRBORNE_LAST_FRAME) && !airborneAtEnd && !getFlag(IMMUNE_TO_FALLING_DAMAGE) && !ra3Flyer)
	{
		doBounceSound(prevPos);
		Coord3D normal;
		normal.x = normal.y = 0.0f;
		normal.z = -1.0f;
		obj->onCollide(nullptr, obj->getPosition(), &normal);

		Real netSpeed = -activeVelZ - d->m_old.m_minFallSpeedForDamage;
		const Bool ra3NoFallDamage = RA3Pathfinder::ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RA3_FALLDAMAGE_OLD") && GGC_LOGIC_ENV("GGC_RA3_FALLDAMAGE_OLD")[0] == '1');
		if (netSpeed > 0.0f && m_pui == nullptr && !ra3NoFallDamage)
		{
			const Real MIN_ANGLE_TAN = 3.0f;
			const Real TINY_DELTA = 0.01f;
			if ((fabs(m_vel.x) <= TINY_DELTA || fabs(activeVelZ / m_vel.x) >= MIN_ANGLE_TAN) &&
			    (fabs(m_vel.y) <= TINY_DELTA || fabs(activeVelZ / m_vel.y) >= MIN_ANGLE_TAN))
			{
				Real damageAmt = netSpeed * getMass() * d->m_old.m_fallHeightDamageFactor;
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = DAMAGE_FALLING;
				damageInfo.in.m_deathType = DEATH_SPLATTED;
				damageInfo.in.m_sourceID = obj->getID();
				damageInfo.in.m_amount = damageAmt;
				damageInfo.in.m_shockWaveAmount = 0.0f;
				obj->attemptDamage(&damageInfo);
				if (obj->isEffectivelyDead())
					obj->setModelConditionState(MODELCONDITION_SPLATTED);
			}
		}
	}

	if (!airborneAtEnd)
	{
		setFlag(IS_IN_FREEFALL, false);
		if (obj->isDisabledByType(DISABLED_FREEFALL))
			obj->clearDisabled(DISABLED_FREEFALL);
		obj->clearModelConditionState(MODELCONDITION_FREEFALL);
	}

	if (d->m_killWhenRestingOnGround && !airborneAtEnd && isRA3VerySmall3D(m_vel))
	{
		if (!obj->isKindOf(KINDOF_DRONE) || obj->isEffectivelyDead() || obj->isDisabledByType(DISABLED_UNMANNED))
			obj->kill();
	}

	setFlag(UPDATE_EVER_RUN, true);
	setFlag(WAS_AIRBORNE_LAST_FRAME, airborneAtEnd);
	setFlag(IS_IN_UPDATE, false);
	return calcSleepTime();
}

//-------------------------------------------------------------------------------------------------
/// (Command & Conquer 3 1.9: 655AD7-655AEF, 6054EE, E2) its AI's collision asks first whether either is a squad's member (what made it is a
/// HORDE) and does nothing then: a member never holds up its own squad, nor anyone else. Not done: its status word's bit 6 (+0x80)
static Bool cc3MemberCollides(const Object *obj, const Object *other)
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_MEMBER_COLLIDE_OLD");
	if (!Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return FALSE;
	return CC3HordeMemberUpdate::squadOf(obj) != nullptr || CC3HordeMemberUpdate::squadOf(other) != nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::onCollide(Object *other, const Coord3D *loc, const Coord3D *normal)
{
	if (m_pui != nullptr)
	{
		if (m_pui->projectileHandleCollision(other))
			return;
	}

	Object *obj = getObject();
	Object *objContainedBy = obj->getContainedBy();

	if (other == nullptr)
	{
		if (objContainedBy)
			objContainedBy->onCollide(other, loc, normal);
		return;
	}

	Object *otherContainedBy = other->getContainedBy();
	if (otherContainedBy == obj || objContainedBy == other)
		return;

	if (obj->testStatus(OBJECT_STATUS_PARACHUTING) && other->testStatus(OBJECT_STATUS_PARACHUTING))
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai != nullptr && ai->getIgnoredObstacleID() == other->getID())
	{
		if (obj->isKindOf(KINDOF_INFANTRY) && other->isDisabledByType(DISABLED_UNMANNED))
		{
			RA3ObjectExtension::newPilot(other);
			other->clearDisabled(DISABLED_UNMANNED);
			other->setCaptured(true);
			other->defect(obj->getTeam(), 0);
			RA3Scripts::transferObjectName(obj->getName(), other);
			TheGameLogic->destroyObject(obj);
		}
		return;
	}

	AIUpdateInterface *aiOther = other->getAIUpdateInterface();
	if (aiOther != nullptr && aiOther->getIgnoredObstacleID() == obj->getID())
		return;

	if (isIgnoringCollisionsWith(other->getID()))
		return;

	Bool immobile = obj->isKindOf(KINDOF_IMMOBILE);
	Bool otherImmobile = other->isKindOf(KINDOF_IMMOBILE);

	if (immobile)
		return;

	if (!immobile && !otherImmobile && RA3Pathfinder::ra3Rules4Game() &&
	    !(GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1'))
	{
		const Bool mySub = RA3WeaponStatuses::isOn(obj, "SUBMERGED") && !RA3WeaponStatuses::isOn(obj, "SURFACED");
		const Bool hisSub = RA3WeaponStatuses::isOn(other, "SUBMERGED") && !RA3WeaponStatuses::isOn(other, "SURFACED");
		if (mySub != hisSub)
			return;
	}

	if (RA3Pathfinder::ra3Rules4Game() &&
	    !(GGC_LOGIC_ENV("GGC_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD") && GGC_LOGIC_ENV("GGC_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD")[0] == '1'))
	{
		auto isAirMode = [](const Object *u) -> Bool
		{
			if (!u)
				return FALSE;
			if (u->isKindOf(KINDOF_AIRCRAFT))
				return TRUE;
			const AIUpdateInterface *uai = u->getAI();
			return uai != nullptr && (uai->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
		};
		const Bool myAir = isAirMode(obj);
		const Bool hisAir = isAirMode(other);
		if (myAir != hisAir)
			return;
	}

	PhysicsBehavior *otherPhysics = other->getPhysics();
	if (otherPhysics)
	{
		if (otherPhysics->isIgnoringCollisionsWith(obj->getID()))
			return;
	}
	else if (!otherImmobile)
	{
		return;
	}

	if (checkForRA3OverlapCollision(other))
		return;

	if (ra3NewUpdate() && cc3MemberCollides(obj, other))
	{
		m_lastCollidee = other->getID();
		return;
	}

	if (ai != nullptr && RA3Push::active(obj) && RA3Push::onCollide(obj, other))
		return;

	// (C33E58, E2) no more: the original's physics takes no collisions, its AI's 7B78D0 is RA3Push::onCollide
	if (ra3NewUpdate())
	{
		m_lastCollidee = other->getID();
		return;
	}

	if (ai)
	{
		if (!((obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_PARACHUTING)) && otherImmobile))
		{
			Bool doForce = ai->processCollision(this, other);
			if (!doForce)
				return;
		}
	}

	pushApart(other, otherImmobile);
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::checkForRA3OverlapCollision(Object *other)
{
	const Bool ra3New = ra3NewUpdate();
	// (7A34E0 -> 6DDA50) only while its locomotor's speed is above 0.1
	if ((ra3New ? ra3CarrierSpeed(getObject()) <= 0.1f : isRA3VerySmall3D(*getVelocity())) && !RA3Crush::crushesStationary(getObject()))
		return false;
	// (6FD200) its place before this frame's step
	const Coord3D moved = ra3New ? ra3MovedNow() : *getVelocity();

	Object *crusherMe = getObject();
	Object *crusheeOther = other;

	Bool selfCrushingOther = RA3Crush::mayCrush(crusherMe, crusheeOther, crusherMe->canCrushOrSquish(crusheeOther, TEST_CRUSH_ONLY));
	Bool selfBeingCrushed = RA3Crush::mayCrush(crusheeOther, crusherMe, crusheeOther->canCrushOrSquish(crusherMe, TEST_CRUSH_ONLY));
	// GGC_RA3_CRUSH_STATUS_OLD=1: a grappler crushes nothing and a dragged one is crushed by nobody, as before
	const char *statusOld = GGC_LOGIC_ENV("GGC_RA3_CRUSH_STATUS_OLD");
	if (statusOld != nullptr && statusOld[0] == '1')
	{
		if (RA3WeaponStatuses::isOn(crusherMe, "GRAPPLE_UPDATE_ACTIVE") || RA3WeaponStatuses::isOn(crusheeOther, "IS_BEING_DRAGGED"))
			selfCrushingOther = FALSE;
		if (RA3WeaponStatuses::isOn(crusheeOther, "GRAPPLE_UPDATE_ACTIVE") || RA3WeaponStatuses::isOn(crusherMe, "IS_BEING_DRAGGED"))
			selfBeingCrushed = FALSE;
	}
	else if (RA3Pathfinder::ra3Rules4Game())
	{
		selfCrushingOther = selfCrushingOther && !RA3Crush::statusForbids(crusherMe, crusheeOther);
		selfBeingCrushed = selfBeingCrushed && !RA3Crush::statusForbids(crusheeOther, crusherMe);
	}

	if (selfCrushingOther && selfBeingCrushed)
		return false;
	if (selfBeingCrushed)
		return true;
	if (!selfCrushingOther)
		return false;

	ra3AddOverlap(crusheeOther);
	if (!ra3WasOverlapped(crusheeOther))
	{
		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_CRUSH;
		damageInfo.in.m_deathType = DEATH_CRUSHED;
		damageInfo.in.m_sourceID = crusherMe->getID();
		damageInfo.in.m_amount = 0.0f;
		crusheeOther->attemptDamage(&damageInfo);
	}

	const Coord3D *crusheePos = crusheeOther->getPosition();
	const Coord3D *crusherPos = crusherMe->getPosition();

	BodyModuleInterface *crusheeBody = crusheeOther->getBodyModule();
	Bool frontCrushed = crusheeBody->getFrontCrushed();
	Bool backCrushed = crusheeBody->getBackCrushed();
	if (!(frontCrushed && backCrushed))
	{
		Bool crushIt = FALSE;
		const Coord3D *dir = crusherMe->getUnitDirectionVector2D();
		const Coord3D *crusheeDir = crusheeOther->getUnitDirectionVector2D();
		Real crushPointOffsetDistance = crusheeOther->getGeometryInfo().getMajorRadius() / 2;

		Coord3D crushPointOffset;
		crushPointOffset.x = crusheeDir->x * crushPointOffsetDistance;
		crushPointOffset.y = crusheeDir->y * crushPointOffsetDistance;
		crushPointOffset.z = 0;

		Coord3D comparisonCoord;
		Real dx, dy;

		CrushEnum crushTarget = NO_CRUSH;
		const Bool byDistance = RA3Crush::segmentByDistance();
		if (frontCrushed || backCrushed)
		{
			if (byDistance)
				crushTarget = TOTAL_CRUSH;
			else if (frontCrushed)
				crushTarget = BACK_END_CRUSH;
			else
				crushTarget = FRONT_END_CRUSH;
		}
		else if (byDistance)
		{
			const Real cx = crusheePos->x - crusherPos->x, cy = crusheePos->y - crusherPos->y;
			const Real center2 = cx * cx + cy * cy;
			const Real fx = cx + crushPointOffset.x, fy = cy + crushPointOffset.y;
			const Real front2 = fx * fx + fy * fy;
			const Real bx = cx - crushPointOffset.x, by = cy - crushPointOffset.y;
			const Real back2 = bx * bx + by * by;
			if (center2 <= front2 && center2 <= back2)
				crushTarget = TOTAL_CRUSH;
			else if (back2 <= front2)
				crushTarget = BACK_END_CRUSH;
			else
				crushTarget = FRONT_END_CRUSH;
		}
		else
		{
			Real frontPerpLength, backPerpLength, centerPerpLength;
			Coord3D frontVector, backVector, centerVector;
			{
				comparisonCoord = *crusheePos;
				comparisonCoord.x += crushPointOffset.x;
				comparisonCoord.y += crushPointOffset.y;
				frontVector = comparisonCoord;
				frontVector.x -= crusherPos->x;
				frontVector.y -= crusherPos->y;
				frontVector.z = 0;
				Real rayLength = frontVector.x * dir->x + frontVector.y * dir->y;
				Coord3D dirVector = { rayLength * dir->x, rayLength * dir->y, 0 };
				Coord3D perpVector = { dirVector.x - frontVector.x, dirVector.y - frontVector.y, 0 };
				frontPerpLength = perpVector.length();
			}
			{
				comparisonCoord = *crusheePos;
				comparisonCoord.x -= crushPointOffset.x;
				comparisonCoord.y -= crushPointOffset.y;
				backVector = comparisonCoord;
				backVector.x -= crusherPos->x;
				backVector.y -= crusherPos->y;
				backVector.z = 0;
				Real rayLength = backVector.x * dir->x + backVector.y * dir->y;
				Coord3D dirVector = { rayLength * dir->x, rayLength * dir->y, 0 };
				Coord3D perpVector = { dirVector.x - backVector.x, dirVector.y - backVector.y, 0 };
				backPerpLength = perpVector.length();
			}
			{
				comparisonCoord = *crusheePos;
				centerVector = comparisonCoord;
				centerVector.x -= crusherPos->x;
				centerVector.y -= crusherPos->y;
				centerVector.z = 0;
				Real rayLength = centerVector.x * dir->x + centerVector.y * dir->y;
				Coord3D dirVector = { rayLength * dir->x, rayLength * dir->y, 0 };
				Coord3D perpVector = { dirVector.x - centerVector.x, dirVector.y - centerVector.y, 0 };
				centerPerpLength = perpVector.length();
			}

			if ((frontPerpLength <= centerPerpLength) && (frontPerpLength <= backPerpLength))
			{
				if (ra3PerpsLogicallyEqual(frontPerpLength, centerPerpLength))
					crushTarget = (frontVector.length() < centerVector.length()) ? FRONT_END_CRUSH : TOTAL_CRUSH;
				else if (ra3PerpsLogicallyEqual(frontPerpLength, backPerpLength))
					crushTarget = (frontVector.length() < backVector.length()) ? FRONT_END_CRUSH : BACK_END_CRUSH;
				else
					crushTarget = FRONT_END_CRUSH;
			}
			else if ((backPerpLength <= centerPerpLength) && (backPerpLength <= frontPerpLength))
			{
				if (ra3PerpsLogicallyEqual(backPerpLength, centerPerpLength))
					crushTarget = (backVector.length() < centerVector.length()) ? BACK_END_CRUSH : TOTAL_CRUSH;
				else if (ra3PerpsLogicallyEqual(backPerpLength, frontPerpLength))
					crushTarget = (backVector.length() < frontVector.length()) ? BACK_END_CRUSH : FRONT_END_CRUSH;
				else
					crushTarget = BACK_END_CRUSH;
			}
			else
			{
				if (ra3PerpsLogicallyEqual(centerPerpLength, frontPerpLength))
					crushTarget = (centerVector.length() < frontVector.length()) ? TOTAL_CRUSH : FRONT_END_CRUSH;
				else if (ra3PerpsLogicallyEqual(centerPerpLength, backPerpLength))
					crushTarget = (centerVector.length() < backVector.length()) ? TOTAL_CRUSH : BACK_END_CRUSH;
				else
					crushTarget = TOTAL_CRUSH;
			}
		}

		Real distanceTooFarSquared = 2.25f * crushPointOffsetDistance * crushPointOffsetDistance;
		if (crushTarget == TOTAL_CRUSH)
			comparisonCoord = *crusheePos;
		else if (crushTarget == FRONT_END_CRUSH)
			comparisonCoord = { crusheePos->x + crushPointOffset.x, crusheePos->y + crushPointOffset.y, crusheePos->z };
		else if (crushTarget == BACK_END_CRUSH)
			comparisonCoord = { crusheePos->x - crushPointOffset.x, crusheePos->y - crushPointOffset.y, crusheePos->z };

		if (crushTarget != NO_CRUSH)
		{
			dx = comparisonCoord.x - crusherPos->x;
			dy = comparisonCoord.y - crusherPos->y;
			Real dot = dir->x * dx + dir->y * dy;
			Real distanceSquared = (dx * dx) + (dy * dy);
			if (RA3Crush::pointPassed(dot, distanceSquared, distanceTooFarSquared, *dir, comparisonCoord, *crusherPos, moved))
				crushIt = TRUE;
		}

		if (RA3Crush::crushesOnContact(crusherMe, crusheeOther))
			crushIt = RA3Crush::directionPasses(crusherMe, crusheeOther, moved, getForwardSpeed2D() < 0.0f);

		if (RA3Crush::vehicleStyleCrush(crusherMe, crusheeOther))
		{
			RA3PhysicsBehavior *victimPhysics = RA3PhysicsBehavior::of(crusheeOther);
			if (victimPhysics != nullptr
				&& RA3Crush::directionPasses(crusherMe, crusheeOther, moved, getForwardSpeed2D() < 0.0f)
				&& victimPhysics->ra3StartVehicleCrush(crusherMe))
			{
				RA3Crush::applyDeceleration(crusherMe, crusheeOther);
				AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound("SoundCrushing");
				crushing.setObjectID(crusherMe->getID());
				TheAudio->addAudioEvent(&crushing);
			}
			else if (crusheeOther->getPhysics() == nullptr
				&& RA3Crush::startPending(crusherMe, crusheeOther, moved, getForwardSpeed2D() < 0.0f))
			{
				RA3Crush::applyDeceleration(crusherMe, crusheeOther);
				AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound("SoundCrushing");
				crushing.setObjectID(crusherMe->getID());
				TheAudio->addAudioEvent(&crushing);
			}
			crushIt = FALSE;
		}

		if (crushIt && !RA3Crush::fastEnough(crusherMe))
			crushIt = FALSE;

		if (crushIt)
		{
			RA3Crush::applyDeceleration(crusherMe, crusheeOther);
			if (!crusheeOther->isEffectivelyDead())
			{
				AudioEventRTS crushing = *crusherMe->getTemplate()->getPerUnitSound("SoundCrushing");
				crushing.setObjectID(crusherMe->getID());
				TheAudio->addAudioEvent(&crushing);
			}
			if (!RA3Crush::kill(crusherMe, crusherMe->getID(), crusheeOther, TRUE))
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = DAMAGE_CRUSH;
				damageInfo.in.m_deathType = DEATH_CRUSHED;
				damageInfo.in.m_sourceID = crusherMe->getID();
				damageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
				crusheeOther->attemptDamage(&damageInfo);
			}
		}
	}

	return true;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3StartVehicleCrush(Object *crusher)
{
	Object *victim = getObject();
	if (m_crushKillFrame != 0 || crusher == nullptr || victim->isEffectivelyDead())
		return FALSE;
	victim->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IMMOBILE));
	RA3WeaponStatuses::setByEngine(victim, "IMMOBILE", TRUE);
	m_crushKillFrame = TheGameLogic->getFrame() + RA3Crush::killDelay(crusher, victim);
	m_crushKiller = crusher->getID();
	setWakeFrame(victim, UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::crc(Xfer *xfer)
{
	RA3PhysicsOldSteps::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;	// 2: the stun's frames, the frame of its overlap
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	RA3PhysicsOldSteps::xfer(xfer);

	ra3XferFlight(xfer);
	xfer->xferUnsignedInt(&m_crushKillFrame);
	xfer->xferObjectID(&m_crushKiller);
	if (version >= 2)
	{
		xfer->xferInt(&m_ra3StunFrames);
		xfer->xferUnsignedInt(&m_ra3OverlapFrame);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::loadPostProcess()
{
	RA3PhysicsOldSteps::loadPostProcess();
}
