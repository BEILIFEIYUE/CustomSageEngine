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
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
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
	if( !getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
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
	if (!player)
		return;

	//Here, we make sure that general specials work as one between command centers
	// only factory type faction buildings should do this, and only with generals powers (in general)
	// but there are no restrictions on the use of SharedNSync on specialPowerTemplates at large
	if ( modData->m_specialPowerTemplate->isSharedNSync() )
	{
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
			Real scale = player->isRA3RedAlert() ? player->getRA3RedAlertModifier(RA3AttributeModifierPool::RECHARGE_TIME) : 1.0f;
			if (const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
				scale *= pool->multiplier(RA3AttributeModifierPool::RECHARGE_TIME);
			if (scale != 1.0f)
				reload = (UnsignedInt)REAL_TO_INT_CEIL(reload * scale);
			// (how far it is charged: of this time)
			m_ra3ChargeFrames = scale != 1.0f ? reload : 0;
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
	std::string name = sp->getName().str();
	const std::string prefix = Sage::definitionPrefix();
	if (name.size() > prefix.size() && _strnicmp(name.c_str(), prefix.c_str(), prefix.size()) == 0)
		name = name.substr(prefix.size());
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
	const Sage::Asset *go = TheSageAssetManager->find("GameObject", Sage::dataObjectName(obj->getTemplate()->getName().str()).c_str());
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
			                   getObject(), nullptr);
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

	// OpenCNC (Red Alert 3, R6.7): its attribute modifier on the objects around where it goes off (the Emperor's Rage on the
	// allies there)
	const SpecialPowerModuleData *md = getSpecialPowerModuleData();

	// OpenCNC (Red Alert 3, 2026-10-31, test5): see-through for a while (TimedOpacityUpdate: the Shinobi's smoke bomb, half
	// for 10 s; the original's f5304-5455, ours stayed solid). Only the look. GGC_RA3_TIMED_OPACITY_OLD=1: not
	const Bool timedOpacityOld = GGC_LOGIC_ENV("GGC_RA3_TIMED_OPACITY_OLD") && GGC_LOGIC_ENV("GGC_RA3_TIMED_OPACITY_OLD")[0] == '1';
	if (md->m_ra3SelfOpacityTime > 0 && !timedOpacityOld)
		if (Drawable *draw = getObject()->getDrawable())
			draw->setRA3TimedOpacity(md->m_ra3SelfOpacity, TheGameLogic->getFrame() + md->m_ra3SelfOpacityTime);

	if (md->m_ra3AreaModifier.isNotEmpty() && md->m_ra3AreaModifierRange > 0.0f)
	{
		Bool allies = FALSE, enemies = FALSE, neutral = FALSE;
		for (const AsciiString &a : md->m_ra3AreaModifierAffects)
		{
			allies |= a.compareNoCase("ALLIES") == 0;
			enemies |= a.compareNoCase("ENEMIES") == 0;
			neutral |= a.compareNoCase("NEUTRAL") == 0;
		}
		const Coord3D *at = location ? location : getObject()->getPosition();
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(at, md->m_ra3AreaModifierRange, FROM_CENTER_2D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == getObject() || o->isEffectivelyDead())
				continue;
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
			struct Recall
			{
				static void each(Object *obj, void *airfield)
				{
					if (obj->getProducerID() == static_cast<const Object *>(airfield)->getID() && !obj->isEffectivelyDead())
						if (AIUpdateInterface *ai = obj->getAI())
							if (JetAIUpdate *jet = ai->getJetAIUpdate())
								jet->ra3ReturnToBase();
				}
			};
			player->iterateObjects(Recall::each, getObject());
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

	// play our initiate sound if we have one
	AudioEventRTS audioEvent = *modData->m_specialPowerTemplate->getInitiateSound();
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
	if (m_pausedCount > 0 || isBlockedByDisabled() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )) {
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
	if (m_pausedCount > 0 || isBlockedByDisabled() || !ra3CanAfford() || !ra3ConditionsAllow( obj )) {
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
	if (m_pausedCount > 0 || isBlockedByDisabled() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )) {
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
	if (m_pausedCount > 0 || isBlockedByDisabled() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )) {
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
	if ( getSpecialPowerTemplate()->isSharedNSync() )
	{
		const Object* obj = getObject();
		if ( obj )
		{
			Player *player = getObject()->getControllingPlayer();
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
