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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// WanderAIUpdate.cpp //////////
// Will give self random move commands
// Author: Graham Smallwood, April 2002

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/LogicSwitch.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/WanderAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "WWMath/DetMath.h"

//-------------------------------------------------------------------------------------------------
AIStateMachine* WanderAIUpdate::makeStateMachine()
{
	return newInstance(AIStateMachine)( getObject(), "WanderAIUpdateMachine");
}

//-------------------------------------------------------------------------------------------------
WanderAIUpdate::WanderAIUpdate( Thing *thing, const ModuleData* moduleData ) : AIUpdateInterface( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
WanderAIUpdate::~WanderAIUpdate()
{

}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime WanderAIUpdate::update()
{
	// If I'm standing still, move somewhere
	if (isIdle())
	{
		Coord3D dest = *(getObject()->getPosition());
		dest.x += GameLogicRandomValue( 5, 50 );
		dest.y += GameLogicRandomValue( 5, 50 );
 		aiMoveToPosition( &dest, CMD_FROM_AI );
	}

	// extend
	/*UpdateSleepTime ret =*/ AIUpdateInterface::update();
	//return (mine < ret) ? mine : ret;
	/// @todo srj -- someday, make sleepy. for now, must not sleep.
	return UPDATE_SLEEP_NONE;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void WanderAIUpdate::crc( Xfer *xfer )
{
	// extend base class
	AIUpdateInterface::crc(xfer);
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void WanderAIUpdate::xfer( Xfer *xfer )
{
  XferVersion currentVersion = 1;
  XferVersion version = currentVersion;
  xfer->xferVersion( &version, currentVersion );

 // extend base class
	AIUpdateInterface::xfer(xfer);

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void WanderAIUpdate::loadPostProcess()
{
 // extend base class
	AIUpdateInterface::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3AnimalAIUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	AIUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "FleeRadius",                INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_fleeRadius) },
		{ "FleeDistance",              INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_fleeDistance) },
		{ "WanderPercentage",          INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_wanderPercentage) },
		{ "MinDistance",               INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_minDistance) },
		{ "MaxDistance",               INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_maxDistance) },
		{ "Radius",                    INI::parseInt,                 nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_radius) },
		{ "FleeUpdateTimer",           INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_fleeUpdateFrames) },
		{ "WanderUpdateTimer",         INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_wanderUpdateFrames) },
		{ "AfraidOfCastles",           INI::parseBool,                nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_afraidOfCastles) },
		{ "InitialFleeBlindlyRadius",  INI::parseReal,                nullptr, offsetof(RA3AnimalAIUpdateModuleData, m_initialFleeBlindlyRadius) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3AnimalAIUpdate::RA3AnimalAIUpdate( Thing *thing, const ModuleData *moduleData ) : AIUpdateInterface( thing, moduleData )
{
	m_homePos.zero();
}

//-------------------------------------------------------------------------------------------------
RA3AnimalAIUpdate::~RA3AnimalAIUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AnimalAIUpdate::update()
{
	Object *obj = getObject();
	const Bool fsmOld = GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1';
	if (!fsmOld && Pathfinder::ra3Rules4Game() && obj != nullptr && !obj->isEffectivelyDead())
	{
		const RA3AnimalAIUpdateModuleData *d = getRA3AnimalAIUpdateModuleData();
		const UnsignedInt now = TheGameLogic->getFrame();
		const Coord3D *myPos = obj->getPosition();
		if (!m_hasHome)
		{
			m_homePos = *myPos;
			m_hasHome = TRUE;
			m_nextFleeFrame = now + std::max<UnsignedInt>(1u, d->m_fleeUpdateFrames);
			m_nextWanderFrame = now + std::max<UnsignedInt>(1u, d->m_wanderUpdateFrames);
		}
		// 1. Flee scan (IDA 0x007DBD90)
		if (d->m_fleeRadius > 0 && d->m_fleeDistance > 0 && now >= m_nextFleeFrame)
		{
			m_nextFleeFrame = now + std::max<UnsignedInt>(1u, d->m_fleeUpdateFrames);
			const Object *closestThreat = nullptr;
			Real closestD2 = 1e30f;
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(myPos, (Real)d->m_fleeRadius, FROM_CENTER_2D);
			MemoryPoolObjectHolder hold(iter);
			for (Object *other = iter->first(); other != nullptr; other = iter->next())
			{
				if (other == obj || other->isEffectivelyDead() || other->getTemplate() == obj->getTemplate())
					continue;
				const Bool isEnemy = obj->getRelationship(other) == ENEMIES;
				const Bool isArmed = other->isKindOf(KINDOF_CAN_ATTACK) && other->isKindOf(KINDOF_SELECTABLE);
				const Bool isCastle = d->m_afraidOfCastles && other->isKindOf(KINDOF_STRUCTURE) && !other->isKindOf(KINDOF_SHRUBBERY);
				if (!isEnemy && !isArmed && !isCastle)
					continue;
				const Real dx = myPos->x - other->getPosition()->x;
				const Real dy = myPos->y - other->getPosition()->y;
				const Real d2 = dx * dx + dy * dy;
				if (d2 < closestD2)
				{
					closestD2 = d2;
					closestThreat = other;
				}
			}
			if (closestThreat != nullptr)
			{
				Real dx = myPos->x - closestThreat->getPosition()->x;
				Real dy = myPos->y - closestThreat->getPosition()->y;
				const Real len = (Real)sqrt(dx * dx + dy * dy);
				if (len > 0.01f)
				{
					dx /= len;
					dy /= len;
				}
				else
				{
					const Real ang = GameLogicRandomValueReal(0.0f, TWO_PI);
					dx = DETMATH_cos(ang);
					dy = DETMATH_sin(ang);
				}
				Coord3D dest = *myPos;
				dest.x += dx * (Real)d->m_fleeDistance;
				dest.y += dy * (Real)d->m_fleeDistance;
				if (!chooseLocomotorSet(LOCOMOTORSET_PANIC))
					chooseLocomotorSet(LOCOMOTORSET_NORMAL);
				aiMoveToPosition(&dest, CMD_FROM_AI);
				m_fleeing = TRUE;
			}
		}
		// 2. Idle wander around homePos (IDA 0x007DBD90)
		if (isIdle())
		{
			if (m_fleeing)
			{
				m_fleeing = FALSE;
				if (!chooseLocomotorSet(LOCOMOTORSET_WANDER))
					chooseLocomotorSet(LOCOMOTORSET_NORMAL);
			}
			if (now >= m_nextWanderFrame)
			{
				m_nextWanderFrame = now + std::max<UnsignedInt>(1u, d->m_wanderUpdateFrames);
				if (d->m_wanderPercentage > 0 && GameLogicRandomValue(0, 99) < d->m_wanderPercentage)
				{
					Coord3D dest = *myPos;
					const Real hdx = myPos->x - m_homePos.x;
					const Real hdy = myPos->y - m_homePos.y;
					const Real maxR = (Real)std::max(0, d->m_radius);
					if (maxR > 0.0f && hdx * hdx + hdy * hdy > maxR * maxR)
					{
						const Real r = GameLogicRandomValueReal(0.0f, 0.75f * maxR);
						const Real ang = GameLogicRandomValueReal(0.0f, TWO_PI);
						dest.x = m_homePos.x + r * DETMATH_cos(ang);
						dest.y = m_homePos.y + r * DETMATH_sin(ang);
					}
					else
					{
						const Int minD = std::max(1, d->m_minDistance);
						const Int maxD = std::max(minD, d->m_maxDistance);
						const Real dist = (Real)GameLogicRandomValue(minD, maxD);
						const Real turn = GameLogicRandomValueReal(-2.0f * PI / 3.0f, 2.0f * PI / 3.0f);
						const Real ang = obj->getOrientation() + turn;
						dest.x = myPos->x + dist * DETMATH_cos(ang);
						dest.y = myPos->y + dist * DETMATH_sin(ang);
						if (maxR > 0.0f)
						{
							const Real ndx = dest.x - m_homePos.x;
							const Real ndy = dest.y - m_homePos.y;
							const Real nd = (Real)sqrt(ndx * ndx + ndy * ndy);
							if (nd > maxR && nd > 0.01f)
							{
								dest.x = m_homePos.x + ndx * (maxR / nd);
								dest.y = m_homePos.y + ndy * (maxR / nd);
							}
						}
					}
					aiMoveToPosition(&dest, CMD_FROM_AI);
				}
			}
		}
	}
	return AIUpdateInterface::update();
}

//-------------------------------------------------------------------------------------------------
void RA3AnimalAIUpdate::crc( Xfer *xfer )
{
	AIUpdateInterface::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AnimalAIUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	AIUpdateInterface::xfer(xfer);
	xfer->xferBool(&m_hasHome);
	xfer->xferCoord3D(&m_homePos);
	xfer->xferUnsignedInt(&m_nextFleeFrame);
	xfer->xferUnsignedInt(&m_nextWanderFrame);
	xfer->xferBool(&m_fleeing);
}

//-------------------------------------------------------------------------------------------------
void RA3AnimalAIUpdate::loadPostProcess()
{
	AIUpdateInterface::loadPostProcess();
}
