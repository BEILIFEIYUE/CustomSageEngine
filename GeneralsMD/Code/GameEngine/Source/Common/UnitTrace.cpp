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

// UnitTrace.cpp -- see UnitTrace.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/UnitTrace.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/SageFsm.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <set>

namespace
{

Bool s_all = false;
std::set<UnsignedInt> s_ids;
UnsignedInt s_from = 0;
UnsignedInt s_to = 0xFFFFFFFFu;
FILE *s_out = nullptr;

Bool init()
{
	const char *objs = getenv("GGC_TRACE_OBJ");
	if (objs == nullptr || objs[0] == 0)
		return false;
	if (strcmp(objs, "all") == 0)
		s_all = true;
	else
	{
		char buf[1024];
		strncpy(buf, objs, sizeof(buf) - 1);
		buf[sizeof(buf) - 1] = 0;
		for (char *tok = strtok(buf, ", ;"); tok; tok = strtok(nullptr, ", ;"))
			s_ids.insert((UnsignedInt)strtoul(tok, nullptr, 10));
	}
	const char *frames = getenv("GGC_TRACE_FRAMES");
	if (frames)
	{
		unsigned a = 0, b = 0xFFFFFFFFu;
		if (sscanf(frames, "%u-%u", &a, &b) >= 1)
		{
			s_from = a;
			s_to = b;
		}
	}
	const char *file = getenv("GGC_TRACE_FILE");
	s_out = file && file[0] ? fopen(file, "w") : nullptr;
	if (s_out == nullptr)
		s_out = stderr;
	fprintf(s_out, "# OpenCNC unit trace (T1): objects %s, frames %u-%u\n", objs, s_from, s_to);
	return true;
}

UnsignedInt bits(Real r)
{
	UnsignedInt u;
	memcpy(&u, &r, sizeof(u));
	return u;
}

UnsignedInt frame()
{
	return TheGameLogic ? TheGameLogic->getFrame() : 0;
}

void line(const Object *obj, const char *layer, const char *fmt, ...)
{
	fprintf(s_out, "T %u %u %s ", frame(), (UnsignedInt)obj->getID(), layer);
	va_list args;
	va_start(args, fmt);
	vfprintf(s_out, fmt, args);
	va_end(args);
	fputc('\n', s_out);
}

}

namespace UnitTrace
{

Bool g_enabled = init();

Bool wants(const Object *obj)
{
	if (!g_enabled || obj == nullptr)
		return false;
	const UnsignedInt f = frame();
	if (f < s_from || f > s_to)
		return false;
	return s_all || s_ids.count((UnsignedInt)obj->getID()) != 0;
}

void aiAfterUpdate(const Object *obj, AIUpdateInterface *ai)
{
	if (!wants(obj))
		return;
	const Object *goalObj = ai->getGoalObject();
	const Coord3D *goal = ai->getGoalPosition();
	Coord3D g;
	g.zero();
	if (goal)
		g = *goal;
	line(obj, "ai", "st=%u goalobj=%u goal=%08X,%08X,%08X src=%d waitpath=%d path=%d moving=%d idle=%d",
		(UnsignedInt)ai->getCurrentStateID(), goalObj ? (UnsignedInt)goalObj->getID() : 0u, bits(g.x), bits(g.y), bits(g.z),
		(Int)ai->getLastCommandSource(), ai->isWaitingForPath() ? 1 : 0, ai->getPath() ? 1 : 0, ai->isMoving() ? 1 : 0,
		ai->isIdle() ? 1 : 0);
	// (rules 4, F0) the state path of a SageFsm machine
	char fsm[64];
	if (SageFsm::describeObject(obj, fsm, sizeof(fsm)))
		line(obj, "fsm", "path=%s", fsm);
}

void pathRequest(const Object *obj, const char *kind, const Coord3D *dest)
{
	if (!wants(obj))
		return;
	Coord3D d;
	d.zero();
	if (dest)
		d = *dest;
	line(obj, "path", "req=%s dest=%08X,%08X,%08X", kind, bits(d.x), bits(d.y), bits(d.z));
}

void pathResult(const Object *obj, AIUpdateInterface *ai)
{
	if (!wants(obj))
		return;
	Path *path = ai->getPath();
	Int nodes = 0;
	Coord3D last;
	last.zero();
	if (path)
	{
		for (PathNode *n = path->getFirstNode(); n; n = n->getNext())
		{
			++nodes;
			last = *n->getPosition();
		}
	}
	line(obj, "path", "got=%d nodes=%d end=%08X,%08X,%08X", path ? 1 : 0, nodes, bits(last.x), bits(last.y), bits(last.z));
}

void locoMove(const Object *obj, const Coord3D &goal, Real onPathDistToGoal, Real desiredSpeed)
{
	if (!wants(obj))
		return;
	line(obj, "loco", "goal=%08X,%08X,%08X dist=%08X want=%08X", bits(goal.x), bits(goal.y), bits(goal.z),
		bits(onPathDistToGoal), bits(desiredSpeed));
}

void physAfterUpdate(const Object *obj, PhysicsBehavior *phys)
{
	if (!wants(obj))
		return;
	const Coord3D *p = obj->getPosition();
	const Coord3D *v = phys->getVelocity();
	const Coord3D *a = phys->getAcceleration();
	line(obj, "phys", "pos=%08X,%08X,%08X dir=%08X vel=%08X,%08X,%08X acc=%08X,%08X,%08X", bits(p->x), bits(p->y), bits(p->z),
		bits(obj->getOrientation()), bits(v->x), bits(v->y), bits(v->z), bits(a->x), bits(a->y), bits(a->z));
}

}
