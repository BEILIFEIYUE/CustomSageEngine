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

// ---------------------------------------------------------------------------
// RA3CaptureSpecialAbilityUpdate.cpp -- 1:1 module for CaptureSpecialAbilityUpdate.xsd
// (retail CaptureSpecialAbilityUpdate ctor 0x00769F60, hash 0x313998B5).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/AudioEventRTS.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3CaptureSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3GarrisonContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3CaptureSpecialAbilityUpdateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse( p );
}

//-------------------------------------------------------------------------------------------------
RA3CaptureSpecialAbilityUpdate::RA3CaptureSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3CaptureSpecialAbilityUpdate::~RA3CaptureSpecialAbilityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_ABILITY_KINDS_OLD=1: its target is its player's in the next frame, wherever it is
Bool RA3CaptureSpecialAbilityUpdate::startOld( const RA3SpecialPowerTemplate *power, const Object *target )
{
	if( power == nullptr || power != getRA3CaptureSpecialAbilityUpdateModuleData()->m_specialPowerTemplate )
		return FALSE;
	m_target = target != nullptr ? target->getID() : INVALID_ID;
	m_active = m_target != INVALID_ID;
	setWakeFrame( getObject(), m_active ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER );
	return m_active;
}

void RA3CaptureSpecialAbilityUpdate::stepOld()
{
	Object *target = m_active && !getObject()->isEffectivelyDead() ? targetObject() : nullptr;
	if( target != nullptr && !target->isEffectivelyDead() )
		target->defect( getObject()->getControllingPlayer()->getDefaultTeam(), RA3ObjectExtension::capturedTime() );
	m_active = FALSE;
	m_target = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
Bool RA3CaptureSpecialAbilityUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at,
	const Waypoint *way, UnsignedInt options )
{
	return ownMachine() ? RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( power, target, at, way, options ) : startOld( power, target );
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3CaptureSpecialAbilityUpdate::update()
{
	if( ownMachine() )
		return RA3SpecialAbilityUpdate::update();
	stepOld();
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/// another player's than its own
Bool RA3CaptureSpecialAbilityUpdate::isAnothers( const Object *target ) const
{
	return target->getControllingPlayer() != getObject()->getControllingPlayer();
}

/// (709A50) CAPTURE_0 to CAPTURE_100: one of the five
void RA3CaptureSpecialAbilityUpdate::showProgress( Object *target, Real part )
{
	static const char *const SHOWN[] = { "CAPTURE_0", "CAPTURE_25", "CAPTURE_50", "CAPTURE_75", "CAPTURE_100" };
	const Int its = part >= 1.0f ? 4 : part > 0.75f ? 3 : part > 0.5f ? 2 : part > 0.25f ? 1 : 0;
	for( Int i = 0; i < 5; ++i )
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName( SHOWN[i] );
		if( bit >= 0 && i != its )
			target->clearModelConditionState( (ModelConditionFlagType)bit );
	}
	const Int bit = ModelConditionFlags::getSingleBitFromName( SHOWN[its] );
	if( bit >= 0 )
		target->setModelConditionState( (ModelConditionFlagType)bit );
}

//-------------------------------------------------------------------------------------------------
/** (7840E0) its target dead, or already its own player's: its unit is told to stop, and it is ended. Not with MUST_FINISH_ABILITY. (The original
	* spares a dead COMMANDCENTER with POST_COLLAPSE: none of Red Alert 3 is one) */
Bool RA3CaptureSpecialAbilityUpdate::step()
{
	const Object *target = targetObject();
	if( target != nullptr && ( target->isEffectivelyDead() || !isAnothers( target ) ) && !mustFinish() )
	{
		if( AIUpdateInterface *ai = getObject()->getAI() )
			RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
		end( FALSE, TRUE );
		return FALSE;
	}
	return RA3SpecialAbilityUpdate::step();
}

/// (76A0B0)
void RA3CaptureSpecialAbilityUpdate::startUnpacking()
{
	if( Object *target = targetObject() )
		showProgress( target, 0.0f );
	RA3SpecialAbilityUpdate::startUnpacking();
}

/** (76A130) its unpacking is over with its first frame, whatever UnpackTime says, and it stays "unpacking": it does not pack up either (the
	* original's; PackTime does nothing). In that frame its target shows START_CAPTURE and is its own to capture, itself CAPTURING. Its target gone, or
	* another one's to capture: over at once */
Bool RA3CaptureSpecialAbilityUpdate::stepAnimation()
{
	if( !RA3SpecialAbilityUpdate::stepAnimation() )
		return FALSE;
	Object *obj = getObject(), *target = targetObject();
	const ObjectID captor = target != nullptr ? RA3ObjectExtension::captorOf( target ) : INVALID_ID;
	if( target == nullptr || ( captor != INVALID_ID && captor != obj->getID() ) )
	{
		finished();
		return TRUE;
	}
	target->clearModelConditionState( MODELCONDITION_CANCEL_CAPTURE );
	RA3ObjectExtension::setCaptor( target, obj->getID() );
	target->setModelConditionState( MODELCONDITION_START_CAPTURE );
	obj->setModelConditionState( MODELCONDITION_CAPTURING );
	return FALSE;
}

/// (7530A0) it raises the flag; who has the building hears of it
void RA3CaptureSpecialAbilityUpdate::startPreparing()
{
	RA3SpecialAbilityUpdate::startPreparing();
	const Object *target = targetObject();
	if( target != nullptr && !isAnothers( target ) )
		return;
	show( "UNPACKING", FALSE );
	show( "RAISING_FLAG", TRUE );
	if( target != nullptr && target->getControllingPlayer() == ThePlayerList->getLocalPlayer() )
		if( RA3Eva *eva = RA3Eva::get() )
			eva->playRA3Misc( "BuildingBeingStolen" );
}

/** (752E20) asked each frame it gets ready: not when its target is gone, or its ally's (it goes on then, all the same, and is done with it at the
	* end: 6DB1E0). DO_CAPTURE_FX: its target shows how far it is, and flashes in its unit's colour with a tick, faster and faster */
Bool RA3CaptureSpecialAbilityUpdate::inAbortRange() const
{
	Object *obj = const_cast<Object *>( getObject() ), *target = targetObject();
	if( target == nullptr || obj->getRelationship( target ) == ALLIES )
		return FALSE;
	const RA3CaptureSpecialAbilityUpdateModuleData *d = getRA3CaptureSpecialAbilityUpdateModuleData();
	Drawable *draw = target->getDrawable();
	if( !optBit( DO_CAPTURE_FX ) || draw == nullptr )
		return TRUE;
	const Bool odd = ( (Int)m_flash & 1 ) != 0;
	const Real part = 1.0f - (Real)m_prepLeft / (Real)( d->m_prepTime > 0 ? d->m_prepTime : 1 );
	showProgress( target, part );
	m_flash += part * 0.33333334f;
	if( odd && ( (Int)m_flash & 1 ) == 0 )
	{
		const Color color = obj->getIndicatorColor();
		RGBColor flash;
		flash.red = (Real)( ( color >> 16 ) & 0xff ) / 255.0f;
		flash.green = (Real)( ( color >> 8 ) & 0xff ) / 255.0f;
		flash.blue = (Real)( color & 0xff ) / 255.0f;
		draw->flashAsSelected( &flash );
		AudioEventRTS tick = TheAudio->getMiscAudio()->m_defectorTimerTickSound;
		tick.setObjectID( target->getID() );
		TheAudio->addAudioEvent( &tick );
	}
	return TRUE;
}

/** (7C7190) what its power's ObjectFilter takes, and is another player's: its garrison goes, the building is its player's by itself too; its upgrades
	* are taken back, to be looked at anew for its new player; it goes over (7AEDB0, for a frame); CAPTURED. (Not here: with a power that has no filter
	* the nearest LINKED_TO_FLAG within 150 of its target goes over with it, and one of these that is being built is lost and paid back: the only
	* power there is has one) */
void RA3CaptureSpecialAbilityUpdate::trigger()
{
	RA3SpecialAbilityUpdate::trigger();
	Object *obj = getObject(), *target = targetObject();
	const RA3ObjectFilter *takes = getRA3CaptureSpecialAbilityUpdateModuleData()->m_specialPowerTemplate->getRA3ObjectFilter();
	if( target == nullptr || ( takes != nullptr && !takes->matches( target, nullptr ) ) || !isAnothers( target ) )
		return;
	Team *team = RA3Player::givenTeam( obj->getControllingPlayer() );
	if( RA3GarrisonContain *garrison = dynamic_cast<RA3GarrisonContain *>( target->getContain() ) )
	{
		garrison->removeAllContained( TRUE );
		garrison->setOriginalTeam( team );
	}
	RA3ObjectExtension::takeUpgradesBack( target );
	target->defect( team, 1 );
	target->setModelConditionState( MODELCONDITION_CAPTURED );
	RA3ObjectExtension::setCaptor( target, INVALID_ID );
}

/// (784040)
void RA3CaptureSpecialAbilityUpdate::end( Bool over, Bool aborted )
{
	if( Object *target = targetObject() )
	{
		showProgress( target, 1.0f );
		RA3ObjectExtension::setCaptor( target, INVALID_ID );
		m_target = INVALID_ID;
	}
	m_flash = 0.0f;
	RA3SpecialAbilityUpdate::end( over, aborted );
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureSpecialAbilityUpdate::crc( Xfer *xfer )
{
	if( ownMachine() )
		RA3SpecialAbilityUpdate::crc( xfer );
	else
		UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Version Info:
	* 1: Initial version: at work, its target
	* 2: the ability it is, whole */
void RA3CaptureSpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if( version >= 2 )
	{
		RA3SpecialAbilityUpdate::xfer( xfer );
		return;
	}
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferObjectID( &m_target );
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureSpecialAbilityUpdate::loadPostProcess()
{
	RA3SpecialAbilityUpdate::loadPostProcess();
}
