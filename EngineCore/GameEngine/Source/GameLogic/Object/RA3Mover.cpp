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

// RA3Mover.cpp -- see RA3Mover.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3Mover.h"

#include "Common/MapObject.h"
#include "Common/NameKeyGenerator.h"
#include "Common/CustomSageRules.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"	// (S-E2c: getForwardSpeed2D; ra3NewUpdate)
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/SageFsm.h"	// (S-E1: the native aircraft's machine)
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace
{
Int s_shared[RA3Mover::SHARED_COUNT] = { 0, 0, 0, 0 };

/// CSE_RA3_MOVER_LOG: 0 off, -1 every mover, else that object's
Int logWhom()
{
	static const Int whom = getenv("CSE_RA3_MOVER_LOG") ? (atoi(getenv("CSE_RA3_MOVER_LOG")) > 1 ? atoi(getenv("CSE_RA3_MOVER_LOG")) : -1) : 0;
	return whom;
}

Bool logs(const Object *obj)
{
	const Int whom = logWhom();
	return whom == -1 || (whom > 0 && obj && (Int)obj->getID() == whom);
}

/// CSE_RA3_MOVER_BLOCKED=turn: 7D7BA0's blocked step (turn toward the goal, no move) on Zero Hour's blocked flag
Bool blockedTurn()
{
	const Bool turn = CSE_LOGIC_ENV("CSE_RA3_MOVER_BLOCKED") && !strcmp(CSE_LOGIC_ENV("CSE_RA3_MOVER_BLOCKED"), "turn");
	return turn;
}

Int s_steps = 0;

Bool poseS2()
{
	const Bool s2 = CSE_LOGIC_ENV("CSE_RA3_MOVER_POSE") && !strcmp(CSE_LOGIC_ENV("CSE_RA3_MOVER_POSE"), "S2");
	return s2;
}
}

static Bool moverAsOriginal( const char *old );

//-------------------------------------------------------------------------------------------------
double RA3MoverGameEnv::randomTurnRadiusScale(float lo, float hi)
{
	// (the original's 600B10: hi when hi - lo is not above 0, else one draw; Zero Hour's draw has the same rule)
	return (double)GameLogicRandomValueReal( lo, hi );
}

//-------------------------------------------------------------------------------------------------
/// Ours: what the path itself does as its cursor goes on (69D770's tail) is the AI's here
void RA3MoverGameEnv::pathStepped(float speed)
{
	AIUpdateInterface *ai = m_obj != nullptr ? m_obj->getAI() : nullptr;
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai))
		ra3Ai->ra3PathStepped( (Real)speed );
}

