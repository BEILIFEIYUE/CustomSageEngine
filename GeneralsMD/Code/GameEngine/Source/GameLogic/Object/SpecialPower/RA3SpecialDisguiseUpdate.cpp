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

#include "Common/DrawModule.h"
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
#include "GameLogic/Module/RA3SpecialPowerModule.h"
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
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameClient/RA3ObjectScripts.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/WeaponSetType.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>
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
		virtual Bool takesProps() const override { return TRUE; }
#if defined(RTS_DEBUG)
		virtual const char *debugGetName() override { return "RA3SpecialDisguiseUpdate::TreeFilter"; }
#endif
	};
}

RA3SpecialDisguiseUpdate::TerrainClassQuery RA3SpecialDisguiseUpdate::terrainClassQuery()
{
	return s_terrainClassQuery;
}

void RA3SpecialDisguiseUpdate::setTerrainClassQuery(TerrainClassQuery q)
{
	s_terrainClassQuery = q;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);	// (what else the ability has is not in its data, or bound: SageBinaryBinder)
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_specialPowerTemplate) },
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_unpackTime) },
		{ "UnpackSound", INI::parseAsciiString, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_unpackSound) },
		{ "FaceTarget", INI::parseBool, nullptr, offsetof(RA3SpecialDisguiseUpdateModuleData, m_faceTarget) },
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
	: RA3SpecialAbilityUpdate( thing, moduleData )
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
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DISGUISE_INSTANT_OLD");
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
/// disguise. CSE_RA3_DISGUISE_VIEW_OLD=1: they see it too, as before
static Bool ownerAloneSees()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_VIEW_OLD" );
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
/// CSE_RA3_DISGUISE_TRUNK_OLD=1: a change of looks in steps when it is not at once, its opacity a wave, the engine's STEALTHED looked at
/// again each frame (not in a transport), its detection counted
static Bool changesAtOnce()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_TRUNK_OLD" ) );
}

//-------------------------------------------------------------------------------------------------
/// (7CA0D0, E1) all of it in this frame, and nothing left to do in the next. (CustomSageEngine: STEALTHED is how the engine's targeting knows it)
void RA3SpecialDisguiseUpdate::disguiseNow()
{
	if ( !changesAtOnce() )
	{
		disguiseNowOld();
		return;
	}
	Object *self = getObject();
	m_disguiseTransitionFramesLeft = 0;
	m_disguiseHalfpointReached = TRUE;
	self->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ) );
	changeVisualDisguise();
	if ( Drawable *draw = self->getDrawable() )
	{
		draw->setEffectiveOpacity( 1.0f, 1.0f );
		draw->setStealthLook( calcStealthedStatusForPlayer( self, rts::getObservedOrLocalPlayer() ) );
	}
}

//-------------------------------------------------------------------------------------------------
/// (753BB0, E1) all of it off in this frame
void RA3SpecialDisguiseUpdate::undisguiseNow()
{
	if ( !m_disguised && m_disguiseAsTemplate == nullptr )
		return;
	Object *self = getObject();
	m_disguiseAsTemplate = nullptr;
	m_disguiseAsPlayerIndex = 0;		// (takeOff makes it nobody)
	m_transitioningToDisguise = FALSE;
	m_disguiseTransitionFramesLeft = 0;
	m_disguiseActive = FALSE;
	changeVisualDisguise();
	m_asProp = FALSE;
	clearStealthed();
	if ( Drawable *draw = self->getDrawable() )
	{
		draw->setEffectiveOpacity( 1.0f, 1.0f );
		draw->setStealthLook( STEALTHLOOK_NONE );
		if ( draw->isSelected() && TheControlBar != nullptr )
			TheControlBar->markUIDirty();
	}
}

