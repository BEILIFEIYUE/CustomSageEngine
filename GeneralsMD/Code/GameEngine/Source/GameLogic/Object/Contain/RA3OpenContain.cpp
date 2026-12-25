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

#include "Common/BitFlagsIO.h"
#include "Common/LogicSwitch.h"
#include "Common/GlobalData.h"
#include "Common/GameAudio.h"
#include "Common/GameState.h"
#include "Common/Module.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "GameLogic/LogicRandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ControlBar.h"

#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
RA3OpenContainModuleData::RA3OpenContainModuleData()
{
	m_containMax = RA3_CONTAIN_MAX_UNKNOWN;
	m_passengersAllowedToFire = FALSE;
	m_passengersInTurret = FALSE;
	m_numberOfExitPaths = 1;
	m_damagePercentageToUnits = 0.0f;
	m_killPassengersOnDeath = FALSE;
	m_isBurnedDeathToUnits = TRUE;
	m_doorOpenTime = 1;
	m_allowInsideKindOf.clear();
	m_allowInsideKindOf.flip();
	m_forbidInsideKindOf.clear();
	m_weaponBonusPassedToPassengers = FALSE;
	m_allowAlliesInside = TRUE;
	m_allowEnemiesInside = TRUE;
	m_allowNeutralInside = TRUE;
	m_allowOwnPlayerInside = FALSE;
	m_passDisabilityToRiders = FALSE;
	m_ignoreDisabledForRiders = MAKE_DISABLED_MASK2( DISABLED_UNDERPOWERED, DISABLED_EMP );
	m_showPips = TRUE;
	m_slingMax = 0;
	m_firePointBone = "FIREPOINT";
}

namespace
{
void parseRA3PassengerFilter( INI *ini, void *, void *store, const void * )
{
	static_cast<WeaponObjectFilter *>( store )->parse( ini );
}

void parseRA3PassengerUpgrade( INI *ini, void *, void *store, const void * )
{
	RA3OpenContainModuleData::PassengerUpgrade pu;
	pu.upgrade = INI::getNextToken();
	pu.filter.parse( ini );
	static_cast<std::vector<RA3OpenContainModuleData::PassengerUpgrade> *>( store )->push_back( pu );
}
}