/// (690470, E1, for 715630) what pushes it does not push it on into a cliff's cell (type 2) of its layer, when it would push it farther than its
/// own radius. CSE_RA3_PUSH_CLIFF_OLD=1: wherever
bool RA3MoverGameEnv::boundaryHit(const RA3MoverVec &p)
{
	if (m_obj == nullptr || !moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_PUSH_CLIFF_OLD") ) || RA3Pathfinder::get() == nullptr)
		return false;
	Coord3D at;
	at.set( p.x, p.y, p.z );
	return RA3Pathfinder::get()->ra3TypeAt( (Int)m_obj->getLayer(), at ) == 2;
}

/// (864240, +96, E1; the names: C5C290, E2) 0 Normal, 1 Portal, 2 WalkPortal, 3 ClimbPortal, 4 PreClimbPortal, 5 Beacon, 6 Spline, 7 FakePathfindPortal,
/// 8 MineshaftPortal: the map's waypointType
int RA3MoverGameEnv::specialNodeKind(int special)
{
	if (!moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_PORTAL_STEP_OLD") ))
		return 0;
	for (MapObject *on = MapObject::getFirstMapObject(); on != nullptr; on = on->getNext())
		if (on->isWaypoint() && (int)on->getWaypointID() == special)
		{
			Bool has = FALSE;
			const Int kind = on->getProperties()->getInt( NAMEKEY("waypointType"), &has );
			return has ? kind : 0;
		}
	return 0;
}

/** 6A7B70 -> 69BB70 (E1): each point of an arc that is tried is looked up, an aircraft's too (one off the map: no arc), and what the unit may go
	through is not let through here. CSE_RA3_ARC_CELLS_OLD=1: not an aircraft's, and that let through */
bool RA3MoverGameEnv::isPassable(const RA3MoverVec &p, int layer, int surfaceMask)
{
	if (m_obj != nullptr && RA3AIUpdateInterface::ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_ARC_CELLS_OLD") ) && RA3Locomotor::ra3LocoXsdOn( m_obj ) &&
		TheAI != nullptr && TheAI->pathfinder() != nullptr)
	{
		Coord3D at;
		at.set( p.x, p.y, p.z );
		return RA3Pathfinder::get()->ra3PointOpen( m_obj, at, layer, (UnsignedInt)surfaceMask ) != FALSE;
	}
	if (m_obj == nullptr || !RA3Locomotor::ra3LocoXsdOn( m_obj ) || TheAI == nullptr || TheAI->pathfinder() == nullptr)
		return true;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( m_obj );
	const RA3Locomotor *loco = ra3Ai != nullptr ? ra3Ai->getRA3CurLocomotor() : nullptr;
	if (loco != nullptr && (loco->getLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0)
		return true;
	Coord3D c;
	c.set( p.x, p.y, p.z );
	return RA3Pathfinder::get()->ra3MoverCellPassable( m_obj, c, layer, (UnsignedInt)surfaceMask ) != FALSE;
}

/// 6A7B70 -> 6A7380 (E1), the line from the arc's end; not asked for an aircraft (its virtual +628: 6AD3A0)
bool RA3MoverGameEnv::isLineClear(const RA3MoverVec &from, const RA3MoverVec &to, int layer, int surfaceMask, bool flag)
{
	if (m_obj == nullptr || !RA3Locomotor::ra3LocoXsdOn( m_obj ) || TheAI == nullptr || TheAI->pathfinder() == nullptr)
		return true;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( m_obj );
	const RA3Locomotor *loco = ra3Ai != nullptr ? ra3Ai->getRA3CurLocomotor() : nullptr;
	if (loco != nullptr && (loco->getLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0)
		return true;
	Coord3D a, b;
	a.set( from.x, from.y, from.z );
	b.set( to.x, to.y, to.z );
	return RA3Pathfinder::get()->ra3MoverLineClear( m_obj, a, b, layer, (UnsignedInt)surfaceMask, flag ? TRUE : FALSE ) != FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3Mover::RA3Mover() :
	m_source(nullptr),
	m_sourceNodes(0),
	m_stepFrame(0),
	m_testPath(FALSE)
{
	m_sourceLast.zero();
	m_goal.zero();
}

//-------------------------------------------------------------------------------------------------
RA3Mover::~RA3Mover()
{
}

static Bool moverAsOriginal( const char *old );	// (below)

//-------------------------------------------------------------------------------------------------
/** (69A070, 7866A0, 6AD3A0, E1) the path's first point is the place it was asked from, a straight one's as high as its goal, and its curve is made from
	there; where the unit has got to by then only moves the cursor (7F51E0: RA3AIUpdateInterface::ra3CursorToPlace). Any other first point (a cell's) is where
	the unit is. CSE_RA3_PATH_FROM_ASKED_OLD=1: always where the unit is, as before */
void RA3Mover::setPath( Path *path, const Object *obj )
{
	std::vector<RA3MoverVec> points;
	std::vector<int> layers;
	for (PathNode *node = path ? path->getFirstNode() : nullptr; node; node = node->getNextOptimized())
	{
		const Coord3D *pos = node->getPosition();
		RA3MoverVec p = { pos->x, pos->y, pos->z };
		points.push_back( p );
		layers.push_back( (int)node->getLayer() );
	}
	// (from where it is: the pathfinder's first node is its cell's)
	if (obj && !points.empty())
	{
		const Coord3D *at = obj->getPosition();
		const RA3AIUpdateInterface *asker = RA3AIUpdateInterface::of( obj );
		const Coord3D *asked = asker != nullptr ? asker->ra3PathFrom() : at;
		if (!moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_PATH_FROM_ASKED_OLD") ) || points[0].x != asked->x || points[0].y != asked->y)
		{
			points[0].x = at->x;
			points[0].y = at->y;
			points[0].z = at->z;
		}
	}
	// CustomSageEngine (rules 4, E191 12-07, the aircraft move package; CSE_RA3_HOVER_FLY_MOVER_OLD) a HOVER flier: every point of its path at
	// its own height. 6A7B70 measures the first leg in 3D, and our pathfinder's points are on the ground (175 below it), so a short
	// path's leg looked long enough for the curve (calibration e191ca1: 990's 60 units built an arc). The original's short paths go
	// straight with Path32's stop (t47q-a 990 f1618, 983 f1851, E3), and 6A56E0 (E1) makes an aircraft's path at one height: it
	// starts at the goal's height, not the aircraft's (its first node (x, y, goal z)), and what goes round a building is on it too
	if (obj && !points.empty())
	{
		const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
		if (ra3Ai != nullptr && (hoverFlyOn( obj, ra3Ai->getRA3CurLocomotor() ) || (wingsNoEndBrakeOn() && wingsOn( obj ))))
			for (size_t k = 0; k < points.size(); ++k)
				points[k].z = obj->getPosition()->z;
	}
	// (P-D PF-04) the curve going into the path: each node with its canOptimize (+28; the curve's copies keep it)
	if (RA3Pathfinder::ra3Ring2CurveOn() && path != nullptr && !points.empty())
	{
		std::vector<unsigned char> flags;
		for (PathNode *node = path->getFirstNode(); node; node = node->getNextOptimized())
			flags.push_back( node->getCanOptimize() ? 1 : 0 );
		m_path.setPolylineFlags( &points[0], layers.empty() ? nullptr : &layers[0], &flags[0], (int)points.size() );
	}
	else
		m_path.setPolyline( points.empty() ? nullptr : &points[0], layers.empty() ? nullptr : &layers[0], (int)points.size() );
}

//-------------------------------------------------------------------------------------------------
static Bool moverAsOriginal( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

void RA3Mover::fillCurveParams( const Object *obj, const RA3Locomotor *loco, Real speed, Bool reversing, RA3CurveParams &out )
{
	out = RA3CurveParams();
	if (!obj)
		return;
	// a3: its facing; 6FAE20 / 7E2990: its position and the cosine and sine of its angle (the cached direction)
	const Coord3D *dir = obj->getUnitDirectionVector2D();
	const Coord3D *pos = obj->getPosition();
	out.heading.x = dir->x;
	out.heading.y = dir->y;
	out.heading.z = 0.0f;
	out.objectDir = out.heading;
	out.objectPos.x = pos->x;
	out.objectPos.y = pos->y;
	out.objectPos.z = pos->z;
	out.reversing = reversing;
	out.hasLocomotor = loco != nullptr;
	if (!loco)
		return;
	const RA3LocomotorTemplate *t = loco->getLocomotorTemplate();
	const BodyModuleInterface *body = obj->getBodyModule();
	// 78D170 (E1): faster than a quarter of what it may go at now (7861C0: its share in reverse and its target's speed in it, then the ceiling, Loc36).
	// CSE_RA3_CURVE_FAST_OLD=1: neither the reverse nor its target counts
	const RA3AIUpdateInterface *mine = RA3AIUpdateInterface::of( obj );
	const Real top = moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_CURVE_FAST_OLD") ) && mine != nullptr && mine->getRA3CurLocomotor() == loco ?
		mine->getCurLocomotorSpeed() : loco->getMaxSpeedForCondition( body ? body->getDamageState() : BODY_PRISTINE );
	out.fast = speed > top * 0.25f;
	// CSE_RA3_ARC_QUARTER_OLD=1: exactly a quarter of a turn does not go the long way round
	out.quarterOld = !moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ARC_QUARTER_OLD") );
	out.slowTurnRadius = t->getRA3SlowTurnRadius();
	out.fastTurnRadius = t->getRA3FastTurnRadius();
	if (RA3Locomotor::ra3LocoXsdOn( obj ))
	{
		Real sizeScale = 1.0f;
		if (const SageAttributeModifierPool *pool = RA3ObjectExtension::attributeModifierPool(obj))
			pool->fold( SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT, sizeScale );
		out.slowTurnRadius *= sizeScale;
		out.fastTurnRadius *= sizeScale;
	}
	out.minRandomTurnRadiusScale = t->getRA3MinRandomTurnRadiusScale();
	out.maxRandomTurnRadiusScale = t->getRA3MaxRandomTurnRadiusScale();
	out.maxTurnWithoutReform = t->getRA3MaxTurnWithoutReform();
	out.turnThresholdHS = t->getRA3TurnThresholdHS();
	out.reorientIfTurnTooSharp = t->getRA3ReorientIfTurnTooSharp();
	out.canMoveBackward = t->getRA3CanMoveBackward();
	out.appearance = t->getRA3Appearance();
	out.behaviorZ = t->getRA3BehaviorZ();
	out.surfaceMask = (RA3Locomotor::ra3LocoXsdOn( obj ) && t->getRA3Surfaces() != 0) ? (int)t->getRA3Surfaces() : (int)loco->getLegalSurfaces();
}

//-------------------------------------------------------------------------------------------------
/// 7D7BA0 (E1): the locomotor moves its object itself, whatever its Appearance. Ours: not without our new physics (PHYS_MOVER), nor with the test
/// aid CSE_RA3_MOVER_OFF=1
Bool RA3Mover::handles( const Object *obj, const RA3Locomotor *loco )
{
	const char *off = CSE_LOGIC_ENV("CSE_RA3_MOVER_OFF");
	return !(off != nullptr && off[0] == '1') && obj != nullptr && loco != nullptr &&
		CustomSageRules::physicsPart( CustomSageRules::PHYS_MOVER, obj );
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, S-E1 = SM-13 W step 1; IDA round 26 D 26.4.6 / section 8 W-1): the original's winged ones move by
	7C1C30, a kinematic step on the path (its curve from 6AD3A0), not by physics. Ours: a Red Alert 3 game of rules 4
	(RA3Pathfinder::ra3Rules4Game: rules 2 / 3 and Generals as before), on the native aircraft path (a SageMachine of an aircraft
	mode, F10) and significantly above the ground (going straight up and down is 1002's and 1010's, which put it where it is each
	frame: RA3JetAIUpdate). With the mover
	part of physics on (handles). CSE_RA3_WINGS_MOVER_OLD=1: never */
Bool RA3Mover::wingsOn( const Object *obj )
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_WINGS_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_WINGS_MOVER_OLD")[0] == '1';
	const Bool airMoverOld = CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD")[0] == '1';
	if (old || obj == nullptr || !RA3Pathfinder::ra3Rules4Game() || !CustomSageRules::physicsPart( CustomSageRules::PHYS_MOVER, obj ))
		return FALSE;
	if (!obj->isSignificantlyAboveTerrain() && (airMoverOld || obj->isKindOf( KINDOF_AIRCRAFT )))
		return FALSE;
	AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI();
	const SageMachine *m = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	const Int mode = m != nullptr ? m->getMode() : -1;
	return mode == 1 || mode == 2 || mode == 4 || mode == 13 || mode == 14 || mode == 15 || mode == 16;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, S-E2c; se2s_summary 11-21 add 6, r36 15): a winged one in the air keeps its speed where it goes from
	Zero Hour's physics to this mover or back: the hold's first step (holdStep), a new move's first step (step), the frame
	after this mover's last step (PF-05 in PhysicsBehavior::update / ra3MoverPose leaves its velocity). The original has
	one speed (Locomotor+56) for 7C1C30's path step and 777DC0's hold; its drone never slows at its shots or turns (test10,
	test11b: straight 148, its attack turns 139-182), ours fell from 150 to 0 at each hand-over (spdx / spdxd 11-21). Only
	wingsOn's (a rules-4 game, the native aircraft path, in the air) with a WINGS locomotor: PF-05 of every other unit
	as before. CSE_RA3_WING_SPEEDCARRY_OLD=1: never */
Bool RA3Mover::wingSpeedCarry( const Object *obj )
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_WING_SPEEDCARRY_OLD") && CSE_LOGIC_ENV("CSE_RA3_WING_SPEEDCARRY_OLD")[0] == '1';
	if (old || obj == nullptr || !wingsOn( obj ))
		return FALSE;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ra3Ai != nullptr ? ra3Ai->getRA3CurLocomotor() : nullptr;
	if (loco == nullptr)
		return FALSE;
	const RA3LocomotorTemplate *t = loco->getLocomotorTemplate();
	return t->getRA3Appearance() >= 0 ? t->getRA3Appearance() == RA3_APP_WINGS : loco->getAppearance() == LOCO_WINGS;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Mover::droneHoverMoverOn( const Object *obj, const RA3Locomotor *loco )
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_DRONE_HOVER_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_DRONE_HOVER_MOVER_OLD")[0] == '1';
	const Bool hoverOld = CSE_LOGIC_ENV("CSE_RA3_HOVER_FLY_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_HOVER_FLY_MOVER_OLD")[0] == '1';
	const Bool airMoverOld = CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_AIR_HOVER_WINGS_MOVER_OLD")[0] == '1';
	if (old || hoverOld || obj == nullptr || loco == nullptr)
		return FALSE;
	if (!RA3Pathfinder::ra3Rules4Game() || !CustomSageRules::physicsPart( CustomSageRules::PHYS_MOVER, obj ))
		return FALSE;
	if (loco->getLocomotorTemplate()->getRA3Appearance() != RA3_APP_HOVER || (loco->getLegalSurfaces() & LOCOMOTORSURFACE_AIR) == 0)
		return FALSE;
	if (airMoverOld && loco->getRA3TakeOffAndLandingSpeed() <= 0.0f)
		return FALSE;
	AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI();
	RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	if (ra3Ai == nullptr || ra3Ai->getRA3JetAIUpdate() != nullptr)
		return FALSE;
	const SageMachine *m = dynamic_cast<const SageMachine *>( ai->getRootStateMachine() );
	return m != nullptr && m->getMode() == 7;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Mover::wingsNoEndBrakeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WINGS_NO_END_BRAKE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E181 12-06, the aircraft move package; see RA3Mover.h). wingsOn's test (a rules-4 game, physics' mover part,
	significantly above the ground, the root machine of an aircraft mode 1 / 2 / 4 / 13 / 14 / 15: taking off and landing stay
	RA3JetAIUpdate's, SM-14) with a HOVER locomotor that may fly. Each template it holds for is logged once (stderr) */
Bool RA3Mover::hoverFlyOn( const Object *obj, const RA3Locomotor *loco )
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_HOVER_FLY_MOVER_OLD") && CSE_LOGIC_ENV("CSE_RA3_HOVER_FLY_MOVER_OLD")[0] == '1';
	if (old || obj == nullptr || loco == nullptr)
		return FALSE;
	if (droneHoverMoverOn( obj, loco ))
		return TRUE;
	if (loco->getLocomotorTemplate()->getRA3Appearance() != RA3_APP_HOVER || (loco->getLegalSurfaces() & LOCOMOTORSURFACE_AIR) == 0)
		return FALSE;
	if (!RA3Pathfinder::ra3Rules4Game() || !CustomSageRules::physicsPart( CustomSageRules::PHYS_MOVER, obj ) || !obj->isSignificantlyAboveTerrain())
		return FALSE;
	AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI();
	const SageMachine *m = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	const Int mode = m != nullptr ? m->getMode() : -1;
	if (!(mode == 1 || mode == 2 || mode == 4 || mode == 13 || mode == 14 || mode == 15 || mode == 16))
		return FALSE;
	static std::vector<const ThingTemplate *> s_told;
	const ThingTemplate *tt = obj->getTemplate();
	Bool told = FALSE;
	for (size_t k = 0; k < s_told.size() && !told; ++k)
		told = s_told[k] == tt;
	if (!told)
	{
		s_told.push_back( tt );
		fprintf(stderr, "[hoverfly] f%u %u %s (mode %d): a HOVER flier on the mover (CSE_RA3_HOVER_FLY_MOVER_OLD unset)\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), tt->getName().str(), (int)mode);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::ra3HoverStop()
{
	m_loco.speed = 0.0f;
	m_loco.flags &= ~(unsigned)RA3_LOCO_BRAKING;
	m_loco.flags &= ~(unsigned)RA3_LOCO_START_ANGLE;	// (778800, R48A 5-3, E2)
}

//-------------------------------------------------------------------------------------------------
static Bool slowMarkGoes()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SLOW_MARK_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

void RA3Mover::ra3Stands( Object *obj, Bool circles )
{
	const Drawable *draw = obj->getDrawable();
	if (moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_STAND_LOOK_OLD") ) &&
		!( draw != nullptr && draw->getModelConditionFlags().test( MODELCONDITION_MOVING ) ))
	{
		m_loco.turnShown = 0;
		if (!circles)
		{
			const Bool walked = m_loco.walking, hurried = m_loco.accelerate, slowed = m_loco.decelerate;
			m_loco.walking = m_loco.accelerate = m_loco.decelerate = false;
			showGait( obj, walked, hurried, slowed );
		}
	}
	if (!slowMarkGoes())
		return;
	m_loco.flags &= ~(unsigned)RA3_LOCO_BRAKING;
	m_loco.slowMove = false;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Mover::startFacingNew()
{
	return moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_START_FACING_OLD") );
}

void RA3Mover::ra3StartMove( Object *obj )
{
	AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	if (ra3Ai == nullptr)
		return;
	if (startFacingNew() && h0ClearNowOn( obj ))
	{
		if (ra3Ai->getRA3Mover() != nullptr)
			ra3Ai->getRA3Mover()->ra3H0Drop();
		return;
	}
	if (hoverFlyOn( obj, ra3Ai->getRA3CurLocomotor() ))
		ra3Ai->ra3MoverForHold()->ra3H0Renew();
	// CustomSageEngine (rules 4, E197 12-07, the miner's facing 8e; R48A-19, E2 + E1: 6FAA30 clears Loc64 0x2000 for every locomotor) any other
	// unit with a mover: its h0 dropped from the frame after its path came in (step). CSE_RA3_MOVER_H0_CLEAR_OLD=1: not, as before
	else if (ra3Ai->getRA3Mover() != nullptr && h0ClearOn( obj ))
	{
		// CustomSageEngine (rules 4, E265 12-16, the fifth cycle's no. 1: H0_CLEAR_NOW; R52TA-19, E2 + E3) dropped here, as 6FAA30, not from the
		// frame after its path came in (that rule is the HOVER fliers', t47q-a). CSE_RA3_H0_CLEAR_NOW_OLD=1: marked, as before
		if (h0ClearNowOn( obj ))
			ra3Ai->getRA3Mover()->ra3H0Drop();
		else
			ra3Ai->getRA3Mover()->ra3H0Renew();
	}
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E197 12-07, the miner's facing 8e; see RA3Mover.h): a rules-4 game, CSE_RA3_MOVER_H0_CLEAR_OLD unset */
Bool RA3Mover::h0ClearOn( const Object *obj )
{
	if (obj == nullptr || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_MOVER_H0_CLEAR_OLD") && CSE_LOGIC_ENV("CSE_RA3_MOVER_H0_CLEAR_OLD")[0] == '1';
	return !old;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E265 12-16, the fifth cycle's no. 1: H0_CLEAR_NOW; see RA3Mover.h): h0ClearOn, CSE_RA3_H0_CLEAR_NOW_OLD unset */
Bool RA3Mover::h0ClearNowOn( const Object *obj )
{
	if (!h0ClearOn( obj ))
		return FALSE;
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_H0_CLEAR_NOW_OLD") && CSE_LOGIC_ENV("CSE_RA3_H0_CLEAR_NOW_OLD")[0] == '1';
	return !old;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Mover::keepsPausedSpeed()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PAUSE_KEEP_SPEED_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

Bool RA3Mover::keepsSpeed()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SPEED_KEPT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && RA3PhysicsBehavior::ra3NewUpdate() && !(old != nullptr && old[0] == '1');
}

/// Ours: with the status PAUSING 7DCFD0 returns before it touches the locomotor (E1), so its speed (+56) stays. A mover of ours that does not step
/// in a frame starts from 0, so the frames of a pause are noted
void RA3Mover::ra3Paused( UnsignedInt frame )
{
	const Bool stepped = m_stepFrame != 0 && m_stepFrame + 1 >= frame;
	if (keepsPausedSpeed() && (stepped || pausedBefore( frame )))
		m_pausedFrame = frame;
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::ra3CarrySpeed( Real speed )
{
	m_loco.speed = speed;	// (a curve made before its first step: 6AD3A0's fast or slow radius by it)
	m_carrySpeed = speed;
	m_carryFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
/** (S-E1) the hold circle's step (7D02D0's point, 777DC0 without a path); the speed: see RA3Mover.h */
void RA3Mover::holdStep( Object *obj, const Coord3D &target, Real want, Real up, Real down, const RA3StepParams &turn )
{
	const Coord3D *pos = obj->getPosition();
	m_loco.pos.x = pos->x;
	m_loco.pos.y = pos->y;
	m_loco.pos.z = pos->z;
	Real speed = m_loco.speed;
	// CustomSageEngine (rules 4, S-E2c) not on this mover the frame before (Zero Hour's physics moved it): the hold goes on from
	// the speed it has (the original's one Locomotor+56), not from the speed this mover kept from its last hold
	if (!RA3PhysicsBehavior::ra3NewUpdate() && !steppedBefore( TheGameLogic->getFrame() ) && wingSpeedCarry( obj ) && obj->getPhysics() != nullptr)
	{
		const Real now = obj->getPhysics()->getForwardSpeed2D();
		speed = now > 0.0f ? now : 0.0f;
	}
	const Bool stood = speed == 0.0f && moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_HOLD_STAND_OLD") );
	if (up <= 0.0f && down <= 0.0f)
		speed = want;
	else if (speed < want)
	{
		speed += up;
		if (speed > want)
			speed = want;
	}
	else if (speed > want)
	{
		speed -= down;
		if (speed < want)
			speed = want;
	}
	const Real dx = target.x - pos->x, dy = target.y - pos->y;
	const Real dist = sqrtf( dx * dx + dy * dy );
	if (dist > 0.0001f)
	{
		Real step = speed;
		const Real least = 20.0f / (Real)LOGICFRAMES_PER_SECOND;	// (777DC0 4444-4447: 20 / the frames a second)
		if (step < least)
			step = least;
		if (step > dist)
			step = dist;
		m_loco.m00 = dx / dist;
		m_loco.m10 = dy / dist;
		m_loco.pos.x += m_loco.m00 * step;
		m_loco.pos.y += m_loco.m10 * step;
	}
	// (79C870, 78D1D0, E1) one that stood: from the way it faced, a step's turn at most. CSE_RA3_HOLD_STAND_OLD=1: its nose at the point at once
	if (stood)
	{
		RA3StepObject o;
		const Coord3D *dir = obj->getUnitDirectionVector2D();
		o.pos = { pos->x, pos->y, pos->z };
		o.angle = obj->getOrientation();
		o.dir = { dir->x, dir->y, 0.0f };
		m_loco.m00 = dir->x;
		m_loco.m10 = dir->y;
		RA3MoverStep::turnToward( m_loco, turn, o, { target.x, target.y, target.z }, RA3MoverStep::turnPerStep( turn ), nullptr );
	}
	m_loco.speed = speed;
	m_loco.moved = true;
	m_loco.hasCandidate = RA3ObjectExtension::nextPlaceOn() != FALSE;	// (777DC0 without a path)
	m_loco.candidate = { pos->x, pos->y, pos->z };
	m_loco.turnDir = 0;
	m_loco.turnShown = 0;
	m_stepFrame = TheGameLogic->getFrame();
	if (logs(obj))
		log( obj, "hold", 0.0f, FALSE );
}

//-------------------------------------------------------------------------------------------------
/** its nose is put straight at the point whatever way it faced (one right over or under it: along x, the angle of no way at all), and that is all
	the turning a moving one does: 79C870 turns only one that stands, from the way it faced and no farther than a step's turn. Its first turn is on
	the object before the rest (7E35D0). It shows a turn to the right whichever way it goes round (+184) */
Real RA3Mover::circleStep( Object *obj, const Coord3D &target, Real want, const RA3StepParams &p )
{
	const Bool stood = m_loco.speed == 0.0f;
	Real turned = 0.0f;
	RA3StepObject o;
	see( obj, o );
	m_loco.m00 = o.dir.x;
	m_loco.m10 = o.dir.y;
	m_loco.pos = o.pos;
	const Real dx = target.x - o.pos.x, dy = target.y - o.pos.y, dz = target.z - o.pos.z;
	if (dz * dz + dy * dy + dx * dx != 0.0f)
	{
		const Real off = RA3MoverStep::wrapPi( (Real)DetMath::atan2( (double)dy, (double)dx ) - o.angle );
		const RA3MoverMath::Flat nose = RA3MoverMath::Turn( off )( { o.dir.x, o.dir.y } );
		m_loco.m00 = nose.x;
		m_loco.m10 = nose.y;
		if (!stood)
			turned = off;
	}
	m_loco.moved = m_loco.level = false;
	m_loco.shortLeg = true;
	m_loco.flags = (m_loco.flags & ~(unsigned)RA3_LOCO_BRAKING) | (unsigned)RA3_LOCO_NO_END_BRAKING;
	const Bool walked = m_loco.walking, hurried = m_loco.accelerate, slowed = m_loco.decelerate;
	m_loco.walking = false;		// (7D8120: gone as it began to stand)
	RA3MoverPath none;
	RA3MoverGameEnv env;
	env.m_obj = obj;
	RA3MoverStep::wings( none, m_loco, p, o, { target.x, target.y, target.z }, 0.0f, want, env );
	m_loco.shortLeg = false;
	m_loco.turnDir = -1;
	RA3MoverStep::showTurn( m_loco, p );
	m_stepFrame = TheGameLogic->getFrame();
	showGait( obj, walked, hurried, slowed );
	if (logs(obj))
		log( obj, "circle", 0.0f, FALSE );
	return turned;
}

//-------------------------------------------------------------------------------------------------
/// what the step sees of the object as it begins
RA3DisturbanceQueue *RA3Mover::see( Object *obj, RA3StepObject &o )
{
	const Coord3D *pos = obj->getPosition(), *dir = obj->getUnitDirectionVector2D();
	o.pos = { pos->x, pos->y, pos->z };
	o.angle = obj->getOrientation();
	o.dir = { dir->x, dir->y, 0.0f };
	Coord3D goes;
	o.hasSpeed = RA3ObjectExtension::speedToNext( obj, goes ) != FALSE;
	if (o.hasSpeed)
		o.speed = { goes.x, goes.y, goes.z };
	// (AI+340) what pushes it, taken by the step (777DC0 -> 7559A0)
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	RA3DisturbanceQueue *queue = ai != nullptr && RA3Push::active( obj ) ? &ai->getRA3Disturbances() : nullptr;
	o.disturbances = queue;
	o.noDisturbances = queue == nullptr || queue->empty();
	o.radius = obj->getGeometryInfo().getBoundingCircleRadius();
	m_loco.disturbance.x = m_loco.disturbance.y = m_loco.disturbance.z = 0.0f;
	return queue;
}

/// 777DC0's model conditions, those that changed, and 79CFA0's
void RA3Mover::showGait( Object *obj, Bool wasWalking, Bool wasAccelerating, Bool wasDecelerating ) const
{
	const auto show = [obj]( ModelConditionFlagType what, Bool was, Bool is )
	{
		if (is && !was)
			obj->setModelConditionState( what );
		else if (was && !is)
			obj->clearModelConditionState( what );
	};
	show( MODELCONDITION_WALKING, wasWalking, m_loco.walking );
	show( MODELCONDITION_ACCELERATE, wasAccelerating, m_loco.accelerate );
	show( MODELCONDITION_DECELERATE, wasDecelerating, m_loco.decelerate );
	// (79CFA0, 79C930, E1) each step puts BACKING_UP (157) on the object itself, or takes it off, with the locomotor's flag 0x80: the scripts see
	// it there. The fifth lesson's RM4c and RM4c2 stop a tank in every frame it has it not. CSE_RA3_BACKING_UP_OLD=1: only in what is drawn
	const Drawable *shown = obj->getDrawable();
	if (shown != nullptr && !Sage::tiberiumGame() && moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_BACKING_UP_OLD") ))
		show( MODELCONDITION_BACKING_UP, shown->getModelConditionFlags().test( MODELCONDITION_BACKING_UP ),
			(m_loco.flags & RA3_LOCO_BACKWARDS) != 0 );
}

//-------------------------------------------------------------------------------------------------
/** by the waypoint of the node after the one it is over at the speed it is to have (6D3A90), for one that goes on the ground (the AI's +628). Portal: its
	speed by a step's share toward that (78D0E0), and it is put where that leads (691D70: past the portal's leg), on that place's layer, its height and
	facing as they come. FakePathfindPortal: its path ends there. In Red Alert 3's maps only the Soviets' third mission has portals (four), one
	FakePathfindPortal is in Uprising's; none has the other three kinds, nor an object that makes one, so theirs is not here: WalkPortal, ClimbPortal,
	PreClimbPortal, MineshaftPortal go on as on any way */
RA3Mover::PortalStep RA3Mover::portalStep( Object *obj, const RA3Locomotor *loco, Real desired )
{
	enum { PORTAL = 1, FAKE_PATHFIND_PORTAL = 7 };
	if (m_path.head() < 0 || loco == nullptr || !moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_PORTAL_STEP_OLD") ) || !RA3Push::canMoveOnGround( obj ))
		return PORTAL_NONE;
	RA3MoverGameEnv env;
	env.m_obj = obj;
	const RA3PathSample ahead = m_path.sampleAhead( desired, env );
	const Int after = m_path.node( ahead.node ).next;
	const Int special = m_path.node( after >= 0 ? after : ahead.node ).special;
	const Int kind = special != RA3_NODE_NORMAL ? env.specialNodeKind( special ) : 0;
	if (kind == FAKE_PATHFIND_PORTAL)
		return PORTAL_ENDS;
	if (kind != PORTAL)
		return PORTAL_NONE;
	const Real top = loco->ra3PaceNow( obj );
	m_loco.speed = desired > m_loco.speed ? min( m_loco.speed + loco->ra3AccelPerStep( obj ), desired ) : desired;
	m_loco.speed = max( 0.0f, min( m_loco.speed, top ) );
	const RA3PathSample on = m_path.sampleLookahead( &m_loco.speed, env );
	Coord3D place;
	place.set( on.pos.x, on.pos.y, on.pos.z );
	obj->setPosition( &place );
	const Int next = m_path.node( on.node ).next;
	obj->setLayer( (PathfindLayerEnum)( on.layer != 0 ? on.layer : m_path.node( next >= 0 ? next : on.node ).layer ) );
	m_path.projectAndCommit( on.pos, m_loco.speed, true, env );
	env.pathStepped( m_loco.speed );
	m_loco.pos = on.pos;
	m_loco.moved = m_loco.hasCandidate = false;
	m_stepFrame = TheGameLogic->getFrame();
	return PORTAL_TAKEN;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Mover::madeFrom( const Path *path ) const
{
	if (path != m_source || path == nullptr)
		return FALSE;
	if (m_curved && RA3Path::of(path)->ra3Serial() != m_srcSerial)
		return FALSE;	// (P-D PF-04) the chain it wrote (or took) changed in place since (ring 2, 6B1F50)
	if (m_testPath)
		return TRUE;
	// (the same object may hold another path later, or this one changed in place)
	Int n = 0;
	const PathNode *last = nullptr;
	for (const PathNode *node = const_cast<Path *>(path)->getFirstNode(); node; node = node->getNextOptimized())
	{
		++n;
		last = node;
	}
	return n == m_sourceNodes && last && last->getPosition()->x == m_sourceLast.x && last->getPosition()->y == m_sourceLast.y;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, P-D PF-04) one chain, one cursor: the curve in the pathfinder's path (Path::ra3TakeCurve)
Bool RA3Mover::ra3TakesAsIs( const Path *path ) const
{
	return path != nullptr && RA3Path::of(path)->ra3Curved() && RA3Pathfinder::ra3Ring2CurveOn();
}

Int RA3Mover::indexOf( const PathNode *node ) const
{
	if (node == nullptr)
		return -1;
	for (Int i = 0; i < (Int)m_srcNodes.size(); ++i)
		if (m_srcNodes[i] == node)
			return i;
	return -1;
}

/// 6AD3A0 (E1) makes the curve in the path itself, the straight nodes kept beside it (path +68); ours made apart, put into the path here
void RA3Mover::writeCurve( Path *path )
{
	std::vector<Coord3D> pos;
	std::vector<Int> layer;
	std::vector<unsigned char> canOpt;
	std::vector<Int> index;
	for (Int i = m_path.head(); i >= 0; i = m_path.node(i).next)
	{
		const RA3MoverNode &n = m_path.node(i);
		Coord3D c;
		c.x = n.pos.x;
		c.y = n.pos.y;
		c.z = n.pos.z;
		pos.push_back( c );
		layer.push_back( n.layer );
		canOpt.push_back( n.flag ? 1 : 0 );
		index.push_back( i );
	}
	if (pos.empty())
		return;
	std::vector<PathNode *> made( pos.size(), nullptr );
	RA3Path::of(path)->ra3TakeCurve( &pos[0], &layer[0], &canOpt[0], (Int)pos.size(), &made[0] );
	Int top = 0;
	for (size_t k = 0; k < index.size(); ++k)
		top = index[k] > top ? index[k] : top;
	m_srcNodes.assign( (size_t)top + 1, nullptr );
	for (size_t k = 0; k < index.size(); ++k)
		m_srcNodes[index[k]] = made[k];
	m_curved = TRUE;
	m_srcSerial = RA3Path::of(path)->ra3Serial();
	m_sourceNodes = (Int)made.size();
	m_sourceLast = pos.back();
}

// the path's chain along +8 as it is (a ring-2 cut, 6B1F50: no curve made again, no random draw), the cursor the path's; the
// mover's +0x20 (Path32) kept (6B1F50 does not touch it)
void RA3Mover::ra3Resync( Path *path )
{
	if (path == nullptr)
		return;
	m_source = path;
	std::vector<RA3MoverVec> pts;
	std::vector<int> layers;
	std::vector<unsigned char> flags;
	std::vector<PathNode *> nodes;
	for (PathNode *n = path->getFirstNode(); n != nullptr; n = n->getNextOptimized())
	{
		const RA3MoverVec v = { n->getPosition()->x, n->getPosition()->y, n->getPosition()->z };
		pts.push_back( v );
		layers.push_back( (int)n->getLayer() );
		flags.push_back( n->getCanOptimize() ? 1 : 0 );
		nodes.push_back( n );
	}
	m_path.setPolylineFlags( pts.empty() ? nullptr : &pts[0], layers.empty() ? nullptr : &layers[0], flags.empty() ? nullptr : &flags[0], (int)pts.size() );
	// each node's index: the polyline drops a point on its predecessor's place (6967B0), the run's first kept
	m_srcNodes.clear();
	std::vector<Int> runOf( nodes.size(), -1 );
	Int cur = m_path.head();
	for (size_t k = 0; k < nodes.size() && cur >= 0; ++k)
	{
		if (k > 0 && !(pts[k].x == pts[k - 1].x && pts[k].y == pts[k - 1].y))
		{
			cur = m_path.node(cur).next;
			if (cur < 0)
				break;
		}
		runOf[k] = cur;
		if ((Int)m_srcNodes.size() <= cur)
			m_srcNodes.resize( (size_t)cur + 1, nullptr );
		if (m_srcNodes[cur] == nullptr)
			m_srcNodes[cur] = nodes[k];
	}
	Int at = -1;
	for (size_t k = 0; k < nodes.size(); ++k)
		if (nodes[k] == RA3Path::of(path)->ra3CursorNode())
			at = runOf[k];
	m_path.setCursor( at, at >= 0 ? RA3Path::of(path)->ra3CursorT() : 0.0f );
	m_curved = TRUE;
	m_srcSerial = RA3Path::of(path)->ra3Serial();
	m_sourceNodes = (Int)nodes.size();
	if (!nodes.empty())
		m_sourceLast = *nodes.back()->getPosition();
}

/// Ours, and the next: our mover has the path's curve in its own arrays; the original's mover reads the path
void RA3Mover::ra3TakeCursor( Path *path )
{
	if (!m_curved || path != m_source)
		return;
	const Int at = indexOf( RA3Path::of(path)->ra3CursorNode() );
	m_path.setCursor( at, at >= 0 ? RA3Path::of(path)->ra3CursorT() : 0.0f );
}

Bool RA3Mover::ra3CursorOnSource( const Path *path, PathNode *&node, Real &t, Coord3D &P ) const
{
	if (!m_curved || path == nullptr || path != m_source || RA3Path::of(path)->ra3Serial() != m_srcSerial)
		return FALSE;
	const Int c = m_path.cursor() >= 0 ? m_path.cursor() : m_path.head();
	if (c < 0 || c >= (Int)m_srcNodes.size() || m_srcNodes[c] == nullptr)
		return FALSE;
	node = m_srcNodes[c];
	t = m_path.cursor() >= 0 ? m_path.fraction() : 0.0f;
	const RA3MoverVec &s = m_path.sampleCache();
	P.x = s.x;
	P.y = s.y;
	P.z = s.z;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::newPath( Object *obj, const RA3Locomotor *loco, Path *path )
{
	if (!obj || !path)
		return;
	m_pathFrame = TheGameLogic->getFrame();	// (E181 12-07, the aircraft move package: the frame its path came in, for ra3StartMove's h0)
	// (6A0A10, E1) a new path has none of the last one's marks (+0x20 stop and turn, +0x21 brake first, +0x22 asked again)
	if (RA3AIUpdateInterface::ra3PathRuleOn( CSE_LOGIC_ENV("CSE_RA3_QUICKPATH_CURVE_OLD") ))
	{
		m_path.setReorientPending( false );
		m_path.setSpecialEnd( RA3Path::of(path)->ra3BrakesFirst() );
		m_path.setSpecialEndRepathed( false );
	}
	// (P-D PF-04) a path whose chain is the curve already: taken as it is (the original makes a curve only at a delivery)
	if (ra3TakesAsIs( path ))
	{
		ra3Resync( path );
		return;
	}
	m_curved = FALSE;
	m_srcNodes.clear();
	m_source = path;
	m_sourceNodes = 0;
	m_sourceLast.zero();
	for (PathNode *node = path->getFirstNode(); node; node = node->getNextOptimized())
	{
		++m_sourceNodes;
		m_sourceLast = *node->getPosition();
	}
	if (m_testPath)
		return;	// (the test's polyline, for good)
	const char *testPath = CSE_LOGIC_ENV("CSE_RA3_MOVER_TESTPATH");
	const Int testObj = CSE_LOGIC_ENV("CSE_RA3_MOVER_TESTOBJ") ? atoi(CSE_LOGIC_ENV("CSE_RA3_MOVER_TESTOBJ")) : 0;
	static Bool testUsed = FALSE;
	if (testPath && !testUsed && (testObj == 0 || testObj == (Int)obj->getID()))
	{
		testUsed = TRUE;
		m_testPath = TRUE;
		std::vector<RA3MoverVec> points;
		const Coord3D *at = obj->getPosition();
		for (const char *c = testPath; *c;)
		{
			double dx = 0, dy = 0;
			if (sscanf(c, "%lf,%lf", &dx, &dy) != 2)
				break;
			RA3MoverVec p = { (float)((double)at->x + dx), (float)((double)at->y + dy), at->z };
			points.push_back( p );
			const char *semi = strchr(c, ';');
			if (!semi)
				break;
			c = semi + 1;
		}
		m_path.setPolyline( points.empty() ? nullptr : &points[0], nullptr, (int)points.size() );
		m_path.setCursor( m_path.head(), 0.0f );
		fprintf(stderr, "[mover] f%u %u %s: the test path (%d points from %.3f %.3f, no curve)\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), (int)points.size(), at->x, at->y);
		return;
	}
	setPath( path, obj );
	const Int before = m_path.countNodes();
	RA3CurveParams prm;
	// (M3 commit D, round 20 A item 11, record: 79C930) the original's own reverse (template +376 allows it, Loc+164 does
	// not force it): it reverses unless (d > T+292 and a4 > T+296) or |angle| > T+300 x pi, d = max(|dx|, |dy|) + 0.25 x
	// min from Loc+12 / +16, a point no code writes (so (0, 0): the distance to the map's origin). Not built here: only
	// the reverse order's (m_loco.reverse). When built, log each time the distance part decides
	fillCurveParams( obj, loco, m_loco.speed, m_loco.reverse, prm );
	// (6AD3A0, E1: the AI's +628, 6EFC10) one that does not go on the ground just now, or is held, does not ask about the line on from its arc.
	// CSE_RA3_ARC_HELD_OLD=1: a held one does
	if (moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ARC_HELD_OLD") ))
		prm.skipFinalLineCheck = !RA3Push::canMoveOnGround( obj );
	// (6B20A0, 6B22E0, 6B26E0, E1: the request's +56) that line minds friends on the move too for a unit that was blocked as it asked; not a path made
	// without a request (7866A0, 786C80, 76F200). CSE_RA3_ARC_MOVING_OLD=1: never
	if (moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_ARC_MOVING_OLD") ) && RA3Pathfinder::get() != nullptr)
		prm.lineFlag = RA3Pathfinder::get()->ra3LineMovingFor( obj ) != FALSE;
	RA3MoverGameEnv env;
	env.m_obj = obj;
	m_path.buildCurve( prm, env );
	// (P-D PF-04; goal20.c 6AD3A0) the curve built in the path itself: written back, the nodes before it to the +0x44 copy
	if (RA3Pathfinder::ra3Ring2CurveOn())
		writeCurve( path );
	if (logs(obj))
		fprintf(stderr, "[mover] f%u %u %s: new path, %d nodes, %d with its curve (%s, Path32 %d)\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), before, m_path.countNodes(), prm.fast ? "fast" : "slow",
			(int)m_path.reorientPending());
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, F-18; IDA round 37 B R37-18 (b), E1 + E3: 804220's 1 JetAIMoveToGoalState (812610) has no braking,
	its arrival is 86's 7F6940; the original's test21 R1: the drones at 15 a frame through the carrier's centre, no
	arrival braking): the object's root machine is mode 14's (StrafingRunAIStateMachine) in its 54
	ReturnToSourceAndEnter (804220 running), in a rules-4 game (RA3Pathfinder::ra3Rules4Game). CSE_RA3_RETURN_NOBRAKE_OLD=1:
	never */
static Bool returnNoBrake( const Object *obj )
{
	if (obj == nullptr || !RA3Pathfinder::ra3Rules4Game() ||
	    (CSE_LOGIC_ENV("CSE_RA3_RETURN_NOBRAKE_OLD") && CSE_LOGIC_ENV("CSE_RA3_RETURN_NOBRAKE_OLD")[0] == '1'))
		return FALSE;
	AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI();
	const SageMachine *m = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr;
	return m != nullptr && m->getMode() == 14 && m->getCurrentStateID() == 54;
}

static Bool wingsAirNoEndBrake( const Object *obj )
{
	if (!RA3Mover::wingsNoEndBrakeOn() || !RA3Mover::wingsOn( obj ))
		return FALSE;
	AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI();
	RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	if (const RA3JetAIUpdate *jet = ra3Ai != nullptr ? ra3Ai->getRA3JetAIUpdate() : nullptr)
		if (jet->friend_isTakeoffOrLandingInProgress())
			return FALSE;
	if (const SageMachine *m = ai != nullptr ? dynamic_cast<const SageMachine *>( ai->getRootStateMachine() ) : nullptr)
	{
		char desc[96] = "";
		m->describePath( desc, (Int)sizeof(desc) );
		if (strstr( desc, ":1013" ) != nullptr || strstr( desc, ":1010" ) != nullptr)
			return FALSE;
		// (E1 + E2) 1019 flies to the pad without braking: its enter 800260 takes the flag off, but its child's 1002 is left at once
		// and 1002's exit (812C80 -> 8009F0) puts it on again for a WINGS locomotor. t38k 1398 / 1401 (E3): 12.000 a frame up to
		// the last step, the way that is left
	}
	return TRUE;
}

/** the locomotor's +64 bit 0x10 (E1): 73ABC0 puts it on for every WINGS one as it is taken; 8006A0 (1002) and 800350 (1010) take it off as they begin
	and 8009F0 puts it on as they end. (800260, 1019: off, and at once on again: its child 7F35A0 runs 812610, whose 1002 ends as it begins.)
	CSE_RA3_END_BRAKE_FLAG_OLD=1: by the names of the states, only in the air, and never in mode 14's 54, not even as it lands */
static Bool noEndBrake( const Object *obj )
{
	if (!moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_END_BRAKE_FLAG_OLD") ) || !RA3Mover::wingsNoEndBrakeOn())
		return returnNoBrake( obj ) || wingsAirNoEndBrake( obj );
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	return jet == nullptr || !jet->friend_isTakeoffOrLandingInProgress();
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::ra3GoesAt( Real speed, UnsignedInt frame )
{
	if (!steppedBefore( frame ) && !pausedOn( frame ) && !pausedBefore( frame ))		// (step() would take it for a move that begins, from standing)
	{
		m_stepFrame = frame - 1;
		m_loco.hasCandidate = false;
		m_loco.flags &= ~(unsigned)RA3_LOCO_BRAKING;
	}
	m_loco.speed = speed;
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::step( Object *obj, const RA3StepParams &p, Real desiredSpeed, Real extraDistance, Bool blocked, Bool turning,
	const Coord3D *point )
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static Bool told = FALSE;
	if (!told)
	{
		told = TRUE;
		fprintf(stderr, "[mover] Red Alert 3's mover on (rules 4, M2): the object goes to %s%s\n", poseS2() ?
			"the point a step further on (CSE_RA3_MOVER_POSE=S2: Object+552)" : "the pose (S1: the locomotor's matrix, as 7D7BA0)",
			"");
	}
	// (not stepped the frame before. keepsSpeed: its speed is what the last step or its stop left. Else a new move from standing, but after a
	// pause: 7DCFD0)
	if (!steppedBefore(frame) && !pausedOn(frame) && !pausedBefore(frame))
	{
		m_loco.turnShown = 0;	// (7D8120: gone while it stood)
		const Real kept = m_loco.speed;
		const Bool goesOn = keepsSpeed();
		if (!goesOn)
		{
			m_loco.speed = 0.0f;
			m_loco.flags &= ~(unsigned)RA3_LOCO_BRAKING;
		}
		// CustomSageEngine (rules 4, S-E2c) a winged one in the air comes from Zero Hour's physics at the speed it has (the
		// original's one Locomotor+56): that speed, not standing
		if (RA3PhysicsBehavior::ra3NewUpdate())
		{
			if (goesOn || wingSpeedCarry( obj ))	// (Locomotor+56 is its only speed: nothing else moved it meanwhile)
				m_loco.speed = kept;
		}
		else if (wingSpeedCarry( obj ) && obj->getPhysics() != nullptr && obj->getPhysics()->getForwardSpeed2D() > 0.0f)
			m_loco.speed = obj->getPhysics()->getForwardSpeed2D();
		m_loco.hasCandidate = false;
		// CustomSageEngine (rules 4, E181 12-06, the aircraft move package) a HOVER flier right after its take-off goes on from the speed
		// carried there (ra3CarrySpeed: the original has one speed, Locomotor+56, for both, E1; t47q-a 983 f1785, E3); RepairDrone carries speed across 1..3-frame SlavedUpdate/AttachUpdate ticks
		const RA3AIUpdateInterface *carryAi = RA3AIUpdateInterface::of( obj );
		const RA3Locomotor *carryLoco = carryAi != nullptr ? carryAi->getRA3CurLocomotor() : nullptr;
		const UnsignedInt carryGap = (carryAi != nullptr && droneHoverMoverOn( obj, carryLoco )) ? 3u : 2u;
		if (p.appearance == RA3_APP_HOVER && m_carrySpeed >= 0.0f && frame <= m_carryFrame + carryGap && carryAi != nullptr &&
			hoverFlyOn( obj, carryLoco ))
			m_loco.speed = m_carrySpeed;
		m_carrySpeed = -1.0f;
	}
	if (m_h0Renew && frame > m_pathFrame && p.appearance == RA3_APP_HOVER && RA3AIUpdateInterface::of( obj ) != nullptr &&
		hoverFlyOn( obj, RA3AIUpdateInterface::of( obj )->getRA3CurLocomotor() ))
	{
		m_loco.flags &= ~(unsigned)RA3_LOCO_START_ANGLE;
		m_h0Renew = FALSE;
	}
	// CustomSageEngine (rules 4, E197 12-07, the miner's facing 8e: DG6-8 / PT6-7 / U-1; R48A-19, E2 + E1: 6FAA30 is every locomotor's; R48T-10,
	// E3: the frame rule of the HOVER fliers above, a path put in at frame F keeps the old h0 at F) any other unit on this mover: the same.
	// Its 2-point paths (one segment: 7159F0 clears it only off the first node) kept the h0 of an older path: the miner's first steps out
	// of the refinery and at the exit turned toward that facing and back, +24 +24 -24 -24 degrees (e157d / e167b, E3; the original's 1922
	// in t35d drives straight on, E3). The frame rule is every unit's (817C90 and 86's enter call 6FAA30 whatever the locomotor
	// is, and the one step they all share, 7DCFD0, has no test of it, E1; E3 for the HOVER fliers); the calibration
	// compares the miner with the original's 1922 (cmp19). CSE_RA3_MOVER_H0_CLEAR_OLD=1: not (ra3StartMove marks none then)
	if (m_h0Renew && frame > m_pathFrame && h0ClearOn( obj ))
	{
		m_loco.flags &= ~(unsigned)RA3_LOCO_START_ANGLE;
		m_h0Renew = FALSE;
	}
	// (7DCFD0, E1) the place ahead is the one the speed it wanted leads to; 7D7BA0 cuts that speed down after. CSE_RA3_SLOWED_GOAL_OLD=1: the cut one's
	const Real aheadBy = desiredSpeed;
	if (m_slowUntil != 0 && frame <= m_slowUntil && desiredSpeed > m_slowTo)	// (7D7BA0)
		desiredSpeed = m_slowTo;
	RA3MoverGameEnv env;
	// 7DCFD0: the goal is the point the speed it wants ahead on the path (691A70), the rest of the way measured from there
	// (68C720) plus the AI's extra (AI392)
	static RA3MoverPath s_noPath;
	RA3MoverPath &path = point != nullptr ? s_noPath : m_path;
	RA3PathSample goal = path.sampleAhead( moverAsOriginal( CSE_LOGIC_ENV("CSE_RA3_SLOWED_GOAL_OLD") ) ? aheadBy : desiredSpeed, env );
	if (point != nullptr)
	{
		goal.pos.x = point->x;
		goal.pos.y = point->y;
		goal.pos.z = point->z;
	}
	const Real remaining = (point != nullptr ? 0.0f : RA3MoverStep::lenWalk( m_path, goal )) + extraDistance;
	RA3StepObject o;
	// (M3) the disturbance queue (AI+340), with the push part on: empty, a blocked unit turns only (7D7BA0)
	const RA3DisturbanceQueue *queue = see( obj, o );
	// (7D7BA0 turns a blocked unit with nothing pushing it toward its goal and does not move it. Our blocked is Zero Hour's
	// collision flag, not the original's, and nothing pushes yet (the disturbances: M3), so it would stay put for good:
	// only with CSE_RA3_MOVER_BLOCKED=turn; else being blocked only holds its speed down, 7DCFD0's bump limit)
	// (M3 item 2) with the push part on, blocked is the original's (7DCFD0's count: RA3Push::beforeStep): its branch on
	o.blocked = RA3Push::active( obj ) ? blocked : (blocked && blockedTurn());
	o.turning = turning;
	const size_t queued = queue != nullptr ? queue->count() : 0;
	const Bool wasAccelerating = m_loco.accelerate, wasDecelerating = m_loco.decelerate, wasWalking = m_loco.walking;
	env.m_obj = obj;	// (the four-switch package B: the path's cursor in the step)
	// CustomSageEngine (rules 4, F-18) mode 14's 54 (returnNoBrake; its units are winged ones on this mover): no braking for the
	// path's end (777DC0's Loc64 0x10, RA3_LOCO_NO_END_BRAKING. 73ABC0, E1: on for every WINGS locomotor as it is taken, off for the
	// others; ours not while RA3JetAIUpdate lands or takes off, which the original does with its TAXIING set and its own states)
	if (p.appearance == RA3_APP_WINGS && noEndBrake( obj ))
		m_loco.flags |= (unsigned)RA3_LOCO_NO_END_BRAKING;
	else
		m_loco.flags &= ~(unsigned)RA3_LOCO_NO_END_BRAKING;
	// CustomSageEngine (rules 4, E197 12-07; a log only, CSE_RA3_MOVER_LOG) the h0 this step interpolates its first segment's facing from (held:
	// Loc64 0x2000 on) as it starts
	if (logs(obj))
		fprintf(stderr, "[moverh0] f%u %u held %d h0 %.9g facing %.9g renew %d pathframe %u\n", frame, (unsigned)obj->getID(),
			(m_loco.flags & RA3_LOCO_START_ANGLE) ? 1 : 0, m_loco.startAngle, o.angle, (int)m_h0Renew, m_pathFrame);
	RA3MoverStep::run( path, m_loco, p, o, goal.pos, remaining, desiredSpeed, env );
	if (queued > 0 && RA3Push::logs( obj ))
		RA3Push::logConsume( obj, queued, queue->count(), m_loco.disturbance );
	m_goal.x = goal.pos.x;
	m_goal.y = goal.pos.y;
	m_goal.z = goal.pos.z;
	m_stepFrame = frame;
	++s_steps;
	showGait( obj, wasWalking, wasAccelerating, wasDecelerating );
	if (logs(obj))
		log( obj, "step", remaining, blocked );
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::log( const Object *obj, const char *what, Real remaining, Bool blocked ) const
{
	const RA3MoverVec &at = m_loco.pos;
	const Coord3D *was = obj->getPosition();	// (where it was at the step's start: not the last pose if pushed since)
	fprintf(stderr, "[mover] f%u %u %s %s pos %.9g %.9g z %.3f head %.9g speed %.9g flags %x seg %d frac %.9g rest %.3f goal %.3f %.3f"
		" blocked %d moved %d w%d a%d d%d turn %d from %.3f %.3f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
		obj->getTemplate()->getName().str(), what, at.x, at.y, at.z, DetMath::atan2((double)m_loco.m10, (double)m_loco.m00), m_loco.speed,
		m_loco.flags, m_path.nodeIndexInPath(m_path.cursor()), m_path.fraction(), remaining, m_goal.x, m_goal.y, (int)blocked,
		(int)m_loco.moved, (int)m_loco.walking, (int)m_loco.accelerate, (int)m_loco.decelerate, m_loco.turnDir, was->x, was->y);
	if (s_steps % 200 == 1)
		fprintf(stderr, "[mover] shared Locomotor calls: handleBehaviorZ %d, getSeaLevelZ %d, surface-relative %d, OVER_WATER %d\n",
			s_shared[SHARED_BEHAVIOR_Z], s_shared[SHARED_SEA_LEVEL], s_shared[SHARED_SURFACE_REL], s_shared[SHARED_OVER_WATER]);
}

//-------------------------------------------------------------------------------------------------
Bool RA3Mover::ra3StepsNextTo( UnsignedInt frame, Coord3D &next ) const
{
	if (m_stepFrame == 0 || m_stepFrame != frame || !m_loco.moved || !m_loco.hasCandidate)
		return FALSE;
	next.x = m_loco.candidate.x;
	next.y = m_loco.candidate.y;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 7C1300 puts the step's transform (locomotor +112) on the object; ours asks for it, if it is this frame's
Bool RA3Mover::takePose( UnsignedInt frame, Coord3D *pos, Real *axisX, Real *axisY ) const
{
	if (m_stepFrame == 0 || m_stepFrame != frame)
		return FALSE;
	const RA3MoverVec &v = (poseS2() && m_loco.moved && m_loco.hasCandidate) ? m_loco.candidate : m_loco.pos;
	if (pos != nullptr)	// (RA3AIUpdateInterface::ra3LocomotorCurrentSpeed asks only whether it stepped)
	{
		pos->x = v.x;
		pos->y = v.y;
		pos->z = v.z;
	}
	if (axisX != nullptr)
		*axisX = m_loco.m00;
	if (axisY != nullptr)
		*axisY = m_loco.m10;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::ra3ChangeWithinSet( const RA3Locomotor *before, const RA3Locomotor *now )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_LOCO_OWN_SPEED_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || !RA3PhysicsBehavior::ra3NewUpdate() || (old != nullptr && old[0] == '1'))
		return;
	const auto motionOf = [this]( const RA3Locomotor *loco ) -> OwnMotion &
	{
		for (OwnMotion &m : m_leftMotions)
			if (m.of == loco)
				return m;
		m_leftMotions.push_back( OwnMotion() );
		m_leftMotions.back().of = loco;
		return m_leftMotions.back();
	};
	OwnMotion &left = motionOf( before );
	left.speed = m_loco.speed;
	left.flags = m_loco.flags;
	left.startAngle = m_loco.startAngle;
	left.turnDir = m_loco.turnDir;
	left.reverse = m_loco.reverse;
	left.slowMove = m_loco.slowMove;
	left.shortLeg = m_loco.shortLeg;
	left.slowTo = m_slowTo;
	left.slowUntil = m_slowUntil;

	const OwnMotion own = motionOf( now );
	m_loco.speed = own.speed;
	m_loco.flags = own.flags;
	m_loco.startAngle = own.startAngle;
	m_loco.turnDir = own.turnDir;
	m_loco.reverse = own.reverse;
	m_loco.slowMove = own.slowMove;
	m_loco.shortLeg = own.shortLeg;
	m_slowTo = own.slowTo;
	m_slowUntil = own.slowUntil;
}

//-------------------------------------------------------------------------------------------------
/// 715100 (E1): a new one starts from nothing
void RA3Mover::ra3NewLocomotor( Bool sameTemplate )
{
	m_leftMotions.clear();	// (the set's old ones are gone)
	if (!sameTemplate)
		m_loco.speed = 0.0f;
	m_loco.flags = 0;
	if (slowMarkGoes())
		m_loco.slowMove = false;
	m_slowTo = 0.0f;
	m_slowUntil = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::ra3SlowTo( Real speed, UnsignedInt until )
{
	if (m_loco.speed > speed)
		m_loco.speed = speed;
	m_slowTo = speed;
	m_slowUntil = until;
}

Real RA3Mover::ra3SlowedTo( Real top ) const
{
	return m_slowUntil != 0 && TheGameLogic->getFrame() <= m_slowUntil ? m_slowTo : top;
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::countShared( SharedCall which )
{
	if (which >= 0 && which < SHARED_COUNT)
		++s_shared[which];
}

Int RA3Mover::sharedCount( SharedCall which )
{
	return which >= 0 && which < SHARED_COUNT ? s_shared[which] : 0;
}