//-------------------------------------------------------------------------------------------------
/// (7CA0D0, E1) as the target: what it is and whose it is. One that is disguised itself is taken for what it is, not for what it looks
/// like. (Which of its draws 1.12 shows then, +208, was not made out.) No target: the disguise comes off
void RA3SpecialDisguiseUpdate::disguiseAsObject( const Object *target )
{
	if ( !changesAtOnce() )
	{
		disguiseAsObjectOld( target );
		return;
	}
	const Player *owner = target != nullptr ? target->getControllingPlayer() : nullptr;
	if ( owner == nullptr )
	{
		undisguiseNow();
		return;
	}
	wear( target->getTemplate(), owner->getPlayerIndex(), FALSE );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::wear( const ThingTemplate *look, Int playerIndex, Bool asProp )
{
	m_asProp = asProp;
	m_disguiseAsTemplate = look;
	m_disguiseAsPlayerIndex = playerIndex;
	m_disguiseActive = TRUE;
	m_transitioningToDisguise = TRUE;
	disguiseNow();
	const Drawable *draw = getObject()->getDrawable();
	if ( draw != nullptr && draw->isSelected() && TheControlBar != nullptr )
		TheControlBar->markUIDirty();
}

//-------------------------------------------------------------------------------------------------
/// (7CA0D0, E1) without a target: a prop of the map, nobody's
void RA3SpecialDisguiseUpdate::disguiseAsTemplate( const ThingTemplate *tmpl, Int playerIndex )
{
	if ( !changesAtOnce() )
		disguiseAsTemplateOld( tmpl, playerIndex );
	else if ( tmpl == nullptr || ThePlayerList->getNthPlayer( playerIndex ) == nullptr )
		undisguiseNow();
	else
		wear( tmpl, playerIndex, TRUE );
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
/// CSE_RA3_DISGUISE_SHOW_OLD=1: everybody hears and sees it put on, and hears it taken off
static Bool showsAs112()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_SHOW_OLD" ) );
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
/// (7CA0D0, its first half, E1) DISGUISED; its owner's own screen alone has the sound (DisguiseStarted, 32) and DisguiseFX
void RA3SpecialDisguiseUpdate::markDisguised( Bool shown )
{
	Object *self = getObject();
	m_disguised = TRUE;
	self->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
	self->setModelConditionState( MODELCONDITION_DISGUISED );
	if ( !shown || self->getControllingPlayer() != ThePlayerList->getLocalPlayer() )
		return;
	AudioEventRTS sound = *self->getTemplate()->getPerUnitSound( "DisguiseStarted" );
	sound.setObjectID( self->getID() );
	TheAudio->addAudioEvent( &sound );
	SageFXList::doFXPos( getRA3SpecialDisguiseUpdateModuleData()->m_disguiseFX, self->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/// (7CA0D0, E1) DISGUISED, and INVISIBLE_CAMOUFLAGE (332) for a prop; then the other look
void RA3SpecialDisguiseUpdate::putOn( Bool loaded )
{
	Object *self = getObject();
	const Player *local = ThePlayerList->getLocalPlayer();
	markDisguised( !loaded );
	const Int asProp = ModelConditionFlags::getSingleBitFromName( "INVISIBLE_CAMOUFLAGE" );
	if ( m_asProp && asProp >= 0 )
		self->setModelConditionState( (ModelConditionFlagType)asProp );

	// (CustomSageEngine) a tree or a rock cannot be picked: who sees through it keeps the unit's own look
	const Bool ownLook = local != nullptr && seesThrough( local );
	if ( ownLook && !m_disguiseAsTemplate->isKindOf( KINDOF_SELECTABLE ) )
	{
		if ( self->getPhysics() )
			self->getPhysics()->resetDynamicPhysics();
		if ( showsOneDraw() )
			tellScript();
		return;
	}
	const Player *worn = ThePlayerList->getNthPlayer( m_disguiseAsPlayerIndex );
	const Bool night = TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT;
	Color color = night ? self->getNightIndicatorColor() : self->getIndicatorColor();
	if ( worn != nullptr && local != nullptr && !ownLook )
		color = night ? worn->getPlayerNightColor() : worn->getPlayerColor();
	lookLike( m_disguiseAsTemplate, color );
	if ( showsOneDraw() )
		hideOtherDraws();
	tellScript();
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_DISGUISE_DRAW_OLD=1: all the draws of what it looks like; and its script does not hear of a disguise its owner sees through
/*static*/ Bool RA3SpecialDisguiseUpdate::showsOneDraw()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_DRAW_OLD" ) );
}

//-------------------------------------------------------------------------------------------------
/// (7CA0D0, 737980, E1) the disguise is the first draw of the target's, and nothing of the others
void RA3SpecialDisguiseUpdate::hideOtherDraws()
{
	Drawable *draw = getObject()->getDrawable();
	DrawModule **module = draw != nullptr ? draw->getDrawModules() : nullptr;
	if ( module == nullptr || *module == nullptr )
		return;
	for ( ++module; *module != nullptr; ++module )
		if ( ObjectDrawInterface *other = (*module)->getObjectDrawInterface() )
			other->setHidden( TRUE );
}

//-------------------------------------------------------------------------------------------------
/// (737980, E1) its object script: onDisguiseAs, with the number of what it looks like; whoever looks at it
void RA3SpecialDisguiseUpdate::tellScript()
{
	Object *self = getObject();
	const char *luaOld = CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_LUA_OLD" );
	if ( !( luaOld != nullptr && luaOld[0] == '1' ) )
	{
		char id[16];
		snprintf( id, sizeof(id), "%u", (unsigned)Sage::instanceHash( m_disguiseAsTemplate->getName().str() ) );
		RA3ObjectScripts::genericEvent2( self, "onDisguiseAs", id );
	}
}

//-------------------------------------------------------------------------------------------------
/// (753BB0, E1) no longer DISGUISED nor INVISIBLE_CAMOUFLAGE; its own look; DisguiseFX, for everybody, and no sound
void RA3SpecialDisguiseUpdate::takeOff()
{
	Object *self = getObject();
	m_disguised = FALSE;
	self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
	self->clearModelConditionState( MODELCONDITION_DISGUISED );
	const Int asProp = ModelConditionFlags::getSingleBitFromName( "INVISIBLE_CAMOUFLAGE" );
	if ( asProp >= 0 )
		self->clearModelConditionState( (ModelConditionFlagType)asProp );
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
/// (CustomSageEngine) 1.12 draws another template through the same drawable (737980); ours is a new drawable in the old one's place. None for one that is
/// destroyed: its machine leaves its state then (601870), at the program's end after TheFramePacer is gone
void RA3SpecialDisguiseUpdate::lookLike( const ThingTemplate *tmpl, Color color )
{
	Object *self = getObject();
	if ( self->isDestroyed() )
		return;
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
/// CSE_RA3_DISGUISE_USABLE_OLD=1: only the statuses its power forbids are asked
static Bool asksItsPower()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_USABLE_OLD" ) );
}

//-------------------------------------------------------------------------------------------------
/// (83FA00, E1) it cannot disguise itself, or stay so, unless it has the power's module, that is charged, may be used, and the power allows
/// one in its state: the statuses it forbids and the ones it requires
Bool RA3SpecialDisguiseUpdate::prevented() const
{
	const RA3SpecialPowerTemplate *power = getRA3SpecialDisguiseUpdateModuleData()->m_specialPowerTemplate;
	if ( !asksItsPower() || power == nullptr )
		return preventedOld();
	const Object *obj = getObject();
	for ( BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m )
	{
		const RA3SpecialPowerModule *module = RA3SpecialPowerModule::fromBehavior( static_cast<const BehaviorModule *>( *m ) );
		if ( module != nullptr && module->isModuleForPower( power ) )
			return !( module->isReady() && module->ra3CanUse( nullptr ) && power->ra3UserAllows( obj ) );
	}
	return TRUE;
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
/// what it can pass for: a prop of the map (SIMPLE_OBJECT_PROP). (CustomSageEngine: a tree that is no object of the game is one too)
static Bool isProp( const ThingTemplate *tmpl )
{
	if ( tmpl == nullptr )
		return FALSE;
	return RA3GameObjectTemplate::has( tmpl ) ? RA3GameObjectTemplate::isNamedKindOf( tmpl, "SIMPLE_OBJECT_PROP" )
		: tmpl->getEditorSorting() == ES_SHRUBBERY;
}

//-------------------------------------------------------------------------------------------------
/// (784E00, E1) within ScanRadiusForPropDisguise, from the nearest on, a prop whose circle is less than twice as wide as its own: the first
/// that stands on the same class of ground as it does, else the last of them. None: what the data has for the ground it stands on, else
/// the first of that list. CSE_RA3_PROP_CHOICE_OLD=1: the nearest tree, whatever its size and ground
const ThingTemplate *RA3SpecialDisguiseUpdate::propToLookLike() const
{
	if ( !RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_PROP_CHOICE_OLD" ) ) || s_terrainClassQuery == nullptr )
		return propToLookLikeOld();

	const RA3SpecialDisguiseUpdateModuleData *d = getRA3SpecialDisguiseUpdateModuleData();
	const Object *obj = getObject();
	const Coord3D *at = obj->getPosition();
	const Int ground = s_terrainClassQuery( at->x, at->y );
	struct Near { Real sqr; const ThingTemplate *tmpl; Coord3D where; };
	std::vector<Near> props;
	const Real reach = d->m_propScanRadius * d->m_propScanRadius;
	const Real widest = 2.0f * obj->getGeometryInfo().getBoundingCircleRadius();
	const auto consider = [&]( const ThingTemplate *tmpl, const Coord3D &where )
	{
		const Real dx = where.x - at->x, dy = where.y - at->y;
		if ( isProp( tmpl ) && dx * dx + dy * dy <= reach && tmpl->getTemplateGeometryInfo().getBoundingCircleRadius() < widest )
			props.push_back( { dx * dx + dy * dy, tmpl, where } );
	};
	if ( d->m_propScanRadius > 0.0f )
	{
		PartitionFilterRA3Props all;
		PartitionFilter *filters[] = { &all, nullptr };
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( obj, d->m_propScanRadius, FROM_CENTER_2D, filters );
		MemoryPoolObjectHolder hold( iter );
		for ( const Object *one = iter->first(); one != nullptr; one = iter->next() )
			consider( one->getTemplate(), *one->getPosition() );
		for ( const MapObject *one = MapObject::getFirstMapObject(); one != nullptr; one = one->getNext() )
			consider( one->getThingTemplate(), *one->getLocation() );
		std::stable_sort( props.begin(), props.end(), []( const Near &a, const Near &b ) { return a.sqr < b.sqr; } );
	}
	for ( const Near &prop : props )
		if ( s_terrainClassQuery( prop.where.x, prop.where.y ) == ground )
			return prop.tmpl;
	if ( !props.empty() )
		return props.back().tmpl;

	for ( const std::pair<Int, AsciiString> &forGround : d->m_terrainDisguise )
		if ( forGround.first == ground )
			if ( const ThingTemplate *tmpl = TheThingFactory->findTemplate( forGround.second, FALSE ) )
				return tmpl;
	return TheThingFactory->findTemplate( d->m_propDisguise, FALSE );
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
/// (C4AF4C, E1) its order and its frames are the special ability's (73F6E0, 773A60). CSE_RA3_DISGUISE_ABILITY_OLD=1, and with one of the switches of
/// the ability's machine: the unit goes on with what it does, is idle if there is an UnpackTime, and neither turns nor plays its UnpackSound
Bool RA3SpecialDisguiseUpdate::ownMachine() const
{
	return kindsOn() && changesAtOnce() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_ABILITY_OLD" ) );
}

//-------------------------------------------------------------------------------------------------
/** (7CA0D0, E1) the ability's trigger; then it looks like its target, or, without one, like a prop. The original's error, kept: when its target went
	* while it unpacked, and there is no prop for it (784E00 finds none: the Sudden Transport's data has none), it is DISGUISED, with the sound and
	* DisguiseFX, but looks what it is, and is taken for its owner's (718500: whose it looks is -1). Uprising has it no longer (7D34D2, E2: DISGUISED goes
	* again at once); CSE_RAU_DISGUISE_NO_PROP_OLD=1: it has */
void RA3SpecialDisguiseUpdate::trigger()
{
	RA3SpecialAbilityUpdate::trigger();
	if ( const Object *target = targetObject() )
		disguiseAsObject( target );
	else if ( propToLookLike() != nullptr )
		disguiseAsProp();
	else
	{
		markDisguised( TRUE );
		if (Sage::currentGame() == Sage::Game::Uprising && RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RAU_DISGUISE_NO_PROP_OLD" ) ))
		{
			Object *self = getObject();
			m_disguised = FALSE;
			m_disguiseAsTemplate = nullptr;
			m_disguiseAsPlayerIndex = -1;
			self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
			self->clearModelConditionState( MODELCONDITION_DISGUISED );
			clearStealthed();
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// (7F54F0 -> the module's +108, 7CA0D0) its unit's machine: the trigger, with no order
void RA3SpecialDisguiseUpdate::ra3DisguiseAsProp()
{
	if ( ownMachine() )
		trigger();
	else
		disguiseAsProp();
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialDisguiseUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
	const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions )
{
	if ( ownMachine() )
		return RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( specialPowerTemplate, targetObj, targetPos, way, commandOptions );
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
		if (m_disguiseAsTemplate == looks && m_disguiseAsPlayerIndex == player && m_orderTarget == INVALID_ID)
			return TRUE;
	}
	m_orderTarget = targetObj->getID();
	m_triggerFrame = TheGameLogic->getFrame() + d->m_unpackTime;
	if (d->m_unpackTime > 0)
		if (AIUpdateInterface *ai = obj->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	setWakeFrame(obj, d->m_unpackTime > 0 ? UPDATE_SLEEP(d->m_unpackTime) : UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// what is left to do later: the looks after a load (785120), and a target once its UnpackTime is over, if its power still allows it. A
/// tank that hides is told by its machine (7F54F0); there is nothing to do each frame
UpdateSleepTime RA3SpecialDisguiseUpdate::update()
{
	if ( !changesAtOnce() )
		return updateOld();
	Object *obj = getObject();
	const Bool own = ownMachine();
	if ( obj->isEffectivelyDead() )
		return own ? RA3SpecialAbilityUpdate::update() : UPDATE_SLEEP_FOREVER;
	if ( m_xferRestoreDisguise )
	{
		const Bool hidden = obj->getDrawable() != nullptr && obj->getDrawable()->isDrawableEffectivelyHidden();
		changeVisualDisguise();
		if ( Drawable *draw = obj->getDrawable() )
		{
			draw->setStealthLook( calcStealthedStatusForPlayer( obj, rts::getObservedOrLocalPlayer() ) );
			if ( hidden )
				draw->setDrawableHidden( TRUE );
		}
	}
	if ( own )
		return RA3SpecialAbilityUpdate::update();
	if ( m_orderTarget == INVALID_ID )
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt now = TheGameLogic->getFrame();
	if ( now < m_triggerFrame )
		return UPDATE_SLEEP( m_triggerFrame - now );
	const Object *target = TheGameLogic->findObjectByID( m_orderTarget );
	m_orderTarget = INVALID_ID;
	if ( target != nullptr && !target->isEffectivelyDead() && !prevented() )
		disguiseAsObject( target );
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::crc( Xfer *xfer )
{
	if ( ownMachine() )
		RA3SpecialAbilityUpdate::crc( xfer );
	else
		UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;	// 2: as a prop; 3: the ability's own
	XferVersion version = ownMachine() ? currentVersion : 2;
	xfer->xferVersion( &version, currentVersion );
	if ( version >= 3 )
		RA3SpecialAbilityUpdate::xfer( xfer );
	else
		UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_orderTarget );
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
		{
			m_xferRestoreDisguise = TRUE;
			if ( changesAtOnce() )		// (it sleeps while it is disguised: its looks have to come back)
				friend_setNextCallFrame( TheGameLogic->getFrame() );
		}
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
	RA3SpecialAbilityUpdate::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialDisguiseUpdate::ra3NoteDisabled( Object *obj, DisabledType type )
{
	const char *v = CSE_LOGIC_ENV( "CSE_RA3_DISGUISE_DISABLE_REVEAL_OLD" );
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
	static const bool log = getenv("CSE_RA3_DISGUISE_LOG") && getenv("CSE_RA3_DISGUISE_LOG")[0] == '1';
	if ( log && was )
		fprintf( stderr, "[ra3disguise] f%u %s %u: revealed by its disabling (type %d, 753C70)\n", (unsigned)TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)type );
}
