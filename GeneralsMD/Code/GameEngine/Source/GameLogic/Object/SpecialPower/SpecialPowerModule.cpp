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

// FILE: SpecialPowerModule.cpp ///////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2002
// Desc:	 Special power module interface
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Science.h"
#include "Common/BitFlagsIO.h"	// OpenCNC (rules 4, E146 12-04) DisabledMaskType::parseFromINI
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/DeletionUpdate.h"
#include "GameLogic/Module/AIUpdate.h"	// (rules 4, G-17) ra3HoldWhileLeaving
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
#include "Common/Upgrade.h"	// (rules 4, E114 11-30: ra3TargetValid)
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/RA3Orders.h"	// OpenCNC (rules 4, E204 12-08, 8f-1: POWER_NUGGET) RA3Orders::aiIdle
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/Module/RA3Superweapons.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/ScriptEngine.h"

#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"

#include <map>
#include <string>



//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SpecialPowerModuleData::SpecialPowerModuleData()
{

	m_specialPowerTemplate = nullptr;
	m_updateModuleStartsAttack = false;
	m_startsPaused = FALSE;
	m_startsReady = FALSE;
	m_scriptedSpecialPowerOnly = FALSE;
	m_ra3ReturnToProducer = FALSE;
	m_ra3RecallUnits = FALSE;
	m_ra3AreaModifierRange = 0.0f;
	m_ra3SelfOpacity = 1.0f;
	m_ra3SelfOpacityTime = 0;
	m_ra3DisabledTypesToIgnore.set( DISABLED_HELD );	// OpenCNC (rules 4, E146 12-04, spec B: the schema's default)

}

/// OpenCNC (rules 4, E146 12-04, PPW-4) an object filter (WeaponObjectFilter's line)
static void ra3ParseFilter( INI *ini, void *, void *store, const void * )
{
	static_cast<WeaponObjectFilter *>( store )->parse( ini );
}