/*static*/ void RA3OpenContainModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "ContainMax",                     INI::parseInt,                 nullptr, offsetof( RA3OpenContainModuleData, m_containMax ) },
		{ "EnterSound",                     INI::parseAudioEventRTS,       nullptr, offsetof( RA3OpenContainModuleData, m_enterSound ) },
		{ "ExitSound",                      INI::parseAudioEventRTS,       nullptr, offsetof( RA3OpenContainModuleData, m_exitSound ) },
		{ "DamagePercentToUnits",           INI::parsePercentToReal,       nullptr, offsetof( RA3OpenContainModuleData, m_damagePercentageToUnits ) },
		{ "KillPassengersOnDeath",          INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_killPassengersOnDeath ) },
		{ "BurnedDeathToUnits",             INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_isBurnedDeathToUnits ) },
		{ "AllowInsideKindOf",              KindOfMaskType::parseFromINI,  nullptr, offsetof( RA3OpenContainModuleData, m_allowInsideKindOf ) },
		{ "ForbidInsideKindOf",             KindOfMaskType::parseFromINI,  nullptr, offsetof( RA3OpenContainModuleData, m_forbidInsideKindOf ) },
		{ "PassengersAllowedToFire",        INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_passengersAllowedToFire ) },
		{ "PassengersInTurret",             INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_passengersInTurret ) },
		{ "NumberOfExitPaths",              INI::parseInt,                 nullptr, offsetof( RA3OpenContainModuleData, m_numberOfExitPaths ) },
		{ "DoorOpenTime",                   INI::parseDurationUnsignedInt, nullptr, offsetof( RA3OpenContainModuleData, m_doorOpenTime ) },
		{ "WeaponBonusPassedToPassengers",  INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_weaponBonusPassedToPassengers ) },
		{ "AllowAlliesInside",              INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_allowAlliesInside ) },
		{ "AllowEnemiesInside",             INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_allowEnemiesInside ) },
		{ "AllowNeutralInside",             INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_allowNeutralInside ) },
		{ "PassengerFilter",                parseRA3PassengerFilter,       nullptr, offsetof( RA3OpenContainModuleData, m_passengerFilter ) },
		{ "AllowOwnPlayerInsideOverride",   INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_allowOwnPlayerInside ) },
		{ "FirePointBone",                  INI::parseAsciiString,         nullptr, offsetof( RA3OpenContainModuleData, m_firePointBone ) },
		{ "PassengerUpgrade",               parseRA3PassengerUpgrade,      nullptr, offsetof( RA3OpenContainModuleData, m_passengerUpgrades ) },
		{ "RA3StatusOfContained",           [](INI *ini, void *instance, void *, const void *)
			{
				RA3OpenContainModuleData *d = static_cast<RA3OpenContainModuleData *>( instance );
				d->setStatusOfContained();
				for (const char *t = ini->getNextTokenOrNull(); t; t = ini->getNextTokenOrNull())
					d->addStatusOfContained( t );
			}, nullptr, 0 },
		{ "StatusWhileContaining",          INI::parseAsciiStringVector,   nullptr, offsetof( RA3OpenContainModuleData, m_statusWhileContaining ) },
		{ "RA3StatusWhileContaining",       INI::parseAsciiStringVector,   nullptr, offsetof( RA3OpenContainModuleData, m_statusWhileContaining ) },
		{ "PassDisabilityToRiders",         INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_passDisabilityToRiders ) },
		{ "RA3PassDisabilityToRiders",      INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_passDisabilityToRiders ) },
		{ "IgnoreDisabledBitsForRiders",    DisabledMaskType::parseFromINI,nullptr, offsetof( RA3OpenContainModuleData, m_ignoreDisabledForRiders ) },
		{ "RA3IgnoreDisabledBitsForRiders", DisabledMaskType::parseFromINI,nullptr, offsetof( RA3OpenContainModuleData, m_ignoreDisabledForRiders ) },
		{ "ShowPips",                       INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_showPips ) },
		{ "RA3ShowPips",                    INI::parseBool,                nullptr, offsetof( RA3OpenContainModuleData, m_showPips ) },
		{ "SlingBone",                      INI::parseAsciiString,         nullptr, offsetof( RA3OpenContainModuleData, m_slingBone ) },
		{ "RA3SlingBone",                   INI::parseAsciiString,         nullptr, offsetof( RA3OpenContainModuleData, m_slingBone ) },
		{ "SlingMax",                       INI::parseInt,                 nullptr, offsetof( RA3OpenContainModuleData, m_slingMax ) },
		{ "RA3SlingMax",                    INI::parseInt,                 nullptr, offsetof( RA3OpenContainModuleData, m_slingMax ) },
		{ "SlingFilter",                    parseRA3PassengerFilter,       nullptr, offsetof( RA3OpenContainModuleData, m_slingFilter ) },
		{ "RA3SlingFilter",                 parseRA3PassengerFilter,       nullptr, offsetof( RA3OpenContainModuleData, m_slingFilter ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
	p.add( RA3DieMuxData::getFieldParse(), offsetof( RA3OpenContainModuleData, m_dieMuxData ) );
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3OpenContain::isEngineerContain( const ContainModuleInterface *c )
{
	const RA3OpenContain *oc = c ? dynamic_cast<const RA3OpenContain *>( c ) : nullptr;
	return oc != nullptr && oc->isEngineerContain();
}

/*static*/ Bool RA3OpenContain::isInfiltratorContain( const ContainModuleInterface *c )
{
	const RA3OpenContain *oc = c ? dynamic_cast<const RA3OpenContain *>( c ) : nullptr;
	return oc != nullptr && oc->isInfiltratorContain();
}

/*static*/ Bool RA3OpenContain::isSlaughterContain( const ContainModuleInterface *c )
{
	const RA3OpenContain *oc = c ? dynamic_cast<const RA3OpenContain *>( c ) : nullptr;
	return oc != nullptr && oc->isSlaughterContain();
}

/*static*/ Bool RA3OpenContain::canAlwaysEnter( const ContainModuleInterface *c, const Object *obj )
{
	const RA3OpenContain *oc = c ? dynamic_cast<const RA3OpenContain *>( c ) : nullptr;
	return oc != nullptr && oc->canAlwaysEnter( obj );
}

/*static*/ Bool RA3OpenContain::passesDisabledToRiders( const ContainModuleInterface *c, DisabledType type )
{
	const RA3OpenContain *oc = c ? dynamic_cast<const RA3OpenContain *>( c ) : nullptr;
	return oc != nullptr && oc->passesDisabledToRiders( type );
}

/*static*/ Bool RA3OpenContain::showsPips( const ContainModuleInterface *c )
{
	const RA3OpenContain *oc = c ? dynamic_cast<const RA3OpenContain *>( c ) : nullptr;
	return oc ? oc->showsPips() : TRUE;
}

//-------------------------------------------------------------------------------------------------
RA3OpenContain::RA3OpenContain( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_containList.clear();
	m_objectEnterExitInfo.clear();
	m_playerEnteredMask = 0;
	m_lastUnloadSoundFrame = 0;
	m_lastLoadSoundFrame = 0;
	m_containListSize = 0;
	m_stealthUnitsContained = 0;
	m_heroUnitsContained = 0;
	m_doorCloseCountdown = 0;

	m_rallyPoint.zero();
	m_rallyPointExists = FALSE;
	m_conditionState.clear();
	m_firePointStart = -1;
	m_firePointNext = 0;
	m_firePointSize = 0;
	m_noFirePointsInArt = false;
	m_whichExitPath = 1;
	m_loadSoundsEnabled = TRUE;

	m_passengerAllowedToFire = getRA3OpenContainModuleData()->m_passengersAllowedToFire;

	for ( Int i = 0; i < MAX_FIRE_POINTS; i++ )
	{
		m_firePoints[i].Make_Identity();
	}
}

Int RA3OpenContain::getContainMax() const
{
	return getRA3OpenContainModuleData()->m_containMax;
}

RA3OpenContain::~RA3OpenContain()
{
	DEBUG_ASSERTCRASH( m_containList.empty(),
		( "RA3OpenContain %s: destroying a container that still has items in it!",
		  getObject()->getTemplate()->getName().str() ) );
	DEBUG_ASSERTCRASH( m_xferContainIDList.empty(),
		( "RA3OpenContain %s: m_xferContainIDList is not empty but should be",
		  getObject()->getTemplate()->getName().str() ) );
#if RETAIL_COMPATIBLE_CRC
	m_containList.clear();
#endif
}

void RA3OpenContain::containReactToTransformChange()
{
	redeployOccupants();
}

UpdateSleepTime RA3OpenContain::update()
{
	m_playerEnteredMask = 0;
	monitorConditionChanges();

	if ( m_doorCloseCountdown )
	{
		--m_doorCloseCountdown;
		if ( m_doorCloseCountdown == 0 )
			getObject()->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_OPENING, MODELCONDITION_DOOR_1_CLOSING );
	}

	if ( !m_objectEnterExitInfo.empty() )
		pruneDeadWanters();

	return UPDATE_SLEEP_NONE;
}

void RA3OpenContain::addOrRemoveObjFromWorld( Object *obj, Bool add )
{
	if ( TheGlobalData->m_ra3Only )
		RA3WeaponStatuses::setByEngine( obj, "NOT_IN_WORLD", !add );

	if ( obj->isKindOf( KINDOF_STRUCTURE ) )
		DEBUG_LOG( ( "WARNING: Containing/Removing structures like '%s' is potentially a very expensive and slow operation",
			obj->getTemplate()->getName().str() ) );

	if ( add )
	{
		ThePartitionManager->registerObject( obj );
		if ( obj->getDrawable() )
			obj->getDrawable()->setDrawableHidden( false );
		TheAI->pathfinder()->addObjectToPathfindMap( obj );
	}
	else
	{
		DEBUG_ASSERTCRASH( !getObject()->isEffectivelyDead() && !getObject()->isDestroyed(),
			( "object shouldn't become an occupant of a dead or destroyed container object" ) );
		obj->leaveGroup();
		ThePartitionManager->unRegisterObject( obj );
		if ( obj->getDrawable() )
			obj->getDrawable()->setDrawableHidden( isSlingRider( obj ) ? false : true );
		TheAI->pathfinder()->removeObjectFromPathfindMap( obj );
	}

	if ( obj->getContain() )
	{
		const ContainedItemsList *items = obj->getContain()->getContainedItemsList();
		if ( items )
		{
			for ( ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it )
			{
				if ( !obj->getContain()->isEnclosingContainerFor( *it ) )
					addOrRemoveObjFromWorld( *it, add );
			}
		}
	}
}

void RA3OpenContain::addToContain( Object *rider )
{
	if ( rider && RA3AttachUpdate::trapKeepsOut( getObject(), rider ) )
		return;

	if ( getObject()->checkAndDetonateBoobyTrap( rider ) )
	{
		if ( getObject()->isEffectivelyDead() || rider->isEffectivelyDead() )
			return;
	}

	if ( rider == nullptr )
		return;

#if !RETAIL_COMPATIBLE_CRC
	if ( getObject()->isDestroyed() )
	{
		DEBUG_CRASH( ( "'%s' is about to be added to '%s', which is destroyed",
			rider->getTemplate()->getName().str(), getObject()->getTemplate()->getName().str() ) );
		return;
	}
#endif

	if ( rider->isDestroyed() )
	{
		DEBUG_CRASH( ( "'%s', which is destroyed, is about to be added to '%s'",
			rider->getTemplate()->getName().str(), getObject()->getTemplate()->getName().str() ) );
		return;
	}

	Drawable *riderDraw = rider->getDrawable();
	Bool wasSelected = ( riderDraw && riderDraw->isSelected() ) ? TRUE : FALSE;

#if defined(RTS_DEBUG)
	if ( !isValidContainerFor( rider, false ) )
	{
		Object *reportObject = rider;
		if ( rider->getContain() )
		{
			const ContainedItemsList *items = rider->getContain()->getContainedItemsList();
			if ( items )
				reportObject = *items->begin();
		}
		DEBUG_CRASH( ( "RA3OpenContain::addToContain() - Object %s not valid for container %s!",
			reportObject ? reportObject->getTemplate()->getName().str() : "null",
			getObject()->getTemplate()->getName().str() ) );
	}
#endif

	if ( rider->getContainedBy() != nullptr )
		return;

	addToContainList( rider );
	m_playerEnteredMask = rider->getControllingPlayer()->getPlayerMask();

	if ( isEnclosingContainerFor( rider ) )
		addOrRemoveObjFromWorld( rider, false );

#if RETAIL_COMPATIBLE_CRC
	redeployOccupants();
#endif

	onContaining( rider, wasSelected );

#if !RETAIL_COMPATIBLE_CRC
	redeployOccupants();
#endif

	rider->onContainedBy( getObject() );
	doLoadSound();
}

Bool RA3OpenContain::isContained( const Object *obj ) const
{
	return obj->getContainedBy() == getObject();
}

void RA3OpenContain::addToContainList( Object *rider )
{
	m_containList.push_back( rider );
	m_containListSize++;
	if ( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
		m_stealthUnitsContained++;
	if ( rider->isKindOf( KINDOF_HERO ) )
		m_heroUnitsContained++;
}

void RA3OpenContain::removeFromContain( Object *rider, Bool exposeStealthUnits )
{
	if ( rider == nullptr )
		return;

	Object *containedBy = rider->getContainedBy();
	if ( containedBy != getObject() )
		return;

#if RETAIL_COMPATIBLE_CRC
	if ( m_containList.empty() )
		return;
#endif

	ContainedItemsList::iterator it = std::find( m_containList.begin(), m_containList.end(), rider );
	if ( it != m_containList.end() )
		removeFromContainViaIterator( it, exposeStealthUnits );
}

void RA3OpenContain::removeAllContained( Bool exposeStealthUnits )
{
	ContainedItemsList::iterator it;
	while ( ( it = m_containList.begin() ) != m_containList.end() )
		removeFromContainViaIterator( it, exposeStealthUnits );
}

void RA3OpenContain::killAllContained()
{
	ContainedItemsList::iterator it = m_containList.begin();
	while ( it != m_containList.end() )
	{
		Object *rider = *it;
		if ( rider )
		{
			m_containList.erase( it );
			--m_containListSize;

			onRemoving( rider );
			rider->onRemovedFrom( getObject() );
			rider->kill();
			it = m_containList.begin();
		}
		else
		{
			++it;
		}
	}

	m_containList.clear();
	m_containListSize = 0;
}

void RA3OpenContain::harmAndForceExitAllContained( DamageInfo *info )
{
	ContainedItemsList::iterator it = m_containList.begin();
	while ( it != m_containList.end() )
	{
		Object *rider = *it;
		if ( rider )
		{
			removeFromContain( rider, true );
			rider->attemptDamage( info );
		}
		it = m_containList.begin();
	}
}

void RA3OpenContain::doLoadSound()
{
	if ( m_loadSoundsEnabled )
	{
		UnsignedInt now = TheGameLogic->getFrame();
		if ( now != m_lastLoadSoundFrame )
		{
			if ( getRA3OpenContainModuleData() )
			{
				AudioEventRTS enterSound( getRA3OpenContainModuleData()->m_enterSound );
				enterSound.setObjectID( getObject()->getID() );
				TheAudio->addAudioEvent( &enterSound );
			}
			m_lastLoadSoundFrame = now;
		}
	}
}

void RA3OpenContain::doUnloadSound()
{
	UnsignedInt now = TheGameLogic->getFrame();
	if ( now != m_lastUnloadSoundFrame )
	{
		if ( getRA3OpenContainModuleData() )
		{
			AudioEventRTS exitSound( getRA3OpenContainModuleData()->m_exitSound );
			exitSound.setObjectID( getObject()->getID() );
			TheAudio->addAudioEvent( &exitSound );
		}
		m_lastUnloadSoundFrame = now;
	}
}

void RA3OpenContain::iterateContained( ContainIterateFunc func, void *userData, Bool reverse )
{
	if ( reverse )
	{
		for ( ContainedItemsList::reverse_iterator it = m_containList.rbegin(); it != m_containList.rend(); )
		{
			Object *rider = *it;
			++it;
			( *func )( rider, userData );
		}
	}
	else
	{
		for ( ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
		{
			Object *rider = *it;
			++it;
			( *func )( rider, userData );
		}
	}
}

Object *RA3OpenContain::getClosestRider( const Coord3D *pos )
{
	Object *closest = nullptr;
	Real closestDistance = 0.0f;

	for ( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
	{
		Object *rider = *it;
		if ( rider )
		{
			Real distance = ThePartitionManager->getDistanceSquared( rider, pos, FROM_CENTER_2D );
			if ( !closest || closestDistance > distance )
			{
				closest = rider;
				closestDistance = distance;
			}
		}
	}

	return closest;
}

void RA3OpenContain::removeFromContainViaIterator( ContainedItemsList::iterator it, Bool exposeStealthUnits )
{
	Object *rider = *it;

	m_containList.erase( it );
	m_containListSize--;
	if ( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
	{
		m_stealthUnitsContained--;
		if ( exposeStealthUnits )
		{
			if ( CC3Stealth::has( rider ) )
				CC3Stealth::markAsDetected( rider );
			else
				RA3WeaponStatuses::markFieldInvisibilityDetected( rider, 0 );
		}
	}
	if ( rider->isKindOf( KINDOF_HERO ) )
		m_heroUnitsContained--;

	if ( isEnclosingContainerFor( rider ) )
	{
		addOrRemoveObjFromWorld( rider, true );
		rider->setPosition( getObject()->getPosition() );
	}

	rider->setLayer( getObject()->getLayer() );
	doUnloadSound();

	onRemoving( rider );
	rider->onRemovedFrom( getObject() );
}

void RA3OpenContain::scatterToNearbyPosition( Object *rider )
{
	Object *theContainer = getObject();
	Real angle = GameLogicRandomValueReal( 0.0f, 2.0f * PI );
	Real minRadius = theContainer->getGeometryInfo().getBoundingCircleRadius();
	Real maxRadius = minRadius + minRadius / 2.0f;
	const Coord3D *containerPos = theContainer->getPosition();
	Real dist = GameLogicRandomValueReal( minRadius, maxRadius );

	Coord3D pos;
	pos.x = dist * Cos( angle ) + containerPos->x;
	pos.y = dist * Sin( angle ) + containerPos->y;
	pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, theContainer->getLayer() );

	rider->setOrientation( angle );

	AIUpdateInterface *ai = rider->getAI();
	if ( ai )
	{
		rider->setPosition( theContainer->getPosition() );
		ai->ignoreObstacle( theContainer );
#if !RETAIL_COMPATIBLE_CRC
		ai->friend_setGoalObject( nullptr );
#endif
		ai->aiMoveToPosition( &pos, CMD_FROM_AI );
	}
	else
	{
		rider->setPosition( &pos );
	}
}

void RA3OpenContain::onContaining( Object *rider, Bool /*wasSelected*/ )
{
	if ( m_loadSoundsEnabled )
	{
		AudioEventRTS enterSound = *getObject()->getTemplate()->getSoundEnter();
		enterSound.setObjectID( getObject()->getID() );
		TheAudio->addAudioEvent( &enterSound );
	}
	passengersChanged( rider, TRUE );
}

Bool RA3OpenContain::passesDisabledToRiders( DisabledType type ) const
{
	const RA3OpenContainModuleData *d = getRA3OpenContainModuleData();
	return d->m_passDisabilityToRiders && !d->m_ignoreDisabledForRiders.test( type );
}

void RA3OpenContain::passengersChanged( Object *rider, Bool entered )
{
	if ( !TheGlobalData->m_ra3Only )
		return;
	Object *us = getObject();
	const std::vector<AsciiString> &whileContaining = getRA3OpenContainModuleData()->m_statusWhileContaining;
	if ( whileContaining.empty() || !RA3WeaponStatuses::engineStatuses() )
		RA3WeaponStatuses::set( us, "CONTAINER_OCCUPIED", getContainCount() > 0 );
	else
		for ( const AsciiString &st : whileContaining )
			RA3WeaponStatuses::set( us, st.str(), getContainCount() > 0 );
	if ( !rider )
		return;
	if ( isGarrisonable() )
		RA3WeaponStatuses::setByEngine( rider, "INSIDE_GARRISON", entered );
	RA3SecondaryObjectListenerModule::notifyPassengerChanged( us, rider, entered, m_containList );
	for ( const RA3OpenContainModuleData::PassengerUpgrade &pu : getRA3OpenContainModuleData()->m_passengerUpgrades )
	{
		if ( !pu.filter.matches( rider, us ) || !TheRA3UpgradeCenter )
			continue;
		const RA3UpgradeTemplate *u = TheRA3UpgradeCenter->findUpgrade( pu.upgrade );
		if ( !u )
			continue;
		if ( entered )
		{
			if ( !RA3ObjectExtension::hasUpgrade(us, u ) )
				RA3ObjectExtension::giveUpgrade(us, u );
			continue;
		}
		Bool still = FALSE;
		for ( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
			if ( *it != rider && pu.filter.matches( *it, us ) )
				still = TRUE;
		if ( !still && RA3ObjectExtension::hasUpgrade(us, u ) )
			RA3ObjectExtension::removeUpgrade(us, u );
	}
}

void RA3OpenContain::onRemoving( Object *rider )
{
	AudioEventRTS exitSound = *getObject()->getTemplate()->getSoundExit();
	exitSound.setObjectID( getObject()->getID() );
	TheAudio->addAudioEvent( &exitSound );

	passengersChanged( rider, FALSE );

	if ( rider )
	{
		AudioEventRTS fallingSound = *rider->getTemplate()->getSoundFalling();
		fallingSound.setObjectID( rider->getID() );
		TheAudio->addAudioEvent( &fallingSound );
	}
}

Real RA3OpenContain::getContainedItemsMass() const
{
	Real mass = 0.0f;
	for ( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
	{
		PhysicsBehavior *phys = ( *it )->getPhysics();
		if ( phys )
			mass += phys->getMass();
	}
	return mass;
}

void RA3OpenContain::onCollide( Object *other, const Coord3D * /*loc*/, const Coord3D * /*normal*/ )
{
	if ( other == nullptr )
		return;

	AIUpdateInterface *ai = other->getAI();
	if ( ai == nullptr )
		return;

	if ( ai->getEnterTarget() != getObject() )
		return;
	if ( getObject()->getContains().size() > 1 && getObject()->getContainFor( other, FALSE ) != this )
		return;

	const char *contestOld = GGC_LOGIC_ENV( "GGC_RA3_CONTEST_GARRISON_OLD" );
	const Bool ra3StealthEvictOnly = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( contestOld && contestOld[0] == '1' );
	for ( ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
	{
		Object *rider = *it;
		++it;

		if ( rider->getControllingPlayer() != other->getControllingPlayer() &&
			( !ra3StealthEvictOnly || rider->isKindOf( KINDOF_STEALTH_GARRISON ) ) )
		{
			if ( rider->getAI() )
			{
				if ( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
					CC3Stealth::markAsDetected( rider );
				rider->getAI()->aiExit( getObject(), CMD_FROM_AI );
			}
			else
			{
				removeFromContain( rider, TRUE );
			}
		}
	}

	if ( !isValidContainerFor( other, TRUE ) )
		return;

	const Bool heliBoardOld = ( GGC_LOGIC_ENV( "GGC_RA3_TWINBLADE_TRANSPORT_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_TWINBLADE_TRANSPORT_OLD" )[0] == '1' ) ||
		( GGC_LOGIC_ENV( "GGC_RA3_HELI_TRANSPORT_BOARD_OLD" ) && GGC_LOGIC_ENV( "GGC_RA3_HELI_TRANSPORT_BOARD_OLD" )[0] == '1' );
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	if ( !heliBoardOld && !takesWhileFlying() && !RA3JetAIUpdate::ra3TakesBoarders( getObject() ) && RA3Pathfinder::ra3Rules4Game() && getObject()->isKindOf( KINDOF_AIRCRAFT ) &&
		!( parked >= 0 && RA3WeaponStatuses::isOn( getObject(), parked ) ) &&
		( getObject()->testStatus( OBJECT_STATUS_AIRBORNE_TARGET ) || getObject()->isSignificantlyAboveTerrain() ) )
		return;

	addToContain( other );
}

void RA3OpenContain::onDelete()
{
	for ( ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
	{
		Object *rider = *it;
		++it;
		TheGameLogic->destroyObject( rider );
	}
}

/** (7B5420 -> 7A5810) KillPassengersOnDeath: each is taken out, thrown along its front at 2.5 to 5 a frame, as much up, and killed. (7B3C00) a
	garrison's: from where it was inside, stunned. Without it they would hang where the container was: nothing falls by itself */
void RA3OpenContain::ra3ThrowOutAndKill()
{
	std::vector<ObjectID> ids;
	for ( const Object *rider : m_containList )
		if ( rider != nullptr )
			ids.push_back( rider->getID() );
	for ( ObjectID id : ids )
	{
		Object *rider = TheGameLogic->findObjectByID( id );
		if ( rider == nullptr || rider->getContainedBy() != getObject() )
			continue;
		const Coord3D was = *rider->getPosition();
		removeFromContain( rider, FALSE );
		RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( rider );
		if ( physics != nullptr && RA3PhysicsBehavior::ra3Ballistic( rider ) )
		{
			if ( isGarrisonable() )
				rider->setPosition( &was );
			const Vector3 front = rider->getTransformMatrix()->Get_X_Vector();
			const Real speed = GameLogicRandomValueReal( 2.5f, 5.0f );
			Coord3D v;
			v.x = front.X * speed;
			v.y = front.Y * speed;
			v.z = speed;
			if ( isGarrisonable() )
			{
				physics->setStunned( TRUE );
				if ( physics->getIsStunned() )
					rider->setModelConditionState( MODELCONDITION_STUNNED_FLAILING );
			}
			physics->ra3LaunchWithVelocity( v, nullptr, nullptr, FALSE );
		}
		if ( !rider->isEffectivelyDead() )
			rider->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
	}
}

void RA3OpenContain::onDie( const DamageInfo *damageInfo )
{
	if ( !getRA3OpenContainModuleData()->m_dieMuxData.isDieApplicable( getObject(), damageInfo ) )
		return;

#if !RETAIL_COMPATIBLE_CRC
	killRidersWhoAreNotFreeToExit();
#endif

	if ( getRA3OpenContainModuleData()->m_killPassengersOnDeath && RA3PhysicsBehavior::ra3NewUpdate() )
		ra3ThrowOutAndKill();
	else if ( getDamagePercentageToUnits() > 0.0f )
		processDamageToContained( getDamagePercentageToUnits() );

#if RETAIL_COMPATIBLE_CRC
	killRidersWhoAreNotFreeToExit();
#endif

	removeAllContained();
}

static Bool ra3GarrisonParkedBarsForContain( const Object *us )
{
	if ( !RA3GameObjectTemplate::of(us->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED ) )
		return FALSE;
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_GARRISON_PARKED_OLD" );
	if ( !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) )
		return FALSE;
	static const Int parked = RA3WeaponStatuses::statusIndex( "PARKED_AT_AIRFIELD" );
	return !( parked >= 0 && RA3WeaponStatuses::isOn( us, parked ) );
}

Bool RA3OpenContain::isSlingRider( const Object *obj ) const
{
	if ( obj == nullptr || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_TWINBLADE_VEHICLE_OLD" );
	if ( old != nullptr && old[0] == '1' )
		return FALSE;
	const RA3OpenContainModuleData *modData = getRA3OpenContainModuleData();
	return modData->m_slingBone.isNotEmpty() && modData->m_slingFilter.isSet() &&
		modData->m_slingFilter.matches( obj, getObject() );
}

Bool RA3OpenContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	const Object *us = getObject();
	const RA3OpenContainModuleData *modData = getRA3OpenContainModuleData();
	const char *twinVehOld = GGC_LOGIC_ENV( "GGC_RA3_TWINBLADE_VEHICLE_OLD" );
	const Bool ra3FilterOverridesAllowKind = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!( twinVehOld != nullptr && twinVehOld[0] == '1' ) && modData->m_passengerFilter.isSet();

	if ( ( !ra3FilterOverridesAllowKind && obj->isAnyKindOf( modData->m_allowInsideKindOf ) == FALSE ) ||
		obj->isAnyKindOf( modData->m_forbidInsideKindOf ) == TRUE )
		return false;

	if ( modData->m_passengerFilter.isSet() && !modData->m_passengerFilter.matches( obj, us ) )
		return false;

	if ( checkCapacity && isSlingRider( obj ) && modData->m_slingMax > 0 )
	{
		Int slungCount = 0;
		for ( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
			if ( *it != obj && isSlingRider( *it ) )
				++slungCount;
		if ( slungCount >= modData->m_slingMax )
			return false;
	}

	if ( ra3GarrisonParkedBarsForContain( us ) )
		return false;

	Bool relationshipRestricted = FALSE;
	Relationship r = obj->getRelationship( us );
	switch ( r )
	{
		case ALLIES:
			if ( modData->m_allowAlliesInside == FALSE )
				relationshipRestricted = TRUE;
			break;
		case ENEMIES:
			if ( modData->m_allowEnemiesInside == FALSE )
				relationshipRestricted = TRUE;
			break;
		case NEUTRAL:
			if ( modData->m_allowNeutralInside == FALSE )
				relationshipRestricted = TRUE;
			break;
		default:
			return FALSE;
	}

	if ( relationshipRestricted == TRUE &&
		!( modData->m_allowOwnPlayerInside && obj->getControllingPlayer() == us->getControllingPlayer() ) )
		return FALSE;

	return true;
}

void RA3OpenContain::exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor )
{
	DEBUG_ASSERTCRASH( exitDoor == DOOR_1, ( "multiple exit doors not supported here" ) );

	removeFromContain( exitObj );
	Object *me = getObject();

	m_doorCloseCountdown = getRA3OpenContainModuleData()->m_doorOpenTime;
	if ( m_doorCloseCountdown )
		me->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_1_OPENING );

	Int numberExits = getRA3OpenContainModuleData()->m_numberOfExitPaths;
	if ( numberExits > 0 )
	{
		AsciiString startBone( "ExitStart" );
		AsciiString endBone( "ExitEnd" );
		Coord3D startPosition;
		Coord3D endPosition;
		if ( numberExits > 1 )
		{
			char suffix[8];
			itoa( m_whichExitPath, suffix, 10 );
			if ( m_whichExitPath < 10 )
			{
				startBone.concat( '0' );
				endBone.concat( '0' );
			}
			m_whichExitPath = ( m_whichExitPath % numberExits ) + 1;
			startBone.concat( suffix );
			endBone.concat( suffix );
		}
		me->getSingleLogicalBonePosition( startBone.str(), &startPosition, nullptr );
		me->getSingleLogicalBonePosition( endBone.str(), &endPosition, nullptr );

		Real exitAngle = me->getOrientation();
		PhysicsBehavior *physics = exitObj->getPhysics();
		Bool canFall = physics ? physics->getAllowToFall() : false;
		exitObj->setPosition( &startPosition );
		exitObj->setOrientation( exitAngle );
		exitObj->setLayer( me->getLayer() );

		AIUpdateInterface *ai = exitObj->getAI();
		AIUpdateInterface *myAi = me->getAI();
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		if ( ai )
		{
			if ( myAi && myAi->isIdle() && me->isKindOf( KINDOF_VEHICLE ) )
			{
				TheAI->pathfinder()->removeUnitFromPathfindMap( me );
				TheAI->pathfinder()->updatePos( me, me->getPosition() );
				TheAI->pathfinder()->updateGoal( me, me->getPosition(), TheTerrainLogic->getLayerForDestination( me->getPosition() ) );
			}
			ai->ignoreObstacle( nullptr );
			ai->setIgnoreCollisionTime( LOGICFRAMES_PER_SECOND );
			RA3Pathfinder::get()->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &endPosition );
		}
		std::vector<Coord3D> exitPath;
		exitPath.push_back( endPosition );
		exitPath.push_back( endPosition );
		if ( const Coord3D *rallyPoint = getRallyPoint() )
			exitPath.push_back( *rallyPoint );

		if ( ai )
		{
			if ( physics )
				physics->setAllowToFall( false );
			ai->aiFollowPath( &exitPath, me, CMD_FROM_AI );
			TheAI->pathfinder()->updateGoal( exitObj, &endPosition, TheTerrainLogic->getLayerForDestination( &endPosition ) );
		}
		if ( physics )
			physics->setAllowToFall( canFall );
	}
	else
	{
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	}
}

void RA3OpenContain::exitObjectInAHurry( Object *exitObj )
{
	removeFromContain( exitObj );
	Object *me = getObject();

	m_doorCloseCountdown = getRA3OpenContainModuleData()->m_doorOpenTime;
	if ( m_doorCloseCountdown )
		me->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_1_OPENING );

	Int numberExits = getRA3OpenContainModuleData()->m_numberOfExitPaths;
	if ( numberExits > 0 )
	{
		AsciiString startBone( "ExitStart" );
		AsciiString endBone( "ExitEnd" );
		Coord3D startPosition;
		Coord3D endPosition;
		if ( numberExits > 1 )
		{
			char suffix[8];
			itoa( m_whichExitPath, suffix, 10 );
			if ( m_whichExitPath < 10 )
			{
				startBone.concat( '0' );
				endBone.concat( '0' );
			}
			m_whichExitPath = ( m_whichExitPath % numberExits ) + 1;
			startBone.concat( suffix );
			endBone.concat( suffix );
		}
		me->getSingleLogicalBonePosition( startBone.str(), &startPosition, nullptr );
		me->getSingleLogicalBonePosition( endBone.str(), &endPosition, nullptr );

		Real exitAngle = me->getOrientation();
		exitObj->setPosition( &startPosition );
		exitObj->setOrientation( exitAngle );
		exitObj->setLayer( me->getLayer() );

		std::vector<Coord3D> exitPath;
		exitPath.push_back( endPosition );
		AIUpdateInterface *ai = exitObj->getAI();
		AIUpdateInterface *myAi = me->getAI();
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		if ( ai )
		{
			if ( myAi && myAi->isIdle() && me->isKindOf( KINDOF_VEHICLE ) )
			{
				TheAI->pathfinder()->removeUnitFromPathfindMap( me );
				TheAI->pathfinder()->updatePos( me, me->getPosition() );
				TheAI->pathfinder()->updateGoal( me, me->getPosition(), TheTerrainLogic->getLayerForDestination( me->getPosition() ) );
			}
			ai->ignoreObstacle( nullptr );
			ai->setIgnoreCollisionTime( LOGICFRAMES_PER_SECOND );
			RA3Pathfinder::get()->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &endPosition );
		}
		exitPath.push_back( endPosition );
		if ( m_rallyPointExists )
			exitPath.push_back( m_rallyPoint );

		if ( ai )
		{
			ai->doQuickExit( &exitPath );
			TheAI->pathfinder()->updateGoal( exitObj, &endPosition, TheTerrainLogic->getLayerForDestination( &endPosition ) );
		}
	}
	else
	{
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	}
}

Bool RA3OpenContain::isPassengerAllowedToFire( ObjectID /*id*/ ) const
{
	if ( !m_passengerAllowedToFire )
		return FALSE;
	if ( getObject()->getContainedBy() != nullptr )
		return getObject()->getContainedBy()->getContain()->isPassengerAllowedToFire();
	return TRUE;
}

void RA3OpenContain::monitorConditionChanges()
{
	Drawable *draw = getObject()->getDrawable();
	Bool stateChanged = false;
	ModelConditionFlags currCondition;

	if ( draw )
	{
		currCondition = draw->getModelConditionFlags();
		if ( currCondition != m_conditionState )
			stateChanged = TRUE;
	}

	if ( stateChanged )
	{
		redeployOccupants();
		m_conditionState = currCondition;
	}
}

void RA3OpenContain::redeployOccupants()
{
	m_noFirePointsInArt = false;
	m_firePointStart = -1;
	m_firePointNext = 0;
	m_firePointSize = 0;

	for ( ContainedItemsList::const_reverse_iterator it = getContainList().rbegin(); it != getContainList().rend(); ++it )
		putObjAtNextFirePoint( *it );
}

void RA3OpenContain::putObjAtNextFirePoint( Object *obj )
{
	if ( obj != nullptr && isSlingRider( obj ) )
	{
		const RA3OpenContainModuleData *modData = getRA3OpenContainModuleData();
		Coord3D bonePos = *getObject()->getPosition();
		Matrix3D boneMtx = *getObject()->getTransformMatrix();
		if ( !getObject()->getSingleLogicalBonePosition( modData->m_slingBone.str(), &bonePos, &boneMtx ) )
		{
			AsciiString numbered( modData->m_slingBone );
			numbered.concat( "01" );
			getObject()->getSingleLogicalBonePosition( numbered.str(), &bonePos, &boneMtx );
		}
		obj->setTransformMatrix( &boneMtx );
		if ( Drawable *d = obj->getDrawable() )
			d->setDrawableHidden( false );
		return;
	}

	if ( m_firePointSize == 0 && m_noFirePointsInArt == false )
	{
		m_firePointSize = getObject()->getMultiLogicalBonePosition(
			getRA3OpenContainModuleData()->m_firePointBone.str(), MAX_FIRE_POINTS, nullptr, m_firePoints, TRUE );
		if ( m_firePointSize == 0 )
			m_noFirePointsInArt = TRUE;
	}

	if ( m_noFirePointsInArt == TRUE )
	{
		obj->setPosition( getObject()->getPosition() );
		return;
	}

	Matrix3D matrix;
	if ( getRA3OpenContainModuleData()->m_passengersInTurret )
	{
		AsciiString firepoint( getRA3OpenContainModuleData()->m_firePointBone );
		char suffix[8];
		itoa( m_firePointNext + 1, suffix, 10 );
		if ( m_firePointNext < 10 )
			firepoint.concat( '0' );
		firepoint.concat( suffix );
		getObject()->getSingleLogicalBonePositionOnTurret( TURRET_MAIN, firepoint.str(), nullptr, &matrix );
	}
	else
	{
		matrix = m_firePoints[m_firePointNext];
	}

	Vector3 vectorPos = matrix.Get_Translation();
	Coord3D pos;
	pos.set( vectorPos.X, vectorPos.Y, vectorPos.Z );

	if ( isEnclosingContainerFor( obj ) )
		obj->setPosition( &pos );
	else
		obj->setTransformMatrix( &matrix );

	m_firePointNext++;
	if ( m_firePointNext >= m_firePointSize )
		m_firePointNext = 0;
}

void RA3OpenContain::onObjectWantsToEnterOrExit( Object *obj, ObjectEnterExitType wants )
{
	if ( obj == nullptr )
		return;

	ObjectID id = obj->getID();
	if ( wants == WANTS_NEITHER )
	{
		ObjectEnterExitMap::iterator it = m_objectEnterExitInfo.find( id );
		if ( it != m_objectEnterExitInfo.end() )
			m_objectEnterExitInfo.erase( it );
	}
	else
	{
		m_objectEnterExitInfo[id] = wants;
	}
}

void RA3OpenContain::pruneDeadWanters()
{
	for ( ObjectEnterExitMap::iterator it = m_objectEnterExitInfo.begin(); it != m_objectEnterExitInfo.end(); )
	{
		ObjectID id = ( *it ).first;
		Object *obj = TheGameLogic->findObjectByID( id );
		if ( obj == nullptr || obj->isEffectivelyDead() )
		{
			ObjectEnterExitMap::iterator tmp = it;
			++it;
			m_objectEnterExitInfo.erase( tmp );
		}
		else
		{
			++it;
		}
	}
}

void RA3OpenContain::markAllPassengersDetected()
{
	for ( ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
	{
		Object *rider = *it;
		++it;
		if ( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
		{
			if ( CC3Stealth::has( rider ) )
				CC3Stealth::markAsDetected( rider );
			else
				RA3WeaponStatuses::markFieldInvisibilityDetected( rider, 0 );
		}
	}
}

void RA3OpenContain::onSelling()
{
	orderAllPassengersToExit( CMD_FROM_AI, FALSE );
}

void RA3OpenContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	for ( ContainedItemsList::const_iterator it = getContainedItemsList()->begin(); it != getContainedItemsList()->end(); )
	{
		Object *rider = *it;
		++it;
		if ( rider->getAI() )
		{
			if ( instantly )
				rider->getAI()->aiExitInstantly( getObject(), commandSource );
			else
				rider->getAI()->aiExit( getObject(), commandSource );
		}
	}
}

void RA3OpenContain::orderAllPassengersToIdle( CommandSourceType commandSource )
{
	for ( ContainedItemsList::const_iterator it = getContainedItemsList()->begin(); it != getContainedItemsList()->end(); )
	{
		Object *rider = *it;
		++it;
		if ( rider->getAI() )
			rider->getAI()->aiIdle( commandSource );
	}
}

void RA3OpenContain::orderAllPassengersToHackInternet( CommandSourceType commandSource )
{
	for ( ContainedItemsList::const_iterator it = getContainedItemsList()->begin(); it != getContainedItemsList()->end(); )
	{
		Object *rider = *it;
		++it;
		if ( rider->isKindOf( KINDOF_MONEY_HACKER ) )
		{
			if ( AIUpdateInterface *ai = rider->getAI() )
				ai->aiHackInternet( commandSource );
		}
	}
}

#if RETAIL_COMPATIBLE_CRC
void RA3OpenContain::processDamageToContainedInternal( Object *const *objects, size_t size, Real percentDamage )
{
	const DeathType deathType = getRA3OpenContainModuleData()->m_isBurnedDeathToUnits ? DEATH_BURNED : DEATH_NORMAL;
	const bool killContained = percentDamage == 1.0f;

	for ( size_t i = 0; i < size; ++i )
	{
		Object *object = objects[i];
		Real damage = object->getBodyModule()->getMaxHealth() * percentDamage;

		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = deathType;
		damageInfo.in.m_sourceID = getObject()->getID();
		damageInfo.in.m_amount = damage;
		object->attemptDamage( &damageInfo );

		if ( !object->isEffectivelyDead() && killContained )
			object->kill();
	}
}
#endif

void RA3OpenContain::processDamageToContained( Real percentDamage )
{
#if RETAIL_COMPATIBLE_CRC
	constexpr const UnsignedInt smallContainerSize = 16;
	if ( m_containListSize < smallContainerSize )
	{
		Object *containCopy[smallContainerSize];
		std::copy( m_containList.begin(), m_containList.end(), containCopy );
		processDamageToContainedInternal( containCopy, m_containListSize, percentDamage );
	}
	else
	{
		const std::vector<Object *> containCopy( m_containList.begin(), m_containList.end() );
		processDamageToContainedInternal( &containCopy[0], containCopy.size(), percentDamage );
	}
#else
	const DeathType deathType = getRA3OpenContainModuleData()->m_isBurnedDeathToUnits ? DEATH_BURNED : DEATH_NORMAL;
	const bool killContained = percentDamage == 1.0f;

	ContainedItemsList list;
	m_containList.swap( list );
	m_containListSize = 0;

	ContainedItemsList::iterator it = list.begin();
	while ( it != list.end() )
	{
		Object *object = *it;
		Real damage = object->getBodyModule()->getMaxHealth() * percentDamage;

		DamageInfo damageInfo;
		damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
		damageInfo.in.m_deathType = deathType;
		damageInfo.in.m_sourceID = getObject()->getID();
		damageInfo.in.m_amount = damage;
		object->attemptDamage( &damageInfo );

		if ( !object->isEffectivelyDead() && killContained )
			object->kill();

		if ( object->isEffectivelyDead() )
		{
			onRemoving( object );
			object->onRemovedFrom( getObject() );
			it = list.erase( it );
		}
		else
		{
			++it;
		}
	}

	m_containList.swap( list );
	m_containListSize = (UnsignedInt)m_containList.size();
#endif
}

Bool RA3OpenContain::isWeaponBonusPassedToPassengers() const
{
	return getRA3OpenContainModuleData()->m_weaponBonusPassedToPassengers;
}

WeaponBonusConditionFlags RA3OpenContain::getWeaponBonusPassedToPassengers() const
{
	return getObject()->getWeaponBonusCondition();
}

Real RA3OpenContain::getDamagePercentageToUnits()
{
	return getRA3OpenContainModuleData()->m_damagePercentageToUnits;
}

Bool RA3OpenContain::isEnclosingContainerFor( const Object * ) const
{
	return TRUE;
}

Bool RA3OpenContain::hasObjectsWantingToEnterOrExit() const
{
	return !m_objectEnterExitInfo.empty();
}

void RA3OpenContain::setRallyPoint( const Coord3D *pos )
{
	m_rallyPoint = *pos;
	m_rallyPointExists = true;
}

const Coord3D *RA3OpenContain::getRallyPoint() const
{
	if ( m_rallyPointExists )
		return &m_rallyPoint;

#if !RETAIL_COMPATIBLE_CRC
	if ( getObject() )
	{
		ExitInterface *primaryExit = getObject()->getObjectExitInterface();
		if ( primaryExit && primaryExit != static_cast<const ExitInterface *>( this ) )
			return primaryExit->getRallyPoint();
	}
#endif

	return nullptr;
}

Bool RA3OpenContain::getNaturalRallyPoint( Coord3D &rallyPoint, Bool /*offset*/ ) const
{
	Int numberExits = getRA3OpenContainModuleData()->m_numberOfExitPaths;
	if ( numberExits > 0 )
	{
		AsciiString endBone( "ExitEnd" );
		if ( numberExits > 1 )
			endBone.concat( "01" );
		getObject()->getSingleLogicalBonePosition( endBone.str(), &rallyPoint, nullptr );
	}
	else
	{
		rallyPoint = *getObject()->getPosition();
	}
	return TRUE;
}

namespace
{
void ra3TestForAttackingProc( Object *obj, void *userData )
{
	Bool *info = (Bool *)userData;
	if ( *info == TRUE )
		return;
	*info = ( obj->testStatus( OBJECT_STATUS_IS_ATTACKING ) );
}
}

Bool RA3OpenContain::isAnyRiderAttacking() const
{
	Bool wellIsHe = FALSE;
	( (ContainModuleInterface *)this )->iterateContained( ra3TestForAttackingProc, &wellIsHe, FALSE );
	return wellIsHe;
}

void RA3OpenContain::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3OpenContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	ObjectID objectID;
	if ( xfer->getXferMode() == XFER_SAVE )
	{
		xfer->xferUnsignedInt( &m_containListSize );
		for ( ContainedItemsList::const_iterator it = m_containList.begin(); it != m_containList.end(); ++it )
		{
			objectID = ( *it )->getID();
			xfer->xferObjectID( &objectID );
		}
	}
	else
	{
		if ( m_containList.empty() == FALSE )
		{
			m_containListSize = 0;
			for ( ContainedItemsList::iterator it = m_containList.begin(); it != m_containList.end(); )
			{
				Object *tmp = *it;
				it = m_containList.erase( it );
				TheGameLogic->destroyObject( tmp );
			}
			m_containList.clear();
		}

		xfer->xferUnsignedInt( &m_containListSize );
		for ( UnsignedInt i = 0; i < m_containListSize; ++i )
		{
			xfer->xferObjectID( &objectID );
			m_xferContainIDList.push_back( objectID );
		}
	}

	xfer->xferPlayerMask( &m_playerEnteredMask );
	xfer->xferUnsignedInt( &m_lastUnloadSoundFrame );
	xfer->xferUnsignedInt( &m_lastLoadSoundFrame );
	xfer->xferUnsignedInt( &m_stealthUnitsContained );
	xfer->xferUnsignedInt( &m_doorCloseCountdown );
	m_conditionState.xfer( xfer );
	xfer->xferUser( &m_firePoints, sizeof( Matrix3D ) * MAX_FIRE_POINTS );
	xfer->xferInt( &m_firePointStart );
	xfer->xferInt( &m_firePointNext );
	xfer->xferInt( &m_firePointSize );
	xfer->xferBool( &m_noFirePointsInArt );
	xfer->xferCoord3D( &m_rallyPoint );
	xfer->xferBool( &m_rallyPointExists );

	UnsignedShort enterExitCount = (UnsignedShort)m_objectEnterExitInfo.size();
	xfer->xferUnsignedShort( &enterExitCount );
	ObjectEnterExitType enterExitType;
	if ( xfer->getXferMode() == XFER_SAVE )
	{
		for ( ObjectEnterExitMap::const_iterator it = m_objectEnterExitInfo.begin(); it != m_objectEnterExitInfo.end(); ++it )
		{
			objectID = ( *it ).first;
			xfer->xferObjectID( &objectID );
			enterExitType = ( *it ).second;
			xfer->xferUser( &enterExitType, sizeof( ObjectEnterExitType ) );
		}
	}
	else
	{
		for ( UnsignedShort i = 0; i < enterExitCount; ++i )
		{
			xfer->xferObjectID( &objectID );
			xfer->xferUser( &enterExitType, sizeof( ObjectEnterExitType ) );
			m_objectEnterExitInfo[objectID] = enterExitType;
		}
	}

	xfer->xferInt( &m_whichExitPath );
	if ( version >= 2 )
		xfer->xferBool( &m_passengerAllowedToFire );
}

void RA3OpenContain::loadPostProcess()
{
	Object *us = getObject();
	UpdateModule::loadPostProcess();

	m_containListSize = 0;
	m_stealthUnitsContained = 0;
	m_heroUnitsContained = 0;
	for ( std::list<ObjectID>::const_iterator idIt = m_xferContainIDList.begin(); idIt != m_xferContainIDList.end(); ++idIt )
	{
		Object *obj = TheGameLogic->findObjectByID( *idIt );
		if ( obj == nullptr )
			throw SC_INVALID_DATA;

		addToContainList( obj );
		if ( isEnclosingContainerFor( obj ) )
			addOrRemoveObjFromWorld( obj, FALSE );
		obj->friend_setContainedBy( us );
	}
	m_xferContainIDList.clear();
}
