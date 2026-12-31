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
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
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
#include "Common/CustomSageRules.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/CrushDie.h"
#include "GameLogic/Module/RA3HeightDieUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3SquishCollide.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3AIPlayer.h"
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

template <int N>
static void parseRA3Reals(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	for (int i = 0; i < N; ++i)
		((Real *)store)[i] = INI::scanReal(ini->getNextToken());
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
	static const Bool on = getenv("CSE_RA3_BALLISTICLOG") != nullptr && getenv("CSE_RA3_BALLISTICLOG")[0] == '1';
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
	Quaternion p = Build_Quaternion(a);
	const Quaternion q = Build_Quaternion(b);
	Real cosT = p.X * q.X + p.Y * q.Y + p.Z * q.Z + p.W * q.W;
	Bool flip = FALSE;
	if (cosT < 0.0f)
	{
		cosT = -cosT;
		flip = TRUE;
	}
	// (8F6680, 8F10A0, 8EB770, E1) less than 5 degrees apart: straight from the one to the other, then made one long. CSE_RA3_THROWN_LERP_OLD=1: as any
	if ((double)cosT > 0.996194697663642 && RA3PhysicsBehavior::ra3Own(CSE_LOGIC_ENV("CSE_RA3_THROWN_LERP_OLD")))
	{
		if (flip)
		{
			p.X = -p.X;
			p.Y = -p.Y;
			p.Z = -p.Z;
			p.W = -p.W;
		}
		Quaternion s;
		s.X = p.X + (q.X - p.X) * t;
		s.Y = p.Y + (q.Y - p.Y) * t;
		s.Z = p.Z + (q.Z - p.Z) * t;
		s.W = p.W + (q.W - p.W) * t;
		const Real l2 = s.X * s.X + s.Y * s.Y + s.Z * s.Z + s.W * s.W;
		const Real one = l2 == 0.0f ? 0.0f : (Real)(1.0 / sqrt((double)l2));
		s.X *= one;
		s.Y *= one;
		s.Z *= one;
		s.W *= one;
		out.Set(s, pos);
		return;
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

/// (85F8C0, then the height of that layer: 5C6500)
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
	// (70F01C, E2) asleep till something throws it: awake for its first frame alone it left a gap in the updates' list, which its last entry filled, so of two
	// planes that ask in the same frame the later came first. CSE_RA3_FIRST_WAKE_OLD=1: awake for a frame
	if (ra3NewUpdate() && RA3ObjectExtension::looksWhenMade())
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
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
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PHYS_UPDATE_OLD");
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
/// claude/P2 ballistic motion spec). Red Alert 3's objects only (C&C 3 and 4 not checked yet). CSE_RA3_BALLISTIC_OLD=1: as before
/// (straight FlingObjects, the satellite's steady lift, the 225 units/s^2 fall, the shock wave's integrated velocity)
static Bool ballisticFlight(const Object *obj)
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_BALLISTIC_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_BALLISTIC_OLD")[0] == '1';
	return !old && CustomSageRules::ruleSetOf(obj) == CustomSageRules::RULESET_RA3;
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
void RA3PhysicsBehavior::ra3SpareOnLand() { ra3Flight().killOnLand = FALSE; }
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
		const char *old = CSE_LOGIC_ENV("CSE_RA3_CURVE_GROUND_OLD");
		if (Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1'))
			terrainMax = RA3BezierProjectileUpdate::highestOnTheWay(f.start, f.end);
		else if (ThePartitionManager && ThePartitionManager->estimateTerrainExtremesAlongLine(f.start, f.end, &lo, &hi, &loAt, &hiAt))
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
		length = RA3Ballistic::approximateLength(cp, 1.0, !ra3Own( CSE_LOGIC_ENV( "CSE_RA3_CURVE_SPLIT_OLD" ) ));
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
		ra3LaunchStep();
		RA3ObjectExtension::savePose(obj, TheGameLogic->getFrame());
		ra3LaunchStep();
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
/// (757840, E1) its two steps are two whole updates (7D64E0): one that lies or gets up counts in each, and one disabled by anything but PARALYZED
/// and FREEFALL (+240) stays where it is, till that is over. CSE_RA3_LAUNCH_HALTED_OLD=1: two points of the curve on whatever disables it
void RA3PhysicsBehavior::ra3LaunchStep()
{
	if (ra3Own(CSE_LOGIC_ENV("CSE_RA3_LAUNCH_HALTED_OLD")) && ra3Halted())
		return;
	if (ra3StunKeepsFrames())
		ra3StunStep();
	ra3StepOfCurve();
}

//-------------------------------------------------------------------------------------------------
/** 757840 (E1): thrown along a curve to that point: from where it is, that high, that fast; who threw it (+232), what it fires as it lands (+236).
	Inside something (but a HORDE's) it is not, and its update sleeps on. CSE_RA3_LAUNCH_INSIDE_OLD=1: its update as it was */
Bool RA3PhysicsBehavior::ra3LaunchCurve(const Coord3D &target, Real apex, Real speed, Object *launcher, const WeaponTemplate *landWeapon)
{
	Object *me = getObject();
	const Bool inside = ra3HeldInside(me);
	if (!inside)
	{
		ra3StartCurveInternal(target, apex, speed, launcher, landWeapon);
		setWakeFrame(me, UPDATE_SLEEP_NONE);
		return TRUE;
	}
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LAUNCH_INSIDE_OLD");
	if (ra3NewUpdate() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1') && m_crushKillFrame == 0)
		setWakeFrame(me, UPDATE_SLEEP_FOREVER);
	return FALSE;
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
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHT_DIE_AFTER_STEP_OLD");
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

	const Bool delayOld = CSE_LOGIC_ENV("CSE_RA3_FLINGDELAY_OLD") && CSE_LOGIC_ENV("CSE_RA3_FLINGDELAY_OLD")[0] == '1';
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

			static const Bool log = getenv("CSE_RA3_BALLOON_LOG") && getenv("CSE_RA3_BALLOON_LOG")[0] == '1';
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
	const char *old = CSE_LOGIC_ENV("CSE_RA3_KNOCK_CANCEL_ABILITY_OLD");
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return;
	const Bool sa = RA3SpecialAbilityUpdate::ra3CancelForFreeze(obj);
	const Bool tg = RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze(obj);
	static const Bool log = getenv("CSE_RA3_KNOCK_LOG") != nullptr && getenv("CSE_RA3_KNOCK_LOG")[0] == '1';
	if (log && (sa || tg))
		fprintf(stderr, "[ra3knock] frame %u %s %u: thrown: abilities called off:%s%s\n", TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), sa ? " ability" : "", tg ? " toggle" : "");
}

//-------------------------------------------------------------------------------------------------
/** 771420 (E1; the landing's height E2): no aircraft alive; one inside something (but a HORDE's) is not thrown, and its update sleeps on. The turning is
	drawn, its abilities are called off, its AI is told. From its height over its layer, its speed and its gravity how long and how high it flies; down
	on a cell it may be on (6A75A0), on that place's layer, but wherever there is water on the water, under a bridge too (7717FC: 85A780 writes over it).
	randomYaw: turning to a heading drawn. Then 757840.
	CSE_RA3_THROWN_STEPS_OLD=1: one inside something stays awake, and the turning is drawn last. CSE_RA3_THROWN_BRIDGE_OLD=1: on the bridge */
Coord3D RA3PhysicsBehavior::ra3LaunchWithVelocity(const Coord3D &v, Object *launcher, const WeaponTemplate *landWeapon, Bool randomYaw)
{
	Object *obj = getObject();
	const Coord3D pos = *obj->getPosition();
	const Bool steps = ra3Own(CSE_LOGIC_ENV("CSE_RA3_THROWN_STEPS_OLD"));
	if (!steps && ra3HeldInside(obj))
		return pos;
	// (771420) no aircraft alive
	if (ra3NewUpdate() && obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isEffectivelyDead())
		return pos;
	if (steps && ra3HeldInside(obj))
	{
		if (m_crushKillFrame == 0)
			setWakeFrame(obj, UPDATE_SLEEP_FOREVER);
		return pos;
	}
	const RA3PhysicsBehaviorModuleData *d = getRA3PhysicsBehaviorModuleData();
	if (steps)
		ra3InitTumble();
	ra3KnockCancelAbilities(obj);
	if (AIUpdateInterface *ai = obj->getAI())
		RA3AIUpdateInterface::fromAI(ai)->ra3OnThrown();
	if (!steps)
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
	// (771420 asks nothing about the map's edge) =1: never over it
	if (!ra3Own(CSE_LOGIC_ENV("CSE_RA3_THROW_MAP_EDGE_OLD")))
	{
		Region3D extent;
		TheTerrainLogic->getExtent(&extent);
		tgt.x = tgt.x < extent.lo.x ? extent.lo.x : (tgt.x > extent.hi.x ? extent.hi.x : tgt.x);
		tgt.y = tgt.y < extent.lo.y ? extent.lo.y : (tgt.y > extent.hi.y ? extent.hi.y : tgt.y);
	}
	tgt.z = ra3LayerGround(tgt.x, tgt.y, tgt.z + 10.0f);
	// (771420 -> 85A780) on the water, not on its floor
	Real waterZ = 0.0f;
	if (ra3NewUpdate() && TheTerrainLogic->isUnderwater(tgt.x, tgt.y, &waterZ) &&
		(waterZ > tgt.z || ra3Own(CSE_LOGIC_ENV("CSE_RA3_THROWN_BRIDGE_OLD"))))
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
void RA3PhysicsBehavior::ra3DropOnto(const Coord3D &to, Real speed)
{
	RA3Flight &f = ra3Flight();
	f.startMtx = *getObject()->getTransformMatrix();
	f.endMtx = Matrix3D(true);
	ra3RotZ(f.endMtx, GameLogicRandomValueReal(0.0f, 6.2831855f));
	f.endMtx.Set_Translation(Vector3(to.x, to.y, to.z));
	f.matrixLerp = TRUE;
	ra3LaunchCurve(to, 0.0f, speed);
}

//-------------------------------------------------------------------------------------------------
void RA3PhysicsBehavior::ra3NotUnderChute()
{
	ra3Flight().nearEnd = FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3SetUnderChute()
{
	Object *obj = getObject();
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CHUTE_STATE_OLD");
	if (ai == nullptr || !ra3NewUpdate() || Sage::tiberiumGame() || (old != nullptr && old[0] == '1') || !ai->ra3HasChuteState())
		return FALSE;
	ra3Flight().nearEnd = TRUE;
	obj->setDisabled(DISABLED_FREEFALL);
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AIRBORNE_TARGET));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 777400 (E1), an object made with a speed: a projectile's own module takes it (FALSE: the caller gives it to that); any other's physics throws it
	along a curve (771420). (Its first way, an object with a dynamics body, +912: none of ours has one) */
Bool RA3PhysicsBehavior::ra3Throw(Object *obj, const Coord3D &v)
{
	if (!ra3Ballistic(obj))
		return FALSE;
	for (BehaviorModule **module = obj->getBehaviorModules(); *module != nullptr; ++module)
		if ((*module)->getProjectileUpdateInterface() != nullptr)
			return FALSE;
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(obj);
	if (physics == nullptr)
		return FALSE;
	physics->ra3LaunchWithVelocity(v, nullptr, nullptr, FALSE);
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
	// (7D64E0, E1) where it will be next: the next point; at the last as far on from where it is as that is from it: there
	const Coord3D &here = *obj->getPosition();
	const Coord3D last = { p.x * 2.0f - here.x, p.y * 2.0f - here.y, p.z * 2.0f - here.z };
	RA3ObjectExtension::setNextPlace(obj, f.index + 1 < cnt ? ra3Coord(f.pts[f.index + 1]) : last);
	++f.index;
}

//-------------------------------------------------------------------------------------------------
/** 7CE130 (E1), the last point: its GroundHitFX; a stunned or falling one's looks; then, while it may bounce (+225 or AllowBouncing) and has bounces
	left (BounceCount), 7CDF30, else 7BA340; and it is not near the end any more (+228) */
void RA3PhysicsBehavior::ra3CurveEnd()
{
	RA3Flight &flight = *m_flight;
	if (flight.pts.empty())
		return;
	const RA3PhysicsBehaviorModuleData *settings = getRA3PhysicsBehaviorModuleData();
	Object *me = getObject();
	if (settings->m_groundHitFX != nullptr)
		SageFXList::doFXPos(settings->m_groundHitFX, me->getPosition());
	const Bool asOriginal = ra3NewUpdate();
	if (asOriginal)
		ra3EndFlailing();
	const Bool bounces = flight.forceBounce || settings->m_ra3AllowBouncing;
	if (bounces && flight.bounces < settings->m_bounceCount)
		ra3Bounce();
	else
		ra3Finish(FALSE);
	flight.nearEnd = FALSE;
	// (ours) what listens for its landing: AudioDynamicsCollide, DamageDynamicsCollide, EnableDynamicsCollide
	if (asOriginal && !me->isDestroyed() && !me->isKindOf(KINDOF_AIRCRAFT))
	{
		const Coord3D down = { 0.0f, 0.0f, -1.0f };
		me->onCollide(nullptr, me->getPosition(), &down);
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
		// (7D64E0) with a ShockStandingTime of 0 nothing counts any more, and it gets up for good: no object of the data's
		if (ra3Own(CSE_LOGIC_ENV("CSE_RA3_STUN_NO_CURVE_OLD")))
			return;
		RA3ObjectExtension::setStandUpFrame(obj, 0);	// (it may fire again: RA3ObjectExtension::knockHoldsFire)
	}
	if (m_ra3StunFrames <= 0)
		setStunned(FALSE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3PhysicsBehavior::ra3Own(const char *old)
{
	return RA3Pathfinder::ra3Rules4Game() && !ra3KeepsForces() && !(old != nullptr && old[0] == '1');
}

Bool RA3PhysicsBehavior::ra3StunKeepsFrames()
{
	return ra3Own(CSE_LOGIC_ENV("CSE_RA3_STUN_KEEPS_FRAMES_OLD"));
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
		if (!ra3StunKeepsFrames())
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
	// (7CDF30 -> 5C64C0 -> 85FA40, E2) on the highest layer that is not above where it lies now. CSE_RA3_BOUNCE_LAYER_OLD=1: on the nearest
	const Coord3D under = { to.x, to.y, at->z };
	to.z = ra3Own(CSE_LOGIC_ENV("CSE_RA3_BOUNCE_LAYER_OLD")) ?
		TheTerrainLogic->getLayerHeight(to.x, to.y, TheTerrainLogic->getHighestLayerForDestination(&under, TRUE), nullptr, true) :
		ra3LayerGround(to.x, to.y, at->z);
	if (ra3BallisticLog())
		fprintf(stderr, "[ra3ballistic] frame %u %u: bounce %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), f.bounces);
	ra3LaunchCurve(to, f.apex * 0.35f, f.speed * 0.85f, nullptr, nullptr);
	if (f.tumble || getRA3PhysicsBehaviorModuleData()->m_tumbleRandomly)
		for (Int i = 0; i < 3; ++i)
			f.omega[i] *= 0.35f;
}

//-------------------------------------------------------------------------------------------------
/** 7BA340 (E1), the flight is over, landed or taken out of it (keepMatrix: its fourth argument). The points go; STUNNED_FLAILING off; the
	turning's end pose, unless taken out; no bounces. One that a landing kills (+227, KillWhenRestingOnGround): SPLATTED, and killed by who threw
	it (+232; 79EA50, UNRESISTABLE, NORMAL). The weapon of its landing (+236), the thrower's, at it. Its FREEFALL off (745A50). Then, unless
	IMMOBILE or without an AI: on ground no locomotor of its set can go on, it is killed too, by the same (70CEB0). The thrower forgotten.
	One thrown out with a parachute (+228: ra3SetUnderChute) is told to come down by it (command 0x59).
	CSE_RA3_FLIGHT_ABORT_OLD=1: one taken out of its flight is spared all from SPLATTED on. CSE_RA3_FALL_KILLER_OLD=1: nobody killed it */
void RA3PhysicsBehavior::ra3Finish(Bool keepMatrix)
{
	RA3Flight &f = *m_flight;
	Object *obj = getObject();
	const Bool original = ra3NewUpdate();
	f.pts.clear();
	f.index = 0;
	if (original)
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
	if (f.releaseHeld)	// (7D6100: what the lift held)
	{
		f.releaseHeld = FALSE;
		obj->clearDisabled(DISABLED_HELD);
		RA3WeaponStatuses::set(obj, "LIFTED_INTO_AIR", FALSE);
		const char *flailClearOld = CSE_LOGIC_ENV("CSE_RA3_YURIKO_DROP_FLAIL_CLEAR_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(flailClearOld != nullptr && flailClearOld[0] == '1'))
		{
			obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			obj->clearModelConditionState(MODELCONDITION_IMPENDING_DOOM);
		}
	}
	const char *abortOld = CSE_LOGIC_ENV("CSE_RA3_FLIGHT_ABORT_OLD"), *killerOld = CSE_LOGIC_ENV("CSE_RA3_FALL_KILLER_OLD");
	const Bool spared = keepMatrix && (ra3KeepsForces() || (abortOld != nullptr && abortOld[0] == '1'));
	if (!spared)
	{
		setFlag(ALLOW_TO_FALL, false);
		if (!original && (getFlag(IS_STUNNED) || (RA3ObjectExtension::standUpFrame(obj) && RA3ObjectExtension::knockLies(obj))))
		{
			obj->clearModelConditionState(MODELCONDITION_STUNNED_FLAILING);
			obj->setModelConditionState(MODELCONDITION_STUNNED);
		}
		if (f.killOnLand || getRA3PhysicsBehaviorModuleData()->m_killWhenRestingOnGround)
		{
			if (original)
				obj->setModelConditionState(MODELCONDITION_SPLATTED);
			if (!obj->isEffectivelyDead())
			{
				DamageInfo fatal;
				fatal.in.m_damageType = DAMAGE_UNRESISTABLE;
				fatal.in.m_deathType = DEATH_NORMAL;
				fatal.in.m_sourceID = ra3KeepsForces() || (killerOld != nullptr && killerOld[0] == '1') ? INVALID_ID : f.launcher;
				fatal.in.m_amount = obj->getBodyModule()->getMaxHealth();
				fatal.in.m_kill = TRUE;
				obj->attemptDamage(&fatal);
			}
		}
		if (const WeaponTemplate *weapon = f.landWeapon)
		{
			f.landWeapon = nullptr;
			Object *from = TheGameLogic->findObjectByID(f.launcher);
			// (79F9F0 -> 75A5D0) none fires it when who threw it is gone
			if (TheWeaponStore && !obj->isDestroyed() && (from != nullptr || ra3KeepsForces()))
				TheWeaponStore->createAndFireTempWeapon(weapon, from ? from : obj, obj);
		}
	}
	if (original && obj->isDisabledByType(DISABLED_FREEFALL))
		obj->clearDisabled(DISABLED_FREEFALL);
	// (7BA340: command 0x59, whoever ordered it last; taken out of its flight as well) CSE_RA3_CHUTE_ABORT_OLD=1: only where it lands
	if (f.nearEnd && (!keepMatrix || ra3Own(CSE_LOGIC_ENV("CSE_RA3_CHUTE_ABORT_OLD"))) && !obj->isDestroyed() && !obj->isEffectivelyDead())
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj))
			ai->ra3ComeDownByChute(ai->getLastCommandSource());
	if (!spared && TheAI && !obj->isDestroyed() && !obj->isEffectivelyDead())
		RA3Pathfinder::get()->ra3CheckLandingSurfaceOrKill(obj, f.launcher, TRUE);
	f.launcher = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/// (7BA340 with 0 and 1, from 7D6100 and 7D6370) taken out of its flight; its update sleeps on from here, and with it what is left of its lying.
/// CSE_RA3_THROWN_STEPS_OLD=1: that goes on
void RA3PhysicsBehavior::ra3AbortFlight()
{
	if (!ra3InFlight())
		return;
	ra3Finish(TRUE);
	if (ra3Own(CSE_LOGIC_ENV("CSE_RA3_THROWN_STEPS_OLD")) && m_crushKillFrame == 0 && !getObject()->isEffectivelyDead())
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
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
	// CustomSageEngine (Red Alert 3): a ship's floor is the sea (the submarines' under its surface); a sunk one goes down.
	// Below that height (a submarine coming up, at its locomotor's pace), the floor is where it is
	if (obj->getLayer() == LAYER_GROUND && !obj->isEffectivelyDead())
	{
		const AIUpdateInterface *ai = obj->getAI();
		const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
		const RA3Locomotor *ra3Loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
		Real seaZ;
		// CustomSageEngine (rules 4, E210 12-08, the 12-07 order's 9-8 SEA_Z744; 744630 changes z directly, t33c E's steps exact: E3) one stepping as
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
			groundZ = RA3BuildabilityGrid::floatHeight(obj, seaZ);
		// Falling aircraft wrecks (KillWhenRestingOnGround, e.g. SovietAntiGroundAircraft_Dying) impact at the water surface
		else if (!ra3Loco && RA3Pathfinder::ra3Rules4Game() &&
		         !(CSE_LOGIC_ENV("CSE_RA3_FALLING_WRECK_WATER_OLD") && CSE_LOGIC_ENV("CSE_RA3_FALLING_WRECK_WATER_OLD")[0] == '1') &&
		         obj->getPhysics() != nullptr && obj->getPhysics()->getKillWhenRestingOnGround() &&
		         TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > groundZ)
			groundZ = seaZ;
		// (V3 of the comparison with the original) an aircraft down at its airfield stands on its pad: the pad's bone
		// (Runway<c>Park<r>Han, 5 over the airfield's floor). It fell to the ground under it -- on a floating airfield
		// the sea's floor, under the water: the parked aircraft were not seen, a landing one sank out of sight, one
		// taking off came up through the water 10-19 frames late (the original's test2). CSE_RA3_PAD_OLD=1: as before
		const char *kirovZOld = CSE_LOGIC_ENV("CSE_RA3_KIROV_KINEMATIC_Z_OLD");
		const LocomotorSurfaceTypeMask legalSurf = ai ? ai->getCurLocomotorLegalSurfaces() : NO_SURFACES;
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(kirovZOld != nullptr && kirovZOld[0] == '1') &&
		    ra3Loco && (legalSurf & LOCOMOTORSURFACE_AIR) != 0 &&
		    (legalSurf & LOCOMOTORSURFACE_WATER) == 0 &&
		    TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > groundZ)
			groundZ = seaZ;
		const Bool padOld = CSE_LOGIC_ENV("CSE_RA3_PAD_OLD") && CSE_LOGIC_ENV("CSE_RA3_PAD_OLD")[0] == '1';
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
	if (ra3KeepsForces())
	{
		m_motiveAccel.zero();
		RA3PhysicsOldSteps::resetDynamicPhysics();
	}
	else
		setWakeFrame(getObject(), calcSleepTime());
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3PhysicsBehavior::ra3KeepsForces()
{
	return !ra3NewUpdate() || Sage::tiberiumGame();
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
/// 880710 (E2: C33F88 +92, and the ProjectileUpdate's C1F1BC +4): 2, whatever its object is. CSE_RA3_PHYSICS_PHASE_OLD=1, and Command & Conquer 3's games: a
/// PROJECTILE's (of those with a flight of their own: the falling aircraft) before the others'
Int RA3PhysicsBehavior::getUpdatePhaseSlot() const
{
	return getObject()->isKindOf(KINDOF_PROJECTILE) && !ra3Own(CSE_LOGIC_ENV("CSE_RA3_PHYSICS_PHASE_OLD")) ? 1 : 2;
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
		const char *raiseOld = CSE_LOGIC_ENV("CSE_RA3_RAISE_FLOOR_OLD");
		if (Sage::tiberiumGame() || (raiseOld != nullptr && raiseOld[0] == '1'))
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
	// (7CE130, E1) one stunned but thrown nowhere (an aircraft in the air) stays as it is, for good: only a curve's end lays it down. Red Alert 3's
	// data has none such: what flies has a ShockwaveResistance of 90, their waves 89 or less. CSE_RA3_STUN_NO_CURVE_OLD=1: it lies down
	else if (getIsStunned() && m_ra3StunFrames <= 0 && !ra3Own(CSE_LOGIC_ENV("CSE_RA3_STUN_NO_CURVE_OLD")))
		ra3EndFlailing();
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
/// not the original's: 7D64E0 (E1) moves what flies along a curve and nothing else. Only with CSE_RA3_RAISE_FLOOR_OLD=1, and for Command &
/// Conquer 3's games: made below the ground and nothing to move it: put on it, once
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
/** 7A3AD0 (E1), when CrushAnimTime is over: by the first that crushed it: that one's crush weapon at it, if it lives and has one (RA3Crush::kill);
	else a crush's damage with no end, in that one's name */
void RA3PhysicsBehavior::ra3CrushTimer()
{
	if (m_crushKillFrame == 0 || TheGameLogic->getFrame() < m_crushKillFrame)
		return;
	m_crushKillFrame = 0;
	Object *crushed = getObject();
	if (crushed->isEffectivelyDead() || RA3Crush::kill(TheGameLogic->findObjectByID(m_crushKiller), m_crushKiller, crushed, FALSE))
		return;
	DamageInfo crush;
	crush.in.m_sourceID = m_crushKiller;
	crush.in.m_damageType = DAMAGE_CRUSH;
	crush.in.m_deathType = DEATH_CRUSHED;
	crush.in.m_amount = HUGE_DAMAGE_AMOUNT;
	crushed->attemptDamage(&crush);
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3PhysicsBehavior::ra3AsksModules()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_COLLIDE_OLD");
	return !ra3KeepsForces() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** The original's physics takes no collisions (its collide interface, C33E58: 6D8CF0, empty). What a contact does (9980E0) is its other
	modules': the projectile's, the crushed one's SquishCollide (7A34E0: RA3SquishCollide, a module of its own here too) and the AI's (7B78D0).
	The first and the last are asked from here, one after the other. None of 7B78D0's and 7A34E0's tests is about parachutes, about one that is under
	water or in the air (their shapes do not touch), or about an obstacle the other does not see.
	CSE_RA3_COLLIDE_OLD=1, and Command & Conquer 3's games: as before (ra3OldCollide) */
void RA3PhysicsBehavior::onCollide(Object *other, const Coord3D *loc, const Coord3D *normal)
{
	if (!ra3AsksModules())
	{
		ra3OldCollide(other, loc, normal);
		return;
	}
	if (m_pui != nullptr && m_pui->projectileHandleCollision(other))
		return;
	Object *obj = getObject();
	if (other == nullptr)	// (ours: it has landed, ra3CurveEnd)
	{
		if (Object *in = obj->getContainedBy())
			in->onCollide(nullptr, loc, normal);
		return;
	}
	const RA3SquishCollide *squish = RA3SquishCollide::of(other);
	if (squish == nullptr || !squish->owns())
		ra3CrushOver(other);
	if (ra3NewCrew(other))
		return;
	if (RA3Push::active(obj) && RA3Push::onCollide(obj, other))
		return;
	m_lastCollidee = other->getID();
}

//-------------------------------------------------------------------------------------------------
/** 7B78D0's end (E1): this one has no pilot (disabled type 5), and the other's AI has it for its goal (+588): it goes over to the team
	that player gets things in, or the one of his computer when it has begun (+2236; 7AEDB0; its experience and its healing begin anew there), has a pilot again (745A50), and the other is no more (4EE150).
	CSE_RA3_RECREW_OLD=1: the pilot does it, where it looks past the vehicle (AI+384), for its own team, and its script name goes along */
Bool RA3PhysicsBehavior::ra3NewCrew(Object *pilot)
{
	Object *obj = getObject();
	const char *v = CSE_LOGIC_ENV("CSE_RA3_RECREW_OLD");
	if (v != nullptr && v[0] == '1')
	{
		const AIUpdateInterface *ai = obj->getAI();
		if (ai == nullptr || ai->getIgnoredObstacleID() != pilot->getID() || !obj->isKindOf(KINDOF_INFANTRY) || !pilot->isDisabledByType(DISABLED_UNMANNED))
			return FALSE;
		RA3ObjectExtension::newPilot(pilot);
		pilot->clearDisabled(DISABLED_UNMANNED);
		pilot->setCaptured(true);
		pilot->defect(obj->getTeam(), 0);
		RA3Scripts::transferObjectName(obj->getName(), pilot);
		TheGameLogic->destroyObject(obj);
		return TRUE;
	}
	const AIUpdateInterface *his = pilot->getAI();
	// (vtable +588 = 6F0380: what it is on its way into; CSE_RA3_PUSH_ENTER_OLD=1: its goal, whatever it wants of it)
	if (!obj->isDisabledByType(DISABLED_UNMANNED) || his == nullptr || (ra3Own(CSE_LOGIC_ENV("CSE_RA3_PUSH_ENTER_OLD")) ?
		const_cast<AIUpdateInterface *>(his)->getEnterTarget() : const_cast<AIUpdateInterface *>(his)->getGoalObject()) != obj ||
		pilot->isDestroyed() || pilot->getControllingPlayer() == nullptr)
		return FALSE;
	const RA3AIPlayer *computer = RA3AIPlayer::of(pilot->getControllingPlayer());
	const Bool begun = computer != nullptr && computer->isBuildStarted();
	obj->defect(begun ? pilot->getControllingPlayer()->getDefaultTeam() : RA3Player::givenTeam(pilot->getControllingPlayer()), 0);
	obj->clearDisabled(DISABLED_UNMANNED);
	RA3ObjectExtension::drivenAgain(obj);
	TheGameLogic->destroyObject(pilot);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (7861C0, 778870, E1) what a crush is reckoned from: how fast it may go now, with its share in reverse and its target's speed in it.
/// CSE_RA3_CRUSH_CAP_OLD=1: by its wounds and its locomotor's cap (+36) alone
static Real crushTopSpeed(const RA3AIUpdateInterface *ai, const Object *obj)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_CAP_OLD");
	if (!Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		return ai->getCurLocomotorSpeed();
	const BodyModuleInterface *body = obj->getBodyModule();
	return ai->getCurLocomotorMaxSpeedForCondition(body != nullptr ? body->getDamageState() : BODY_PRISTINE);
}

/** 78DE40 (E1) before the kill, or as the vehicle under it is stopped: the crusher's crushing sound; then its speed: what it may go now
	(778870: its top speed, or what an earlier crush left it) less its own CrushDecelerationPercent (template +748) of its top speed (7861C0),
	not below 0, at once if it goes faster, and for a second. No such loss for a vehicle over what is neither a vehicle nor a structure, nor
	over a SIMPLE_OBJECT_PROP. Not here, as the data has none: the modifiers CRUSH_DECELERATE, CRUSHED_DECELERATE and
	MIN_CRUSH_VELOCITY_PERCENTAGE, a squad's share, and CrusherInfo's knock (+752, +756).
	CSE_RA3_CRUSH_SLOW_OLD=1 and Uprising (its own, 0x7E1650): RA3Crush::applyDeceleration */
void RA3PhysicsBehavior::ra3SlowForCrush(Object *victim)
{
	Object *obj = getObject();
	AudioEventRTS crushing = *obj->getTemplate()->getPerUnitSound("SoundCrushing");
	crushing.setObjectID(obj->getID());
	TheAudio->addAudioEvent(&crushing);
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_SLOW_OLD");
	if (Sage::isUprisingData() || (old != nullptr && old[0] == '1'))
	{
		RA3Crush::applyDeceleration(obj, victim);
		return;
	}
	const Bool light = (obj->isKindOf(KINDOF_VEHICLE) && !victim->isKindOf(KINDOF_VEHICLE) && !victim->isKindOf(KINDOF_STRUCTURE)) ||
		RA3GameObjectTemplate::of(victim->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP);
	const Real loses = light ? 0.0f : RA3Crush::decelerationOf(obj);
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	RA3Mover *mover = ai != nullptr && ai->getRA3CurLocomotor() != nullptr ? ai->getRA3Mover() : nullptr;
	if (loses <= 0.0f || mover == nullptr)
		return;
	const Real top = crushTopSpeed(ai, obj);
	mover->ra3SlowTo(std::max(0.0f, mover->ra3SlowedTo(top) - top * loses), TheGameLogic->getFrame() + LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
/** 7A34E0 (E1 + E2), the victim's SquishCollide told of this one. Neither is dead; the victim is not under the Iron Curtain (status 208) nor
	stunned (its physics' +224), nor being crushed by this one already; the levels, the statuses, whose it is (RA3Crush::mayCrush,
	statusForbids: 716770, 716800, 6FB430, 6FB8D0); this one is on the move (6DDA50: above 0.1) or crushes standing; the victim is not behind
	it, from where it is or from where it was (6FD200), as it goes (backwards: locomotor +64 bit 7), unless UseDirectionCheck is off.
	A vehicle over a vehicle (or over a UseVehicleStyleCrush): slowed (78DE40), the victim held and killed after its CrushKillDelay. Else, too
	slow for it (78E220): its top speed as it is now for a second against an enemy (79E630), no more. Else slowed, and the kill: the crush
	weapon, or 999999 CRUSH.
	Not here: too slow, one with a MeleeWeapon (+303) turns on it (79E630, 747220, 79E0B0: only what crushes standing gets there, and that has
	none), VEHICLE_CRUSH_CENTER for CrushAnimTime
	(734FC0: no drawing of the data has a state for it).
	CSE_RA3_CRUSH_SHIELD_OLD=1: under the Iron Curtain or stunned it is crushed too. CSE_RA3_CRUSH_SLOW_OLD=1: too slow, it goes on as it was */
void RA3PhysicsBehavior::ra3CrushOver(Object *victim)
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead() || victim->isEffectivelyDead() || !RA3Crush::takesCrushing(victim))
		return;
	const RA3PhysicsBehavior *its = RA3PhysicsBehavior::of(victim);
	const char *shieldOld = CSE_LOGIC_ENV("CSE_RA3_CRUSH_SHIELD_OLD");
	if (!(shieldOld != nullptr && shieldOld[0] == '1') &&
		(RA3WeaponStatuses::isOn(victim, "UNDER_IRON_CURTAIN") || (its != nullptr && its->getIsStunned())))
		return;
	if (!RA3Crush::mayCrush(obj, victim, obj->canCrushOrSquish(victim, TEST_CRUSH_ONLY)) || RA3Crush::statusForbids(obj, victim))
		return;
	if (!ra3Moves(obj, 0.1f) && !RA3Crush::crushesStationary(obj))
		return;
	const Coord3D moved = ra3MovedNow();
	const Bool backwards = getForwardSpeed2D() < 0.0f;
	if (!RA3Crush::directionPasses(obj, victim, moved, backwards))
		return;
	ra3AddOverlap(victim);	// (ours, for the drawing: how high it rides over it)
	if (RA3Crush::vehicleStyleCrush(obj, victim))
	{
		RA3SquishCollide *squish = RA3SquishCollide::of(victim);
		if (squish != nullptr && squish->owns())
		{
			if (squish->startCrush(obj))
				ra3SlowForCrush(victim);
			return;
		}
		RA3PhysicsBehavior *held = RA3PhysicsBehavior::of(victim);
		if (held != nullptr ? held->ra3StartVehicleCrush(obj) : RA3Crush::startPending(obj, victim, moved, backwards))
			ra3SlowForCrush(victim);
		return;
	}
	if (!RA3Crush::fastEnough(obj))
	{
		const char *old = CSE_LOGIC_ENV("CSE_RA3_CRUSH_SLOW_OLD");
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
		RA3Mover *mover = ai != nullptr && ai->getRA3CurLocomotor() != nullptr ? ai->getRA3Mover() : nullptr;
		if (!(old != nullptr && old[0] == '1') && mover != nullptr && obj->getRelationship(victim) == ENEMIES)
		{
			const Real top = crushTopSpeed(ai, obj);
			mover->ra3SlowTo(mover->ra3SlowedTo(top), TheGameLogic->getFrame() + LOGICFRAMES_PER_SECOND);
		}
		return;
	}
	ra3SlowForCrush(victim);
	RA3Crush::kill(obj, obj->getID(), victim, TRUE);
}

#include "RA3PhysicsBehaviorOld.inl"	// (the old update and its collisions)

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
	RA3Crush::addBump(crusher, victim);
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
