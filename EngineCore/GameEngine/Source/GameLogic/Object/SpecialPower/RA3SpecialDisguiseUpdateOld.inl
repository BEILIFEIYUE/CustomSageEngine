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
// CSE_RA3_DISGUISE_SHOW_OLD=1. Included by RA3SpecialDisguiseUpdate.cpp.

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
			!( CSE_LOGIC_ENV("CSE_RA3_DISGUISE_LUA_OLD") && CSE_LOGIC_ENV("CSE_RA3_DISGUISE_LUA_OLD")[0] == '1' ) )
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

//-------------------------------------------------------------------------------------------------
// CSE_RA3_PROP_CHOICE_OLD=1
const ThingTemplate *RA3SpecialDisguiseUpdate::propToLookLikeOld() const
{
	const RA3SpecialDisguiseUpdateModuleData *d = getRA3SpecialDisguiseUpdateModuleData();
	const Object *obj = getObject();
	static const bool log = getenv("CSE_RA3_DISGUISE_LOG") && getenv("CSE_RA3_DISGUISE_LOG")[0] == '1';
	if (d->m_propScanRadius > 0.0f && ThePartitionManager)
	{
		TreeFilter trees;
		PartitionFilter *filters[] = { &trees, nullptr };
		Real dist = 0.0f;
		if (Object *tree = ThePartitionManager->getClosestObject(obj, d->m_propScanRadius, FROM_CENTER_2D, filters, &dist))
		{
			if (log)
				fprintf(stderr, "[ra3disguise] %u: the tree %s (id %u) %.1f away\n", obj->getID(), tree->getTemplate()->getName().str(),
				        tree->getID(), dist);
			return tree->getTemplate();
		}
		const Coord3D *at = obj->getPosition();
		const MapObject *best = nullptr;
		Real bestSqr = d->m_propScanRadius * d->m_propScanRadius;
		for (const MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
		{
			const ThingTemplate *t = m->getThingTemplate();
			if (!t || t->getEditorSorting() != ES_SHRUBBERY)
				continue;
			const Real dx = m->getLocation()->x - at->x, dy = m->getLocation()->y - at->y;
			const Real sqr = dx * dx + dy * dy;
			if (sqr <= bestSqr)
			{
				bestSqr = sqr;
				best = m;
			}
		}
		if (best)
		{
			if (log)
				fprintf(stderr, "[ra3disguise] %u: the map's tree %s %.1f away\n", obj->getID(), best->getThingTemplate()->getName().str(),
				        sqrtf(bestSqr));
			return best->getThingTemplate();
		}
	}
	if (s_terrainClassQuery && !d->m_terrainDisguise.empty())
	{
		const Int cls = s_terrainClassQuery(obj->getPosition()->x, obj->getPosition()->y);
		if (log)
			fprintf(stderr, "[ra3disguise] %u: no tree within %.0f; the ground's class %d\n", obj->getID(), d->m_propScanRadius, cls);
		for (const std::pair<Int, AsciiString> &t : d->m_terrainDisguise)
			if (t.first == cls)
				if (const ThingTemplate *prop = TheThingFactory->findTemplate(t.second, FALSE))
					return prop;
	}
	return TheThingFactory->findTemplate(d->m_propDisguise, FALSE);
}

// CSE_RA3_DISGUISE_TRUNK_OLD=1, CSE_RA3_DISGUISE_USABLE_OLD=1 (preventedOld)
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialDisguiseUpdate::preventedOld() const
{
	const Object *obj = getObject();
	for (const AsciiString &st : getRA3SpecialDisguiseUpdateModuleData()->m_preventStatus)
	{
		if (st == "REALLYDAMAGED")
		{
			const BodyModuleInterface *body = obj->getBodyModule();
			if (body && body->getDamageState() >= BODY_REALLYDAMAGED)
				return TRUE;
			continue;
		}
		if (st == "INVISIBLE_DETECTED")
		{
			if (obj->testStatus(OBJECT_STATUS_DETECTED) || RA3WeaponStatuses::has(obj, st.str()))
				return TRUE;
			continue;
		}
		if (RA3WeaponStatuses::has(obj, st.str()))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::disguiseNowOld()
{
	Object *self = getObject();
	m_disguiseTransitionFramesLeft = 0;
	m_disguiseHalfpointReached = TRUE;
	self->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ) );
	if ( self->getDrawable() )
	{
		changeVisualDisguise();
		if ( Drawable *draw = self->getDrawable() )
		{
			draw->setEffectiveOpacity( 1.0f, 1.0f );
			draw->setStealthLook( calcStealthedStatusForPlayer( self, rts::getObservedOrLocalPlayer() ) );
		}
	}
	static const Bool log = getenv("CSE_RA3_DISGUISE_LOG") != nullptr && getenv("CSE_RA3_DISGUISE_LOG")[0] == '1';
	if ( log )
		fprintf( stderr, "[ra3disguise] f%u %s %u: disguised now (no transition)%s\n", (unsigned)TheGameLogic->getFrame(),
			self->getTemplate()->getName().str(), (unsigned)self->getID(), self->getDrawable() ? "" : " (no drawable: nothing done)" );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::disguiseAsObjectOld( const Object *target )
{
	Object *self = getObject();
	const RA3SpecialDisguiseUpdateModuleData *data = getRA3SpecialDisguiseUpdateModuleData();
	if ( target && target->getControllingPlayer() )
	{
		const ThingTemplate *targetDisguise = target->getDisguisedTemplate();
		if ( targetDisguise != nullptr )
		{
			m_disguiseAsTemplate = targetDisguise;
			m_disguiseAsPlayerIndex = target->getDisguisedPlayerIndex();
		}
		else
		{
			m_disguiseAsTemplate = target->getTemplate();
			m_disguiseAsPlayerIndex = target->getControllingPlayer()->getPlayerIndex();
		}

		m_asProp = FALSE;
		m_disguiseActive = TRUE;
		m_transitioningToDisguise = TRUE;
		m_disguiseTransitionFramesLeft = data->m_disguiseTransitionFrames;
		m_disguiseHalfpointReached = FALSE;

		setWakeFrame( self, UPDATE_SLEEP_NONE );
		if ( disguiseInstantOn() )
			disguiseNow();
	}
	else if ( m_disguised || m_disguiseAsTemplate != nullptr )
	{
		m_disguiseAsTemplate = nullptr;
		m_disguiseAsPlayerIndex = 0;
		m_disguiseTransitionFramesLeft = data->m_disguiseRevealTransitionFrames;
		m_transitioningToDisguise = FALSE;
		m_disguiseHalfpointReached = FALSE;

		const char *revealOld = CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_REVEAL_INSTANT_OLD" );
		if ( disguiseInstantOn() && !( revealOld != nullptr && revealOld[0] == '1' ) && self->getDrawable() )
		{
			m_disguiseTransitionFramesLeft = 0;
			m_disguiseHalfpointReached = TRUE;
			changeVisualDisguise();
			if ( Drawable *own = self->getDrawable() )
			{
				own->setEffectiveOpacity( 1.0f, 1.0f );
				own->setStealthLook( STEALTHLOOK_NONE );
			}
			m_disguiseActive = FALSE;
			clearStealthed();
			self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DETECTED ) );
			static const Bool revealLog = getenv("CSE_RA3_DISGUISE_LOG") != nullptr && getenv("CSE_RA3_DISGUISE_LOG")[0] == '1';
			if ( revealLog )
				fprintf( stderr, "[ra3disguise] f%u %s %u: revealed now (no transition)\n", (unsigned)TheGameLogic->getFrame(),
					self->getTemplate()->getName().str(), (unsigned)self->getID() );
		}
		else
		{
			setWakeFrame( self, UPDATE_SLEEP_NONE );
		}
	}

	Drawable *draw = self->getDrawable();
	if ( draw && draw->isSelected() && TheControlBar )
		TheControlBar->markUIDirty();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::disguiseAsTemplateOld( const ThingTemplate *tmpl, Int playerIndex )
{
	if ( !tmpl || !ThePlayerList->getNthPlayer( playerIndex ) )
	{
		disguiseAsObject( nullptr );
		return;
	}
	const RA3SpecialDisguiseUpdateModuleData *data = getRA3SpecialDisguiseUpdateModuleData();
	m_asProp = TRUE;	// (disguiseAsProp's alone)
	m_disguiseAsTemplate = tmpl;
	m_disguiseAsPlayerIndex = playerIndex;
	m_disguiseActive = TRUE;
	m_transitioningToDisguise = TRUE;
	m_disguiseTransitionFramesLeft = data->m_disguiseTransitionFrames;
	m_disguiseHalfpointReached = FALSE;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
	if ( disguiseInstantOn() )
		disguiseNow();

	Drawable *draw = getObject()->getDrawable();
	if ( draw && draw->isSelected() && TheControlBar )
		TheControlBar->markUIDirty();
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpecialDisguiseUpdate::updateOld()
{
	const RA3SpecialDisguiseUpdateModuleData *d = getRA3SpecialDisguiseUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;

	if (m_xferRestoreDisguise)
	{
		Drawable *draw = obj->getDrawable();
		const Bool wasHidden = draw && draw->isDrawableEffectivelyHidden();
		changeVisualDisguise();
		draw = obj->getDrawable();
		if (wasHidden && draw)
			draw->setDrawableHidden(TRUE);
	}

	const UnsignedInt now = TheGameLogic->getFrame();

	if (m_disguiseActive)
	{
		Drawable *draw = obj->getDrawable();
		if (draw)
		{
			if (m_disguiseTransitionFramesLeft > 0)
			{
				--m_disguiseTransitionFramesLeft;
				const UnsignedInt total = m_transitioningToDisguise
					? (d->m_disguiseTransitionFrames > 0 ? d->m_disguiseTransitionFrames : 1)
					: (d->m_disguiseRevealTransitionFrames > 0 ? d->m_disguiseRevealTransitionFrames : 1);
				const Real factor = 1.0f - ((Real)m_disguiseTransitionFramesLeft / (Real)total);
				if (factor >= 0.5f && !m_disguiseHalfpointReached)
				{
					changeVisualDisguise();
					draw = obj->getDrawable();
					m_disguiseHalfpointReached = TRUE;
				}
				if (draw)
				{
					const Real opacity = fabsf(1.0f - (factor * 2.0f));
					const Real overrideOpacity = opacity < 1.0f ? 0.0f : 1.0f;
					draw->setEffectiveOpacity(opacity, overrideOpacity);
				}
				if (m_disguiseTransitionFramesLeft == 0 && !m_transitioningToDisguise)
				{
					m_disguiseActive = FALSE;
					clearStealthed();
					obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_DETECTED));
					if (draw)
						draw->setStealthLook(STEALTHLOOK_NONE);
				}
			}
			else
			{
				draw->setEffectiveOpacity(0.5f + (Sin(m_pulsePhase) * 0.5f));
				m_pulsePhase += m_pulsePhaseRate;
			}
		}

		if (m_disguiseActive)
		{
			const Object *containedBy = obj->getContainedBy();
			ContainModuleInterface *contain = containedBy ? containedBy->getContain() : nullptr;
			const Bool allowStealth = !(contain && !contain->isGarrisonable()) &&
				!obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSTEALTHED) &&
				obj->getStatusBits().test(OBJECT_STATUS_CAN_STEALTH);
			if (allowStealth)
				obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));
			else
				clearStealthed();

			if (m_detectionExpiresFrame > now)
				obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_DETECTED));
			else
				obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_DETECTED));

			if (Drawable *curDraw = obj->getDrawable())
				curDraw->setStealthLook(calcStealthedStatusForPlayer(obj, rts::getObservedOrLocalPlayer()));
		}
	}

	if (m_orderTarget != INVALID_ID)
	{
		if (now < m_triggerFrame)
			return m_disguiseActive ? UPDATE_SLEEP_NONE : UPDATE_SLEEP(m_triggerFrame - now);
		const Object *target = TheGameLogic->findObjectByID(m_orderTarget);
		m_orderTarget = INVALID_ID;
		if (target && !target->isEffectivelyDead() && !prevented())
			disguiseAsObject(target);
	}

	if (d->m_propDisguise.isEmpty())
		return m_disguiseActive ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;

	if (ra3DisguiseByMachine(obj))
		return m_disguiseActive ? UPDATE_SLEEP_NONE : UPDATE_SLEEP(3);

	const Bool stop = busy() || prevented();
	if (stop)
	{
		m_stillSince = 0;
		if (isDisguised())
			disguiseAsObject(nullptr);
	}
	else if (!isDisguised())
	{
		if (m_stillSince == 0)
			m_stillSince = now;
		else if (now - m_stillSince >= d->m_autoDelay)
		{
			disguiseAsProp();
			m_stillSince = 0;
		}
	}
	return m_disguiseActive ? UPDATE_SLEEP_NONE : UPDATE_SLEEP(3);
}