static void ra3ParseCanAffectFilter( INI *ini, void *instance, void *store, const void * )
{
	static_cast<SpecialPowerModuleData *>( instance )->m_ra3HasCanAffectFilter = TRUE;
	static_cast<WeaponObjectFilter *>( store )->parse( ini );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/* static */ void SpecialPowerModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	BehaviorModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate",			INI::parseSpecialPowerTemplate, nullptr, offsetof( SpecialPowerModuleData, m_specialPowerTemplate ) },
		{ "UpdateModuleStartsAttack", INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_updateModuleStartsAttack ) },
		{ "StartsPaused",							INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_startsPaused ) },
		{ "StartsReady",							INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_startsReady ) },
		{ "InitiateSound",						INI::parseAudioEventRTS,				nullptr, offsetof( SpecialPowerModuleData, m_initiateSound ) },
		{ "ScriptedSpecialPowerOnly", INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_scriptedSpecialPowerOnly ) },
		{ "SelfAttributeModifier",		INI::parseAsciiString,					nullptr, offsetof( SpecialPowerModuleData, m_selfAttributeModifier ) },
		{ "RA3ReturnToProducer",			INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_ra3ReturnToProducer ) },
		{ "RA3RecallUnits",						INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_ra3RecallUnits ) },
		{ "RA3AreaModifier",					INI::parseAsciiString,					nullptr, offsetof( SpecialPowerModuleData, m_ra3AreaModifier ) },
		{ "RA3AreaModifierRange",			INI::parseReal,									nullptr, offsetof( SpecialPowerModuleData, m_ra3AreaModifierRange ) },
		{ "RA3AreaModifierAffects",		INI::parseAsciiStringVector,		nullptr, offsetof( SpecialPowerModuleData, m_ra3AreaModifierAffects ) },
		{ "RA3SelfOpacity",						INI::parseReal,									nullptr, offsetof( SpecialPowerModuleData, m_ra3SelfOpacity ) },
		{ "RA3SelfOpacityTime",				INI::parseDurationUnsignedInt,	nullptr, offsetof( SpecialPowerModuleData, m_ra3SelfOpacityTime ) },
		// OpenCNC (rules 4, E146 12-04) the importer's, read only under rules 4
		{ "RA3DisabledTypesToIgnore",	DisabledMaskType::parseFromINI,	nullptr, offsetof( SpecialPowerModuleData, m_ra3DisabledTypesToIgnore ) },
		{ "RA3LeechTrigger",				INI::parseAsciiString,					nullptr, offsetof( SpecialPowerModuleData, m_ra3LeechTrigger ) },
		{ "RA3LeechFrom",					INI::parseAsciiString,					nullptr, offsetof( SpecialPowerModuleData, m_ra3LeechFrom ) },
		{ "RA3AreaModifierFilter",		ra3ParseFilter,									nullptr, offsetof( SpecialPowerModuleData, m_ra3AreaModifierFilter ) },
		{ "RA3IgnoreTemporarilyBusy",	INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_ra3IgnoreTemporarilyBusy ) },
		{ "RA3IdleWhenStartingPower",	INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_ra3IdleWhenStarting ) },	// OpenCNC (rules 4, E204 12-08, 8f-1)
		{ "RA3MaxAircraftToRecall",		INI::parseInt,									nullptr, offsetof( SpecialPowerModuleData, m_ra3MaxAircraftToRecall ) },
		{ "RA3PlayReturnVoice",			INI::parseBool,									nullptr, offsetof( SpecialPowerModuleData, m_ra3PlayReturnVoice ) },
		{ "RA3ObjectFilterDistType",	INI::parseInt,									nullptr, offsetof( SpecialPowerModuleData, m_ra3ObjectFilterDistType ) },
		{ "RA3CanAffectFilter",			ra3ParseCanAffectFilter,						nullptr, offsetof( SpecialPowerModuleData, m_ra3CanAffectFilter ) },
		{ "RA3SetModelCondition",		INI::parseAsciiString,					nullptr, offsetof( SpecialPowerModuleData, m_ra3SetModelCondition ) },
		{ "RA3SetModelConditionTime",	INI::parseDurationUnsignedInt,	nullptr, offsetof( SpecialPowerModuleData, m_ra3SetModelConditionTime ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);

}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SpecialPowerModule::SpecialPowerModule( Thing *thing, const ModuleData *moduleData )
									: BehaviorModule( thing, moduleData )
{

#if RETAIL_COMPATIBLE_CRC
	m_availableOnFrame = 0;
#else
	m_availableOnFrame = 0xFFFFFFFF;
#endif
	m_pausedCount = 0;
	m_pausedOnFrame = 0;
	m_pausedPercent = 0.0f;
	m_ra3ChargeFrames = 0;

	// we won't be able to use the power for X number of frames now

	// if we're pre-built, start counting down
	// OpenCNC (rules 4, E114 11-30, SPT-10 / R43A-6; 720300, E1) a shared timer of Red Alert 3's: its player's entry made now,
	// whatever its construction (ra3SharedSyncOnCreation); not one of them: as before
	if( !ra3SharedSyncOnCreation() && !getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
	{
		//A sharedNSync special only startPowerRecharges when first scienced or when executed,
		//Since a new module with same SPTemplates may construct at any time.
		if ( getSpecialPowerTemplate()->isSharedNSync() == FALSE )
		{
			startPowerRecharge();

			if (startsReady())
				m_availableOnFrame = TheGameLogic->getFrame();
		}
	}
	// WE USED TO DO THE POLL-EVERYBODY-AND-VOTE-ON-WHO-TO-SYNC-TO THING HERE,
	// BUT NO MORE, NOW IT IS HANDLED IN PLAYER

	// Some Special powers need to be activated by an Upgrade, so prevent the timer from going until then
	const SpecialPowerModuleData *md = (const SpecialPowerModuleData *)moduleData;
	if( md->m_startsPaused )
		pauseCountdown( TRUE );

	resolveSpecialPower();

	// Now, if we find that we have just come into being,
	// but there is already a science granted for our shared superweapon,
	// lets make sure TheIngameUI knows about our public timer
	// add this weapon to the UI if it has a public timer for all to see
	if( m_pausedCount == 0 &&
			getSpecialPowerTemplate()->isSharedNSync() == TRUE &&
			getSpecialPowerTemplate()->hasPublicTimer() == TRUE &&
			getObject()->getControllingPlayer() &&
			getObject()->isKindOf( KINDOF_STRUCTURE ) )
	{
		TheInGameUI->addSuperweapon( getObject()->getControllingPlayer()->getPlayerIndex(),
																 getPowerName(),
																 getObject()->getID(),
																 getSpecialPowerModuleData()->m_specialPowerTemplate );
	}


}

//-------------------------------------------------------------------------------------------------
const AudioEventRTS& SpecialPowerModule::getInitiateSound() const
{
	return getSpecialPowerModuleData()->m_initiateSound;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SpecialPowerModule::~SpecialPowerModule()
{

 	if( getSpecialPowerModuleData()->m_specialPowerTemplate->hasPublicTimer() == TRUE &&
			getObject()->getControllingPlayer() )
 		TheInGameUI->removeSuperweapon( getObject()->getControllingPlayer()->getPlayerIndex(),
																		getPowerName(),
																		getObject()->getID(),
																		getSpecialPowerModuleData()->m_specialPowerTemplate );

}

//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::setReadyFrame( UnsignedInt frame )
{
	m_availableOnFrame = frame;
	// OpenCNC (rules 4, E114 11-30, SPT-10) a shared timer of Red Alert 3's (ra3SharedSync): its ready frame is its player's entry
	// (the scenario tool's charge, the scripts)
	if( getSpecialPowerTemplate()->ra3SharedSync() && getObject()->getControllingPlayer() )
		getObject()->getControllingPlayer()->expressSpecialPowerReadyFrame( getSpecialPowerTemplate(), frame );

	//If a script should change the ready frame, we need to update the paused frame. This value isn't
	//used directly to determine if paused or not... it uses m_pausedCount.
	m_pausedOnFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::resolveSpecialPower()
{
	/*

	// if we're pre-built, and not from a command center, and a building register us with the UI
	if( getSpecialPowerModuleData()->m_specialPowerTemplate->hasPublicTimer() == TRUE &&
			TheGameLogic->getFrame() == 0 && getObject()->getControllingPlayer() &&
		  getObject()->isKindOf( KINDOF_COMMANDCENTER ) == FALSE &&
			getObject()->isKindOf( KINDOF_STRUCTURE ) )
	{
		//KM: The KINDOF_STRUCTURE check was made to prevent scripted bombers from registering their
		//    special powers as public timers.
		TheInGameUI->addSuperweapon( getObject()->getControllingPlayer()->getPlayerIndex(),
																 getPowerName(),
																 getObject()->getID(),
																 getSpecialPowerModuleData()->m_specialPowerTemplate );
	}
	*/
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::onSpecialPowerCreation()
{
	// THIS gets called by addScience(), that is, when the General has purchased a new special power,
	// and this module is thus activated.

	// start a power recharge going
	// OpenCNC (rules 4, E114 11-30, SPT-10; 720300 again when it is finished: 845430 keep = 1) a shared timer of Red Alert 3's is
	// not started again here: made when its player has none (ra3SharedSyncOnCreation)
	if( !ra3SharedSyncOnCreation() )
		startPowerRecharge();

	// Dustin wants these special powers to start ready to fire,
	// so here (and only here) we will expressly set them to ready-now.
	if ( getSpecialPowerTemplate()->isSharedNSync())
	{
		Player *player = getObject()->getControllingPlayer();
		if ( player )
		{
			player->expressSpecialPowerReadyFrame( getSpecialPowerTemplate(), TheGameLogic->getFrame() );
			m_availableOnFrame = player->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
		}
	}

	// Some Special powers need to be activated by an Upgrade, so prevent the timer from going until then
	const SpecialPowerModuleData *md = getSpecialPowerModuleData();
	if( md->m_startsPaused )
		pauseCountdown( TRUE );

	// add this weapon to the UI if it has a public timer for all to see
	if( getSpecialPowerModuleData()->m_specialPowerTemplate->hasPublicTimer() == TRUE &&
			getObject()->getControllingPlayer() &&
			getObject()->isKindOf( KINDOF_STRUCTURE ) )
	{
		TheInGameUI->addSuperweapon( getObject()->getControllingPlayer()->getPlayerIndex(),
																 getPowerName(),
																 getObject()->getID(),
																 getSpecialPowerModuleData()->m_specialPowerTemplate );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ScienceType SpecialPowerModule::getRequiredScience() const
{

	return getSpecialPowerModuleData()->m_specialPowerTemplate->getRequiredScience();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
const SpecialPowerTemplate * SpecialPowerModule::getSpecialPowerTemplate() const
{

	return getSpecialPowerModuleData()->m_specialPowerTemplate;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
AsciiString SpecialPowerModule::getPowerName() const
{

	return getSpecialPowerModuleData()->m_specialPowerTemplate->getName();
}

//-------------------------------------------------------------------------------------------------
/** Is this module designed for the power identifier template passed in? */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::isModuleForPower( const SpecialPowerTemplate *specialPowerTemplate ) const
{

	// get the module data
	const SpecialPowerModuleData *modData = getSpecialPowerModuleData();

	//
	// if the special power template defined in the module data matches the template we want
	// to check then we are for it!
	//
	if( modData->m_specialPowerTemplate == specialPowerTemplate )
	{
		//We match templates.
		return TRUE;
	}
	//We don't match templates.
	return FALSE;

}

//-------------------------------------------------------------------------------------------------
/** Is this special power ready to use */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::isReady() const
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	// this is a cheat ... remove this for release!
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return TRUE;
#endif

	const Object* obj = getObject();
	const SpecialPowerModuleData *modData = getSpecialPowerModuleData();

	if ( obj && modData )
	{
		Player *player = getObject()->getControllingPlayer();
		if ( player )
		{
			// OpenCNC (rules 4, E271 12-16, SHARED_SYNC_BUILT: R52B-12) no entry yet (its building not finished, ra3SharedSyncOnCreation):
			// not ready, and none made by the asking (getOrStartSpecialPowerReadyFrame would make one ready now)
			if ( modData->m_specialPowerTemplate->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !player->ra3HasSharedPowerTimer( modData->m_specialPowerTemplate ) )
				return FALSE;
			// (OpenCNC rules 4, E114 11-30, SPT-10) a shared timer of Red Alert 3's: its player's entry, not while paused (its pause
			// is not carried to the entry: STAND-IN, the original's for a shared timer E0)
			if ( modData->m_specialPowerTemplate->ra3SharedSync() )
				return m_pausedCount == 0 && TheGameLogic->getFrame() >= player->getOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate );
			if ( modData->m_specialPowerTemplate->isSharedNSync())
				return (TheGameLogic->getFrame() >= player->getOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate ) );
		}
	}

	return (m_pausedCount == 0) && (TheGameLogic->getFrame() >= m_availableOnFrame);

}

//-------------------------------------------------------------------------------------------------
/** Get the percentage ready a special power is to use
	* 1.0f = ready now
	* 0.5f = 50% ready
	* 0.2f = 20% ready
	* etc ... */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3IsCountdownPaused() const
{
	if (m_pausedCount > 0)
		return TRUE;
	const SpecialPowerTemplate *sp = getSpecialPowerModuleData()->m_specialPowerTemplate;
	const Object *obj = getObject();
	const Player *player = obj ? obj->getControllingPlayer() : nullptr;
	if (sp && sp->ra3SharedSync() && player && ra3SharedPauseOn())
	{
		if (ra3SharedBuiltOn() && !player->ra3HasSharedPowerTimer(sp))
			return TRUE;
		for (const Object *o = TheGameLogic ? TheGameLogic->getFirstObject() : nullptr; o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != player || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			const SpecialPowerModule *m = dynamic_cast<const SpecialPowerModule *>(o->getSpecialPowerModule(sp));
			if (m != nullptr && m->ra3SharedSourceUsable())
				return FALSE;
		}
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Real SpecialPowerModule::getPercentReady() const
{
	if( m_pausedCount > 0 && m_pausedPercent == 1.0f )
	{
			//Don't consider it ready if paused.
		return 0.99999f;
	}

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return 1.0f;
#endif

	// easy case ... is ready
	if( isReady() )
		return 1.0f;

	if( m_pausedCount > 0 )
	{
		return m_pausedPercent;
	}

	// get the module data
	const SpecialPowerModuleData *modData = getSpecialPowerModuleData();

	// sanity
	if( modData->m_specialPowerTemplate == nullptr )
		return 0.0f;

	UnsignedInt readyFrame = m_availableOnFrame;

	//unless
	const Object* obj = getObject();
	if ( obj )
	{
		Player *player = getObject()->getControllingPlayer();
		if ( player )
		{
			// OpenCNC (rules 4, E271 12-16, SHARED_SYNC_BUILT) no entry yet: nothing of its charge, none made by the asking
			if ( modData->m_specialPowerTemplate->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !player->ra3HasSharedPowerTimer( modData->m_specialPowerTemplate ) )
				return 0.0f;
			// (OpenCNC rules 4, E114 11-30, SPT-10) a shared timer of Red Alert 3's: its player's entry
			if ( modData->m_specialPowerTemplate->ra3SharedSync() )
				readyFrame = player->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
			if ( modData->m_specialPowerTemplate->isSharedNSync())
			{
				readyFrame = player->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
			}
		}
	}

	// calculate the percent (OpenCNC (Red Alert 3, R6.10 (4)): of this charge's time, when its attribute modifiers made it
	// another)
	const UnsignedInt chargeFrames = m_ra3ChargeFrames ? m_ra3ChargeFrames : modData->m_specialPowerTemplate->getReloadTime();
	Real percent = 1.0f - ((readyFrame - TheGameLogic->getFrame()) / (Real)chargeFrames);

	return percent;
}

Bool SpecialPowerModule::startsReady() const
{
#if RETAIL_COMPATIBLE_CRC
	// (OpenCNC: Red Alert 3's abilities are ready from the start, AvailableAtStart)
	if (!TheGlobalData->m_ra3Only)
		return false;
#endif

	const SpecialPowerModuleData* modData = getSpecialPowerModuleData();
	return modData->m_startsReady;
}

//-------------------------------------------------------------------------------------------------
// A special power module that is only supposed to be fired via scripts. An example of this
// are the various cargo plane units we have. Scripters can launch specials from them after
// specifying a waypoint path for them to follow them.
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::isScriptOnly() const
{
	const SpecialPowerModuleData *modData = getSpecialPowerModuleData();
	return modData->m_scriptedSpecialPowerOnly;
}


//-------------------------------------------------------------------------------------------------
/** A special power has been used ... start the recharge process by computing the frame
	* we will become fully available on in the future again */
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::startPowerRecharge()
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	// this is a cheat ... remove this for release!
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return;
#endif

	const SpecialPowerModuleData *modData = getSpecialPowerModuleData();

	// sanity
	if( modData->m_specialPowerTemplate == nullptr )
	{
		DEBUG_CRASH(("special power not found"));
		return;
	}

	Object* obj = getObject();
	if (!obj)
		return;

	Player* player = getObject()->getControllingPlayer();

	//Here, we make sure that general specials work as one between command centers
	// only factory type faction buildings should do this, and only with generals powers (in general)
	// but there are no restrictions on the use of SharedNSync on specialPowerTemplates at large
	// OpenCNC (rules 4, E114 11-30, SPT-10 / R43A-6; 6EBBF0 / 6ECDE0 -> 845430 keep = 0, E1) a shared timer of Red Alert 3's
	// (ra3SharedSync): its player's entry reset to now + max(1, its frames), its attribute modifiers not asked
	if ( modData->m_specialPowerTemplate->ra3SharedSync() )
	{
		if (!player)
			return;
		Int frames = ra3ReloadFrames();
		if (modData->m_specialPowerTemplate->ra3RespectRechargeDiscount() && Pathfinder::ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1'))
		{
			Real scale = player->isRA3RedAlert() ? player->getRA3RedAlertModifier(RA3AttributeModifierPool::RECHARGE_TIME) : 1.0f;
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
				scale *= pool->multiplier(RA3AttributeModifierPool::RECHARGE_TIME);
			if (scale != 1.0f)
				frames = (Int)(scale * (Real)frames);
		}
		const UnsignedInt reload = (UnsignedInt)( frames > 1 ? frames : 1 );
		player->expressSpecialPowerReadyFrame( modData->m_specialPowerTemplate, TheGameLogic->getFrame() + reload );
		m_ra3ChargeFrames = reload != modData->m_specialPowerTemplate->getReloadTime() ? reload : 0;
		return;
	}
	if ( modData->m_specialPowerTemplate->isSharedNSync() )
	{
		if (!player)
			return;
		player->resetOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate );
	}
	else
	{
		// set the frame we will be 100% available on now
		UnsignedInt reload = getSpecialPowerTemplate()->getReloadTime();
		// OpenCNC (Red Alert 3): its attribute modifiers' RECHARGE_TIME (R6.10 (4): the Allied high technology's 75%), and
		// (R6.10 (2)) in the red alert a quarter of it (RedAlertEffect RECHARGE_TIME 25%)
		if (TheGlobalData->m_ra3Only)
		{
			Real scale = (player && player->isRA3RedAlert()) ? player->getRA3RedAlertModifier(RA3AttributeModifierPool::RECHARGE_TIME) : 1.0f;
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
				scale *= pool->multiplier(RA3AttributeModifierPool::RECHARGE_TIME);
			if (scale != 1.0f)
				reload = (UnsignedInt)REAL_TO_INT_CEIL(reload * scale);
			// OpenCNC (rules 4, E114 11-30, SPT-9 / R43A-5; 839C50 -> 6EBBF0 -> 83BA20, E1 + E2: fistp under 0xC00) the original's
			// frames: (Int)(its seconds x 15.0f), then, with a scale not 1, max(1, (Int)(scale x frames)), single precision, cut
			// (0.5 s: 7, ours 8; 2 s x 0.75: 22, ours 23); SpecialPowerUpdateModule's family (6ECDE0: no "0 as 1") is not told
			// apart (STAND-IN). GGC_RA3_SP_RELOAD_TRUNC_OLD=1: as before
			if (ra3ReloadTruncOn(modData->m_specialPowerTemplate))
			{
				Int frames = (Int)(modData->m_specialPowerTemplate->getRA3ReloadSeconds() * 15.0f);
				if (scale != 1.0f)
				{
					const Int scaled = (Int)(scale * (Real)frames);
					frames = scaled > 1 ? scaled : 1;
				}
				reload = (UnsignedInt)frames;
			}
			// (how far it is charged: of this time)
			m_ra3ChargeFrames = scale != 1.0f || reload != getSpecialPowerTemplate()->getReloadTime() ? reload : 0;	// (E114: or the original's frames)
		}
		m_availableOnFrame = TheGameLogic->getFrame() + reload;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::initiateIntentToDoSpecialPower( const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions )
{
	Bool valid = false;
	// OpenCNC (rules 4, R40D-6; r41 B sec 3 item 2, E2: the ability machine's state 1 SA_AIApproachTargetState cleans up by
	// 7F6D30) the original's command 85 into 96: a path its unit kept past its move's end goes, unless status 157
	// (AIUpdateInterface::ra3AbilityDropsKeptPath; GGC_RA3_MOVEEND_KEEPPATH_OLD=1: not)
	if( AIUpdateInterface *ra3Ai = getObject()->getAI() )
		ra3Ai->ra3AbilityDropsKeptPath();
	// tell our update modules that we intend to do this special power.
	for( BehaviorModule** u = getObject()->getBehaviorModules(); *u; ++u )
	{
		SpecialPowerUpdateInterface* spu = (*u)->getSpecialPowerUpdateInterface();
		if( spu )
		{
			//Validate that we are calling the correct module!
			if( isModuleForPower( getSpecialPowerModuleData()->m_specialPowerTemplate ) )
			{
				if( spu->doesSpecialPowerUpdatePassScienceTest() )
				{
					if( spu->initiateIntentToDoSpecialPower( getSpecialPowerModuleData()->m_specialPowerTemplate, targetObj, targetPos, way, commandOptions ) )
					{
						//Kris: Aug 2003
						//We have executed the special power, so don't try to execute any more. This logic
						//was changed for multi-level spectres. Before, multiple modules would get launched
						//causing 2 or 3 spectres to be created.
						valid = true;
						break;
					}
				}
			}
		}
	}

#if RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @info we need to leave early if we are in the MissileLauncherBuildingUpdate crash fix codepath
	if (m_availableOnFrame == 0xFFFFFFFF)
	{
		DEBUG_ASSERTCRASH(!valid, ("Using MissileLauncherBuildingUpdate escape path when valid is set to true"));
		return false;
	}
#endif

	getObject()->getControllingPlayer()->getAcademyStats()->recordSpecialPowerUsed( getSpecialPowerModuleData()->m_specialPowerTemplate );

	//If we depend on our update module to trigger the special power, make sure we have the
	//appropriate update module!
	if( !valid && getSpecialPowerModuleData()->m_updateModuleStartsAttack )
	{
		DEBUG_CRASH( ("Object does not contain a special power module to execute.  Did you forget to add it to the object INI?"));
		//DEBUG_CRASH(( "Object does not contain special power module (%s) to execute.  Did you forget to add it to the object INI?",
		//							command->m_specialPower->getName().str() ));
	}

	return valid;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R5.9): whether its owner has what it costs (SpecialPowerTemplate::getRA3Money) */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3CanAfford() const
{
	const Int money = getSpecialPowerModuleData()->m_specialPowerTemplate->getRA3Money();
	if (money >= 0 || !getObject()->getControllingPlayer())
		return TRUE;
	return getObject()->getControllingPlayer()->getMoney()->countMoney() >= (UnsignedInt)-money;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, R10.15; the user's issue 19): a power's TriggerFX (Red Alert 3's special power modules': the Cryo
/// Satellite's frost and snow where it comes down), from the game's data: the module of that power in the object's
/// GameObject (for the player's powers, its spell book's); per object kind and power once. For the eye only
static UnsignedInt ra3TriggerFX(const Object *obj, const SpecialPowerTemplate *sp)
{
	if (!obj || !sp || !TheSageAssetManager)
		return 0;
	static std::map<std::pair<const ThingTemplate *, const SpecialPowerTemplate *>, UnsignedInt> known;
	const auto key = std::make_pair(obj->getTemplate(), sp);
	const auto it = known.find(key);
	if (it != known.end())
		return it->second;
	UnsignedInt fx = 0;
	// the power's instance id: its name as the game's (the engine's has the definitions' prefix), lower case
	std::string name = Sage::stripDefinitionPrefix(sp->getName().str());
	const uint32_t spId = Sage::instanceHash(name.c_str());
	// a reference field's instance id (a module's fields are a Tokenized table: a strong reference is an index into the
	// GameObject's references, a weak one the hash)
	auto refId = [](const Sage::TokenObject &m, const char *field, const char *type) -> uint32_t
	{
		const uint32_t off = m.offset(field);
		if (!off || !m.asset())
			return 0;
		const uint32_t v = m.u32At(off);
		const Sage::Asset &a = *m.asset();
		if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
			return a.refs[v - 1].instanceId;
		return v;
	};
	SageAssetManager *mgr = SageAssetManager::forEngineName(obj->getTemplate()->getName().str());
	Sage::ScopedGame sg(mgr ? mgr->game() : Sage::currentGame());
	const Sage::Asset *go = mgr ? mgr->find("GameObject", Sage::dataObjectName(obj->getTemplate()->getName().str()).c_str()) : nullptr;
	if (go && go->data)
		for (const Sage::TokenObject &m : Sage::TokenObject::root(*go).list("Behaviors"))
			if (refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate") == spId)
			{
				fx = refId(m, "TriggerFX", "FXList");
				if (fx)
					break;
			}
	known[key] = fx;
	fprintf(stderr, "[ra3power] %s's %s: TriggerFX %s (%08x)\n", obj->getTemplate()->getName().str(), sp->getName().str(),
	        !go ? "(no GameObject)" : fx ? "found" : "none", fx);
	return fx;
}

void SpecialPowerModule::triggerSpecialPower( const Coord3D *location )
{
	aboutToDoSpecialPower( location );	// do BEFORE recharge

	// OpenCNC (Red Alert 3, R10.15): its TriggerFX where it goes off. (2026-10-30, test6) turned as the object is, for
	// the nuggets that OrientToObject: the dog's bark (its Offset x 20 in front of the dog) went along the world's x
	// whichever way the dog faced. GGC_RA3_TRIGGERFX_TURN_OLD=1: not turned, as before
	if (TheGlobalData->m_ra3Only && TheRA3FXListPlayer)
		if (const UnsignedInt fx = ra3TriggerFX(getObject(), getSpecialPowerModuleData()->m_specialPowerTemplate))
		{
			const Bool turnOld = GGC_LOGIC_ENV("GGC_RA3_TRIGGERFX_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_TRIGGERFX_TURN_OLD")[0] == '1';
			TheRA3FXListPlayer(fx, location ? location : getObject()->getPosition(), turnOld ? nullptr : getObject()->getTransformMatrix(),
			                   getObject(), nullptr, nullptr);
		}

	// OpenCNC (Red Alert 3, R5.9): what it costs (the spy's bribe)
	const Int money = getSpecialPowerModuleData()->m_specialPowerTemplate->getRA3Money();
	if (money != 0 && getObject()->getControllingPlayer())
	{
		Money *purse = getObject()->getControllingPlayer()->getMoney();
		if (money < 0)
			purse->withdraw((UnsignedInt)-money);
		else
			purse->deposit((UnsignedInt)money);
	}

	// OpenCNC (Red Alert 3, R5.9): its attribute modifier on itself (the Imperial Warrior's banzai, the Tsunami tank's
	// nano armor, the King Oni's charge)
	const AsciiString &selfModifier = getSpecialPowerModuleData()->m_selfAttributeModifier;
	if (selfModifier.isNotEmpty())
		if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(getObject()))
			pool->add(selfModifier);

	// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1: POWER_NUGGET; R46B-17, 76B600 E1) IdleWhenStartingPower (the Burst Drone's attach
	// dummy, its SpecialPowerNugget's power): its AI told to idle as it triggers (54B0A0(.., 2), as the hit reaction's GoIdle); after the
	// self modifier, before the recharge (76B600's order). GGC_RA3_POWER_NUGGET_OLD=1 or not rules 4: not
	if (getSpecialPowerModuleData()->m_ra3IdleWhenStarting && WeaponEffect::ra3PowerNuggetOn())
		if (AIUpdateInterface *ai = getObject()->getAI())
		{
			if (WeaponEffect::ra3NuggetLog())
				fprintf(stderr, "[nugget] frame %u power %s: %s %u told to idle (IdleWhenStartingPower)\n", TheGameLogic->getFrame(),
						getSpecialPowerModuleData()->m_specialPowerTemplate ? getSpecialPowerModuleData()->m_specialPowerTemplate->getName().str() : "?",
						getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID());
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
		}

	// OpenCNC (Red Alert 3, R6.7): its attribute modifier on the objects around where it goes off (the Emperor's Rage on the
	// allies there)
	const SpecialPowerModuleData *md = getSpecialPowerModuleData();

	// OpenCNC (Red Alert 3, 2026-10-31, test5): see-through for a while (TimedOpacityUpdate: the Shinobi's smoke bomb, half
	// for 10 s; the original's f5304-5455, ours stayed solid). Only the look. GGC_RA3_TIMED_OPACITY_OLD=1: not
	const Bool timedOpacityOld = GGC_LOGIC_ENV("GGC_RA3_TIMED_OPACITY_OLD") && GGC_LOGIC_ENV("GGC_RA3_TIMED_OPACITY_OLD")[0] == '1';
	if (md->m_ra3SelfOpacityTime > 0 && !timedOpacityOld)
		if (Drawable *draw = getObject()->getDrawable())
			draw->setRA3TimedOpacity(md->m_ra3SelfOpacity, TheGameLogic->getFrame() + md->m_ra3SelfOpacityTime);
	const char *laserOrdOld = GGC_LOGIC_ENV("GGC_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	const Bool spTimedMcOn = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(laserOrdOld != nullptr && laserOrdOld[0] == '1');
	if (spTimedMcOn && md->m_ra3SetModelConditionTime > 0 && md->m_ra3SetModelCondition.isNotEmpty())
		if (Drawable *draw = getObject()->getDrawable())
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(md->m_ra3SetModelCondition.str());
			if (bit >= 0)
				draw->setRA3TimedModelCondition((ModelConditionFlagType)bit, TheGameLogic->getFrame() + md->m_ra3SetModelConditionTime);
		}

	if (md->m_ra3AreaModifier.isNotEmpty() && md->m_ra3AreaModifierRange > 0.0f)
	{
		// OpenCNC (rules 4, E146 12-04, PPW-4: 7B5A80 -> 737F00, 6EBD90 / 719810, E1; the user's 12-01 test, E3: the enemy's too) the ones its
		// RA3AreaModifierFilter (AttributeModifierAffects) takes that its player sees, any player's, not its own object.
		// GGC_RA3_PP_AREAMOD_FILTER_OLD=1: by the relationships, as before
		const Bool ra3Filter = ra3AreaFilterOn() && md->m_ra3AreaModifierFilter.isSet();
		Bool allies = FALSE, enemies = FALSE, neutral = FALSE;
		for (const AsciiString &a : md->m_ra3AreaModifierAffects)
		{
			allies |= a.compareNoCase("ALLIES") == 0;
			enemies |= a.compareNoCase("ENEMIES") == 0;
			neutral |= a.compareNoCase("NEUTRAL") == 0;
		}
		const Coord3D *at = location ? location : getObject()->getPosition();
		const char *distOld = GGC_LOGIC_ENV("GGC_RA3_SP_FILTER_DISTTYPE_OLD");
		const Bool useDistType = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(distOld && distOld[0] == '1');
		const DistanceCalculationType distType = (useDistType && md->m_ra3ObjectFilterDistType == 1)
			? FROM_BOUNDINGSPHERE_2D : FROM_CENTER_2D;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(at, md->m_ra3AreaModifierRange, distType);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == getObject() || o->isEffectivelyDead())
				continue;
			if (ra3Filter)
			{
				// (719810 / 718650: seen by the owner's player: not one stealthed and not detected; a computer's own that fired lately:
				// STAND-IN, not; a horde's or a container's stealth: not asked)
				if (!md->m_ra3AreaModifierFilter.matches(o, getObject()) ||
					(o->testStatus(OBJECT_STATUS_STEALTHED) && !o->testStatus(OBJECT_STATUS_DETECTED)))
					continue;
				if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(o))
					pool->add(md->m_ra3AreaModifier);
				continue;
			}
			const Relationship r = getObject()->getRelationship(o);
			if ((r == ALLIES && allies) || (r == ENEMIES && enemies) || (r == NEUTRAL && neutral))
				if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(o))
					pool->add(md->m_ra3AreaModifier);
		}
	}

	// OpenCNC (Red Alert 3, R6.6): back to its airfield (an aircraft's button); the airfield calling its aircraft back
	if (getSpecialPowerModuleData()->m_ra3ReturnToProducer)
		if (AIUpdateInterface *ai = getObject()->getAI())
			if (JetAIUpdate *jet = ai->getJetAIUpdate())
				jet->ra3ReturnToBase();
	if (getSpecialPowerModuleData()->m_ra3RecallUnits)
		if (Player *player = getObject()->getControllingPlayer())
		{
			const SpecialPowerModuleData *recallData = getSpecialPowerModuleData();
			const Bool fsmNew = Pathfinder::ra3Rules4Game() &&
				!(GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD") && GGC_LOGIC_ENV("GGC_RAU_AI_FSM_OLD")[0] == '1');
			const char *recallParkOld = GGC_LOGIC_ENV("GGC_RA3_RECALL_PARKABLE_ONLY_OLD");
			const Bool recallParkOnly = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(recallParkOld != nullptr && recallParkOld[0] == '1');
			const ParkingPlaceBehavior *airfieldPPB = nullptr;
			if (recallParkOnly)
				for (BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m)
					if (const ParkingPlaceBehavior *ppb = dynamic_cast<const ParkingPlaceBehavior *>(*m))
					{
						airfieldPPB = ppb;
						break;
					}
			const Bool airfieldValid = !recallParkOnly ||
				(!getObject()->isEffectivelyDead() &&
				 !getObject()->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
				 !getObject()->isDisabled() &&
				 airfieldPPB != nullptr);
			struct RecallCtx
			{
				const Object *airfield;
				const ParkingPlaceBehavior *airfieldPPB;
				Bool recallParkOnly;
				Int maxCount;
				Int recalled;
				Object *firstRecalled;
				static void each(Object *obj, void *userData)
				{
					RecallCtx *ctx = static_cast<RecallCtx *>(userData);
					if (ctx->maxCount > 0 && ctx->recalled >= ctx->maxCount)
						return;
					if (obj->getProducerID() == ctx->airfield->getID() && !obj->isEffectivelyDead())
					{
						if (ctx->recallParkOnly &&
						    (obj->isDisabled() || ctx->airfieldPPB == nullptr || !ctx->airfieldPPB->ra3CanParkObject(obj)))
							return;
						if (AIUpdateInterface *ai = obj->getAI())
							if (JetAIUpdate *jet = ai->getJetAIUpdate())
								if (!jet->ra3ParkedAtAirfield())
								{
									jet->ra3ReturnToBase();
									++ctx->recalled;
									if (ctx->firstRecalled == nullptr)
										ctx->firstRecalled = obj;
								}
					}
				}
			};
			RecallCtx ctx = {
				getObject(),
				airfieldPPB,
				recallParkOnly,
				fsmNew ? recallData->m_ra3MaxAircraftToRecall : 0,
				0,
				nullptr
			};
			if (airfieldValid)
				player->iterateObjects(RecallCtx::each, &ctx);
			if (fsmNew && recallData->m_ra3PlayReturnVoice && ctx.firstRecalled != nullptr)
			{
				const AudioEventRTS *voice = ctx.firstRecalled->getTemplate()->getVoiceEnter();
				if (voice == nullptr || voice->getEventName().isEmpty())
					voice = ctx.firstRecalled->getTemplate()->getVoiceMove();
				if (voice != nullptr && voice->getEventName().isNotEmpty())
				{
					AudioEventRTS ev = *voice;
					ev.setObjectID(ctx.firstRecalled->getID());
					TheAudio->addAudioEvent(&ev);
				}
			}
		}

	createViewObject(location);

	// we won't be able to use the power for X number of frames now
	startPowerRecharge();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::createViewObject( const Coord3D *location )
{
	const SpecialPowerModuleData *modData = getSpecialPowerModuleData();
	const SpecialPowerTemplate *powerTemplate = modData->m_specialPowerTemplate;

	if( modData == nullptr  ||  powerTemplate == nullptr )
		return;

	Real visionRange = powerTemplate->getViewObjectRange();
	UnsignedInt visionDuration = powerTemplate->getViewObjectDuration();

	if( visionRange == 0 || visionDuration == 0 )
		return; // We don't want a view object at all.

	AsciiString objectName = TheGlobalData->m_specialPowerViewObjectName;
	if( objectName.isEmpty() )
		return;

	const ThingTemplate *viewObjectTemplate = TheThingFactory->findTemplate( objectName );
	if( viewObjectTemplate == nullptr )
		return;

	Object *viewObject = TheThingFactory->newObject( viewObjectTemplate, getObject()->getControllingPlayer()->getDefaultTeam() );

	if( viewObject == nullptr )
		return;

	viewObject->setPosition( location );
	viewObject->setShroudClearingRange( visionRange );

	static NameKeyType key_DeletionUpdate = NAMEKEY("DeletionUpdate");
	DeletionUpdate* dup = (DeletionUpdate*)viewObject->findUpdateModule(key_DeletionUpdate);
	if( dup )
	{
		dup->setLifetimeRange( visionDuration, visionDuration );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::markSpecialPowerTriggered( const Coord3D *location )
{
	triggerSpecialPower( location );
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::aboutToDoSpecialPower( const Coord3D *location )
{
	// Tell the scripting engine!
	TheScriptEngine->notifyOfTriggeredSpecialPower(
		getObject()->getControllingPlayer()->getPlayerIndex(),
		getSpecialPowerModuleData()->m_specialPowerTemplate->getName(),
		getObject()->getID());

	// Let EVA do her thing
	SpecialPowerType type = getSpecialPowerModuleData()->m_specialPowerTemplate->getSpecialPowerType();

	Player *localPlayer = rts::getObservedOrLocalPlayer();
	Relationship relationship = localPlayer->getRelationship(getObject()->getTeam());

  // Only play the EVA sounds if this is not the local player, and the local player doesn't consider the
	// person an enemy.
	// Kris: Actually, all players need to hear these warnings.
  // Ian: But now there are different Eva messages depending on who launched
	//if (localPlayer != getObject()->getControllingPlayer() && localPlayer->getRelationship(getObject()->getTeam()) != ENEMIES)
  {
		if( type == SPECIAL_PARTICLE_UPLINK_CANNON || type == SUPW_SPECIAL_PARTICLE_UPLINK_CANNON || type == LAZR_SPECIAL_PARTICLE_UPLINK_CANNON )
    {
      if ( localPlayer == getObject()->getControllingPlayer() )
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Own_ParticleCannon);
      }
      else if (relationship != ENEMIES)
      {
        // Note: counting relationship NEUTRAL as ally. Not sure if this makes a difference???
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Ally_ParticleCannon);
      }
      else
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Enemy_ParticleCannon);
      }
    }
    else if( type == SPECIAL_NEUTRON_MISSILE || type == NUKE_SPECIAL_NEUTRON_MISSILE || type == SUPW_SPECIAL_NEUTRON_MISSILE )
    {
      if ( localPlayer == getObject()->getControllingPlayer() )
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Own_Nuke);
      }
      else if (relationship != ENEMIES)
      {
        // Note: counting relationship NEUTRAL as ally. Not sure if this makes a difference???
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Ally_Nuke);
      }
      else
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Enemy_Nuke);
      }
    }
		else if (type == SPECIAL_SCUD_STORM)
    {
      if ( localPlayer == getObject()->getControllingPlayer() )
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Own_ScudStorm);
      }
      else if (relationship != ENEMIES)
      {
        // Note: counting relationship NEUTRAL as ally. Not sure if this makes a difference???
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Ally_ScudStorm);
      }
      else
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Enemy_ScudStorm);
      }
    }
		else if (type == SPECIAL_GPS_SCRAMBLER || type == SLTH_SPECIAL_GPS_SCRAMBLER )
    {
			// This is Ghetto.  Voices should be ini lines in the special power entry.  You shouldn't have to
			// add to an enum to get a new voice
      if ( localPlayer == getObject()->getControllingPlayer() )
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Own_GPS_Scrambler);
      }
      else if (relationship != ENEMIES)
      {
        // Note: counting relationship NEUTRAL as ally. Not sure if this makes a difference???
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Ally_GPS_Scrambler);
      }
      else
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Enemy_GPS_Scrambler);
      }
    }
		else if (type == SPECIAL_SNEAK_ATTACK)
    {
      if ( localPlayer == getObject()->getControllingPlayer() )
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Own_Sneak_Attack);
      }
      else if (relationship != ENEMIES)
      {
        // Note: counting relationship NEUTRAL as ally. Not sure if this makes a difference???
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Ally_Sneak_Attack);
      }
      else
      {
        TheEva->setShouldPlay(EVA_SuperweaponLaunched_Enemy_Sneak_Attack);
      }
    }
	}

	// OpenCNC (Red Alert 3, R6.8 (2)): its announcements (EvaEventToPlayOnInitiateOwner/Ally/Enemy; EvaEventToPlayOnSuccess,
	// to its owner, here too), by what the local player is to its owner
	if (TheGlobalData->m_ra3Only && TheEva)
	{
		const SpecialPowerTemplate *spt = getSpecialPowerModuleData()->m_specialPowerTemplate;
		const Int toWhom = localPlayer == getObject()->getControllingPlayer() ? 0 : relationship == ALLIES ? 1 : relationship == ENEMIES ? 2 : -1;
		if (spt && toWhom >= 0)
			TheEva->playRA3(spt->getRA3EvaInitiate(toWhom));
		if (spt && toWhom == 0)
			TheEva->playRA3(spt->getRA3EvaSuccess());
	}

	// get module data
	const SpecialPowerModuleData *modData = getSpecialPowerModuleData();

	// play our initiate sound (or situational RA3 named voice, e.g. WhileUnderAttack) if we have one
	AudioEventRTS audioEvent = *modData->m_specialPowerTemplate->getInitiateSound();
	if (TheGlobalData->m_ra3Only)
	{
		const SpecialPowerTemplate *spt = modData->m_specialPowerTemplate;
		const BodyModuleInterface *body = getObject()->getBodyModule();
		const UnsignedInt *lastDmg = body != nullptr ? body->getLastDamageTimestamp() : nullptr;
		const Bool underAttack = lastDmg != nullptr && *lastDmg != 0 && *lastDmg != 0xFFFFFFFFu &&
			TheGameLogic->getFrame() <= *lastDmg + (UnsignedInt)(LOGICFRAMES_PER_SECOND * 5);
		UnsignedInt vh = underAttack ? spt->getRA3VoiceHash(2) : 0u;
		if (!vh)
			vh = spt->getRA3VoiceHash(0);
		if (vh != 0u)
		{
			char key[24];
			snprintf(key, sizeof(key), "Named%08x", (unsigned)vh);
			const AudioEventRTS *named = getObject()->getTemplate()->getPerUnitSound(AsciiString(key));
			if (named != nullptr && !named->getEventName().isEmpty())
				audioEvent = *named;
		}
	}
	audioEvent.setObjectID(getObject()->getID());
	TheAudio->addAudioEvent( &audioEvent );

	// play sound at target location if specified
	if( location )
	{

		AudioEventRTS soundAtLocation = *modData->m_specialPowerTemplate->getInitiateAtTargetSound();
		soundAtLocation.setPosition( location );
		soundAtLocation.setPlayerIndex(getObject()->getControllingPlayer()->getPlayerIndex());
		TheAudio->addAudioEvent( &soundAtLocation );

	}

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E146 12-04, the chrono / protocol package: claude_docs/chronopkg_1204.md) its switches */
//-------------------------------------------------------------------------------------------------
static Bool ra3PpSwitch( const char *v )
{
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}
Bool SpecialPowerModule::ra3DisablePauseOn() { return ra3PpSwitch( GGC_LOGIC_ENV( "GGC_RA3_PP_DISABLEPAUSE_OLD" ) ); }
Bool SpecialPowerModule::ra3LeechOn() { return ra3PpSwitch( GGC_LOGIC_ENV( "GGC_RA3_PP_LEECH_OLD" ) ); }
Bool SpecialPowerModule::ra3AreaFilterOn() { return ra3PpSwitch( GGC_LOGIC_ENV( "GGC_RA3_PP_AREAMOD_FILTER_OLD" ) ); }
/// OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 SP_DISABLED_GATE) see the header
Bool SpecialPowerModule::ra3DisabledGateOn() { return ra3PpSwitch( GGC_LOGIC_ENV( "GGC_RA3_SP_DISABLED_GATE_OLD" ) ); }

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E146 12-04, spec B: 6DD730(1) asks the interface's vt+0x9C, 70AB10, E2) not paused when its object has no
	disabled bit, or one of them is one it ignores (DisabledTypesToIgnore: HELD unless the data says other) */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3PausesFor( const DisabledMaskType &flags ) const
{
	return flags.any() && !TEST_DISABLEDMASK_ANY( flags, getSpecialPowerModuleData()->m_ra3DisabledTypesToIgnore );
}

