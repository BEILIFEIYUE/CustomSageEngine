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

// RA3SpecialDisguiseUpdate.cpp -- Standalone 1:1 RA3 SpecialDisguiseUpdate module.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AcademyStats.h"
#include "Common/AudioEventRTS.h"
#include "Common/FramePacer.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingSort.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameClient/RA3ObjectScripts.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/WeaponSetType.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cstdlib>

namespace
{
	RA3SpecialDisguiseUpdate::TerrainClassQuery s_terrainClassQuery = nullptr;

	/// TerrainDisguise = <TerrainClassType> <object>
	void parseTerrainDisguise(INI *ini, void *, void *store, const void *)
	{
		std::vector<std::pair<Int, AsciiString>> &list = *(std::vector<std::pair<Int, AsciiString>> *)store;
		const Int cls = INI::scanInt(ini->getNextToken());
		const char *name = ini->getNextToken();
		list.push_back(std::make_pair(cls, AsciiString(name)));
	}

	class TreeFilter : public PartitionFilter
	{
	public:
		virtual Bool allow(Object *other) override
		{
			return other && !other->isEffectivelyDead() && other->getTemplate() &&
				other->getTemplate()->getEditorSorting() == ES_SHRUBBERY;
		}
#if defined(RTS_DEBUG)
		virtual const char *debugGetName() override { return "RA3SpecialDisguiseUpdate::TreeFilter"; }
#endif
	};
}

