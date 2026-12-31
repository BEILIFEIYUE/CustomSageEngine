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

#include "PreRTS.h"

#include "Common/SageGame.h"

#include "Common/LogicSwitch.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/Module/RA3ReplaceSelfSpecialAbility.h"
#include "Common/Xfer.h"
#include "Common/SageSettings/SageBuildSystemSettings.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"

void RA3ReplaceSelfSpecialAbilityModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
}

RA3ReplaceSelfSpecialAbility::RA3ReplaceSelfSpecialAbility( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

RA3ReplaceSelfSpecialAbility::~RA3ReplaceSelfSpecialAbility() {}

//-------------------------------------------------------------------------------------------------
/** (7DB8D0) UNPACKING on, what its queues hold given back; then each entry of its list: a unit it becomes is there at once; for a building its place
	* is asked about, and with room for any it goes there first (replaceStep), or else packs up again. No command is taken for as long as the new one unpacks (NewObjectUnpackTime) */
void RA3ReplaceSelfSpecialAbility::trigger()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3ReplaceSelfSpecialAbilityModuleData();
	Object *obj = getObject();
	const ThingTemplate *becomes = d->m_replaceWith.empty() ? nullptr : TheThingFactory->findTemplate( d->m_replaceWith.front() );
	if( becomes == nullptr )
		return;
	RA3WeaponStatuses::set( obj, "UNPACKING", TRUE );
	if( RA3ConstructionQueue *queue = RA3ConstructionQueue::of( obj ) )
		queue->cancelAll();
	Bool room = FALSE, asked = FALSE;
	for( const AsciiString &name : d->m_replaceWith )
	{
		const ThingTemplate *entry = TheThingFactory->findTemplate( name );
		if( entry == nullptr )
			continue;
		if( isPlacedAsBuilding( entry ) )
		{
			asked = TRUE;
			room = canReplaceHere( entry ) || room;
		}
		else
			replaceSelf();
		if( Sage::tiberiumGame() )
			break;
	}
	if( room )
		m_replacing = TRUE;
	else if( asked )
		noteFailed( 0 );
	if( !obj->isDestroyed() )
		busyTill( TheGameLogic->getFrame() + replaceUnpackFrames() );
}

/// (6EB220) the announcer, for its owner
void RA3ReplaceSelfSpecialAbility::noRoom()
{
	if( TheEva != nullptr )
		RA3Eva::get()->playRA3Of( getObject()->getTemplate(), "placementFailed", getObject()->getControllingPlayer() );
}

/// (784C90) over with nothing to show for it: there was no room, or no way there
void RA3ReplaceSelfSpecialAbility::end( Bool over, Bool aborted )
{
	if( !m_replacing && !aborted && !m_noTarget )
		noRoom();
	m_replacing = FALSE;
	RA3WeaponStatuses::set( getObject(), "UNPACKING", FALSE );
	RA3SpecialAbilityUpdate::end( over, aborted );
}

/// (7D9670) CLEAR_LOCATION: its place is cleared as it comes near (70A300). Triggered, it does nothing but become the building
Bool RA3ReplaceSelfSpecialAbility::step()
{
	ra3EarlyClear( TheGameLogic->getFrame() );
	return m_replacing ? replaceStep() : RA3SpecialAbilityUpdate::step();
}

/// CSE_RA3_REPLACE_MOVER_OLD=1: it slides straight there, turning nowhere
static Bool slidesByMover()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_REPLACE_MOVER_OLD" );
	return !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

/** (7D9670) more than 1 from its place: a straight step there at its speed, its facing as it is. There it turns, from the facing it has to the
	* order's, a part of the way (RotationalSnapIterations) a frame, till the two angles are of one size: from one side to the other it does not turn
	* (the original's error, kept). Then its place is asked about once more: it is the building, or there is no room */
Bool RA3ReplaceSelfSpecialAbility::replaceStep()
{
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();
	const Real dx = m_targetPos.x - pos->x, dy = m_targetPos.y - pos->y, dist = sqrtf( dx * dx + dy * dy );
	AIUpdateInterface *ai = obj->getAI();
	RA3Locomotor *locomotor = ai != nullptr ? RA3AIUpdateInterface::fromAI( ai )->getRA3CurLocomotor() : nullptr;
	if( dist > 1.0f && locomotor != nullptr )
	{
		const Real speed = locomotor->getMaxSpeedForCondition( obj->getBodyModule() != nullptr ? obj->getBodyModule()->getDamageState() : BODY_PRISTINE );
		RA3Mover *mover = slidesByMover() ? RA3AIUpdateInterface::fromAI( ai )->ra3MoverForHold() : nullptr;
		// (7D9670, 7D7BA0) a step of its locomotor's towards the place, at its full speed from the first. One that is clamped to its path turns only by
		// its path's tangent while it moves (79C870, 78D6C0), and it has no path here: it slides as it stands (E3, t46c: 5 steps of 4.3333, -71.6
		// degrees all the way)
		if( mover != nullptr )
		{
			mover->ra3GoesAt( speed, TheGameLogic->getFrame() );
			locomotor->locoUpdate_ra3Mover( obj, mover, speed, 99999.0f, FALSE, &m_targetPos );
			return TRUE;
		}
		Coord3D to = *pos;
		to.x = dist <= speed ? m_targetPos.x : pos->x + dx * ( speed / dist );
		to.y = dist <= speed ? m_targetPos.y : pos->y + dy * ( speed / dist );
		obj->setPosition( &to );
		return TRUE;
	}
	if( !m_stageTurning )
	{
		m_stageTurning = TRUE;
		m_stageNow = normalizeAngle( obj->getOrientation() );
		m_stageTo = snappedAngle( m_angle != INVALID_ANGLE ? normalizeAngle( m_angle ) : m_stageNow );		// (544E30)
		m_stageDelta = normalizeAngle( m_stageTo - m_stageNow );
	}
	if( fabsf( fabsf( m_stageNow ) - fabsf( m_stageTo ) ) >= 0.0001f )
	{
		m_stageNow = normalizeAngle( m_stageNow + m_stageDelta / SageBuildSystemSettings::get().m_rotationalSnapIterations );
		obj->setOrientation( m_stageNow );
		return TRUE;
	}
	if( !ra3StageCanPlace( m_angle != INVALID_ANGLE || snapsAsOriginal() ? m_stageNow : replaceAngle() ) )
	{
		noteFailed( 0 );
		noRoom();
		end( FALSE, TRUE );
		return FALSE;
	}
	obj->setOrientation( m_stageTo );
	replaceSelf();
	return FALSE;
}


void RA3ReplaceSelfSpecialAbility::crc( Xfer *xfer ) { RA3SpecialAbilityUpdate::crc( xfer ); }
void RA3ReplaceSelfSpecialAbility::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3SpecialAbilityUpdate::xfer( xfer );
}
void RA3ReplaceSelfSpecialAbility::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
