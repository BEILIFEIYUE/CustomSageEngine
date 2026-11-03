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

#include "GameLogic/RA3Mover.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/BodyModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
double RA3MoverGameEnv::randomTurnRadiusScale(float lo, float hi)
{
	// (the original's 600B10: hi when hi - lo is not above 0, else one draw; Zero Hour's draw has the same rule)
	return (double)GameLogicRandomValueReal( lo, hi );
}

//-------------------------------------------------------------------------------------------------
RA3Mover::RA3Mover()
{
}

//-------------------------------------------------------------------------------------------------
RA3Mover::~RA3Mover()
{
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::setPath( Path *path )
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
	m_path.setPolyline( points.empty() ? nullptr : &points[0], layers.empty() ? nullptr : &layers[0], (int)points.size() );
}

//-------------------------------------------------------------------------------------------------
void RA3Mover::fillCurveParams( const Object *obj, const Locomotor *loco, Real speed, Bool reversing, RA3CurveParams &out )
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
	const LocomotorTemplate *t = loco->getLocomotorTemplate();
	const BodyModuleInterface *body = obj->getBodyModule();
	// 78D170: faster than a quarter of its top speed (with its speed ceiling, Loc36: the override)
	const Real top = loco->getMaxSpeedForCondition( body ? body->getDamageState() : BODY_PRISTINE );
	out.fast = speed > top * 0.25f;
	out.slowTurnRadius = t->getRA3SlowTurnRadius();
	out.fastTurnRadius = t->getRA3FastTurnRadius();
	out.minRandomTurnRadiusScale = t->getRA3MinRandomTurnRadiusScale();
	out.maxRandomTurnRadiusScale = t->getRA3MaxRandomTurnRadiusScale();
	out.maxTurnWithoutReform = t->getRA3MaxTurnWithoutReform();
	out.turnThresholdHS = t->getRA3TurnThresholdHS();
	out.reorientIfTurnTooSharp = t->getRA3ReorientIfTurnTooSharp();
	out.canMoveBackward = t->getRA3CanMoveBackward();
	out.appearance = t->getRA3Appearance();
	out.behaviorZ = t->getRA3BehaviorZ();
	out.surfaceMask = (int)loco->getLegalSurfaces();
}
