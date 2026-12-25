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

// RA3SpecialDisguiseUpdateOld.inl -- the change of looks before 1.12's 7CA0D0 and 753BB0 were read for its sound and effect: with
// GGC_RA3_DISGUISE_SHOW_OLD=1. Included by RA3SpecialDisguiseUpdate.cpp.

#pragma once

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::changeVisualDisguiseOld()
{
	Object *self = getObject();
	const RA3SpecialDisguiseUpdateModuleData *data = getRA3SpecialDisguiseUpdateModuleData();

	Drawable *draw = self->getDrawable();
	if ( draw == nullptr )
		return;
	const Bool selected = draw->isSelected();

	if ( m_disguiseAsTemplate )
	{
		Player *player = ThePlayerList->getNthPlayer( m_disguiseAsPlayerIndex );
		ModelConditionFlags flags = draw->getModelConditionFlags();

		const Player *viewer = ThePlayerList->getLocalPlayer();
		const Bool keepOwn = TheGlobalData->m_ra3Only && !m_disguiseAsTemplate->isKindOf( KINDOF_SELECTABLE ) && viewer && seesThrough( viewer );
		if ( keepOwn )
		{
			if ( self->getPhysics() )
				self->getPhysics()->resetDynamicPhysics();
		}
		else
		{
			TheGameClient->destroyDrawable( draw );
			draw = TheThingFactory->newDrawable( m_disguiseAsTemplate );
			if ( draw )
			{
				TheGameLogic->bindObjectAndDrawable( self, draw );
				draw->setPosition( self->getPosition() );
				draw->setOrientation( self->getOrientation() );
				draw->setModelConditionFlags( flags );
				draw->updateDrawable( TheFramePacer->getActualLogicTimeScaleOverFpsRatio() );
				if ( self->getPhysics() )
					self->getPhysics()->resetDynamicPhysics();
				if ( selected )
					TheInGameUI->selectDrawable( draw );
				Player *clientPlayer = ThePlayerList->getLocalPlayer();
				if ( player && clientPlayer && !seesThrough( clientPlayer ) )
				{
					if ( TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT )
						draw->setIndicatorColor( player->getPlayerNightColor() );
					else
						draw->setIndicatorColor( player->getPlayerColor() );
				}
				else
				{
					if ( TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT )
						draw->setIndicatorColor( self->getNightIndicatorColor() );
					else
						draw->setIndicatorColor( self->getIndicatorColor() );
				}
			}
		}

		if ( !keepOwn && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV("GGC_RA3_DISGUISE_LUA_OLD") && GGC_LOGIC_ENV("GGC_RA3_DISGUISE_LUA_OLD")[0] == '1' ) )
		{
			char id[16];
			snprintf( id, sizeof(id), "%u", (unsigned)Sage::instanceHash( m_disguiseAsTemplate->getName().str() ) );
			RA3ObjectScripts::genericEvent2( self, "onDisguiseAs", id );
		}

		AudioEventRTS sound = *self->getTemplate()->getPerUnitSound( "DisguiseStarted" );
		sound.setObjectID( self->getID() );
		TheAudio->addAudioEvent( &sound );

		SageFXList::doFXPos( data->m_disguiseFX, self->getPosition() );

		m_disguised = TRUE;
		self->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
		self->setModelConditionState( MODELCONDITION_DISGUISED );

		self->getControllingPlayer()->getAcademyStats()->recordVehicleDisguised();
	}
	else if ( m_disguiseAsPlayerIndex != -1 )
	{
		m_disguiseAsPlayerIndex = -1;
		ModelConditionFlags flags = draw->getModelConditionFlags();
		const ThingTemplate *tTemplate = self->getTemplate();

		if ( TheGlobalData->m_ra3Only && draw->getTemplate() == tTemplate )
		{
			if ( self->getPhysics() )
				self->getPhysics()->resetDynamicPhysics();
			self->forceRefreshSubObjectUpgradeStatus();
		}
		else
		{
			TheGameClient->destroyDrawable( draw );
			draw = TheThingFactory->newDrawable( tTemplate );
			if ( draw )
			{
				TheGameLogic->bindObjectAndDrawable( self, draw );
				draw->setPosition( self->getPosition() );
				draw->setOrientation( self->getOrientation() );
				draw->setModelConditionFlags( flags );
				draw->updateDrawable( TheFramePacer->getActualLogicTimeScaleOverFpsRatio() );
				if ( self->getPhysics() )
					self->getPhysics()->resetDynamicPhysics();
				if ( TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT )
					draw->setIndicatorColor( self->getNightIndicatorColor() );
				else
					draw->setIndicatorColor( self->getIndicatorColor() );
				if ( selected )
					TheInGameUI->selectDrawable( draw );
				self->forceRefreshSubObjectUpgradeStatus();
			}
		}

		Bool successfulReveal = FALSE;
		if ( AIUpdateInterface *ai = self->getAI() )
			if ( ai->getCurrentVictim() != nullptr )
				successfulReveal = TRUE;

		AudioEventRTS sound = successfulReveal
			? *self->getTemplate()->getPerUnitSound( "DisguiseRevealedSuccess" )
			: *self->getTemplate()->getPerUnitSound( "DisguiseRevealedFailure" );
		sound.setObjectID( self->getID() );
		TheAudio->addAudioEvent( &sound );

		SageFXList::doFXPos( data->m_disguiseRevealFX, self->getPosition() );
		m_disguised = FALSE;
		self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
		self->clearModelConditionState( MODELCONDITION_DISGUISED );
	}

	m_xferRestoreDisguise = FALSE;
}