void RA3SpecialDisguiseUpdate::setTerrainClassQuery(TerrainClassQuery q)
{
	s_terrainClassQuery = q;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_specialPowerTemplate) },
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_unpackTime) },
		{ "PropDisguise", INI::parseAsciiString, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_propDisguise) },
		{ "PropScanRadius", INI::parseReal, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_propScanRadius) },
		{ "TerrainDisguise", parseTerrainDisguise, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_terrainDisguise) },
		{ "AutoDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_autoDelay) },
		{ "PreventStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_preventStatus) },
		{ "DisguiseFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_disguiseFX) },
		{ "DisguiseRevealFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_disguiseRevealFX) },
		{ "FriendlyOpacityMin", INI::parsePercentToReal, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_friendlyOpacityMin) },
		{ "DisguiseTransitionTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_disguiseTransitionFrames) },
		{ "DisguiseRevealTransitionTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_disguiseRevealTransitionFrames) },
		{ "RA3DisguiseInstant", INI::parseBool, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_disguiseInstant) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SpecialDisguiseUpdate::RA3SpecialDisguiseUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_pulsePhaseRate = SageUnitAISettings::get().opacityPhasePerFrame();
	m_pulsePhase = GameClientRandomValueReal( 0.0f, PI );
	getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_STEALTH ) );
	setWakeFrame( getObject(), getRA3SpecialDisguiseUpdateModuleData()->m_propDisguise.isEmpty() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
RA3SpecialDisguiseUpdate::~RA3SpecialDisguiseUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3SpecialDisguiseUpdate *RA3SpecialDisguiseUpdate::of( Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( RA3SpecialDisguiseUpdate *d = dynamic_cast<RA3SpecialDisguiseUpdate *>( *m ) )
			return d;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3SpecialDisguiseUpdate *RA3SpecialDisguiseUpdate::of( const Object *obj )
{
	return of( const_cast<Object *>( obj ) );
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialDisguiseUpdate::disguiseInstantOn() const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DISGUISE_INSTANT_OLD");
	const Object *self = getObject();
	return getRA3SpecialDisguiseUpdateModuleData()->m_disguiseInstant && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!( v != nullptr && v[0] == '1' ) && !self->isEffectivelyDead() && !self->testStatus( OBJECT_STATUS_DESTROYED );
}

//-------------------------------------------------------------------------------------------------
/// the engine's STEALTHED goes with the disguise, unless it is invisible as well
void RA3SpecialDisguiseUpdate::clearStealthed()
{
	if ( !RA3InvisibilityManager::isInvisible( getObject() ) )
		getObject()->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ) );
}

//-------------------------------------------------------------------------------------------------
/// 7CA0D0, 737980 (E1: +1048 against the local player): its owner alone sees what it is; his allies and who only watches see the
/// disguise. GGC_RA3_DISGUISE_VIEW_OLD=1: they see it too, as before
static Bool ownerAloneSees()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_DISGUISE_VIEW_OLD" );
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

Bool RA3SpecialDisguiseUpdate::seesThrough( const Player *viewer ) const
{
	const Player *owner = getObject()->getControllingPlayer();
	if ( viewer == nullptr || owner == nullptr )
		return FALSE;
	if ( ownerAloneSees() )
		return owner == viewer;
	return owner->getRelationship( viewer->getDefaultTeam() ) == ALLIES || !viewer->isPlayerActive();
}

//-------------------------------------------------------------------------------------------------
StealthLookType RA3SpecialDisguiseUpdate::calcStealthedStatusForPlayer( const Object *obj, const Player *player ) const
{
	if ( obj == nullptr || player == nullptr || obj->isEffectivelyDead() )
		return STEALTHLOOK_NONE;
	if ( obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
	{
		if ( ownerAloneSees() )
			return isDisguised() && !seesThrough( player ) ? STEALTHLOOK_DISGUISED_ENEMY : STEALTHLOOK_NONE;
		const Team *team = obj->getTeam();
		Relationship r = team ? team->getRelationship( player->getDefaultTeam() ) : NEUTRAL;
		if ( !player->isPlayerActive() )
			r = ALLIES;
		if ( r != ALLIES && isDisguised() )
			return STEALTHLOOK_DISGUISED_ENEMY;
	}
	return STEALTHLOOK_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::disguiseNow()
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
	static const Bool log = getenv("GGC_RA3_DISGUISE_LOG") != nullptr && getenv("GGC_RA3_DISGUISE_LOG")[0] == '1';
	if ( log )
		fprintf( stderr, "[ra3disguise] f%u %s %u: disguised now (no transition)%s\n", (unsigned)TheGameLogic->getFrame(),
			self->getTemplate()->getName().str(), (unsigned)self->getID(), self->getDrawable() ? "" : " (no drawable: nothing done)" );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::disguiseAsObject( const Object *target )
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

		const char *revealOld = GGC_LOGIC_ENV( "GGC_RA3_DISGUISE_REVEAL_INSTANT_OLD" );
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
			static const Bool revealLog = getenv("GGC_RA3_DISGUISE_LOG") != nullptr && getenv("GGC_RA3_DISGUISE_LOG")[0] == '1';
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
void RA3SpecialDisguiseUpdate::disguiseAsTemplate( const ThingTemplate *tmpl, Int playerIndex )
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
void RA3SpecialDisguiseUpdate::markAsDetected( UnsignedInt numFrames )
{
	if ( isDisguised() )
		disguiseAsObject( nullptr );
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( numFrames > 0 && m_detectionExpiresFrame < now + numFrames )
		m_detectionExpiresFrame = now + numFrames;
}

#include "RA3SpecialDisguiseUpdateOld.inl"

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_DISGUISE_SHOW_OLD=1: everybody hears and sees it put on, and hears it taken off
static Bool showsAs112()
{
	return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_DISGUISE_SHOW_OLD" ) );
}

//-------------------------------------------------------------------------------------------------
/// the look of the moment, on or off: 7CA0D0 and 753BB0 (E1). After a load only the look comes back (785120)
void RA3SpecialDisguiseUpdate::changeVisualDisguise()
{
	if ( !showsAs112() )
	{
		changeVisualDisguiseOld();
		return;
	}
	if ( getObject()->getDrawable() == nullptr )
		return;
	const Bool loaded = m_xferRestoreDisguise;
	if ( m_disguiseAsTemplate != nullptr )
		putOn( loaded );
	else if ( m_disguiseAsPlayerIndex != -1 )
		takeOff();
	m_xferRestoreDisguise = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (7CA0D0, E1) DISGUISED; its owner's own screen alone has the sound (DisguiseStarted, 32) and DisguiseFX; then the other look
void RA3SpecialDisguiseUpdate::putOn( Bool loaded )
{
	Object *self = getObject();
	const Player *local = ThePlayerList->getLocalPlayer();
	m_disguised = TRUE;
	self->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
	self->setModelConditionState( MODELCONDITION_DISGUISED );

	if ( !loaded && self->getControllingPlayer() == local )
	{
		AudioEventRTS sound = *self->getTemplate()->getPerUnitSound( "DisguiseStarted" );
		sound.setObjectID( self->getID() );
		TheAudio->addAudioEvent( &sound );
		SageFXList::doFXPos( getRA3SpecialDisguiseUpdateModuleData()->m_disguiseFX, self->getPosition() );
	}

	// (OpenCNC) a tree or a rock cannot be picked: who sees through it keeps the unit's own look
	const Bool ownLook = local != nullptr && seesThrough( local );
	if ( ownLook && !m_disguiseAsTemplate->isKindOf( KINDOF_SELECTABLE ) )
	{
		if ( self->getPhysics() )
			self->getPhysics()->resetDynamicPhysics();
		return;
	}
	const Player *worn = ThePlayerList->getNthPlayer( m_disguiseAsPlayerIndex );
	const Bool night = TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT;
	Color color = night ? self->getNightIndicatorColor() : self->getIndicatorColor();
	if ( worn != nullptr && local != nullptr && !ownLook )
		color = night ? worn->getPlayerNightColor() : worn->getPlayerColor();
	lookLike( m_disguiseAsTemplate, color );

	const char *luaOld = GGC_LOGIC_ENV( "GGC_RA3_DISGUISE_LUA_OLD" );
	if ( !( luaOld != nullptr && luaOld[0] == '1' ) )
	{
		char id[16];
		snprintf( id, sizeof(id), "%u", (unsigned)Sage::instanceHash( m_disguiseAsTemplate->getName().str() ) );
		RA3ObjectScripts::genericEvent2( self, "onDisguiseAs", id );
	}
}

//-------------------------------------------------------------------------------------------------
/// (753BB0, E1) no longer DISGUISED; its own look; DisguiseFX, for everybody, and no sound
void RA3SpecialDisguiseUpdate::takeOff()
{
	Object *self = getObject();
	m_disguised = FALSE;
	self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
	self->clearModelConditionState( MODELCONDITION_DISGUISED );
	m_disguiseAsPlayerIndex = -1;

	const ThingTemplate *own = self->getTemplate();
	if ( self->getDrawable()->getTemplate() != own )
		lookLike( own, TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT ? self->getNightIndicatorColor() : self->getIndicatorColor() );
	else if ( self->getPhysics() )
		self->getPhysics()->resetDynamicPhysics();
	self->forceRefreshSubObjectUpgradeStatus();
	SageFXList::doFXPos( getRA3SpecialDisguiseUpdateModuleData()->m_disguiseFX, self->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/// (OpenCNC) 1.12 draws another template through the same drawable (737980); ours is a new drawable in the old one's place
void RA3SpecialDisguiseUpdate::lookLike( const ThingTemplate *tmpl, Color color )
{
	Object *self = getObject();
	Drawable *draw = self->getDrawable();
	const Bool selected = draw->isSelected();
	const ModelConditionFlags conditions = draw->getModelConditionFlags();
	TheGameClient->destroyDrawable( draw );
	draw = TheThingFactory->newDrawable( tmpl );
	if ( draw == nullptr )
		return;

	TheGameLogic->bindObjectAndDrawable( self, draw );
	draw->setPosition( self->getPosition() );
	draw->setOrientation( self->getOrientation() );
	draw->setModelConditionFlags( conditions );
	draw->updateDrawable( TheFramePacer->getActualLogicTimeScaleOverFpsRatio() );
	if ( self->getPhysics() )
		self->getPhysics()->resetDynamicPhysics();
	draw->setIndicatorColor( color );
	if ( selected )
		TheInGameUI->selectDrawable( draw );
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialDisguiseUpdate::prevented() const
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
Bool RA3SpecialDisguiseUpdate::ra3PropUsable() const
{
	if ( getRA3SpecialDisguiseUpdateModuleData()->m_propDisguise.isEmpty() )
		return FALSE;
	return !prevented();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::ra3Undisguise()
{
	m_stillSince = 0;
	if ( isDisguised() || m_disguised )
		disguiseAsObject( nullptr );
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialDisguiseUpdate::busy() const
{
	const Object *obj = getObject();
	if (obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || obj->testStatus(OBJECT_STATUS_IS_ATTACKING))
		return TRUE;
	const AIUpdateInterface *ai = obj->getAI();
	return ai && ai->isMoving();
}

//-------------------------------------------------------------------------------------------------
const ThingTemplate *RA3SpecialDisguiseUpdate::propToLookLike() const
{
	const RA3SpecialDisguiseUpdateModuleData *d = getRA3SpecialDisguiseUpdateModuleData();
	const Object *obj = getObject();
	static const bool log = getenv("GGC_RA3_DISGUISE_LOG") && getenv("GGC_RA3_DISGUISE_LOG")[0] == '1';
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

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::disguiseAsProp()
{
	const ThingTemplate *prop = propToLookLike();
	Player *neutral = ThePlayerList->getNeutralPlayer();
	if (prop && neutral)
		disguiseAsTemplate(prop, neutral->getPlayerIndex());
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialDisguiseUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3SpecialDisguiseUpdateModuleData *d = getRA3SpecialDisguiseUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || obj->isEffectivelyDead() || prevented())
		return FALSE;
	if (!targetObj)
	{
		if (d->m_propDisguise.isEmpty())
			return FALSE;
		disguiseAsProp();
		return TRUE;
	}
	if (targetObj == obj || targetObj->isEffectivelyDead())
		return FALSE;
	{
		const ThingTemplate *theirDisguise = targetObj->getDisguisedTemplate();
		const ThingTemplate *looks = theirDisguise ? theirDisguise : targetObj->getTemplate();
		const Int player = theirDisguise ? targetObj->getDisguisedPlayerIndex()
		                   : targetObj->getControllingPlayer() ? targetObj->getControllingPlayer()->getPlayerIndex() : -1;
		if (m_disguiseAsTemplate == looks && m_disguiseAsPlayerIndex == player && m_target == INVALID_ID)
			return TRUE;
	}
	m_target = targetObj->getID();
	m_triggerFrame = TheGameLogic->getFrame() + d->m_unpackTime;
	if (d->m_unpackTime > 0)
		if (AIUpdateInterface *ai = obj->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	setWakeFrame(obj, d->m_unpackTime > 0 ? UPDATE_SLEEP(d->m_unpackTime) : UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpecialDisguiseUpdate::update()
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

	if (m_target != INVALID_ID)
	{
		if (now < m_triggerFrame)
			return m_disguiseActive ? UPDATE_SLEEP_NONE : UPDATE_SLEEP(m_triggerFrame - now);
		const Object *target = TheGameLogic->findObjectByID(m_target);
		m_target = INVALID_ID;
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

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;	// 2: as a prop
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_target );
	xfer->xferUnsignedInt( &m_triggerFrame );
	xfer->xferUnsignedInt( &m_stillSince );

	AsciiString templateName;
	if ( m_disguiseAsTemplate )
		templateName = m_disguiseAsTemplate->getName();
	xfer->xferAsciiString( &templateName );
	if ( xfer->getXferMode() == XFER_LOAD )
	{
		m_disguiseAsTemplate = templateName.isNotEmpty() ? TheThingFactory->findTemplate( templateName ) : nullptr;
		if ( m_disguiseAsTemplate != nullptr )
			m_xferRestoreDisguise = TRUE;
	}
	xfer->xferInt( &m_disguiseAsPlayerIndex );
	xfer->xferBool( &m_disguised );
	xfer->xferBool( &m_disguiseActive );
	xfer->xferBool( &m_transitioningToDisguise );
	xfer->xferUnsignedInt( &m_disguiseTransitionFramesLeft );
	xfer->xferBool( &m_disguiseHalfpointReached );
	xfer->xferUnsignedInt( &m_detectionExpiresFrame );
	xfer->xferReal( &m_pulsePhase );
	xfer->xferReal( &m_pulsePhaseRate );
	if ( version >= 2 )
		xfer->xferBool( &m_asProp );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::ra3NoteDisabled( Object *obj, DisabledType type )
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_DISGUISE_DISABLE_REVEAL_OLD" );
	if ( obj == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) )
		return;
	const Bool typeReveals = type == DISABLED_PARALYZED || type == DISABLED_EMP || type == DISABLED_UNMANNED ||
		( type == DISABLED_SUBDUED && RA3ObjectExtension::freezeTypeOn() );
	if ( !typeReveals || obj->isKindOf( KINDOF_INFANTRY ) )
		return;
	RA3SpecialDisguiseUpdate *m = of( obj );
	if ( m == nullptr )
		return;
	const Bool was = m->isDisguised();
	m->ra3Undisguise();
	static const bool log = getenv("GGC_RA3_DISGUISE_LOG") && getenv("GGC_RA3_DISGUISE_LOG")[0] == '1';
	if ( log && was )
		fprintf( stderr, "[ra3disguise] f%u %s %u: revealed by its disabling (type %d, 753C70)\n", (unsigned)TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)type );
}
