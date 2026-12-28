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
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"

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
		{ "RA3PassengerData",               []( INI *ini, void *instance, void *, const void * )		// a bone, MaxPassengers, the Filter
			{
				const AsciiString bone = ini->getNextToken();
				const Int most = INI::scanInt( ini->getNextToken() );
				AsciiString filter;
				for ( const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull() )
				{
					filter.concat( token );
					filter.concat( ' ' );
				}
				static_cast<RA3OpenContainModuleData *>( instance )->addSeats( bone.str(), most, filter.str() );
			}, nullptr, 0 },
		{ "SlingBone",                      INI::parseAsciiString,         nullptr, offsetof( RA3OpenContainModuleData, m_slingBone ) },
		{ "RA3SlingBone",                   INI::parseAsciiString,         nullptr, offsetof( RA3OpenContainModuleData, m_slingBone ) },
		{ "SlingMax",                       INI::parseInt,                 nullptr, offsetof( RA3OpenContainModuleData, m_slingMax ) },
		{ "RA3SlingMax",                    INI::parseInt,                 nullptr, offsetof( RA3OpenContainModuleData, m_slingMax ) },
		{ "SlingFilter",                    parseRA3PassengerFilter,       nullptr, offsetof( RA3OpenContainModuleData, m_slingFilter ) },
		{ "RA3SlingFilter",                 parseRA3PassengerFilter,       nullptr, offsetof( RA3OpenContainModuleData, m_slingFilter ) },
		{ "KWUpgradeOnContain",             CC3KWContainExtensions::parseUpgradeContainerOnContain, nullptr, offsetof( RA3OpenContainModuleData, m_kwUpgradeOnContain ) },
		{ "KWUpgradeOnContainFilter",       CC3KWContainExtensions::parseUpgradeContainerOnContainFilter, nullptr, offsetof( RA3OpenContainModuleData, m_kwUpgradeOnContain ) },
		{ "KWOpenContainUpgradeOverride",   CC3KWContainExtensions::parseOpenContainUpgradeOverride, nullptr, offsetof( RA3OpenContainModuleData, m_kwOpenContainOverride ) },
		{ "ModelConditionsWhenNotEmpty",    ModelConditionFlags::parseFromINI, nullptr, offsetof( RA3OpenContainModuleData, m_kwModelConditionsNotEmpty ) },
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
/*static*/ Bool RA3OpenContain::stepsOn() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_STEPS_OLD" ) ); }
/*static*/ Bool RA3OpenContain::whoOn() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_WHO_OLD" ) ); }
/*static*/ Bool RA3OpenContain::seatsOn() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_PASSENGER_SEATS_OLD" ) ); }
/*static*/ Bool RA3OpenContain::exitOn() { return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_EXIT_OLD" ) ); }

namespace
{
void hear( const AudioEventRTS *sound, const Object *from )
{
	AudioEventRTS event = *sound;
	event.setObjectID( from->getID() );
	TheAudio->addAudioEvent( &event );
}

/// (745940, E1, without its stop) there at once, not gone there
void putAt( Object *obj, const Coord3D *at )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	obj->setPosition( at );
	RA3ObjectExtension::savePose( obj, now );
	RA3ObjectExtension::savePose( obj, now );
	RA3AttachUpdate::placedAtOnce( obj );
}

/// (AptRenderItem_Op_582890) who is in it now: a rider's way out changes the list under a loop
std::vector<Object *> copyOf( const ContainedItemsList &riders )
{
	return std::vector<Object *>( riders.begin(), riders.end() );
}
}

