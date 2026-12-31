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

// UnitTrace.h -- CustomSageEngine (T1, the four-line plan, a project doc): the units' "black box". For chosen objects it writes,
// every logic frame, what passes between the four layers that decide how a unit moves, so that two runs can be lined up
// and the first difference found (tools/trace/tracediff.py):
//   ai    after AIUpdateInterface::update: the state, the goal, where the command came from, the path state
//   path  a path asked for (requestPath & co.), and the path the pathfinder gave (doPathfind)
//   loco  Locomotor::locoUpdate_moveTowardsPosition: the goal and the speed it was asked for
//   phys  after PhysicsBehavior::update: position, orientation, velocity, last acceleration
//   fsm   after AIUpdateInterface::update, for a SageFsm machine (rules 4): its state path ("7:1>86")
// Read only: it never changes the game (nothing it calls changes state; it uses no random numbers).
//
//   CSE_TRACE_OBJ=all | <id>,<id>,...   which objects (none: off)
//   CSE_TRACE_FILE=<path>                 where (default: stderr)
//   CSE_TRACE_FRAMES=<from>-<to>          only these logic frames
// A line: "T <frame> <object id> <layer> <field>=<value> ...", reals as the 8 hex digits of their bits (exact).

#pragma once

#include "Lib/BaseType.h"

class Object;
class AIUpdateInterface;
class PhysicsBehavior;

namespace UnitTrace
{

extern Bool g_enabled;	///< CSE_TRACE_OBJ was given

Bool wants(const Object *obj);

void aiAfterUpdate(const Object *obj, AIUpdateInterface *ai);
void pathRequest(const Object *obj, const char *kind, const Coord3D *dest);
void pathResult(const Object *obj, AIUpdateInterface *ai);
void locoMove(const Object *obj, const Coord3D &goal, Real onPathDistToGoal, Real desiredSpeed);
void physAfterUpdate(const Object *obj, PhysicsBehavior *phys);

struct AIScope
{
	const Object *m_obj;
	AIUpdateInterface *m_ai;
	AIScope(AIUpdateInterface *ai, const Object *obj) : m_obj(obj), m_ai(g_enabled ? ai : nullptr) {}
	~AIScope() { if (m_ai) aiAfterUpdate(m_obj, m_ai); }
};

struct PathScope
{
	const Object *m_obj;
	AIUpdateInterface *m_ai;
	PathScope(AIUpdateInterface *ai, const Object *obj) : m_obj(obj), m_ai(g_enabled ? ai : nullptr) {}
	~PathScope() { if (m_ai) pathResult(m_obj, m_ai); }
};

struct PhysScope
{
	const Object *m_obj;
	PhysicsBehavior *m_phys;
	PhysScope(PhysicsBehavior *phys, const Object *obj) : m_obj(obj), m_phys(g_enabled ? phys : nullptr) {}
	~PhysScope() { if (m_phys) physAfterUpdate(m_obj, m_phys); }
};

}
