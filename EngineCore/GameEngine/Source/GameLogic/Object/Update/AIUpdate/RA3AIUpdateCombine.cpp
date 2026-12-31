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

// RA3AIUpdateCombine.cpp -- a unit that is one with another: who is with whom, and when it goes off to fight
// (Every address here but 7B78D0 is Command & Conquer 3 1.9's: AI+4F4 the one it is with, AI+4F8 those with it. Red Alert 3 1.12 has the same at AI+510
// and in 77CC40 and 7562A0, and nothing in its data or Uprising's combines.) The way there and
// being there: state 81 (RA3FsmTable.cpp, COMBINED_ROW).
// (Not here: its place by CombinedInfoModule, 5C2915, and joining as it is made, SpawnBehavior's CombineOnCreate, 62B5BA:
// the Planetary Assault Carrier's and the Buzzer Hive's.)

#include "PreRTS.h"

#include "Common/Player.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/SageFsm.h"
#include "GameLogic/Weapon.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
/// (5D829C; 6F0500) index of childID in m_combineChildren, or -1 if absent
Int RA3AIUpdateInterface::getCombineChildIndex( ObjectID childID ) const
{
	for (size_t i = 0; i < m_combineChildren.size(); ++i)
		if (m_combineChildren[i] == childID)
			return (Int)i;
	return -1;
}

//-------------------------------------------------------------------------------------------------
/// (5F125A, 5D82DC) both have an AI, it is with none yet, the other has room (its MaxCombineChildren) and is no CLONED one
Bool RA3AIUpdateInterface::mayCombineWith( const Object *obj ) const
{
	const RA3AIUpdateInterface *other = RA3AIUpdateInterface::of( obj );
	return other != nullptr && other != this && m_combineParent == INVALID_ID &&
		(Int)other->m_combineChildren.size() < other->getRA3AIUpdateModuleData()->m_ra3MaxCombineChildren &&
		!RA3WeaponStatuses::isOn( obj, "CLONED" );
}

//-------------------------------------------------------------------------------------------------
/// (61EB99) it is that one's from now on, and on its way there
void RA3AIUpdateInterface::combineWith( Object *obj )
{
	RA3AIUpdateInterface *other = RA3AIUpdateInterface::of( obj );
	SageMachine *machine = dynamic_cast<SageMachine *>( getStateMachine() );
	if (other == nullptr || machine == nullptr || !machine->isNative( RA3States::COMBINED_UNIT ))
		return;
	m_combineParent = obj->getID();
	std::vector<ObjectID> &all = other->m_combineChildren;
	if (std::find( all.begin(), all.end(), getObject()->getID() ) == all.end())
		all.push_back( getObject()->getID() );
	machine->clear();
	machine->setGoalObject( obj );
	setLastCommandSource( CMD_FROM_AI );
	machine->enterGameState( RA3States::COMBINED_UNIT );
	wakeUpNow();
}

//-------------------------------------------------------------------------------------------------
/// (60036F) it is nobody's any more. Its state sees that and ends
void RA3AIUpdateInterface::uncombine()
{
	if (m_combineParent == INVALID_ID)
		return;
	Object *parent = TheGameLogic->findObjectByID( m_combineParent );
	if (RA3AIUpdateInterface *other = RA3AIUpdateInterface::of( parent ))
	{
		std::vector<ObjectID> &all = other->m_combineChildren;
		all.erase( std::remove( all.begin(), all.end(), getObject()->getID() ), all.end() );
		if (all.empty())
			RA3WeaponStatuses::set( parent, "COMBINED_PARENT", FALSE );
	}
	m_combineParent = INVALID_ID;
	RA3WeaponStatuses::set( getObject(), "COMBINED_CHILD", FALSE );
	wakeUpNow();
}

//-------------------------------------------------------------------------------------------------
/// (60C1D1) it from the one it is with, or, with none, all that are with it
void RA3AIUpdateInterface::uncombineAll()
{
	if (m_combineParent != INVALID_ID)
	{
		uncombine();
		return;
	}
	const std::vector<ObjectID> all = m_combineChildren;
	for (ObjectID id : all)
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( TheGameLogic->findObjectByID( id ) ))
			ai->uncombine();
	m_combineChildren.clear();
}

//-------------------------------------------------------------------------------------------------
/// (61EB53) it goes: nobody is one with it any more (it died: RA3ObjectExtension::dying, 61EB48)
void RA3AIUpdateInterface::onDelete()
{
	if (TheGameLogic != nullptr && !TheGameLogic->isClearingGameData())
	{
		uncombineAll();
		if (SageMachine *machine = dynamic_cast<SageMachine *>( getStateMachine() ))
			machine->leaveForGood();
	}
	AIUpdateInterface::onDelete();
}

//-------------------------------------------------------------------------------------------------
/// its physics moves nothing apart: what one unit does about another is 7B78D0 (RA3Push::onCollide)
Bool RA3AIUpdateInterface::processCollision( PhysicsBehavior *physics, Object *other )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (655CEB) it changes sides: those with it go too; not one still on its way that must not (SKIP_DEFECT_IF_UNCOMBINED)
void RA3AIUpdateInterface::combinedDefect( Team *team )
{
	const std::vector<ObjectID> all = m_combineChildren;
	for (ObjectID id : all)
	{
		Object *child = TheGameLogic->findObjectByID( id );
		if (child != nullptr && !child->isEffectivelyDead() && (RA3WeaponStatuses::isOn( child, "COMBINED_ATTACHED" ) ||
		    !RA3GameObjectTemplate::isNamedKindOf( child->getTemplate(), "SKIP_DEFECT_IF_UNCOMBINED" )))
			child->defect( team, 0 );
	}
}

//-------------------------------------------------------------------------------------------------
/** (61CBC5, idle) it left the one it is with for a target (its weapon's CombinedAttackObjectFilter): after it. Once done, the
	* next one if that is within its sight of the one it is with (times GarrisonedRangeMultiplier); else back there */
//-------------------------------------------------------------------------------------------------
void RA3AIUpdateInterface::updateCombined()
{
	if (m_combineParent == INVALID_ID)
		return;
	if (m_combineTarget != INVALID_ID)
	{
		Object *target = TheGameLogic->findObjectByID( m_combineTarget );
		m_combineTarget = INVALID_ID;
		if (target != nullptr)
		{
			RA3Orders::aiAttackObject( this, RA3Orders::ORIGIN_EFFECT, target, NO_MAX_SHOTS_LIMIT, getLastCommandSource() );
			m_combineFought = TRUE;
		}
		return;
	}
	const Bool fought = m_combineFought;
	m_combineFought = FALSE;
	Object *parent = TheGameLogic->findObjectByID( m_combineParent );
	if (parent == nullptr)
		return;
	if (fought)
		if (Object *next = getNextMoodTarget( TRUE, TRUE ))
		{
			Coord3D way = *parent->getPosition();
			way.sub( *next->getPosition() );
			const Real reach = getObject()->getVisionRange() * SageUnitAISettings::get().m_garrisonedRangeMultiplier;
			if (way.lengthSqr() < reach * reach)
			{
				const Object *squad = RA3HordeMemberUpdate::squadOf( next );
				m_combineTarget = squad != nullptr ? squad->getID() : next->getID();
				wakeUpNow();
				return;
			}
		}
	combineWith( parent );
}