//-------------------------------------------------------------------------------------------------
UnsignedInt SpecialPowerModule::ra3TotalFrames() const
{
	return m_ra3ChargeFrames ? m_ra3ChargeFrames : getSpecialPowerTemplate()->getReloadTime();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E146 12-04, PPW-1: r45_result_A 3-(a), 70AAA0 -> 6EC980, E1 + E2; t26a_decode 6, E3: rank 1 used at f19457, rank 2
	bought at f19753, ready at f22761) that science bought, its trigger: the lower rank's power (RA3LeechFrom, on its object) charging, not
	a shared timer, neither paused: ready at now + (Int)((float)left / (float)its frames x (float)these frames) (single precision, three
	steps, cut; left not less than its frames: nothing); the lower one's ready frame not later than now: that one. Nothing unless rules 4
	and GGC_RA3_PP_LEECH_OLD not 1 */
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::ra3Leech( ScienceType science )
{
	const SpecialPowerModuleData *md = getSpecialPowerModuleData();
	if( !ra3LeechOn() || md->m_ra3LeechTrigger.isEmpty() || md->m_ra3LeechFrom.isEmpty() || TheScienceStore == nullptr ||
		TheSpecialPowerStore == nullptr )
		return;
	if( TheScienceStore->getScienceFromInternalName( md->m_ra3LeechTrigger ) != science )
		return;
	const SpecialPowerTemplate *from = TheSpecialPowerStore->findSpecialPowerTemplate( md->m_ra3LeechFrom );
	SpecialPowerModule *low = nullptr;
	for( BehaviorModule **m = getObject()->getBehaviorModules(); from != nullptr && *m != nullptr && low == nullptr; ++m )
		if( SpecialPowerModuleInterface *sp = ( *m )->getSpecialPower() )
			if( sp->isModuleForPower( from ) )
				low = dynamic_cast<SpecialPowerModule *>( *m );
	// 70AAA0: the lower one charging (70A580 not ready), not a shared timer
	if( low == nullptr || low == this || low->isReady() || low->getSpecialPowerTemplate()->ra3SharedSync() ||
		low->getSpecialPowerTemplate()->isSharedNSync() )
		return;
	// 6EC980: neither paused (its "in progress": ours never)
	if( low->m_pausedCount > 0 || m_pausedCount > 0 )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt ready = low->m_availableOnFrame;
	if( ready > now )
	{
		const UnsignedInt left = ready - now;
		const UnsignedInt lowTotal = low->ra3TotalFrames();
		if( lowTotal == 0 || left >= lowTotal )
			return;
		const Real part = (Real)(Int)left / (Real)(Int)lowTotal;
		const Real frames = part * (Real)(Int)ra3TotalFrames();
		setReadyFrame( now + (UnsignedInt)(Int)frames );
	}
	else
		setReadyFrame( ready );
}