//-------------------------------------------------------------------------------------------------
/** (794B60, E1) */
RA3OpenContain::RA3OpenContain( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_containListSize( 0 ), m_stealthUnitsContained( 0 ), m_whichExitPath( 1 ), m_doorCloseCountdown( 0 ),
	m_playerEnteredMask( 0 ), m_lastUnloadSoundFrame( 0 ), m_lastLoadSoundFrame( 0 ),
	m_firePointStart( -1 ), m_firePointNext( 0 ), m_firePointSize( 0 ), m_noFirePointsInArt( FALSE ),
	m_rallyPointExists( FALSE ), m_loadSoundsEnabled( TRUE ),
	m_passengerAllowedToFire( getRA3OpenContainModuleData()->m_passengersAllowedToFire )
{
	m_conditionState.clear();
	m_rallyPoint.zero();
	for ( Matrix3D &point : m_firePoints )
		point.Make_Identity();
}

//-------------------------------------------------------------------------------------------------
/** (782940, E1) whoever is left in it goes with it (onDelete has let them all out: 767AD0) */
RA3OpenContain::~RA3OpenContain()
{
	DEBUG_ASSERTCRASH( m_containList.empty() && m_xferContainIDList.empty(),
		( "RA3OpenContain %s: there is somebody in it still", getObject()->getTemplate()->getName().str() ) );
	m_containList.clear();
}

//-------------------------------------------------------------------------------------------------
Int RA3OpenContain::getContainMax() const
{
	return getRA3OpenContainModuleData()->m_containMax;		// (6E3F90)
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3OpenContain::getContainCount() const
{
	return CC3KWContainExtensions::effectiveContainCount( m_containListSize, m_kwUpgradesGranted );
}

//-------------------------------------------------------------------------------------------------
/** (6D69A0, E1) */
void RA3OpenContain::containReactToTransformChange()
{
	redeployOccupants();
}

//-------------------------------------------------------------------------------------------------
/** (7A56B0, E1) nobody has gone in this frame yet; what the model shows; the door shuts; who wanted in and is gone. Not here: one it is
	* told to let go of later (6E8910, 767910: nobody calls it), KillIfEmptyTime (no data has it) */
UpdateSleepTime RA3OpenContain::update()
{
	m_playerEnteredMask = 0;
	monitorConditionChanges();
	if ( m_doorCloseCountdown != 0 && --m_doorCloseCountdown == 0 )
		getObject()->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_OPENING, MODELCONDITION_DOOR_1_CLOSING );
	if ( !m_objectEnterExitInfo.empty() )
		pruneDeadWanters();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (491EA4, 4C4672, E2: the data is cleared before it is read) not written: no status at all, so its riders are seen and do not attack.
	* GGC_RA3_NO_CONTAINED_STATUS_OLD=1: nullptr, they are hidden. Command & Conquer 3's data has no such field: nullptr */
const std::vector<AsciiString> *RA3OpenContain::getStatusOfContained() const
{
	const RA3OpenContainModuleData *d = getRA3OpenContainModuleData();
	const std::vector<AsciiString> *base =
		d->m_hasStatusOfContained || RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_NO_CONTAINED_STATUS_OLD" ) ) ?
		&d->m_statusOfContained : nullptr;
	return CC3KWContainExtensions::resolveStatusOfContained( getObject(), d->m_kwOpenContainOverride, base );
}

//-------------------------------------------------------------------------------------------------
Bool RA3OpenContain::hasStatusOfContained( const char *name ) const
{
	const std::vector<AsciiString> *statuses = getStatusOfContained();
	if ( statuses != nullptr )
		for ( const AsciiString &status : *statuses )
			if ( status.compare( name ) == 0 )
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (6E8CA0) ENCLOSED of ObjectStatusOfContained: they are not seen. A container without the data hides them */
Bool RA3OpenContain::hidesRider( const Object *rider ) const
{
	if ( seatsOn() && getStatusOfContained() != nullptr )
		return hasStatusOfContained( "ENCLOSED" );
	return !isSlingRider( rider );
}

//-------------------------------------------------------------------------------------------------
/** ENCLOSED, and MASKED, the engine's name for one that cannot be aimed at */
void RA3OpenContain::setEnclosed( Object *rider, Bool on )
{
	RA3WeaponStatuses::set( rider, "ENCLOSED", on );
	rider->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_MASKED ), on );
}

//-------------------------------------------------------------------------------------------------
/** ObjectStatusWhileContaining, CONTAINER_OCCUPIED unless the data says otherwise */
void RA3OpenContain::setOccupied( Bool on )
{
	Object *us = getObject();
	const std::vector<AsciiString> &whileContaining = getRA3OpenContainModuleData()->m_statusWhileContaining;
	if ( whileContaining.empty() || !RA3WeaponStatuses::engineStatuses() )
		RA3WeaponStatuses::set( us, "CONTAINER_OCCUPIED", on );
	else
		for ( const AsciiString &status : whileContaining )
			RA3WeaponStatuses::set( us, status.str(), on );
}

//-------------------------------------------------------------------------------------------------
/** (750E80, E1) seen again, where the container is; or out of its group, not found and not seen. With a container that hides them those in
	* it too. It is not NOT_IN_WORLD: that is the chronosphere's and the stores' (75D0B0: 76F8F0, 779300, 7CAA70) */
void RA3OpenContain::showInWorld( Object *rider, Bool show )
{
	if ( show )
	{
		putAt( rider, getObject()->getPosition() );
		if ( rider->friend_getPartitionData() == nullptr )
			ThePartitionManager->registerObject( rider );
	}
	else
	{
		rider->leaveGroup();
		ThePartitionManager->unRegisterObject( rider );
	}
	if ( Drawable *draw = rider->getDrawable() )
		draw->setDrawableHidden( !show );
	const ContainModuleInterface *his = rider->getContain();
	if ( his != nullptr && his->getContainedItemsList() != nullptr && ( getStatusOfContained() == nullptr || hasStatusOfContained( "ENCLOSED" ) ) )
		for ( Object *inside : copyOf( *his->getContainedItemsList() ) )
			showInWorld( inside, show );
}

//-------------------------------------------------------------------------------------------------
/** (7083D0, E1) on the pathfinder's map or off it, and those in it */
void RA3OpenContain::setInPathfindMap( Object *rider, Bool in )
{
	if ( in )
		TheAI->pathfinder()->addObjectToPathfindMap( rider );
	else
		TheAI->pathfinder()->removeObjectFromPathfindMap( rider );
	const ContainModuleInterface *his = rider->getContain();
	if ( his != nullptr && his->getContainedItemsList() != nullptr )
		for ( Object *inside : copyOf( *his->getContainedItemsList() ) )
			setInPathfindMap( inside, in );
}

//-------------------------------------------------------------------------------------------------
/** (7B4B40, E1) unless it is in something: on the list; the listener's upgrade; the container's statuses; whose it is; onContaining; the
	* seats; its own statuses (745030); the sound; not seen, when they are not; off the pathfinder's map */
void RA3OpenContain::addToContain( Object *rider )
{
	if ( rider && RA3AttachUpdate::trapKeepsOut( getObject(), rider ) )		// (Command & Conquer 3's booby trap)
		return;
	if ( !stepsOn() )
	{
		addToContainOld( rider );
		return;
	}
	if ( rider == nullptr || rider->getContainedBy() != nullptr )
		return;
	Object *us = getObject();
	const Bool wasSelected = rider->getDrawable() != nullptr && rider->getDrawable()->isSelected();
	addToContainList( rider );
	const RA3OpenContainModuleData *kwData = getRA3OpenContainModuleData();
	CC3KWContainExtensions::onContainAddedModelConditions( us, kwData->m_kwModelConditionsNotEmpty );
	CC3KWContainExtensions::grantUpgradeContainerOnContain( us, kwData->m_kwUpgradeOnContain, getContainMax(), m_kwUpgradesGranted, rider );
	CC3KWContainExtensions::syncRiderContainedStatuses( us, rider, getStatusOfContained(), TRUE );
	RA3SecondaryObjectListenerModule::notifyPassengerChanged( us, rider, TRUE, m_containList );
	setOccupied( TRUE );
	m_playerEnteredMask = rider->getControllingPlayer()->getPlayerMask();
	onContaining( rider, wasSelected );
	redeployOccupants();
	rider->onContainedBy( us );
	doLoadSound();
	if ( hidesRider( rider ) )
		showInWorld( rider, FALSE );
	setInPathfindMap( rider, FALSE );
}

//-------------------------------------------------------------------------------------------------
/** (708610, E1) */
Bool RA3OpenContain::isContained( const Object *obj ) const
{
	if ( !stepsOn() )
		return obj->getContainedBy() == getObject();
	return std::find( m_containList.begin(), m_containList.end(), obj ) != m_containList.end();
}

//-------------------------------------------------------------------------------------------------
/** (7341A0, E1) */
void RA3OpenContain::addToContainList( Object *rider )
{
	m_containList.push_back( rider );
	++m_containListSize;
	if ( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
		++m_stealthUnitsContained;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3OpenContain::getHeroUnitsContained() const
{
	UnsignedInt heroes = 0;
	for ( const Object *rider : m_containList )
		heroes += rider->isKindOf( KINDOF_HERO ) ? 1 : 0;
	return heroes;
}

//-------------------------------------------------------------------------------------------------
/** (794D90, E1 + E2) one that is in it: it may attack again (NO_ATTACK, 5, off: 794DAB; what 7B4CD0 put on it for want of a seat); the listener's
	* upgrade, then out; the last one takes the container's statuses with it. Whether it is seen on its way out (exposeStealthUnits) is asked by
	* nothing in there. (removeAllContained, 767A80, does not come here: the original's own.) GGC_RA3_OUT_NO_ATTACK_OLD=1: NO_ATTACK stays on it */
void RA3OpenContain::removeFromContain( Object *rider, Bool exposeStealthUnits )
{
	if ( !stepsOn() )
	{
		removeFromContainOld( rider, exposeStealthUnits );
		return;
	}
	if ( rider == nullptr || !isContained( rider ) )
		return;
	if ( RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_OUT_NO_ATTACK_OLD" ) ) )
		RA3WeaponStatuses::set( rider, "NO_ATTACK", FALSE );
	RA3SecondaryObjectListenerModule::notifyPassengerChanged( getObject(), rider, FALSE, m_containList );
	letGo( rider );
	if ( getContainCount() == 0 )
		setOccupied( FALSE );
}

//-------------------------------------------------------------------------------------------------
/** (750FC0, E1) off the list; seen again, where the container is; on the pathfinder's map; on the container's layer unless it is dead; the
	* sound; onRemoving; 745160 */
void RA3OpenContain::letGo( Object *rider )
{
	Object *us = getObject();
	if ( RA3WeaponStatuses::isOn( rider, "PORTER_TAGGED" ) )
		RA3WeaponStatuses::set( us, "PORTER_TAGGED", FALSE );
	const size_t before = m_containList.size();
	m_containList.remove( rider );		// (71F480)
	m_containListSize -= (UnsignedInt)( before - m_containList.size() );
	const RA3OpenContainModuleData *kwData = getRA3OpenContainModuleData();
	CC3KWContainExtensions::syncRiderContainedStatuses( us, rider, getStatusOfContained(), FALSE );
	CC3KWContainExtensions::onContainRemovedModelConditions( us, getContainCount(), kwData->m_kwModelConditionsNotEmpty );
	if ( rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
		--m_stealthUnitsContained;
	RA3WeaponStatuses::set( rider, "TAGGED", FALSE );
	if ( RA3WeaponStatuses::isOn( rider, "ENCLOSED" ) || hidesRider( rider ) )
	{
		setEnclosed( rider, FALSE );
		showInWorld( rider, TRUE );
	}
	setInPathfindMap( rider, TRUE );
	if ( !rider->isEffectivelyDead() )
		rider->setLayer( us->getLayer() );
	doUnloadSound();
	onRemoving( rider );
	rider->onRemovedFrom( us );
}

//-------------------------------------------------------------------------------------------------
/** (767A80, E1) the first one out till there is none. (The container's statuses stay: the original's own) */
void RA3OpenContain::removeAllContained( Bool exposeStealthUnits )
{
	while ( !m_containList.empty() )
	{
		if ( stepsOn() )
			letGo( m_containList.front() );
		else
			removeFromContainViaIteratorOld( m_containList.begin(), exposeStealthUnits );
	}
}

//-------------------------------------------------------------------------------------------------
/** (6D69B0, E1) EnterSound, once a frame */
void RA3OpenContain::doLoadSound()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( !m_loadSoundsEnabled || now == m_lastLoadSoundFrame )
		return;
	hear( &getRA3OpenContainModuleData()->m_enterSound, getObject() );
	m_lastLoadSoundFrame = now;
}

//-------------------------------------------------------------------------------------------------
/** (6D6A30, E1) ExitSound, once a frame */
void RA3OpenContain::doUnloadSound()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( now == m_lastUnloadSoundFrame )
		return;
	hear( &getRA3OpenContainModuleData()->m_exitSound, getObject() );
	m_lastUnloadSoundFrame = now;
}

//-------------------------------------------------------------------------------------------------
/** (708490, E1) from the first or (flag 8) the last; the next one is known before this one is shown */
void RA3OpenContain::iterateContained( ContainIterateFunc func, void *userData, Bool reverse )
{
	if ( reverse )
		for ( ContainedItemsList::reverse_iterator next = m_containList.rbegin(); next != m_containList.rend(); )
			func( *next++, userData );
	else
		for ( ContainedItemsList::iterator next = m_containList.begin(); next != m_containList.end(); )
			func( *next++, userData );
}

//-------------------------------------------------------------------------------------------------
/** (708770, E1) the nearest on the ground plane, the first of equals */
Object *RA3OpenContain::getClosestRider( const Coord3D *pos )
{
	Object *nearest = nullptr;
	Real least = 0.0f;
	for ( Object *rider : m_containList )
	{
		if ( rider == nullptr )
			continue;
		const Real away = sqr( pos->x - rider->getPosition()->x ) + sqr( pos->y - rider->getPosition()->y );
		if ( nearest == nullptr || least > away )
		{
			nearest = rider;
			least = away;
		}
	}
	return nearest;
}

//-------------------------------------------------------------------------------------------------
/** (751130, E1) from a container that has died to a place around it: any way when they were not seen, else the way it sat; one to one and a
	* half radii off. One without an AI is there at once. (AI +384, the obstacle it does not mind: the container) */
void RA3OpenContain::scatterAround( Object *rider )
{
	if ( !stepsOn() )
	{
		scatterToNearbyPositionOld( rider );
		return;
	}
	const Object *us = getObject();
	const Coord3D *middle = us->getPosition();
	const Bool hidden = getStatusOfContained() == nullptr || hasStatusOfContained( "ENCLOSED" );
	Real way = GameLogicRandomValueReal( 0.0f, 6.2831855f );
	if ( !hidden )
	{
		const Coord2D to = { rider->getPosition()->x - middle->x, rider->getPosition()->y - middle->y };
		way = to.toAngle();
	}
	const Real radius = us->getGeometryInfo().getBoundingCircleRadius();
	const Real off = GameLogicRandomValueReal( radius, radius * 1.5f );
	Coord3D place;
	place.x = Cos( way ) * off + middle->x;
	place.y = Sin( way ) * off + middle->y;
	place.z = TheTerrainLogic->getLayerHeight( place.x, place.y, us->getLayer() );
	AIUpdateInterface *ai = rider->getAI();
	if ( ai == nullptr )
	{
		rider->setPosition( &place );
		return;
	}
	if ( hidden )
		putAt( rider, middle );
	ai->ignoreObstacle( us );
	{
		const RA3Orders::AsCommand asCommand;	// (751130 -> 787500)
		ai->aiMoveToPosition( &place, CMD_FROM_AI );
	}
}

//-------------------------------------------------------------------------------------------------
/** (7512C0, E1) the container's own sound. Not here: MemberTemplateStatusInfo (no data has it) */
void RA3OpenContain::onContaining( Object *rider, Bool /*wasSelected*/ )
{
	Object *us = getObject();
	if ( m_loadSoundsEnabled && us->getDrawable() != nullptr )
		hear( us->getTemplate()->getSoundEnter(), us );
	if ( !stepsOn() )
		passengersChangedOld( rider, TRUE );
}

//-------------------------------------------------------------------------------------------------
/** (782C30, E1) the container's own sound, the rider's, its seat free. Not here: ModifierToGiveOnExit, MemberTemplateStatusInfo (no data has
	* them) */
void RA3OpenContain::onRemoving( Object *rider )
{
	Object *us = getObject();
	if ( us->getDrawable() != nullptr )
		hear( us->getTemplate()->getSoundExit(), us );
	if ( !stepsOn() )
		passengersChangedOld( rider, FALSE );
	if ( rider == nullptr || rider->getDrawable() == nullptr )
		return;
	hear( rider->getTemplate()->getSoundFalling(), rider );
	if ( hangsUnder( rider ) )
		rider->getDrawable()->setInstanceMatrix( nullptr );		// (51B080: not on its bone any more)
	m_boneOf.erase( rider->getID() );
	m_seatOf.erase( rider->getID() );
}

//-------------------------------------------------------------------------------------------------
/** (6D6BD0, E1) the way its last owner's units went is forgotten. GGC_RA3_CONTAIN_EXIT_OLD=1: not */
void RA3OpenContain::onCapture( Player * /*oldOwner*/, Player * /*newOwner*/ )
{
	if ( exitOn() )
		m_rallyPointExists = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (6E8C60, E1) */
Bool RA3OpenContain::passesDisabledToRiders( DisabledType type ) const
{
	const RA3OpenContainModuleData *d = getRA3OpenContainModuleData();
	return d->m_passDisabilityToRiders && !d->m_ignoreDisabledForRiders.test( type );
}

//-------------------------------------------------------------------------------------------------
/** (751460, E1) one with an AI that is on its way into this: the others' stealthy ones out; if it may go in with the room there is, and is
	* not in it, in it goes. Its state is the garrisoned one at once (572D80, command 82, by whoever gave its last command). Not here: a squad (KindOf
	* HORDE: no data makes one), CollidePickup (all data yes).
	* GGC_RA3_TOUCH_GARRISONED_OLD=1: when its state machine has come to it (7F2430, asked in 15 alone). It walks on till then, inside; and one made IMMOBILE
	* in there (the Sudden Transport's ObjectStatusOfContained) stays on its way for good (813800) */
void RA3OpenContain::onCollide( Object *other, const Coord3D * /*loc*/, const Coord3D * /*normal*/ )
{
	Object *us = getObject();
	AIUpdateInterface *ai = other != nullptr ? other->getAI() : nullptr;
	if ( ai == nullptr || ai->getEnterTarget() != us )
		return;
	if ( us->getContains().size() > 1 && us->getContainFor( other, FALSE ) != this )	// (an engineer's or a spy's way in is a container of ours)
		return;
	if ( !RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_TOUCH_OLD" ) ) )
	{
		onCollideOld( other );
		return;
	}
	turnOutEnemies( other );
	if ( !isValidContainerFor( other, TRUE ) || other->getContainedBy() == us )
		return;
	addToContain( other );
	RA3AIUpdateInterface *its = !other->isDestroyed() && other->getContainedBy() == us ? RA3AIUpdateInterface::of( other ) : nullptr;
	if ( its != nullptr && RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_TOUCH_GARRISONED_OLD" ) ) )
		its->ra3Garrison( its->getLastCommandSource() );
}

//-------------------------------------------------------------------------------------------------
/** (751350, E1) another player's that hide in it (KindOf STEALTH_GARRISON: no unit of Red Alert 3's): seen, and out */
void RA3OpenContain::turnOutEnemies( const Object *other )
{
	for ( Object *rider : copyOf( m_containList ) )
	{
		if ( rider->getControllingPlayer() == other->getControllingPlayer() || !rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
			continue;
		if ( AIUpdateInterface *ai = rider->getAI() )
		{
			RA3WeaponStatuses::markFieldInvisibilityDetected( rider, 0 );		// (4F9A00)
			{
				const RA3Orders::AsCommand asCommand;	// (751350 -> 787500)
				ai->aiExit( getObject(), CMD_FROM_AI );
			}
		}
		else
			removeFromContain( rider, TRUE );
	}
}

//-------------------------------------------------------------------------------------------------
/** (75D230) whoever killed the container has killed its passenger */
/*static*/ void RA3OpenContain::creditKiller( ObjectID killerID, Object *victim )
{
	Object *killer = killerID != INVALID_ID ? TheGameLogic->findObjectByID( killerID ) : nullptr;
	if ( killer != nullptr )
		killer->scoreTheKill( victim );
}

/// (767C70, 7A6410) nobody killed him: still a loss of his player's (84DF90)
/*static*/ void RA3OpenContain::creditKillerOrLoss( ObjectID killer, Object *victim )
{
	if ( TheGameLogic->findObjectByID( killer ) != nullptr )
		creditKiller( killer, victim );
	else if ( victim->getControllingPlayer() != nullptr )
		victim->getControllingPlayer()->getScoreKeeper()->addObjectLost( victim );
}

//-------------------------------------------------------------------------------------------------
/** (767AD0, E1) it is taken off the map: each one out of it first, a living one its last attacker's kill, or, when he is gone, its owner's loss;
	* and off the map with it. GGC_RA3_CONTAIN_LOSS_OLD=1: no loss. GGC_RA3_CONTAIN_DEATH_OLD=1: only off the map */
void RA3OpenContain::onDelete()
{
	const Bool out = RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_DEATH_OLD" ) );
	const BodyModuleInterface *body = getObject()->getBodyModule();
	const DamageInfo *last = body != nullptr ? body->getLastDamageInfo() : nullptr;
	for ( Object *rider : copyOf( m_containList ) )
	{
		if ( out && !rider->isDestroyed() )
		{
			removeFromContain( rider, TRUE );
			if ( !rider->isEffectivelyDead() && last != nullptr )
			{
				// (72F700 E1 + E2: a body has its record from the start, there as here: one that was never hit is nobody's kill, so a loss)
				if ( RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_LOSS_OLD" ) ) )
					creditKillerOrLoss( last->in.m_sourceID, rider );
				else
					creditKiller( last->in.m_sourceID, rider );
			}
		}
		TheGameLogic->destroyObject( rider );
	}
}

//-------------------------------------------------------------------------------------------------
/** (767C70, E1) by a blow of 9999 (after the armour) or more those in it are gone with it, unseen, the attacker's kills. Else: hurt or killed by
	* what the data says (7B5420); those who may not get out here are killed; the others out. Not here: EjectPassengersOnDeath (all data yes) */
void RA3OpenContain::onDie( const DamageInfo *damageInfo )
{
	const RA3OpenContainModuleData *d = getRA3OpenContainModuleData();
	if ( !d->m_dieMuxData.isDieApplicable( getObject(), damageInfo ) )		// (734E00)
		return;
	if ( !RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_DEATH_OLD" ) ) )
	{
		onDieOld();
		return;
	}
	const ObjectID killer = damageInfo != nullptr ? damageInfo->in.m_sourceID : INVALID_ID;
	if ( damageInfo == nullptr || damageInfo->out.m_actualDamageDealt < 9999.0f )
	{
		if ( d->m_damagePercentageToUnits > 0.0f || d->m_killPassengersOnDeath )
			killPassengers();
		killRidersWhoAreNotFreeToExit( killer );
		removeAllContained( FALSE );
		return;
	}
	for ( Object *rider : copyOf( m_containList ) )
	{
		if ( rider == nullptr )
			continue;
		if ( Drawable *draw = rider->getDrawable() )
			draw->setDrawableHidden( TRUE );
		creditKillerOrLoss( killer, rider );
		TheGameLogic->destroyObject( rider );
	}
}

//-------------------------------------------------------------------------------------------------
/** (7B5420, E1) */
void RA3OpenContain::killPassengers()
{
	for ( Object *rider : copyOf( m_containList ) )
		if ( isContained( rider ) )		// (one that dies in it is out at once: 79ECB0)
			killPassenger( rider );
}

//-------------------------------------------------------------------------------------------------
/** (7A5810, E1) KillPassengersOnDeath: out, thrown the way it faces at 2.5 to 5 a frame and as much up, killed, the kill of whoever hurt the
	* container last. Else DamagePercentToUnits of its health, burnt; all of it: killed. Not here: a KindOf ROCK, gone unseen (none goes in one) */
void RA3OpenContain::killPassenger( Object *rider )
{
	Object *us = getObject();
	const RA3OpenContainModuleData *d = getRA3OpenContainModuleData();
	if ( d->m_killPassengersOnDeath )
	{
		removeFromContain( rider, FALSE );
		if ( RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of( rider ) )
		{
			const Vector3 front = rider->getTransformMatrix()->Get_X_Vector();
			const Real speed = GameLogicRandomValueReal( 2.5f, 5.0f );
			Coord3D v;
			v.x = front.X * speed;
			v.y = front.Y * speed;
			v.z = speed;
			physics->ra3LaunchWithVelocity( v, nullptr, nullptr, FALSE );
		}
		rider->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
		const DamageInfo *last = us->getBodyModule() != nullptr ? us->getBodyModule()->getLastDamageInfo() : nullptr;
		if ( last != nullptr )
			creditKiller( last->in.m_sourceID, rider );
		return;
	}
	DamageInfo hurt;
	hurt.in.m_damageType = DAMAGE_UNRESISTABLE;
	hurt.in.m_deathType = DEATH_BURNED;
	hurt.in.m_sourceID = us->getID();
	hurt.in.m_amount = rider->getBodyModule()->getMaxHealth() * d->m_damagePercentageToUnits;
	rider->attemptDamage( &hurt );
	if ( !rider->isEffectivelyDead() && d->m_damagePercentageToUnits == 1.0f )
		rider->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
}

//-------------------------------------------------------------------------------------------------
/** (745940, E1) there at once: no way it came from; what it is at with an ability is called off (727AC0); no order, no path.
	* GGC_RA3_PLACED_CALLS_OFF_OLD=1: its ability goes on. Last (7457F0) who else hears of it: RA3AttachUpdate::placedAtOnce */
void RA3OpenContain::placeAt( Object *obj, const Coord3D &at )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	obj->setPosition( &at );
	RA3ObjectExtension::savePose( obj, now );
	RA3ObjectExtension::savePose( obj, now );
	const Bool callsOff = RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_PLACED_CALLS_OFF_OLD" ) );
	if ( callsOff )
	{
		RA3SpecialAbilityUpdate::ra3CancelForFreeze( obj );
		RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze( obj );
	}
	if ( AIUpdateInterface *ai = obj->getAIUpdateInterface() )
	{
		if ( callsOff )
			RA3WeaponStatuses::set( obj, "IS_LEAVING_FACTORY", FALSE );
		{
			const RA3Orders::AsCommand asCommand;	// (745940 -> 787500)
			ai->aiIdle( CMD_FROM_AI );
		}
		ai->destroyPath();
	}
	RA3AttachUpdate::placedAtOnce( obj );
}

//-------------------------------------------------------------------------------------------------
/** USER_PARALYZED (disabled type 1): a freeze's, or what stands for it here */
/*static*/ Bool RA3OpenContain::isParalyzed( const Object *obj )
{
	return RA3ObjectExtension::isUserParalyzed( obj ) || RA3WeaponStatuses::isOn( obj, "USER_PARALYZED" );
}

//-------------------------------------------------------------------------------------------------
/** (708530, E1) an ally's, a neutral's, an enemy's, as the data says; the owner's own by AllowOwnPlayerInsideOverride too */
Bool RA3OpenContain::passengerRelationshipAllowed( const Object *obj ) const
{
	const RA3OpenContainModuleData *d = getRA3OpenContainModuleData();
	const Object *us = getObject();
	switch ( obj->getRelationship( us ) )
	{
		case ENEMIES:
			return d->m_allowEnemiesInside;
		case NEUTRAL:
			return d->m_allowNeutralInside;
		case ALLIES:
			return ( obj->getControllingPlayer() == us->getControllingPlayer() && d->m_allowOwnPlayerInside ) || d->m_allowAlliesInside;
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/** (6E8BE0, E1) the first PassengerData with a MaxPassengers whose Filter takes it has less than that in */
Bool RA3OpenContain::hasSeatFor( const Object *obj ) const
{
	for ( const RA3OpenContainModuleData::Seats &seats : getRA3OpenContainModuleData()->m_seats )
	{
		if ( seats.most == 0 || !seats.filter.matches( obj, nullptr ) )
			continue;
		Int taken = 0;
		for ( const Object *rider : m_containList )		// (708350)
			if ( seats.filter.matches( rider, getObject() ) )
				++taken;
		return taken < seats.most;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (71F570, E1) the container is not frozen, nor made by the chronosphere (CLONED), nor one to be entered only on its airfield and away from it;
	* the one that asks is there and has not changed sides for a time; PassengerFilter takes it; both are in one hive or out of any. With
	* room asked for: whose it is (one that CAN_ENTER_ANYTHING need not care), and MaxPassengers. Not here: Enabled (all data yes); a KindOf
	* COMBO_HORDE, CHUNK_VENDOR or ROCK_VENDOR (none is made). GGC_RA3_CONTAIN_WHO_OLD=1: as before */
Bool RA3OpenContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if ( !whoOn() )
		return isValidContainerForOld( obj, checkCapacity );
	const Object *us = getObject();
	if ( obj == nullptr || isParalyzed( us ) || obj->isDestroyed() || RA3WeaponStatuses::isOn( obj, "TEMPORARILY_DEFECTED" ) ||
		RA3WeaponStatuses::isOn( us, "CLONED" ) )
		return FALSE;
	if ( RA3GameObjectTemplate::of( us->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED ) &&
		!RA3WeaponStatuses::isOn( us, "PARKED_AT_AIRFIELD" ) )
		return FALSE;
	const RA3OpenContainModuleData *d = getRA3OpenContainModuleData();
	if ( !d->m_passengerFilter.matches( obj, us ) )
		return FALSE;
	if ( RA3EncloseUpdate::goesByZone() ? RA3EncloseUpdate::inOtherZone( us, obj )		// (78CDE0 -> 6E24C0)
		: RA3EncloseUpdate::encloses( obj ) != RA3EncloseUpdate::encloses( us ) ||
		( RA3EncloseUpdate::encloses( obj ) && RA3EncloseUpdate::domeAt( *obj->getPosition() ) != RA3EncloseUpdate::domeAt( *us->getPosition() ) ) )
		return FALSE;
	return !checkCapacity || RA3WeaponStatuses::isOn( obj, "CAN_ENTER_ANYTHING" ) || ( passengerRelationshipAllowed( obj ) && hasSeatFor( obj ) );
}

//-------------------------------------------------------------------------------------------------
/** (767E60, 768570, E1) DoorOpenTime frames till it shuts */
void RA3OpenContain::openDoor()
{
	m_doorCloseCountdown = getRA3OpenContainModuleData()->m_doorOpenTime;
	if ( m_doorCloseCountdown != 0 )
		getObject()->clearAndSetModelConditionState( MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_1_OPENING );
}

//-------------------------------------------------------------------------------------------------
/** (767E60, 768570, E1) ExitStart and ExitEnd; with more ways out than one the next one's, 01, 02... */
AsciiString RA3OpenContain::nextExitBones( AsciiString &endBone )
{
	const Int ways = getRA3OpenContainModuleData()->m_numberOfExitPaths;
	AsciiString number;
	if ( ways > 1 )
	{
		number.format( "%02d", m_whichExitPath );
		m_whichExitPath = m_whichExitPath % ways + 1;
	}
	AsciiString startBone( "ExitStart" );
	startBone.concat( number );
	endBone.set( "ExitEnd" );
	endBone.concat( number );
	return startBone;
}

//-------------------------------------------------------------------------------------------------
/** (767E60, E1) out by the door: out of it; what leaves something hidden shows; the door open; at the ExitStart bone, turned as the container,
	* on its layer; for a second it runs into nothing; to a free place by the ExitEnd bone and on to where the container sends them, that place
	* its own. Without a way out: where it is. Not here: a SHIP's, a way to the shore (no data gives a ship a TransportContain).
	* GGC_RA3_CONTAIN_DOOR_OLD=1: as before */
void RA3OpenContain::exitObjectViaDoor( Object *exitObj, ExitDoorType /*exitDoor*/ )
{
	if ( !RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_DOOR_OLD" ) ) )
	{
		exitObjectViaDoorOld( exitObj );
		return;
	}
	Object *us = getObject();
	removeFromContain( exitObj, FALSE );
	Bool carrier = FALSE;
	for ( BehaviorModule **module = exitObj->getBehaviorModules(); *module != nullptr; ++module )
		carrier = carrier || ( *module )->getParkingPlaceBehaviorInterface() != nullptr;
	if ( !carrier && RA3Visibility::hiddenFrom( us, nullptr ) )		// (727BC0 with -1)
	{
		exitObj->clearModelConditionState( MODELCONDITION_INVISIBLE_STEALTH );
		RA3WeaponStatuses::set( exitObj, "CAN_ATTACK_WHILE_STEALTHED", FALSE );
	}
	openDoor();
	if ( getRA3OpenContainModuleData()->m_numberOfExitPaths <= 0 )
	{
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		return;
	}
	AsciiString endBone;
	const AsciiString startBone = nextExitBones( endBone );
	Coord3D start, end;
	us->getSingleLogicalBonePosition( startBone.str(), &start, nullptr );
	us->getSingleLogicalBonePosition( endBone.str(), &end, nullptr );
	const Real facing = us->getOrientation();
	exitObj->setPosition( &start );
	exitObj->setOrientation( facing );
	if ( exitObj->getLayer() != us->getLayer() )
		exitObj->setLayer( us->getLayer() );
	TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	AIUpdateInterface *ai = exitObj->getAI();
	if ( ai == nullptr )
		return;
	ai->ignoreObstacleID( exitObj->getID() );		// (itself: so none)
	ai->setIgnoreCollisionTime( LOGICFRAMES_PER_SECOND );
	RA3Pathfinder::get()->ra3PossibleDestination( exitObj, ai->getPathfindLocoProps(), &end );	// (6ACAF0)
	std::vector<Coord3D> path( 2, end );
	if ( m_rallyPointExists )
		path.push_back( m_rallyPoint );
	{
		const RA3Orders::AsCommand asCommand;	// (767E60 -> 787500)
		ai->aiFollowPath( &path, us, CMD_FROM_AI );
	}
	TheAI->pathfinder()->updateGoal( exitObj, &end, TheTerrainLogic->getLayerForDestination( &end ) );
}

//-------------------------------------------------------------------------------------------------
/** (768570, E1) as by the door, but a vehicle that stands idle keeps its place, and the one that comes out goes at once */
void RA3OpenContain::exitObjectInAHurry( Object *exitObj )
{
	if ( !RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_CONTAIN_DOOR_OLD" ) ) )
	{
		exitObjectInAHurryOld( exitObj );
		return;
	}
	Object *us = getObject();
	removeFromContain( exitObj, FALSE );
	openDoor();
	if ( getRA3OpenContainModuleData()->m_numberOfExitPaths <= 0 )
	{
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		return;
	}
	AsciiString endBone;
	const AsciiString startBone = nextExitBones( endBone );
	Coord3D start, end;
	us->getSingleLogicalBonePosition( startBone.str(), &start, nullptr );
	us->getSingleLogicalBonePosition( endBone.str(), &end, nullptr );
	const Real facing = us->getOrientation();
	exitObj->setPosition( &start );
	exitObj->setOrientation( facing );
	if ( exitObj->getLayer() != us->getLayer() )
		exitObj->setLayer( us->getLayer() );
	std::vector<Coord3D> path( 1, end );
	AIUpdateInterface *ai = exitObj->getAI();
	const AIUpdateInterface *ours = us->getAI();
	TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
	if ( ai == nullptr )
		return;
	if ( ours != nullptr && ours->isIdle() && us->isKindOf( KINDOF_VEHICLE ) )
	{
		TheAI->pathfinder()->updatePos( us, us->getPosition() );		// (6B1C90, 6B30A0)
		TheAI->pathfinder()->updateGoal( us, us->getPosition(), TheTerrainLogic->getLayerForDestination( us->getPosition() ) );
	}
	ai->ignoreObstacle( nullptr );
	ai->setIgnoreCollisionTime( LOGICFRAMES_PER_SECOND );
	RA3Pathfinder::get()->ra3PossibleDestination( exitObj, ai->getPathfindLocoProps(), &end );	// (6ACAF0)
	path.push_back( end );
	if ( m_rallyPointExists )
		path.push_back( m_rallyPoint );
	ai->doQuickExit( &path );
	TheAI->pathfinder()->updateGoal( exitObj, &end, TheTerrainLogic->getLayerForDestination( &end ) );
}

//-------------------------------------------------------------------------------------------------
/** (6E8950, E1) not out of phase nor disabled */
Bool RA3OpenContain::canLetOut() const
{
	return !RA3WeaponStatuses::isOn( getObject(), "OUT_OF_PHASE" ) && !getObject()->isDisabled();
}

//-------------------------------------------------------------------------------------------------
/** (751530, E1) CAN_ATTACK of ObjectStatusOfContained; in something itself, that must let its own fire too */
Bool RA3OpenContain::isPassengerAllowedToFire( ObjectID /*id*/ ) const
{
	if ( !m_passengerAllowedToFire )
		return FALSE;
	const Object *holder = getObject()->getContainedBy();
	return holder == nullptr || holder->getContain()->isPassengerAllowedToFire();
}

//-------------------------------------------------------------------------------------------------
/** (6E8A80, E1) its model shows something else: they are seated again */
void RA3OpenContain::monitorConditionChanges()
{
	const Drawable *draw = getObject()->getDrawable();
	if ( draw == nullptr )
		return;
	const ModelConditionFlags shown = draw->getModelConditionFlags();
	if ( shown == m_conditionState )
		return;
	redeployOccupants();
	m_conditionState = shown;
}

//-------------------------------------------------------------------------------------------------
/** (7515B0, E1) a container without the data (an engineer's or a spy's way in): as before */
void RA3OpenContain::redeployOccupants()
{
	if ( seatsOn() && getStatusOfContained() != nullptr )
		seatRiders();
	else
		redeployOccupantsOld();
}

//-------------------------------------------------------------------------------------------------
void RA3OpenContainModuleData::addSeats( const char *bone, Int most, const char *filter )
{
	m_seats.emplace_back();
	m_seats.back().bone = bone;
	m_seats.back().most = most;
	m_seats.back().filter.parseString( filter );
}

//-------------------------------------------------------------------------------------------------
/** (6E8AF0, E1) BonePrefix of the first PassengerData whose Filter takes it; none does: ARROW_ */
const AsciiString &RA3OpenContain::seatBoneFor( const Object *rider ) const
{
	static const AsciiString arrow( "ARROW_" );
	for ( const RA3OpenContainModuleData::Seats &seats : getRA3OpenContainModuleData()->m_seats )
		if ( seats.filter.matches( rider, nullptr ) )
			return seats.bone;
	return arrow;
}

//-------------------------------------------------------------------------------------------------
/** (6E8B50 from 7A60B0, E1) PassengerData's SlingUnderBone, the first whose Filter takes it: it is shown hanging from its bone, its own height
	* (985C70) lower. Only the picture: its place is the bone's. GGC_RA3_SLING_OFFSET_OLD=1: shown at the bone, in the helicopter */
Bool RA3OpenContain::hangsUnder( const Object *rider ) const
{
	static const char *old = getenv( "GGC_RA3_SLING_OFFSET_OLD" );
	return RA3ObjectExtension::isNew( old ) && isSlingRider( rider );
}

//-------------------------------------------------------------------------------------------------
/** (7B4CD0, E1) where each of them sits, in the order they went in, a RIDER_IS_PILOT left as it is.
	* - Its bone's name is NONE: no attack, enclosed, not seen, where the container is.
	* - Its seat is kept as long as it is in there: the first of the prefix's bones (32 at most) nobody has. Without numbered bones: the bone of
	*   that very name; without that either: the container's own place, but only the first time (the original's own: after that there is no
	*   seat for it).
	* - No seat left: as with NONE, till there is one. With one: attacks again, when those in it can and are seen.
	* - Without the bones nobody attacks (the player, 12-26: nobody fires out of a transport; the Sudden Transport's data lets them, its CHASSIS is
	*   not in the model). GGC_RA3_TRANSPORT_HOLD_OLD=1: the last one to get in does till it moves (7B4EEA to 7B4FF2, E2: seat 0 the first time)
	* - Those that are seen take the bone's place and facing (ForceOrientationContainer: all data yes), the others its place.
	* A bone's number has a 0 before it in the search, 010 too (the original's own) */
void RA3OpenContain::seatRiders()
{
	Object *us = getObject();
	const Bool hidden = hasStatusOfContained( "ENCLOSED" );
	const Bool attack = hasStatusOfContained( "CAN_ATTACK" );
	const Bool nobodyFires = attack && RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_TRANSPORT_HOLD_OLD" ) );
	enum { MOST_BONES = 32 };
	Matrix3D bones[MOST_BONES];
	AsciiString prefix;
	Bool numbered = TRUE;
	Int count = 0;
	for ( Object *rider : copyOf( m_containList ) )
	{
		if ( RA3WeaponStatuses::isOn( rider, "RIDER_IS_PILOT" ) )
			continue;
		const AsciiString &wanted = seatBoneFor( rider );
		if ( wanted.compare( "NONE" ) == 0 )
		{
			RA3WeaponStatuses::set( rider, "NO_ATTACK", TRUE );		// (734320)
			setEnclosed( rider, TRUE );
			showInWorld( rider, FALSE );
			rider->setPosition( us->getPosition() );
			continue;
		}
		if ( wanted.compare( prefix ) != 0 )
		{
			prefix = wanted;
			count = us->getMultiLogicalBonePosition( prefix.str(), MOST_BONES, nullptr, bones, TRUE );
			if ( count == 0 && us->getSingleLogicalBonePosition( prefix.str(), nullptr, &bones[0] ) )
			{
				count = 1;
				numbered = FALSE;
			}
			else if ( count == 0 )
				bones[0] = *us->getTransformMatrix();
		}
		const ObjectID id = rider->getID();
		AsciiString name;
		Int seat = 0;
		Bool seated = TRUE;
		const std::map<ObjectID, Int>::const_iterator known = m_seatOf.find( id );
		if ( known != m_seatOf.end() )
		{
			seat = known->second;
			seated = seat < count;
		}
		else
		{
			for ( ; seat < count; ++seat )
			{
				name = prefix;
				if ( numbered )
				{
					AsciiString number;
					number.format( "0%d", seat + 1 );
					name.concat( number );
				}
				Bool taken = FALSE;
				for ( const std::pair<const ObjectID, AsciiString> &other : m_boneOf )
					taken = taken || other.second.compare( name ) == 0;
				if ( !taken )
					break;
			}
			seated = count == 0 || seat < count;
			if ( seated )
				m_seatOf[id] = seat;
		}
		Matrix3D place = *us->getTransformMatrix();
		if ( seated )
		{
			if ( count == 0 && nobodyFires )
				RA3WeaponStatuses::set( rider, "NO_ATTACK", TRUE );
			else if ( attack && !hidden )
				RA3WeaponStatuses::set( rider, "NO_ATTACK", FALSE );
			name = prefix;
			if ( numbered )
			{
				AsciiString number;
				number.format( seat < 10 ? "0%d" : "%d", seat + 1 );
				name.concat( number );
			}
			m_boneOf[id] = name;
			place = bones[seat];
			if ( getRA3OpenContainModuleData()->m_passengersInTurret )
				us->getSingleLogicalBonePositionOnTurret( TURRET_MAIN, name.str(), nullptr, &place );
			if ( Drawable *draw = rider->getDrawable() )
			{
				draw->setDrawableHidden( hidden );		// (7A60B0)
				if ( !hidden && hangsUnder( rider ) )
				{
					Matrix3D down( TRUE );
					down.Set_Z_Translation( -rider->getGeometryInfo().getMaxHeightAbovePosition() );
					draw->setInstanceMatrix( &down );
				}
			}
		}
		else
		{
			RA3WeaponStatuses::set( rider, "NO_ATTACK", TRUE );
			setEnclosed( rider, TRUE );
			showInWorld( rider, FALSE );
		}
		if ( hidden )
		{
			const Vector3 at = place.Get_Translation();
			Coord3D point;
			point.set( at.X, at.Y, at.Z );
			rider->setPosition( &point );
		}
		else
			rider->setTransformMatrix( &place );
	}
}

//-------------------------------------------------------------------------------------------------
/** (782DE0, E1) */
void RA3OpenContain::onObjectWantsToEnterOrExit( Object *obj, ObjectEnterExitType wants )
{
	if ( obj == nullptr )
		return;
	if ( wants == WANTS_NEITHER )
		m_objectEnterExitInfo.erase( obj->getID() );
	else
		m_objectEnterExitInfo[obj->getID()] = wants;
}

//-------------------------------------------------------------------------------------------------
/** (734390, E1) those who wanted in or out and are gone or dead */
void RA3OpenContain::pruneDeadWanters()
{
	for ( ObjectEnterExitMap::iterator one = m_objectEnterExitInfo.begin(); one != m_objectEnterExitInfo.end(); )
	{
		const Object *obj = TheGameLogic->findObjectByID( one->first );
		if ( obj == nullptr || obj->isEffectivelyDead() )
			one = m_objectEnterExitInfo.erase( one );
		else
			++one;
	}
}

//-------------------------------------------------------------------------------------------------
/** (7085B0, E1) those that hide in it (KindOf STEALTH_GARRISON) */
void RA3OpenContain::markAllPassengersDetected()
{
	for ( Object *rider : m_containList )
	{
		if ( !rider->isKindOf( KINDOF_STEALTH_GARRISON ) )
			continue;
		if ( CC3Stealth::has( rider ) )
			CC3Stealth::markAsDetected( rider );
		else
			RA3WeaponStatuses::markFieldInvisibilityDetected( rider, 0 );		// (4F9A00)
	}
}

//-------------------------------------------------------------------------------------------------
/** (6D6AD0, E1) it is being sold: who comes out now is not killed for it, and out they go */
void RA3OpenContain::onSelling()
{
	m_diesWithThem = FALSE;
	orderAllPassengersToExit( CMD_FROM_AI, FALSE );
}

//-------------------------------------------------------------------------------------------------
/** (751630, E1) each its own order to go out; a player's order not while the container is disabled. GGC_RA3_CONTAIN_EXIT_OLD=1: then too.
	* (instantly: only GGC_RA3_HELI_EVACUATE28_OLD=1's and Command & Conquer 3's) */
void RA3OpenContain::orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly )
{
	Object *us = getObject();
	if ( commandSource == CMD_FROM_PLAYER && us->isDisabled() && exitOn() )
		return;
	for ( Object *rider : copyOf( *getContainedItemsList() ) )
	{
		AIUpdateInterface *ai = rider->getAI();
		if ( ai == nullptr )
			continue;
		if ( instantly )
			ai->aiExitInstantly( us, commandSource );
		else
			{
				const RA3Orders::AsCommand asCommand;	// (751630 -> 787500)
				ai->aiExit( us, commandSource );
			}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3OpenContain::isWeaponBonusPassedToPassengers() const
{
	return getRA3OpenContainModuleData()->m_weaponBonusPassedToPassengers;
}

WeaponBonusConditionFlags RA3OpenContain::getWeaponBonusPassedToPassengers() const
{
	return getObject()->getWeaponBonusCondition();
}

//-------------------------------------------------------------------------------------------------
/** ENCLOSED: as those in it are by the data; one that has it for want of a seat (7B4CD0). GGC_RA3_PASSENGER_SEATS_OLD=1: always */
Bool RA3OpenContain::isEnclosingContainerFor( const Object *obj ) const
{
	if ( !seatsOn() || getStatusOfContained() == nullptr )
		return TRUE;
	return hasStatusOfContained( "ENCLOSED" ) || ( obj != nullptr && obj->getContainedBy() == getObject() && RA3WeaponStatuses::isOn( obj, "ENCLOSED" ) );
}

//-------------------------------------------------------------------------------------------------
Bool RA3OpenContain::hasObjectsWantingToEnterOrExit() const
{
	return !m_objectEnterExitInfo.empty();		// (6E8AE0)
}

//-------------------------------------------------------------------------------------------------
/** (6D6B50, E1) */
void RA3OpenContain::setRallyPoint( const Coord3D *pos )
{
	m_rallyPoint = *pos;
	m_rallyPointExists = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (6D6B80, E1) */
const Coord3D *RA3OpenContain::getRallyPoint() const
{
	return m_rallyPointExists ? &m_rallyPoint : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (71F780, E1) the ExitEnd bone (the first of more than one), else where it is; it always says yes */
Bool RA3OpenContain::getNaturalRallyPoint( Coord3D &rallyPoint, Bool /*offset*/ ) const
{
	const Int ways = getRA3OpenContainModuleData()->m_numberOfExitPaths;
	if ( ways <= 0 )
		rallyPoint = *getObject()->getPosition();
	else
		getObject()->getSingleLogicalBonePosition( ways > 1 ? "ExitEnd01" : "ExitEnd", &rallyPoint, nullptr );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3OpenContain::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

namespace
{
/// a map's size, then its pairs: a number and what one puts after it
template<class MAP, class ONE> void xferMap( Xfer *xfer, MAP &map, ONE one )
{
	UnsignedShort count = (UnsignedShort)map.size();
	xfer->xferUnsignedShort( &count );
	if ( xfer->getXferMode() == XFER_LOAD )
	{
		map.clear();
		for ( UnsignedShort i = 0; i < count; ++i )
		{
			ObjectID id = INVALID_ID;
			typename MAP::mapped_type value = typename MAP::mapped_type();
			xfer->xferObjectID( &id );
			one( value );
			map[id] = value;
		}
		return;
	}
	for ( std::pair<const ObjectID, typename MAP::mapped_type> &pair : map )
	{
		ObjectID id = pair.first;
		xfer->xferObjectID( &id );
		one( pair.second );
	}
}
}

//-------------------------------------------------------------------------------------------------
/** what 7A5AD0 (E1) keeps, in our own file's order: who is in it, the bones and seats, who came this frame, the sounds' frames, the
	* stealthy ones, the door, what the model showed, the way out, who wants in or out.
	* Version Info
	* 2: whether passengers may fire
	* 3: the seats and their bones; whether they die with it */
void RA3OpenContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = ( xfer->getXferMode() != XFER_LOAD && m_kwUpgradesGranted == 0 ) ? 3 : 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferUnsignedInt( &m_containListSize );
	if ( xfer->getXferMode() != XFER_LOAD )
	{
		for ( const Object *rider : m_containList )
		{
			ObjectID id = rider->getID();
			xfer->xferObjectID( &id );
		}
	}
	else
	{
		// (made with the object, before its own came)
		for ( Object *made : copyOf( m_containList ) )
			TheGameLogic->destroyObject( made );
		m_containList.clear();
		for ( UnsignedInt i = 0; i < m_containListSize; ++i )
		{
			ObjectID id = INVALID_ID;
			xfer->xferObjectID( &id );
			m_xferContainIDList.push_back( id );
		}
	}
	xfer->xferPlayerMask( &m_playerEnteredMask );
	xfer->xferUnsignedInt( &m_lastUnloadSoundFrame );
	xfer->xferUnsignedInt( &m_lastLoadSoundFrame );
	xfer->xferUnsignedInt( &m_stealthUnitsContained );
	xfer->xferUnsignedInt( &m_doorCloseCountdown );
	m_conditionState.xfer( xfer );
	xfer->xferUser( &m_firePoints, sizeof( m_firePoints ) );
	xfer->xferInt( &m_firePointStart );
	xfer->xferInt( &m_firePointNext );
	xfer->xferInt( &m_firePointSize );
	xfer->xferBool( &m_noFirePointsInArt );
	xfer->xferCoord3D( &m_rallyPoint );
	xfer->xferBool( &m_rallyPointExists );
	xferMap( xfer, m_objectEnterExitInfo, [xfer]( ObjectEnterExitType &wants ) { xfer->xferUser( &wants, sizeof( wants ) ); } );
	xfer->xferInt( &m_whichExitPath );
	if ( version >= 2 )
		xfer->xferBool( &m_passengerAllowedToFire );
	if ( version >= 3 )
	{
		xferMap( xfer, m_seatOf, [xfer]( Int &seat ) { xfer->xferInt( &seat ); } );
		xferMap( xfer, m_boneOf, [xfer]( AsciiString &bone ) { xfer->xferAsciiString( &bone ); } );
		xfer->xferBool( &m_diesWithThem );
	}
	if ( version >= 4 )
		xfer->xferUnsignedInt( &m_kwUpgradesGranted );
}

//-------------------------------------------------------------------------------------------------
/** (751710, E1) the numbers become objects again, in the same order: on the list, not seen when this container or one around it hides them, off
	* the pathfinder's map, the container theirs. One that is no more is passed over. GGC_RA3_LOAD_NO_RIDER_OLD=1: the save is refused then.
	* GGC_RA3_LOAD_HIDDEN_OLD=1: the ones around it are not asked */
void RA3OpenContain::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	Bool hiddenFurtherOut = FALSE;
	const Object *around = RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_LOAD_HIDDEN_OLD" ) ) ? getObject()->getContainedBy() : nullptr;
	for ( ; around != nullptr && !hiddenFurtherOut; around = around->getContainedBy() )
	{
		const RA3OpenContain *its = dynamic_cast<const RA3OpenContain *>( around->getContain() );
		if ( its == nullptr )
			break;
		hiddenFurtherOut = its->hasStatusOfContained( "ENCLOSED" );
	}
	m_containListSize = 0;
	m_stealthUnitsContained = 0;
	for ( ObjectID id : m_xferContainIDList )
	{
		Object *rider = TheGameLogic->findObjectByID( id );
		if ( rider == nullptr )
		{
			if ( RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_LOAD_NO_RIDER_OLD" ) ) )
				continue;
			throw SC_INVALID_DATA;
		}
		addToContainList( rider );
		if ( !stepsOn() )
		{
			if ( isEnclosingContainerFor( rider ) )
				addOrRemoveObjFromWorldOld( rider, FALSE );
		}
		else
		{
			if ( hidesRider( rider ) || RA3WeaponStatuses::isOn( rider, "ENCLOSED" ) || hiddenFurtherOut )
				showInWorld( rider, FALSE );
			setInPathfindMap( rider, FALSE );
		}
		rider->friend_setContainedBy( getObject() );
	}
	m_xferContainIDList.clear();
}

#include "RA3OpenContainOld.inl"
