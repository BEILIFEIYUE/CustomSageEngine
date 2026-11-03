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
#include "GameLogic/LogicRandomValue.h"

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