//-------------------------------------------------------------------------------------------------
/** Whether being disabled stops its use and its reload. OpenCNC (Red Alert 3, R5.13): not held in place (HELD: the
	* Tesla trooper in his short circuit, the Allied engineer in his medical tent switch them off again) */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::isBlockedByDisabled() const
{
	const Object *obj = getObject();
	if (!obj->isDisabled())
		return FALSE;
	if (TheGlobalData->m_ra3Only)
	{
		DisabledMaskType flags = obj->getDisabledFlags();
		flags.set(DISABLED_HELD, 0);
		return flags.any();
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 SP_DISABLED_GATE; R51-16 = R51B-52, r51_result_B-cont 16-2: 7176C0 asks a command
	with a target object or without the automatic option 0x80 the power interface's vt+0x9C, 70AB10 (70AB12-70AB5A): the owner's disabled
	word +0x26C 0 -> through; else (word & the module data's +0x54, 6EBA40) != 0 -> through, else refused: no 85, nothing kept; +0x54 is
	DisabledTypesToIgnore (4A7B60, default HELD; the data: the time belt's HELD PARALYZED, the engineer's HELD, GenericUnpackPower's
	none), E2; the path 510 -> 81D5E0 -> 7178A0 -> 7176C0, E1 + E2 in part) ra3DisabledGateOn: refused when its object has a disabled bit
	and none of them is one its power ignores (ra3PausesFor, 6DD730's own test: imported since E146, RA3DisabledTypesToIgnore). One bit in
	common lets it through (the original's quirk: HELD with EMP gets through; DEVLOG's original-bug section), and HELD alone is refused for
	a power that ignores none. The HEAD's isBlockedByDisabled (any type but HELD) otherwise. The frozen time (TEMPORARILY_BUSY's stand-in,
	no disabled bit of ours): AIUpdateInterface::ra3KeepPowerOrder. STAND-INs: the automatic option's own mask (AutoAbilityBehavior,
	6DEFF0) not apart (ours sends none); 81D5E0's 77 / 93 test before the gate not apart for a disabled bit (ours keeps after it) */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3GateBlocks() const
{
	if (!ra3DisabledGateOn())
		return isBlockedByDisabled();
	return ra3PausesFor( getObject()->getDisabledFlags() );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R11.2 (7)): the conditions of its power on its user and on the target */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3ConditionsAllow( const Object *target ) const
{
	const SpecialPowerTemplate *sp = getSpecialPowerModuleData()->m_specialPowerTemplate;
	// OpenCNC (rules 4, MC-1 L1; 70A610, E1: the power module's own "may it be used" (7204C0 / 70AA40 / 7D9C50) asks its
	// GameDependency) its GameDependency's other fields too (SpecialPowerTemplate::ra3DepAllows: TRUE outside rules 4 and with
	// GGC_RA3_DEP_FORBIDMC_OLD=1)
	return sp == nullptr || ( sp->ra3UserAllows( getObject() ) && sp->ra3TargetAllows( target ) && sp->ra3DepAllows( getObject() ) );
}

namespace
{
/// (E114 11-30) a switch set to 1
Bool ra3SptOld( const char *v )
{
	return v != nullptr && v[0] == '1';
}

/// (SPT-3) a bridge's deck over the point
Bool ra3OnBridge( const Coord3D &p )
{
	for( Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext() )
		if( b->isPointOnBridge( &p ) )
			return TRUE;
	return FALSE;
}

/// (SPT-6, 70A610) the object on the ground layer with a bridge's deck over it, above it
Bool ra3UnderBridge( const Object *o )
{
	if( o == nullptr || TheTerrainLogic == nullptr || o->getLayer() != LAYER_GROUND )
		return FALSE;
	const Coord3D p = *o->getPosition();
	for( Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext() )
		if( b->isPointOnBridge( &p ) && b->getBridgeHeight( &p, nullptr ) > p.z )
			return TRUE;
	return FALSE;
}

/// (SPT-3) the points of the circle of radius r round p the original's scans look at (6EBF70: step max(2, r / 5); 6EC330: max(1,
/// r / 5); r <= 1: the centre alone): the centre, then a square grid of that step within r; TRUE when f says so at one of them.
/// STAND-IN: the original's own points (its loops' start and order) are not read
template <class F> Bool ra3AnyInCircle( const Coord3D &p, Real r, Real step, F f )
{
	if( f( p.x, p.y ) )
		return TRUE;
	if( r <= 1.0f )
		return FALSE;
	for( Real dy = -r; dy <= r; dy += step )
		for( Real dx = -r; dx <= r; dx += step )
			if( dx * dx + dy * dy <= r * r && f( p.x + dx, p.y + dy ) )
				return TRUE;
	return FALSE;
}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E114 11-30, SPT-9 / R43A-5): see SpecialPowerModule.h; GGC_RA3_SP_RELOAD_TRUNC_OLD=1, outside rules 4 and
	without RA3ReloadSeconds: the template's (the ceiling of its milliseconds x 0.015) */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3ReloadTruncOn( const SpecialPowerTemplate *sp )
{
	return sp != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && sp->getRA3ReloadSeconds() >= 0.0f &&
		   !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_RELOAD_TRUNC_OLD" ) );
}

Int SpecialPowerModule::ra3ReloadFrames() const
{
	const SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	return ra3ReloadTruncOn( sp ) ? (Int)( sp->getRA3ReloadSeconds() * 15.0f ) : (Int)sp->getReloadTime();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E114 11-30, SPT-10 / R43A-6; 720300 -> 845430 keep = 1, 8455D0 with the data's byte +445, E1): see
	SpecialPowerModule.h. The entry: ready now + max(1, its frames) (ra3ReloadFrames; RESPECT_RECHARGE_TIME_DISCOUNT, data 0: not
	scaled), now when it StartsReady; left as it is when the player has one (E271 12-16, R52B-14: taken out when its last source is
	gone, 74C990 -> 841F60, E1 + E2: Player::ra3UpdateSharedPowerTimers; never before that). STAND-IN: an object taken over
	(720300's other way) is not looked at */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3SharedSyncOnCreation()
{
	const SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if( sp == nullptr || !sp->ra3SharedSync() )
		return FALSE;
	// OpenCNC (rules 4, E271 12-16, the fifth cycle's no. 7 SHARED_SYNC_BUILT: R52-38 = R52B-12, ppm52, E2 + E1: 720300 comes from
	// 737EA0 for a SPELL_BOOK at its making, 737EC0 at the waking of one with 134 LOADED_FROM_MAP, 737EE0 at the finish of one without;
	// the spell book's PlayerPowerManager makes no entry) a building put down under construction: not now, at its finish
	// (ra3ChargeOnBuilt), so the two Japanese superweapons count down from their finish. One made whole (the spell book, a map's object,
	// a spawned one): now, as before. GGC_RA3_SHARED_SYNC_BUILT_OLD=1: now, whatever its construction, as before
	if( ra3SharedBuiltOn() && getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return TRUE;
	Player *player = getObject()->getControllingPlayer();
	if( player != nullptr && !player->ra3HasSharedPowerTimer( sp ) )
	{
		Int frames = ra3ReloadFrames();
		if( sp->ra3RespectRechargeDiscount() )
		{
			Real scale = player->isRA3RedAlert() ? player->getRA3RedAlertModifier( RA3AttributeModifierPool::RECHARGE_TIME ) : 1.0f;
			if( const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of( getObject() ) )
				scale *= pool->multiplier( RA3AttributeModifierPool::RECHARGE_TIME );
			if( scale != 1.0f )
				frames = (Int)( scale * (Real)frames );
		}
		player->expressSpecialPowerReadyFrame( sp, TheGameLogic->getFrame() + ( startsReady() ? 0u : (UnsignedInt)( frames > 1 ? frames : 1 ) ) );
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E271 12-16, the fifth cycle's no. 7: SHARED_SYNC_BUILT, PP_SHAREDPAUSE): see SpecialPowerModule.h */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3SharedBuiltOn()
{
	if( !ra3BuiltChargeOn() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_SHARED_SYNC_BUILT_OLD" );
	return !( old != nullptr && old[0] == '1' );
}

Bool SpecialPowerModule::ra3SharedPauseOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_PP_SHAREDPAUSE_OLD" );
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

Bool SpecialPowerModule::ra3SharedTimerLog()
{
	static const Bool on = getenv( "GGC_RA3_SHARED_TIMER_LOG" ) != nullptr && getenv( "GGC_RA3_SHARED_TIMER_LOG" )[0] == '1';
	return on;
}

Bool SpecialPowerModule::ra3SharedSourceUsable() const
{
	const Object *obj = getObject();
	return obj != nullptr && !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->getDisabledFlags().any() &&
	       !obj->testStatus( OBJECT_STATUS_SOLD ) && ra3ConditionsAllow( nullptr );
}
//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E248 12-13, the third cycle's group 2 no. 18: BUILT_POWER_CHARGE): see SpecialPowerModule.h */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3BuiltChargeOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_BUILT_POWER_CHARGE_OLD" );
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E248 12-13, BUILT_POWER_CHARGE; R50-12, r50_result_D: each object's charge starts once, 720300 the same either way:
	737EC0 at its waking (727270) when it has 134 LOADED_FROM_MAP, 737EE0 at its finish (6FB280) when not; a player's building's 6FB280 at
	775270, its finish, E2 + E1; D1 sw_d, E3 ours: the Iron Curtain / Chronosphere a player put down ready at frame 0 to 902, never charged).
	Ours: the constructor starts a power whose object is not under construction (one made whole: 727270's frame); a building put down
	under construction (RA3Construction's placing; RA3SpecialAbilityUpdate's replacing: a core's, an MCV's building) here, at its finish.
	Its shared timers (Red Alert 3's ra3SharedSync: the player's entry
	made at the module's making, ra3SharedSyncOnCreation; Generals' SharedNSync) as before (E248-D3). StartsReady: ready now, as the
	constructor's. StartsPaused: none in Red Alert 3's / Uprising's data (SDK XML, E2): not looked at.
	GGC_RA3_BUILT_POWER_LOG=1: [builtpower] each (prints only) */
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::ra3ChargeOnBuilt( Object *obj )
{
	if( obj == nullptr || !ra3BuiltChargeOn() )
		return;
	// (E260 12-14, the 51st round's: R51-75 = R51C-75-1, 7D8FA0 makes a core's / an MCV's building with the build assistant's 552920,
	// whose 552AAD sets 165 PLACED_BY_PLAYER on a STRUCTURE (not a WALL_PIECE) before 727270 wakes it, E2: its charge starts at its finish,
	// as ours here; E248-D4 closed)
	static const Bool log = getenv( "GGC_RA3_BUILT_POWER_LOG" ) != nullptr && getenv( "GGC_RA3_BUILT_POWER_LOG" )[0] == '1';
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		SpecialPowerModule *spm = dynamic_cast<SpecialPowerModule *>( *m );
		const SpecialPowerTemplate *sp = spm != nullptr ? spm->getSpecialPowerTemplate() : nullptr;
		// OpenCNC (rules 4, E271 12-16, the fifth cycle's no. 7 SHARED_SYNC_BUILT: R52-38 = R52B-12, 737EE0 -> 720300 -> 845430 keep = 1 /
		// 8455D0, E2 + E1) a shared timer's entry made here, at the finish, when its player has none (its constructor made none:
		// ra3SharedSyncOnCreation): ready now + max(1, its frames), now when it StartsReady, as there; one there already (another
		// source's) is left as it is. GGC_RA3_SHARED_SYNC_BUILT_OLD=1: made at the module's making, as before
		if( sp != nullptr && sp->ra3SharedSync() && ra3SharedBuiltOn() )
		{
			Player *ra3Player = obj->getControllingPlayer();
			if( ra3Player != nullptr && !ra3Player->ra3HasSharedPowerTimer( sp ) )
			{
				const Int ra3Frames = spm->ra3ReloadFrames();
				ra3Player->expressSpecialPowerReadyFrame( sp, TheGameLogic->getFrame() +
					( spm->startsReady() ? 0u : (UnsignedInt)( ra3Frames > 1 ? ra3Frames : 1 ) ) );
				if( ra3SharedTimerLog() )
					fprintf( stderr, "[sharedtimer] f%u player %d %s: made at the finish of %u %s, ready %u\n", TheGameLogic->getFrame(),
						(int)ra3Player->getPlayerIndex(), sp->getName().str(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
						spm->getReadyFrame() );
			}
			continue;
		}
		if( sp == nullptr || sp->ra3SharedSync() || sp->isSharedNSync() )
			continue;
		spm->startPowerRecharge();
		if( spm->startsReady() )
			spm->m_availableOnFrame = TheGameLogic->getFrame();
		if( log )
			fprintf( stderr, "[builtpower] f%u %u %s: %s charged from its finish, ready %u (reload %u)\n", TheGameLogic->getFrame(),
				(unsigned)obj->getID(), obj->getTemplate()->getName().str(), sp->getName().str(), spm->getReadyFrame(),
				(unsigned)sp->getReloadTime() );
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E114 11-30, the special-power target validity package; claude_docs/sptpkg_1130.md, r43_result_A 4.0-4.2,
	sp_audit_1130 (cont.) 4-1..8 / 16): see SpecialPowerModule.h. The original's order (only the why depends on it):
	- at a place (+0x6C 7DBD50 / +0x70 7DBCE0 -> 7D9910): L0 TargetType 0 / 1 / 3 (OBJFILTER) -> L3 7204C0 -> 70A610 (CMDCHECK:
	  canUseSpecialPower; USERSTATE: CARRYING_FLAG, NOT_WHILE_BENEATH_BRIDGE), CLONED / OUT_OF_PHASE (USERSTATE) -> L4 6EBEE0 the
	  map's edge (TERRAIN) -> L5 7205F0 something there its ObjectFilter takes (OBJFILTER) -> L6 6EBF70 water (TERRAIN) -> L7
	  6EC190 the distance (CASTLIMIT) -> L8 6EC2A0 the forbidden objects (FORBIDDEN) -> L9 6EC330 pathable / cliff / obstacles
	  (TERRAIN) -> L12 seen now (SHROUD) -> L14 7D46D0 the nanoswarm dome (NANOSWARM);
	- at an object (+0x74 7D9C50): O0 TargetType 2 / 3 -> O2 CANNOT_TARGET_SELF (OBJFILTER) -> O3 6EC110 (CASTLIMIT) -> O4 6EC230
	  its ObjectFilter (OBJFILTER), the forbidden filter (FORBIDDEN) -> O6 6EC750 its model states (OBJFILTER) -> O7 70A610 -> O9
	  CLONED / OUT_OF_PHASE, the target OUT_OF_PHASE (USERSTATE) -> O11 7D46D0 at the target (NANOSWARM);
	- none (+0x78 7D9DB0): N0 TargetType 4 -> N3 CLONED / OUT_OF_PHASE -> N5 7D46D0 at the user itself (the Japanese transforms do
	  not transform in a dome) -> then 7176C0 -> 83FA00 -> 7204C0 -> 70A610.
	The rest of the chain is asked as before by the callers (ready, Prevent / RequiredConditions, the target's statuses (O5
	6EC6D0), scrambled, the money, disabled). STAND-IN: 70A9C0 (L2 / O8 / N2), 7204C0's +447 -> 70A8D0, 8479E0 and 6DDCA0; L1 /
	L13 and IGNORE_SELF_IN_NEEDED_OBJECT_FILTER (data 0); the dome by its radius (RA3EncloseUpdate::domeAt); the scans' points and
	distances (2D from the centres) as said at each */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3TargetValid( const Object *user, const SpecialPowerTemplate *sp, const Coord3D *loc, const Object *target, const char **why,
										 Bool only83FA00 )
{
	static char s_why[192];
	if( why != nullptr )
		*why = nullptr;
	if( user == nullptr || sp == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() || sp->getRA3TargetType() < 0 )
		return TRUE;
	const Bool shroudOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_SHROUD_OLD" ) );
	const Bool swarmOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_NANOSWARM_OLD" ) );
	const Bool stateOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_USERSTATE_OLD" ) );
	const Bool terrainOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_TERRAIN_OLD" ) );
	const Bool forbiddenOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_FORBIDDEN_OLD" ) );
	const Bool filterOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_OBJFILTER_OLD" ) );
	const Bool castOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_CASTLIMIT_OLD" ) );
	const Bool cmdOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_CMDCHECK_OLD" ) );
	const Int tt = sp->getRA3TargetType();
	const char *no = nullptr;
	// 70A610's parts (L3 / O7 / after N5)
	auto dependency = [&]() -> const char *
	{
		if( cmdOn && !TheSpecialPowerStore->canUseSpecialPower( const_cast<Object *>( user ), sp ) )
			return "its player may not use it now (canUseSpecialPower: its protocol, ForbiddenPlayerTech, the objects it needs; SPT-8)";
		if( stateOn && RA3WeaponStatuses::isOn( user, "CARRYING_FLAG" ) )
			return "its user carries a flag (CARRYING_FLAG; SPT-6)";
		if( stateOn && sp->ra3NotWhileBeneathBridge() && ra3UnderBridge( user ) )
			return "its user is under a bridge (NOT_WHILE_BENEATH_BRIDGE; SPT-6)";
		return nullptr;
	};
	// CLONED / OUT_OF_PHASE on its user (7204C0 / 7D9C50 / 7D9DB0)
	auto phase = [&]() -> const char *
	{
		if( stateOn && RA3WeaponStatuses::isOn( user, "CLONED" ) )
			return "its user is CLONED (SPT-6)";
		if( stateOn && RA3WeaponStatuses::isOn( user, "OUT_OF_PHASE" ) )
			return "its user is OUT_OF_PHASE (SPT-6)";
		return nullptr;
	};
	// 7D46D0: the dome at the point; CANNOT_LEAVE_ENCLOSURE: its user's dome the same (7D1670)
	auto dome = [&]( const Coord3D &p ) -> const char *
	{
		if( !swarmOn || !( sp->ra3NotInNanoswarm() || sp->ra3CannotLeaveEnclosure() ) )
			return nullptr;
		const Object *there = RA3EncloseUpdate::domeAt( p );
		if( sp->ra3NotInNanoswarm() && there != nullptr )
			return "in a nanoswarm dome (NOT_IN_NANOSWARM; SPT-2)";
		if( sp->ra3CannotLeaveEnclosure() && RA3EncloseUpdate::domeAt( *user->getPosition() ) != there )
			return "not in the dome its user is in (CANNOT_LEAVE_ENCLOSURE; SPT-2)";
		return nullptr;
	};
	static const std::vector<AsciiString> s_none;
	auto modelStatesAllow = [&]( const Object *o ) -> Bool
	{
		return !sp->ra3NoForbiddenModelStates() || UpgradeTemplate::ra3DepConditionsAllow( o, sp->getRA3DisallowedTargetModelStates(), s_none, s_none );
	};
	auto refuse = [&]( const char *text ) -> Bool
	{
		if( why != nullptr )
			*why = text;
		return FALSE;
	};
	// (E114 round 2, the coordinator's STP-12: the human interface's TargetType misfit only logged, BTN-3 pending; E121 11-30,
	// STP-20: the power bar aims by the TargetType now (BTN-3), the exemption removed) a TargetType that does not fit the
	// command: refused, whoever sent it (=1: GGC_RA3_SP_OBJFILTER_OLD's checks not asked at all)
	auto shape = [&]( const char *text ) -> Bool
	{
		return refuse( text );
	};
	// OpenCNC (rules 4, E133 12-01, R44A-16: r44_result_A 5-(a); 8051A0 / 805230 E2, 7176C0 -> 83FA00 E1; GGC_RA3_SP_MULTIPOINT_OLD) a
	// command at more places than one (the original's 562): the place checks (838460 -> 7D9910) are called per place but their
	// answer dropped; only 83FA00 asks, at the first: its Prevent / Required are the callers' (ra3UserAllows), its 7204C0 70A610's
	// parts and CLONED / OUT_OF_PHASE (as L3; STAND-IN as there: 7204C0's +447 -> 70A8D0, 8479E0, 6DDCA0 not done)
	if( only83FA00 )
	{
		if( ( no = dependency() ) != nullptr || ( no = phase() ) != nullptr )
			return refuse( no );
		return TRUE;
	}
	if( loc != nullptr )
	{
		// L0 (SPT-16): 7DBD50 takes TargetType 0 / 3, 7DBCE0 1 with an angle, 0 / 3 without (ours: 0, 1, 3 whatever the angle)
		if( filterOn && tt != 0 && tt != 1 && tt != 3 )
			return shape( "its TargetType is not a place's (SPT-16)" );
		if( ( no = dependency() ) != nullptr || ( no = phase() ) != nullptr )
			return refuse( no );
		const Real r = sp->getRA3RadiusLogic();
		// L4 6EBEE0: within the playable area less the radius (IGNORE_MAP_EXTENTS: less 1), strictly
		if( terrainOn && TheTerrainLogic != nullptr )
		{
			Region3D ext;
			TheTerrainLogic->getExtent( &ext );
			const Real m = sp->ra3IgnoreMapExtents() ? 1.0f : r;
			if( !( loc->x > ext.lo.x + m && loc->x < ext.hi.x - m && loc->y > ext.lo.y + m && loc->y < ext.hi.y - m ) )
			{
				snprintf( s_why, sizeof( s_why ), "not within the playable area less %.0f (%.0f %.0f; the area %.0f %.0f .. %.0f %.0f; SPT-3)",
						  m, loc->x, loc->y, ext.lo.x, ext.lo.y, ext.hi.x, ext.hi.y );
				return refuse( s_why );
			}
		}
		// L5 7205F0 (83C7B0's radius: ReachableTargetsCircleDisplayRadius with FIND_REACHABLE_TARGETS, else RadiusCursorRadius):
		// something within it its ObjectFilter takes, with the target's statuses and model states (as 6EC6D0 / 6EC750); 2D from the centres
		const Real searchR = sp->getRA3SearchRadius();
		if( filterOn && sp->getRA3ObjectFilter() != nullptr && searchR != 0.0f && ThePartitionManager != nullptr )
		{
			Bool found = FALSE;
			SimpleObjectIterator *it = ThePartitionManager->iterateObjectsInRange( loc, searchR, FROM_CENTER_2D );
			MemoryPoolObjectHolder hold( it );
			for( Object *o = it->first(); o != nullptr && !found; o = it->next() )
				found = !o->isEffectivelyDead() && !( sp->ra3IgnoreSelfInFilter() && o == user ) &&
						sp->getRA3ObjectFilter()->matches( o, user ) && sp->ra3TargetAllows( o ) && modelStatesAllow( o );
			if( !found )
				return refuse( "nothing there its ObjectFilter takes (NEEDS_OBJECT_FILTER; SPT-5)" );
		}
		// L6 6EBF70: no water (WATER_OK not set): the centre and the circle (step max(2, r / 5))
		if( terrainOn && !sp->ra3WaterOK() && TheTerrainLogic != nullptr &&
			ra3AnyInCircle( *loc, r, r / 5.0f > 2.0f ? r / 5.0f : 2.0f, []( Real x, Real y ) -> Bool { return TheTerrainLogic->isUnderwater( x, y ); } ) )
			return refuse( "water there (WATER_OK not set; SPT-3)" );
		// L7 6EC190: its user to the place, 3D squared: <= max^2 and > min^2
		if( castOn && sp->ra3HasCastRange() )
		{
			const Coord3D *u = user->getPosition();
			const Real dx = loc->x - u->x, dy = loc->y - u->y, dz = loc->z - u->z;
			const Real d2 = dx * dx + dy * dy + dz * dz;
			const Real mx = sp->getRA3MaxCastRange(), mn = sp->getRA3MinCastRange();
			if( !( d2 <= mx * mx && d2 > mn * mn ) )
				return refuse( "too near or too far (LIMIT_DISTANCE; SPT-7)" );
		}
		// L8 6EC2A0: nothing its ForbiddenObjectFilter takes within ForbiddenObjectRange (2D from the centres, its user and the dead
		// left out: STAND-IN)
		if( forbiddenOn && sp->getRA3ForbiddenObjectFilter() != nullptr && ThePartitionManager != nullptr )
		{
			SimpleObjectIterator *it = ThePartitionManager->iterateObjectsInRange( loc, sp->getRA3ForbiddenObjectRange(), FROM_CENTER_2D );
			MemoryPoolObjectHolder hold( it );
			for( Object *o = it->first(); o != nullptr; o = it->next() )
				if( o != user && !o->isEffectivelyDead() && sp->getRA3ForbiddenObjectFilter()->matches( o, user ) )
				{
					snprintf( s_why, sizeof( s_why ), "a forbidden object there: %s %u (NO_FORBIDDEN_OBJECTS; SPT-4)", o->getTemplate()->getName().str(),
							  (unsigned)o->getID() );
					return refuse( s_why );
				}
		}
		// L9 6EC330: PATHABLE_ONLY (skipped by PATHABLE_ONLY_NO_LOCOMOTOR_CHECK): where its user's locomotors go; then the
		// circle (step max(1, r / 5); r <= 1 the centre): NOT_CLIFF_CELL no cliff off a bridge, PATHABLE_ONLY /
		// PATHABLE_ONLY_NO_LOCOMOTOR_CHECK / NOT_ON_OBSTACLES no cell of type 4 / 5 / 6
		if( terrainOn && ( sp->ra3PathableOnly() || sp->ra3PathableOnlyNoLoco() || sp->ra3NotCliffCell() || sp->ra3NotOnObstacles() ) && TheAI != nullptr && TheTerrainLogic != nullptr )
		{
			const AIUpdateInterface *ai = user->getAI();
			if( sp->ra3PathableOnly() && !sp->ra3PathableOnlyNoLoco() && ai != nullptr && ai->getCurLocomotor() != nullptr &&
				!TheAI->pathfinder()->validMovementPosition( user->getCrusherLevel() > 0, LAYER_GROUND, ai->getLocomotorSet(), loc ) )
				return refuse( "not where its user can go (PATHABLE_ONLY; SPT-3)" );
			const Bool cliff = sp->ra3NotCliffCell(), blocked = sp->ra3PathableOnly() || sp->ra3PathableOnlyNoLoco() || sp->ra3NotOnObstacles();
			const char *bad = nullptr;
			ra3AnyInCircle( *loc, r, r / 5.0f > 1.0f ? r / 5.0f : 1.0f, [&]( Real x, Real y ) -> Bool
			{
				Coord3D c;
				c.set( x, y, 0.0f );
				if( cliff && TheTerrainLogic->isCliffCell( x, y ) && !ra3OnBridge( c ) )
					bad = "a cliff there (NOT_CLIFF_CELL; SPT-3)";
				else if( blocked )
				{
					const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, &c );
					const Int type = cell != nullptr ? (Int)cell->getType() : 0;
					if( type == PathfindCell::CELL_OBSTACLE || type == PathfindCell::CELL_BRIDGE_IMPASSABLE || type == PathfindCell::CELL_IMPASSABLE )
						bad = "an obstacle or impassable cell there (PATHABLE_ONLY / NOT_ON_OBSTACLES; SPT-3)";
				}
				return bad != nullptr;
			} );
			if( bad != nullptr )
				return refuse( bad );
		}
		// NOT_ON_BRIDGE (7D9910:929-968: centre + 4 corners at +-2*r) and NOT_BENEATH_BRIDGE (7D9910:969-974)
		if( terrainOn && TheTerrainLogic != nullptr )
		{
			if( sp->ra3NotOnBridge() )
			{
				const Real br = 2.0f * r;
				const Real pts[5][2] = { { loc->x, loc->y }, { loc->x - br, loc->y - br }, { loc->x + br, loc->y - br },
										 { loc->x - br, loc->y + br }, { loc->x + br, loc->y + br } };
				for( int pi = 0; pi < ( r > 0.0f ? 5 : 1 ); ++pi )
				{
					Coord3D bp;
					bp.set( pts[pi][0], pts[pi][1], loc->z );
					if( ra3OnBridge( bp ) )
						return refuse( "on a bridge (NOT_ON_BRIDGE)" );
				}
			}
			if( sp->ra3NotBeneathBridge() )
			{
				for( Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext() )
					if( b->isPointOnBridge( loc ) && b->getBridgeHeight( loc, nullptr ) > loc->z + 2.0f )
						return refuse( "beneath a bridge (NOT_BENEATH_BRIDGE)" );
			}
		}
		// L12 (992130 -> 98FEF0 == 1, E1): somebody of its player's sees it now (FOGGED_SHROUDED_CELLS_OK not set)
		if( shroudOn && !sp->ra3FoggedCellsOK() && ThePartitionManager != nullptr && user->getControllingPlayer() != nullptr &&
			ThePartitionManager->getShroudStatusForPlayer( user->getControllingPlayer()->getPlayerIndex(), loc ) != CELLSHROUD_CLEAR )
			return refuse( "its place not seen now (FOGGED_SHROUDED_CELLS_OK not set; SPT-1)" );
		// L14
		if( ( no = dome( *loc ) ) != nullptr )
			return refuse( no );
		return TRUE;
	}
	if( target != nullptr )
	{
		// O0 (SPT-16), O2
		if( filterOn && tt != 2 && tt != 3 )
			return shape( "its TargetType is not an object's (SPT-16)" );
		if( filterOn && sp->ra3CannotTargetSelf() && target == user )
			return refuse( "at itself (CANNOT_TARGET_SELF; SPT-5)" );
		// O3 6EC110: (2D between the centres less both bounding radii, at least 0)^2 <= max^2 and (min 0 or > min^2)
		if( castOn && sp->ra3HasCastRange() )
		{
			const Coord3D *u = user->getPosition(), *v = target->getPosition();
			const Real dx = v->x - u->x, dy = v->y - u->y;
			Real d = sqrtf( dx * dx + dy * dy ) - user->getGeometryInfo().getBoundingCircleRadius() - target->getGeometryInfo().getBoundingCircleRadius();
			if( d < 0.0f )
				d = 0.0f;
			const Real d2 = d * d, mx = sp->getRA3MaxCastRange(), mn = sp->getRA3MinCastRange();
			if( !( d2 <= mx * mx && ( mn == 0.0f || d2 > mn * mn ) ) )
				return refuse( "too near or too far (LIMIT_DISTANCE; SPT-7)" );
		}
		// O4 6EC230: its ObjectFilter takes it; its ForbiddenObjectFilter does not; O6 6EC750
		if( filterOn && sp->getRA3ObjectFilter() != nullptr && !sp->getRA3ObjectFilter()->matches( target, user ) )
			return refuse( "not one its ObjectFilter takes (NEEDS_OBJECT_FILTER; SPT-5)" );
		if( forbiddenOn && sp->getRA3ForbiddenObjectFilter() != nullptr && sp->getRA3ForbiddenObjectFilter()->matches( target, user ) )
			return refuse( "a forbidden object (NO_FORBIDDEN_OBJECTS; SPT-4)" );
		if( filterOn && !modelStatesAllow( target ) )
			return refuse( "in a model state not allowed (NO_FORBIDDEN_MODEL_STATES; SPT-5)" );
		// O7, O9, O11
		if( ( no = dependency() ) != nullptr || ( no = phase() ) != nullptr )
			return refuse( no );
		if( stateOn && RA3WeaponStatuses::isOn( target, "OUT_OF_PHASE" ) )
			return refuse( "its target is OUT_OF_PHASE (SPT-6)" );
		if( terrainOn && sp->ra3NotOnBridge() && ( target->isKindOf( KINDOF_BRIDGE ) || ( target->getLayer() != LAYER_GROUND && ra3OnBridge( *target->getPosition() ) ) ) )
			return refuse( "its target is on a bridge (NOT_ON_BRIDGE)" );
		if( terrainOn && sp->ra3NotBeneathBridge() && ra3UnderBridge( target ) )
			return refuse( "its target is beneath a bridge (NOT_BENEATH_BRIDGE)" );
		if( ( no = dome( *target->getPosition() ) ) != nullptr )
			return refuse( no );
		return TRUE;
	}
	// N0, N3, N5 (at its user), then 70A610's parts (83FA00 -> 7204C0)
	if( filterOn && tt != 4 )
		return shape( "its TargetType is not none's (SPT-16)" );
	if( ( no = phase() ) != nullptr || ( no = dome( *user->getPosition() ) ) != nullptr || ( no = dependency() ) != nullptr )
		return refuse( no );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E133 12-01, BTN-2's logic half / R44A-15 / R44A-16: claude_docs/swppkg_1201.md) see SpecialPowerModule.h */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerModule::ra3PathLineOn()
{
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SWEEP_PATHLINE_OLD" ) );
}

Bool SpecialPowerModule::ra3PointsUncheckedOn()
{
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_MULTIPOINT_OLD" ) );
}

Bool SpecialPowerModule::s_ra3FromAI = FALSE;	// (rules 4, E133 12-01, SWP12)

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E133 12-01, BTN-2's logic half: r44_result_A-cont 8.2) at more places than one: each in turn, no angle
	(the original's base 7B6010 hands the list whole to 76B600: STAND-IN, no class of ours takes a list) */
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::ra3DoSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions )
{
	for( Int i = 0; points != nullptr && i < count; ++i )
		doSpecialPowerAtLocation( &points[i], INVALID_ANGLE, commandOptions );
}

//-------------------------------------------------------------------------------------------------
//By default, special powers are not triggered by it's update module -- in which case
//it triggers it and resets its timer immediately. When the update module triggers it,
//then all we do is initiate the special power, and trust that the update module will
//do the rest.
//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, G-17; 787500 keeps an ability's order 85 while status 93 is on, E1; t22d 1027 / t22c 1021, E3) a unit's
	power order while it leaves its factory: kept in its AI's one slot, nothing started here (no trigger, no reload), run
	through here again at the AI update after its exit path ended (AIUpdateInterface::ra3HoldWhileLeaving).
	GGC_RA3_LEAVING93_OLD=1: never */
//-------------------------------------------------------------------------------------------------
static Bool ra3HeldWhileLeaving( Object *me, const SpecialPowerTemplate *power, const Object *target, const Coord3D *pos,
	Real angle, UnsignedInt options )
{
	AIUpdateInterface *ai = me != nullptr ? me->getAI() : nullptr;
	return ai != nullptr && ai->ra3HoldWhileLeaving( power, target, pos, angle, options );
}

//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::doSpecialPower( UnsignedInt commandOptions )
{
	// OpenCNC (rules 4, G-17) kept while it leaves its factory (ra3HeldWhileLeaving)
	if (ra3HeldWhileLeaving( getObject(), getSpecialPowerModuleData()->m_specialPowerTemplate, nullptr, nullptr, INVALID_ANGLE, commandOptions ))
		return;
	// (rules 4, E256 12-14, SP_DISABLED_GATE) the original's disabled gate, 70AB10 (ra3GateBlocks; =1: isBlockedByDisabled, as before)
	if (m_pausedCount > 0 || ra3GateBlocks() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )) {
		return;
	}

	//This tells the update module that we want to do our special power. The update modules
	//will then start processing each frame.
	initiateIntentToDoSpecialPower( nullptr, nullptr, nullptr, commandOptions );

	//Only trigger the special power immediately if the updatemodule doesn't start the attack.
	//An example of a case that wouldn't trigger immediately is for a unit that needs to
	//close to range before firing the special attack. A case that would trigger immediately
	//is the napalm strike. If we don't call this now, it's up to the update module to do so.
	if( !getSpecialPowerModuleData()->m_updateModuleStartsAttack )
	{
		triggerSpecialPower( nullptr );// Location-less trigger
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	// OpenCNC (rules 4, G-17) kept while it leaves its factory (ra3HeldWhileLeaving)
	if (ra3HeldWhileLeaving( getObject(), getSpecialPowerModuleData()->m_specialPowerTemplate, obj, nullptr, INVALID_ANGLE, commandOptions ))
		return;
	// (rules 4, E256 12-14, SP_DISABLED_GATE) the original's disabled gate, 70AB10 (ra3GateBlocks; =1: isBlockedByDisabled, as before)
	if (m_pausedCount > 0 || ra3GateBlocks() || !ra3CanAfford() || !ra3ConditionsAllow( obj )) {
		return;
	}

	// OpenCNC (Red Alert 3, R8.8): the skirmish AIs that are its owner's enemies keep out of where it comes down
	if (TheGlobalData->m_ra3Only && obj)
		RA3AI::noticePower(getObject(), getSpecialPowerModuleData()->m_specialPowerTemplate, obj->getPosition());

	//This tells the update module that we want to do our special power. The update modules
	//will then start processing each frame.
	initiateIntentToDoSpecialPower( obj, nullptr, nullptr, commandOptions );

	//Only trigger the special power immediately if the updatemodule doesn't start the attack.
	//An example of a case that wouldn't trigger immediately is for a unit that needs to
	//close to range before firing the special attack. A case that would trigger immediately
	//is the napalm strike. If we don't call this now, it's up to the update module to do so.
	if( !getSpecialPowerModuleData()->m_updateModuleStartsAttack )
	{
		triggerSpecialPower( obj->getPosition() );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	// OpenCNC (rules 4, G-17) kept while it leaves its factory (ra3HeldWhileLeaving)
	if (ra3HeldWhileLeaving( getObject(), getSpecialPowerModuleData()->m_specialPowerTemplate, nullptr, loc, angle, commandOptions ))
		return;
	// (rules 4, E256 12-14, SP_DISABLED_GATE) the original's disabled gate, 70AB10 (ra3GateBlocks; =1: isBlockedByDisabled, as before)
	if (m_pausedCount > 0 || ra3GateBlocks() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )) {
		return;
	}

	// OpenCNC (Red Alert 3, R8.8): the skirmish AIs that are its owner's enemies keep out of where it comes down
	if (TheGlobalData->m_ra3Only)
		RA3AI::noticePower(getObject(), getSpecialPowerModuleData()->m_specialPowerTemplate, loc);

	//This tells the update module that we want to do our special power. The update modules
	//will then start processing each frame.
	// OpenCNC (Red Alert 3, 2026-10-30): with the order's angle for the abilities (a nanocore's building faces it)
	RA3SpecialAbilityUpdate::s_orderAngle = angle;
	initiateIntentToDoSpecialPower( nullptr, loc, nullptr, commandOptions );
	RA3SpecialAbilityUpdate::s_orderAngle = INVALID_ANGLE;

#if RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @info we need to leave early if we are in the MissileLauncherBuildingUpdate crash fix codepath
	if (m_availableOnFrame == 0xFFFFFFFF)
		return;
#endif

	//Only trigger the special power immediately if the updatemodule doesn't start the attack.
	//An example of a case that wouldn't trigger immediately is for a unit that needs to
	//close to range before firing the special attack. A case that would trigger immediately
	//is the napalm strike. If we don't call this now, it's up to the update module to do so.
	if( !getSpecialPowerModuleData()->m_updateModuleStartsAttack )
	{
		triggerSpecialPower( loc );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::doSpecialPowerUsingWaypoints( const Waypoint *way, UnsignedInt commandOptions )
{
	// (rules 4, E256 12-14, SP_DISABLED_GATE) the original's disabled gate, 70AB10 (ra3GateBlocks; =1: isBlockedByDisabled, as before)
	if (m_pausedCount > 0 || ra3GateBlocks() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )) {
		return;
	}

	//This tells the update module that we want to do our special power. The update modules
	//will then start processing each frame.
	initiateIntentToDoSpecialPower( nullptr, nullptr, way, commandOptions );

	//Only trigger the special power immediately if the updatemodule doesn't start the attack.
	//An example of a case that wouldn't trigger immediately is for a unit that needs to
	//close to range before firing the special attack. A case that would trigger immediately
	//is the napalm strike. If we don't call this now, it's up to the update module to do so.
	if( !getSpecialPowerModuleData()->m_updateModuleStartsAttack )
	{
		triggerSpecialPower( nullptr );// This type doesn't create view objects
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerModule::pauseCountdown( Bool pause )
{
	if (pause)// If pausing
	{
		if( m_pausedCount == 0 )
		{
			// Only record this with the first pausing, otherwise upon final unpausing you would get credited the time
			// between pauses as time served.
			m_pausedOnFrame = TheGameLogic->getFrame();
			m_pausedPercent = getPercentReady();
		}

		++m_pausedCount;
	}
	else if( m_pausedCount > 0 )//Else if unpausing, but only if I am in fact paused, so multiple unpauses don't break.
	{
		--m_pausedCount;

		// And only update the ready time if we are fully unpaused now.
		if( m_pausedCount == 0 )
		{
			m_availableOnFrame += (TheGameLogic->getFrame() - m_pausedOnFrame);
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UnsignedInt SpecialPowerModule::getReadyFrame() const
{
	if ( getSpecialPowerTemplate()->isSharedNSync() || getSpecialPowerTemplate()->ra3SharedSync() )	// (E114 11-30, SPT-10: Red Alert 3's too)
	{
		const Object* obj = getObject();
		if ( obj )
		{
			Player *player = getObject()->getControllingPlayer();
			// OpenCNC (rules 4, E271 12-16, SHARED_SYNC_BUILT) no entry yet: a whole charge away, none made by the asking
			if ( player && getSpecialPowerTemplate()->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !player->ra3HasSharedPowerTimer( getSpecialPowerTemplate() ) )
			{
				const Int ra3Frames = ra3ReloadFrames();
				return TheGameLogic->getFrame() + (UnsignedInt)( ra3Frames > 1 ? ra3Frames : 1 );
			}
			if ( player )
				return player->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
		}
	}

	if (m_pausedCount > 0 || isBlockedByDisabled())
	{
		Int pausedFrames = TheGameLogic->getFrame() - m_pausedOnFrame;
		return m_availableOnFrame + pausedFrames;
	}
	else
	{
		return m_availableOnFrame;
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SpecialPowerModule::crc( Xfer *xfer )
{

	// extend base class
	BehaviorModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: OpenCNC (Red Alert 3 mode only, R6.10 (4)): this charge's time */
// ------------------------------------------------------------------------------------------------
void SpecialPowerModule::xfer( Xfer *xfer )
{

	// version (OpenCNC (Red Alert 3, R6.10 (4)): 2 in Red Alert 3 mode, this charge's time)
	XferVersion currentVersion = TheGlobalData->m_ra3Only ? 2 : 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	BehaviorModule::xfer( xfer );

	// available on frame
	xfer->xferUnsignedInt( &m_availableOnFrame );

	// paused by script
	xfer->xferInt( &m_pausedCount );

	// paused on frame
	xfer->xferUnsignedInt( &m_pausedOnFrame );

	// paused percent
	xfer->xferReal( &m_pausedPercent );

	// (OpenCNC: this charge's time)
	if( version >= 2 )
		xfer->xferUnsignedInt( &m_ra3ChargeFrames );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SpecialPowerModule::loadPostProcess()
{

	// extend base class
	BehaviorModule::loadPostProcess();



	// Now, if we find that we have just come into being,
	// but there is already a science granted for our shared superweapon,
	// lets make sure TheIngameUI knows about our public timer
	// add this weapon to the UI if it has a public timer for all to see
	if( m_pausedCount == 0 &&
			getSpecialPowerTemplate()->isSharedNSync() == TRUE &&
			getSpecialPowerTemplate()->hasPublicTimer() == TRUE &&
			getObject()->getControllingPlayer() &&
			getObject()->isKindOf( KINDOF_STRUCTURE ) )
	{
		TheInGameUI->addSuperweapon( getObject()->getControllingPlayer()->getPlayerIndex(),
																 getPowerName(),
																 getObject()->getID(),
																 getSpecialPowerModuleData()->m_specialPowerTemplate );
	}






}
