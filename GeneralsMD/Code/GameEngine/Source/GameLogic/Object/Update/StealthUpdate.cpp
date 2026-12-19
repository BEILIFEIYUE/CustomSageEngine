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

// FILE: StealthUpdate.cpp ////////////////////////////////////////////////////////////////////////
// Author: Kris Morness, May 2002
// Desc:	 An update that checks for a status bit to stealth the owning object
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_STEALTHLEVEL_NAMES
#define DEFINE_OBJECT_STATUS_NAMES

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/FramePacer.h"
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/GameClient.h"
#include "GameClient/Eva.h"

#include "GameLogic/Damage.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "Common/LogicSwitch.h"	// OpenCNC (rules 4, E88 11-29, R41C-7) GGC_LOGIC_ENV
#include "Common/RA3GlobalSettings1C.h"	// OpenCNC (rules 4, Phase 1C: CamouflageDetectorObjectFilter, 0x4DF5F0)
#include "GameLogic/AIPathfind.h"	// OpenCNC (rules 4, E88 11-29, R41C-7) Pathfinder::ra3Rules4Game
#include "Common/SageAssetStream.h"	// OpenCNC (rules 4, E153 12-05, LUA-1) Sage::instanceHash
#include "GameClient/RA3ObjectScripts.h"	// (rules 4, E153 12-05, LUA-1) the scripts' onDisguiseAs



StealthUpdateModuleData::StealthUpdateModuleData()
{
		m_disguiseFX = nullptr;
    m_disguiseRevealFX = nullptr;
    m_stealthDelay		= UINT_MAX;
    m_stealthLevel		= 0;
    m_stealthSpeed		= 0.0f;
    m_friendlyOpacityMin = 0.5f;
    m_friendlyOpacityMax = 1.0f;
    m_pulseFrames = 30;
    m_teamDisguised		= false;
    m_revealDistanceFromTarget = 0.0f;
    m_orderIdleEnemiesToAttackMeUponReveal = false;
    m_innateStealth   = true;
    m_disguiseTransitionFrames = 0;
    m_disguiseRevealTransitionFrames = 0;
    m_blackMarketCheckFrames = 0;
    m_enemyDetectionEvaEvent = EVA_Invalid;
    m_ownDetectionEvaEvent = EVA_Invalid;
    m_grantedBySpecialPower = FALSE;
    m_grantKeptOnCommands = FALSE;
    m_ra3ReinvisibilityDelay = -1.0f;
    m_ra3DisguiseInstant = FALSE;	// OpenCNC (rules 4, E220 12-08, 10'-e DISGUISE_INSTANT)
	m_ra3FieldFireStatus = FALSE;	// OpenCNC (rules 4, E233 12-12, L7 FIELD_FIRESTATUS)
	m_ra3Camouflage = FALSE;	// OpenCNC (rules 4, Phase 1C: InvisibilityType CAMOUFLAGE)
}


//-------------------------------------------------------------------------------------------------
void StealthUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "StealthDelay",									INI::parseDurationUnsignedInt,	nullptr, offsetof( StealthUpdateModuleData, m_stealthDelay ) },
		{ "MoveThresholdSpeed",						INI::parseVelocityReal,					nullptr, offsetof( StealthUpdateModuleData, m_stealthSpeed ) },
		{ "StealthForbiddenConditions",		INI::parseBitString32,					TheStealthLevelNames, offsetof( StealthUpdateModuleData, m_stealthLevel) },
		{ "HintDetectableConditions",	  	ObjectStatusMaskType::parseFromINI,	nullptr, offsetof( StealthUpdateModuleData, m_hintDetectableStates) },
		{ "RequiredStatus",								ObjectStatusMaskType::parseFromINI,	nullptr, offsetof( StealthUpdateModuleData, m_requiredStatus ) },
		{ "ForbiddenStatus",							ObjectStatusMaskType::parseFromINI,	nullptr, offsetof( StealthUpdateModuleData, m_forbiddenStatus ) },
		{ "FriendlyOpacityMin",						INI::parsePercentToReal,				nullptr, offsetof( StealthUpdateModuleData, m_friendlyOpacityMin ) },
		{ "FriendlyOpacityMax",						INI::parsePercentToReal,				nullptr, offsetof( StealthUpdateModuleData, m_friendlyOpacityMax ) },
		{ "PulseFrequency",								INI::parseDurationUnsignedInt,	nullptr, offsetof( StealthUpdateModuleData, m_pulseFrames ) },
		{ "DisguisesAsTeam",							INI::parseBool,									nullptr, offsetof( StealthUpdateModuleData, m_teamDisguised ) },
		{ "RevealDistanceFromTarget",			INI::parseReal,									nullptr, offsetof( StealthUpdateModuleData, m_revealDistanceFromTarget ) },
		{ "OrderIdleEnemiesToAttackMeUponReveal", INI::parseBool,					nullptr, offsetof( StealthUpdateModuleData, m_orderIdleEnemiesToAttackMeUponReveal ) },
		{ "DisguiseFX",										INI::parseFXList,								nullptr, offsetof( StealthUpdateModuleData, m_disguiseFX ) },
		{ "DisguiseRevealFX",							INI::parseFXList,								nullptr, offsetof( StealthUpdateModuleData, m_disguiseRevealFX ) },
		{ "DisguiseTransitionTime",				INI::parseDurationUnsignedInt,  nullptr, offsetof( StealthUpdateModuleData, m_disguiseTransitionFrames ) },
		{ "DisguiseRevealTransitionTime",	INI::parseDurationUnsignedInt,  nullptr, offsetof( StealthUpdateModuleData, m_disguiseRevealTransitionFrames ) },
		{ "InnateStealth",								INI::parseBool,									nullptr, offsetof( StealthUpdateModuleData, m_innateStealth ) },
		{ "UseRiderStealth",							INI::parseBool,									nullptr, offsetof( StealthUpdateModuleData, m_useRiderStealth ) },
    { "EnemyDetectionEvaEvent",				Eva::parseEvaMessageFromIni,  	nullptr, offsetof( StealthUpdateModuleData, m_enemyDetectionEvaEvent ) },
    { "OwnDetectionEvaEvent",		  		Eva::parseEvaMessageFromIni,  	nullptr, offsetof( StealthUpdateModuleData, m_ownDetectionEvaEvent ) },
		{ "BlackMarketCheckDelay",				INI::parseDurationUnsignedInt,  nullptr, offsetof( StealthUpdateModuleData, m_blackMarketCheckFrames ) },
    { "GrantedBySpecialPower",        INI::parseBool,                 nullptr, offsetof( StealthUpdateModuleData, m_grantedBySpecialPower ) },
    // OpenCNC (Red Alert 3, R5.10): the Mirage tank's field hides its allies whatever they are told to do
    { "GrantKeptOnCommands",          INI::parseBool,                 nullptr, offsetof( StealthUpdateModuleData, m_grantKeptOnCommands ) },
    // OpenCNC (rules 4, E88 11-29, R41C-7) the GameObject's ReinvisibilityDelay in seconds (the Red Alert 3 import's; unset: none)
    { "RA3ReinvisibilityDelay",       INI::parseReal,                 nullptr, offsetof( StealthUpdateModuleData, m_ra3ReinvisibilityDelay ) },
    // OpenCNC (rules 4, E220 12-08, 10'-e DISGUISE_INSTANT: R48C-9) a Red Alert 3 disguise (the importer's: SpecialDisguiseUpdate), no transition
    { "RA3DisguiseInstant",           INI::parseBool,                 nullptr, offsetof( StealthUpdateModuleData, m_ra3DisguiseInstant ) },
	// OpenCNC (rules 4, E233 12-12, L7 FIELD_FIRESTATUS: R49A-5) the Mirage field's (the importer's): the default ForbiddenConditions, the weapons' states
	{ "RA3FieldFireStatus",           INI::parseBool,                 nullptr, offsetof( StealthUpdateModuleData, m_ra3FieldFireStatus ) },
	// OpenCNC (rules 4, Phase 1C GLOBAL_SETTINGS_1C: InvisibilityManagerSettings CamouflageDetectorObjectFilter, 0x4DF5F0)
	{ "RA3Camouflage",                INI::parseBool,                 nullptr, offsetof( StealthUpdateModuleData, m_ra3Camouflage ) },

		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
StealthUpdate::StealthUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	const StealthUpdateModuleData *data = getStealthUpdateModuleData();

	m_stealthAllowedFrame = TheGameLogic->getFrame() + data->m_stealthDelay;

	//Must be enabled manually if using disguise system (bomb truck uses)
	m_enabled = !data->m_teamDisguised;

	m_detectionExpiresFrame = 0;
	m_pulsePhaseRate		= 0.2f;
	m_pulsePhase				= GameClientRandomValueReal(0, PI);

	m_disguiseAsPlayerIndex			= -1;
	m_disguiseAsTemplate			  = nullptr;
	m_transitioningToDisguise		= false;
	m_disguised									= false;
	m_disguiseTransitionFrames	= 0;
	m_disguiseHalfpointReached  = false;
	m_nextBlackMarketCheckFrame = 0;
	m_framesGranted = 0;
	m_ra3ReinvisFrame = 0;

	if( data->m_innateStealth )
	{
		//Giving innate stealth units this status bit allows other code to easily check the status bit.
		getObject()->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_STEALTH ) );
	}

	// start active, since some stealths start enabled from the get-go
  if ( data->m_grantedBySpecialPower )
	  setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
  else
	  setWakeFrame( getObject(), UPDATE_SLEEP_NONE );

	// we do not need to restore a disguise
	m_xferRestoreDisguise = FALSE;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
StealthUpdate::~StealthUpdate()
{

}

//-------------------------------------------------------------------------------------------------
void isBlackMarket( Object *obj, void *userData )
{
	if( obj && obj->isKindOf( KINDOF_FS_BLACK_MARKET ) )
	{
		if( obj->isEffectivelyDead() )
		{
			return;
		}
		if( obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) )
		{
			return;
		}
		if( obj->testStatus( OBJECT_STATUS_SOLD ) )
		{
			return;
		}
		*(Bool*)userData = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E88 11-29, R41C-7; stl41.c 4E68F0, gp27 4E6AF0, toggle34 4DC260, gs27 4D8AF0, E1) the original's reinvisibility
	* delay: with an RA3ReinvisibilityDelay (the Red Alert 3 import's: the GameObject's ReinvisibilityDelay, 0.5 s), rules 4,
	* GGC_RA3_REINVIS_OLD not 1 */
// (E233 12-12, L7: the rule is E3 too, t50a segment r, R50TB-1 / R50TB-5: a Guardian in the Mirage field seen at f + 1 of its shots at
// f = 19906 / 20145 / 20311, its record r12 = r16 = the frame it turned visible + 7 each time; there its reload, longer, decides)
//-------------------------------------------------------------------------------------------------
Bool StealthUpdate::ra3ReinvisOn() const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_REINVIS_OLD");
	return getStealthUpdateModuleData()->m_ra3ReinvisibilityDelay >= 0.0f && !(v != nullptr && v[0] == '1') &&
	      Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
/** (R41C-7) seen at this frame f (4DC260: only when it turns visible): not stealthed again before f + 1 + (Int)(G x 15 x
	* ReinvisibilityDelay) (0.5 s: f + 8; 4D8AF0 / 4E6AF0 put f + 7 and 4E33C0 still sees 99 / 100 then; G, the game's speed:
	* STAND-IN 1; truncated as the original's, not a duration rounded up) */
// (E249 12-13, the third cycle's group 2 no. 20 L9: t50a r = r50_t50a_result_B R50TB-5, E3: the record = the frame it turned visible +
// 7, stealthed again from f + 8; ra3ReinvisOn's E233 note) the rule E3 (the comment only); G: only 1 is played
//-------------------------------------------------------------------------------------------------
void StealthUpdate::ra3NoteSeen()
{
	if( ra3ReinvisOn() )
		m_ra3ReinvisFrame = TheGameLogic->getFrame() + 1 + (UnsignedInt)(Int)( 1.0f * 15.0f * getStealthUpdateModuleData()->m_ra3ReinvisibilityDelay );
}

//-------------------------------------------------------------------------------------------------
/** (R41C-7) before its reinvisibility frame */
//-------------------------------------------------------------------------------------------------
Bool StealthUpdate::ra3ReinvisWaits() const
{
	return ra3ReinvisOn() && TheGameLogic->getFrame() < m_ra3ReinvisFrame;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E220 12-08, the 10' leftovers 10'-e DISGUISE_INSTANT: R48C-9, claude_docs/r48_result_C.md 2 (e); DisguiseTransitionTime's
	* hash nowhere in .text (E2: no transition field, nor a reveal one in the XSD); SpecialDisguiseUpdate overrides only the special power base's
	* +0x5C 76B540 (the opacity while it unpacks, drawn only) and +0x6C 7CA0D0: in the trigger frame the target's template, colour and tint taken,
	* OnDisguiseAs sent, E1 sm27) a Red Alert 3 disguise (RA3DisguiseInstant, the importer's) has no transition under rules 4: taken on in
	* the frame it is asked (ra3DisguiseNow). Taking it off stays Generals' reveal transition: STAND-IN (the original's undisguise path E0,
	* IDA E220-IDA-2). Not while it dies or is destroyed (an AI state's exit there: the drawable is not made anew; the Generals transition
	* then, which never ends). GGC_RA3_DISGUISE_INSTANT_OLD=1: Generals' 500 ms transition, as before */
//-------------------------------------------------------------------------------------------------
Bool StealthUpdate::ra3DisguiseInstantOn() const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DISGUISE_INSTANT_OLD");
	const Object *self = getObject();
	return getStealthUpdateModuleData()->m_ra3DisguiseInstant && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!( v != nullptr && v[0] == '1' ) && !self->isEffectivelyDead() && !self->testStatus( OBJECT_STATUS_DESTROYED );
}

//-------------------------------------------------------------------------------------------------
/** (E220 12-08, DISGUISE_INSTANT) what update's transition does at its half-way point (changeVisualDisguise: the drawable made anew, DISGUISED
	* and its model condition, OnDisguiseAs, the sound and FX; only with a drawable, as there) and its last frame's opacity, now (taking it
	* on only: the reveal keeps its transition, STAND-IN). Prints (GGC_RA3_DISGUISE_LOG=1): [ra3disguise] "disguised now" */
//-------------------------------------------------------------------------------------------------
void StealthUpdate::ra3DisguiseNow()
{
	Object *self = getObject();
	m_disguiseTransitionFrames = 0;
	m_disguiseHalfpointReached = true;
	if( self->getDrawable() )
	{
		changeVisualDisguise();
		if( Drawable *draw = self->getDrawable() )
			draw->setEffectiveOpacity( 1.0f, 1.0f );
	}
	static const Bool log = getenv("GGC_RA3_DISGUISE_LOG") != nullptr && getenv("GGC_RA3_DISGUISE_LOG")[0] == '1';
	if( log )
		fprintf( stderr, "[ra3disguise] f%u %s %u: disguised now (no transition)%s\n", (unsigned)TheGameLogic->getFrame(),
			self->getTemplate()->getName().str(), (unsigned)self->getID(), self->getDrawable() ? "" : " (no drawable: nothing done)" );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E233 12-12, the third cycle's L7 FIELD_FIRESTATUS: R49-01 / R49A-1 / R49A-5, E2 + E1: the original's stealth test
	* 4E6AF0 runs in the frame's first segment (4F85CE -> 4EEC90), before every module, and the Mirage tank's InvisibilityTemplate
	* (AlliedAntiVehicleVehicleTech3InvisibilityBroadcastTemplate) writes no ForbiddenConditions: the XSD's default, PREATTACK / FIRING /
	* FIRING_OR_PREATTACK / RELOADING / USING_WEAPON of A..C, which 713310 sets in phase 2 as the weapons' states go; t50a segment r,
	* R50TB-1 / -2, E3: a Guardian in the field stealthed in its shot's frame f, seen from f + 1, seen while it goes on attacking, stealthed
	* again at its last shot + 31 (FiringDuration 3 + ClipReloadTime 27: the frame after it is Ready again), a stop or a move order not
	* sooner) the field's StealthUpdate (RA3FieldFireStatus, the importer's) under rules 4: not while one of the object's weapons was not
	* Ready at this frame's start (Object::ra3WeaponBusyAtFrameStart: the weapons' states as the frame began; our StealthUpdate runs in
	* phase 2, after the AI update's shots, so the states as they are now would show the shot in its own frame; an order does not clear
	* them, as the original's MCs).
	* IS_FIRING_WEAPON not read (the template's ForbiddenStatus; ours comes on a frame before the shot in the Generals attack state, D0 4-3):
	* (E260 12-14, the 51st round's: R51-08 = R51B-25, the original's 14 is lit only while one of its weapons is not Ready, 713310 setting it
	* with PREATTACK / FIRING in one switch, E2 + E1: reading it or not gives the same, E233-D2 made final, no longer a STAND-IN). Without the
	* table (no drawable, GGC_RA3_WEAPON_STATE_MC_OLD=1): as before. GGC_RA3_FIELD_FIRESTATUS_OLD=1: IS_FIRING_WEAPON (the field's three
	* FIRING_* are STEALTH_NOT_WHILE_FIRING_WEAPON), then REINVIS's f + 8, as before */
//-------------------------------------------------------------------------------------------------
Bool StealthUpdate::ra3FieldFireStatusOn() const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FIELD_FIRESTATUS_OLD");
	return getStealthUpdateModuleData()->m_ra3FieldFireStatus && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!( v != nullptr && v[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/** (E233 12-12, L7) the process print (GGC_RA3_FIELD_LOG=1, prints only): a field StealthUpdate turning seen / stealthed, both ways */
//-------------------------------------------------------------------------------------------------
void StealthUpdate::ra3FieldLog( const char *what ) const
{
	static const Bool s_log = getenv("GGC_RA3_FIELD_LOG") != nullptr && getenv("GGC_RA3_FIELD_LOG")[0] == '1';
	if( !s_log || !getStealthUpdateModuleData()->m_ra3FieldFireStatus )
		return;
	const Object *self = getObject();
	fprintf( stderr, "[ra3field] f%u %u %s %s; the weapon states at the frame's start %d %d %d, IS_FIRING_WEAPON %d, reinvisibility frame %u, %s\n",
		(unsigned)TheGameLogic->getFrame(), (unsigned)self->getID(), self->getTemplate()->getName().str(), what,
		self->ra3WeaponStateAtFrameStart( 0 ), self->ra3WeaponStateAtFrameStart( 1 ), self->ra3WeaponStateAtFrameStart( 2 ),
		self->getStatusBits().test( OBJECT_STATUS_IS_FIRING_WEAPON ) ? 1 : 0, (unsigned)m_ra3ReinvisFrame,
		ra3FieldFireStatusOn() ? "the weapons' states (FIELD_FIRESTATUS)" : "IS_FIRING_WEAPON (FIELD_FIRESTATUS_OLD)" );
}

//---------------------------------------------------------------------------------------~-_-~-_-~-
void StealthUpdate::receiveGrant( Bool active, UnsignedInt frames )
{
  Object *obj = getObject();
  if ( obj == nullptr )
    return;

  if (this->canDisguise())
    return; //so bombtrucks and stuff do not get foiled by this.

	//Kris: Turn it off if we pass in FALSE for active.
	if( !active && m_enabled )
	{
		//markAsDetected();
	}

	const Bool ra3WasOn = m_enabled;	// (rules 4, E88 11-29, R41C-7: a grant it has already, 4F98B0's node there)
	m_enabled = active;

	if( m_enabled )
	{
		//On
		// OpenCNC (rules 4, E88 11-29, R41C-7; 4F98B0, E1) a new grant is judged at once (4E6AF0: stealthed when nothing forbids it
		// and its reinvisibility frame has come), one it has already only lasts longer (its update judges it). GGC_RA3_REINVIS_OLD=1:
		// stealthed at once, as before
		if( ra3ReinvisOn() )
		{
			obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_CAN_STEALTH ) );
			if( !ra3WasOn && !ra3ReinvisWaits() && allowedToStealth( calcStealthOwner() ) )
				obj->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ) );
		}
		else
			obj->setStatus( MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_CAN_STEALTH, OBJECT_STATUS_STEALTHED ) );
		m_stealthAllowedFrame = TheGameLogic->getFrame();
	  setWakeFrame( obj, UPDATE_SLEEP_NONE );
		m_framesGranted = frames;
	}
	else
	{
		//Off
		// OpenCNC (rules 4, E88 11-29, R41C-7) seen from now on: its reinvisibility frame
		if( obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
			ra3NoteSeen();
		obj->clearStatus( MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_CAN_STEALTH, OBJECT_STATUS_STEALTHED ) );
		m_stealthAllowedFrame = FOREVER;
		m_framesGranted = 0;
		Drawable *draw = obj->getDrawable();
		if( draw )
		{
			draw->setEffectiveOpacity( 1.0f );
		}
	}

  const ContainModuleInterface *contain = obj->getContain();
  if ( contain && contain->isRiderChangeContain() )
  {
    const Object *rider = contain->friend_getRider();
    if ( rider )
    {
      StealthUpdate *riderStealth = rider->getStealth();
      if ( riderStealth )
        riderStealth->receiveGrant( active, frames );
    }
  }



}


//-------------------------------------------------------------------------------------------------
Bool StealthUpdate::allowedToStealth( Object *stealthOwner ) const
{
	const Object *self = getObject();
	const StealthUpdateModuleData *data = getStealthUpdateModuleData();
	UnsignedInt now = TheGameLogic->getFrame();

	UnsignedInt flags = data->m_stealthLevel;
	if( self != stealthOwner )
	{
		//Extract the rules from the rider's stealthupdate module data instead
		//of our own, because the rider determines if the container can stealth or not.

    const StealthUpdate *stealthUpdate = stealthOwner->getStealth();
		if( stealthUpdate )
		{
			flags = stealthUpdate->getStealthLevel();
		}
	}

	//With regards to slaves that stealth with us, we need to all be stealthed or not at all. If
	//any of the slaves can't stealth, then reveal everyone!
	if( self->isKindOf( KINDOF_SPAWNS_ARE_THE_WEAPONS ) )
	{
		SpawnBehaviorInterface *sbInterface = self->getSpawnBehaviorInterface();
		if( sbInterface )
		{
			if( !sbInterface->areAllSlavesStealthed() )
			{
				sbInterface->revealSlaves();
				return FALSE;
			}
		}
	}

	if( flags & STEALTH_NOT_WHILE_ATTACKING && self->getStatusBits().test( OBJECT_STATUS_IS_FIRING_WEAPON ) )
	{
		//Doesn't stealth while aggressive (includes approaching).
		return FALSE;
	}

	if( flags & STEALTH_NOT_WHILE_USING_ABILITY && self->getStatusBits().test( OBJECT_STATUS_IS_USING_ABILITY ) )
	{
		//Doesn't stealth while using a special ability (starting with preparation, which takes place after unpacking).
		return FALSE;
	}

	if( flags & STEALTH_ONLY_WITH_BLACK_MARKET && m_nextBlackMarketCheckFrame < now )
	{
		//randomize timer a little incase we have a whole bunch on the same frame.
		m_nextBlackMarketCheckFrame += data->m_blackMarketCheckFrames + GameLogicRandomValue( 0, 10 );

		//If we can't find an active black market, then we can't stealth.
		Bool blackMarket = FALSE;
		self->getControllingPlayer()->iterateObjects( isBlackMarket, &blackMarket );
		if( !blackMarket )
		{
			return FALSE;
		}
	}

	if( !stealthOwner->getStatusBits().test( OBJECT_STATUS_CAN_STEALTH ) )
	{
		return FALSE;
	}

	const UnsignedInt *lastDamageTimestamp = self->getBodyModule()->getLastDamageTimestamp();
	if( flags & STEALTH_NOT_WHILE_TAKING_DAMAGE && lastDamageTimestamp && *lastDamageTimestamp >= now - 1 )
	{
#if RETAIL_COMPATIBLE_CRC || PRESERVE_STRUCTURE_STEALTH_DURING_REPAIR
		//Only if it's not healing damage.
		if( self->getBodyModule()->getLastDamageInfo()->in.m_damageType != DAMAGE_HEALING )
#endif
		{
#if RETAIL_COMPATIBLE_CRC
			//But it's initialized to 0xffffffff so we don't think we took damage on the first frame.
			if( *lastDamageTimestamp != 0xffffffff )
#endif
			{
				//Can't stealth if we just took damage in the last frame or two.
				return FALSE;
			}
		}
	}

	// OpenCNC (multi-game 1.3.12): not while really damaged (Command & Conquer 3's stealth tank: REALLYDAMAGED); its body's
	// damage state, not its model
	if( (flags & STEALTH_NOT_WHILE_REALLY_DAMAGED) && self->getBodyModule()->getDamageState() >= BODY_REALLYDAMAGED )
		return FALSE;

	//We need all required status or else we fail
	if( !self->getStatusBits().testForAll( data->m_requiredStatus ) )
		return FALSE;

	//If we have any forbidden statii, then fail
	if( self->getStatusBits().testForAny( data->m_forbiddenStatus ) )
		return FALSE;


	// OpenCNC (rules 4, E233 12-12, L7 FIELD_FIRESTATUS: ra3FieldFireStatusOn) the Mirage field's: not while one of its weapons was not Ready at
	// the frame's start; known (0 / 1): IS_FIRING_WEAPON not read below. -1 (the HEAD's way, no drawable, the table's old way): as before
	const Int ra3Busy = ra3FieldFireStatusOn() ? self->ra3WeaponBusyAtFrameStart() : -1;
	if( ra3Busy > 0 )
		return FALSE;

	//Do a quick preliminary test to see if we are restricted by firing particular weapons and we fired a shot last frame or this frame.
	if( ra3Busy < 0 && flags & STEALTH_NOT_WHILE_FIRING_WEAPON && self->getStatusBits().test( OBJECT_STATUS_IS_FIRING_WEAPON ) )
	{
		if( (flags & STEALTH_NOT_WHILE_FIRING_WEAPON) == STEALTH_NOT_WHILE_FIRING_WEAPON )
		{
			//Not allowed to stealth while firing ANY weapon!
			return FALSE;
		}

		//Now do weapon specific checks.
		Weapon *weapon;
		UnsignedInt lastFrame = TheGameLogic->getFrame() - 1;

		if( flags & STEALTH_NOT_WHILE_FIRING_PRIMARY )
		{
			//Check primary weapon status
			weapon = self->getWeaponInWeaponSlot( PRIMARY_WEAPON );
			if( weapon && weapon->getLastShotFrame() >= lastFrame )
			{
				return FALSE;
			}
		}
		if( flags & STEALTH_NOT_WHILE_FIRING_SECONDARY )
		{
			//Check secondary weapon status
			weapon = self->getWeaponInWeaponSlot( SECONDARY_WEAPON );
			if( weapon && weapon->getLastShotFrame() >= lastFrame )
			{
				return FALSE;
			}
		}
		if( flags & STEALTH_NOT_WHILE_FIRING_TERTIARY )
		{
			//Check tertiary weapon status
			weapon = self->getWeaponInWeaponSlot( TERTIARY_WEAPON );
			if( weapon && weapon->getLastShotFrame() >= lastFrame )
			{
				return FALSE;
			}
		}
	}

	const Object *containedBy = self->getContainedBy();
	if( containedBy )
	{
		ContainModuleInterface *contain = containedBy->getContain();
		if( contain && !contain->isGarrisonable() )
		{
			return FALSE;
		}
	}

  //new past-alpha feature, grr...
	if( flags & STEALTH_NOT_WHILE_RIDERS_ATTACKING )
	{
    ContainModuleInterface *myContain = self->getContain();
    if ( myContain && myContain->isPassengerAllowedToFire() )
    {
      if ( myContain->isAnyRiderAttacking() )
        return FALSE;

    }
  }



	const PhysicsBehavior *physics = self->getPhysics();
	if ((flags & STEALTH_NOT_WHILE_MOVING) && physics != nullptr &&
					physics->getVelocityMagnitude() > getStealthUpdateModuleData()->m_stealthSpeed)
		return FALSE;

	if( self->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSTEALTHED))
	{
		//We can't stealth because a script disabled this ability for this object!
		return FALSE;
	}

	return TRUE;
}


//---------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
void StealthUpdate::hintDetectableWhileUnstealthed()
{
	Object *self = getObject();
	const StealthUpdateModuleData *md = getStealthUpdateModuleData();

	if( self && md->m_hintDetectableStates.testForAny( self->getStatusBits() ) )
	{
		if ( self->getControllingPlayer() == rts::getObservedOrLocalPlayer() )
		{
			Drawable *selfDraw = self->getDrawable();
			if ( selfDraw )
				selfDraw->setSecondMaterialPassOpacity( 1.0f );
		}
	}
}



//-------------------------------------------------------------------------------


Real StealthUpdate::getFriendlyOpacity() const
{
	return getStealthUpdateModuleData()->m_friendlyOpacityMin;
}


//=============================================================================
// indicate how the given unit is "stealthed" with respect to a given player.
StealthLookType StealthUpdate::calcStealthedStatusForPlayer(const Object* obj, const Player* player)
{
	/*
		for stealthy things, there are these distinct "logical" states:

		-- not stealthed at all (ie, totally visible)
		-- stealthed
		-- stealthed-but-detected

		and the following visual states:

		-- normal (n)
		-- invisible (i)
		-- stealthed-but-visible-to-friendly-folks (sv)
		-- stealthed-but-visible-to-everyone-due-to-being-detected (sd)

		Let's be ubergeeks and make a matrix of the possibilities:

								Ally		Nonally
		normal:			(n)			(n)
		stealthed:	(sv)		(i)
		detected:		(sd)		(sd)


		Or, to put it another way:

		If normal, you always appear normal.
		If stealthed (and not detected), you appear as (sv) to allies and (i) to others.
		If detected, you always appears as (sd).

		Sorry, there is one more condition, stealthed, but visible to friendly folks, YET detected
		In this state we render ourselves visible and we ovlerlay the detection effect as a warning
		we'll call this STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED


	*/


	if (obj->isEffectivelyDead())
		return STEALTHLOOK_NONE;			// making sure he turns visible when he dies

	if( obj->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
	{
		const Team* team = obj->getTeam();
		Relationship r = team ? team->getRelationship(player->getDefaultTeam()) : NEUTRAL;
		if( !player->isPlayerActive() )
		{
			//Observer players are friends to everyone!
			r = ALLIES;
		}

// srj sez: disguised stuff doesn't work well when combined with the normal "detected" stuff.
// so special case it here.
		if (canDisguise())
		{
			if (r != ALLIES && isDisguised())
				return STEALTHLOOK_DISGUISED_ENEMY;
			else
				return STEALTHLOOK_NONE;
		}

		if( obj->getStatusBits().test( OBJECT_STATUS_DETECTED ) )			// we're detected.
		{
			if (r == ALLIES)// if we're friendly to the given player, detection DOES matter though.
				return STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED;
			else
				return STEALTHLOOK_VISIBLE_DETECTED;
		}
		else
		{
			if (r == ALLIES)
			{
				// if we're friendly to the given player, detection doesn't matter.
				return STEALTHLOOK_VISIBLE_FRIENDLY;
			}
			else
			{
// srj sez: disguised stuff doesn't work well when combined with the normal "detected" stuff.
// so special case it above.
//				if( getStealthUpdateModuleData()->m_teamDisguised )
//				{
//					return STEALTHLOOK_DISGUISED_ENEMY;
//				}
				// we're effectively hidden.
				return STEALTHLOOK_INVISIBLE;
			}
		}
	}
	else
	{
		return STEALTHLOOK_NONE;
	}
}

//-------------------------------------------------------------------------------------------------
Object* StealthUpdate::calcStealthOwner()
{
	const StealthUpdateModuleData *data = getStealthUpdateModuleData();
	//If we are going to use the rider for stealth rules, then we need to separate the
	//rider and the container. The rider will determine if the container is stealthed or
	//not.
	if( data->m_useRiderStealth )
	{
		//We're actually going to logically check the rider as the stealth owner, but the
		//stealth effects will go on the container.
		ContainModuleInterface *contain = getObject()->getContain();
		if( contain )
		{
			const ContainedItemsList *riderList = contain->getContainedItemsList();
			ContainedItemsList::const_iterator riderIterator;
			riderIterator = riderList->begin();
			if( riderIterator != riderList->end() )
			{
				//Return this rider!
				return *riderIterator;
			}
		}
	}
	//Not applicable, return ourself.
	return getObject();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpdateSleepTime StealthUpdate::calcSleepTime() const
{
	return m_enabled ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
/** The update callback. */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime StealthUpdate::update()
{

	// restore disguise if we need to from a game load
	if( m_xferRestoreDisguise == TRUE )
	{
		Drawable *draw = getObject()->getDrawable();
		Bool wasHidden = FALSE;

		// hack! if drawable was hidden (such as if we're inside a container) we must keep that state
		if( draw && draw->isDrawableEffectivelyHidden() )
			wasHidden = TRUE;

		// do the change (we get a new drawable from this)
		changeVisualDisguise();

		// restore hidden state in the new drawable
		draw = getObject()->getDrawable();
		if( wasHidden && draw )
			draw->setDrawableHidden( TRUE );

	}

	Object *self = getObject();
	Object *stealthOwner = calcStealthOwner();

	UnsignedInt stealthDelay;

	if( self == stealthOwner )
	{
		const StealthUpdateModuleData *data = getStealthUpdateModuleData();
		stealthDelay = data->m_stealthDelay;
	}
	else
	{
		//Extract the rules from the rider's stealthupdate module data instead
		//of our own, because the rider determines if the container can stealth or not.
    const StealthUpdate *stealthUpdate = stealthOwner->getStealth();
		if( stealthUpdate )
		{
			stealthDelay = stealthUpdate->getStealthDelay();
		}
	}

	UnsignedInt now = TheGameLogic->getFrame();

/// @todo srj -- improve sleeping behavior. we currently just sleep when not enabled,
// and demand every-frame attention when enabled. this could probably be smartened.

	if( !m_enabled )
	{
		return calcSleepTime();
	}

	Drawable* draw = self->getDrawable();

	if( draw )
	{
		const StealthUpdateModuleData *data = getStealthUpdateModuleData();
		//Are we disguise transitioning (either gaining or losing disguise look?)
		/** @todo srj -- evil hack here... this whole heat-vision thing is fucked.
			don't want it on mines but no good way to do that. hack for now. */
		if (self->isKindOf(KINDOF_MINE))
		{
			// special case for mines
			draw->setEffectiveOpacity( 0.0f, 0.0f );
		}
		else if( m_disguiseTransitionFrames )
		{
			m_disguiseTransitionFrames--;
			Real factor;
			if( m_transitioningToDisguise )
			{
				factor = 1.0f - ( (Real)m_disguiseTransitionFrames / (Real)data->m_disguiseTransitionFrames );
			}
			else
			{
				factor = 1.0f - ( (Real)m_disguiseTransitionFrames / (Real)data->m_disguiseRevealTransitionFrames );
			}
			if( factor >= 0.5f && !m_disguiseHalfpointReached )
			{
				//Switch models at the halfway point
				changeVisualDisguise();

				// TheSuperHackers @fix Skyaero 06/05/2025 obtain the new drawable
				draw = getObject()->getDrawable();

				m_disguiseHalfpointReached = true;
			}
			//Opacity ranges from full to none at midpoint and full again at the end
			Real opacity = fabs( 1.0f - (factor * 2.0f) );
			Real overrideOpacity = opacity < 1.0f ? 0.0f : 1.0f;
			draw->setEffectiveOpacity( opacity, overrideOpacity );
			if( !m_disguiseTransitionFrames && !m_transitioningToDisguise )
			{
				//We're finished removing disguise so turn off stealth update.
				m_enabled = false;
				self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ) );
				self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DETECTED ) );
				return calcSleepTime();
			}
		}
		else
		{
			draw->setEffectiveOpacity( 0.5f + ( Sin( m_pulsePhase ) * 0.5f ) );
			// between one half and full opacity
			m_pulsePhase += m_pulsePhaseRate;
		}
	}

/// @todo srj -- do we need to do this EVERY frame?
	Real revealDistance = getRevealDistanceFromTarget();
	if( revealDistance > 0.0f )
	{
		AIUpdateInterface *ai = self->getAI();
		if( ai )
		{
			Object *target = ai->getCurrentVictim();
			if( target )
			{
				Real distSqrd = ThePartitionManager->getDistanceSquared( self, target, FROM_CENTER_2D );
				if( distSqrd <= revealDistance * revealDistance )
				{
					//We're close enough to reveal ourselves
					markAsDetected();
					return calcSleepTime();
				}
			}
		}
	}

	//Deal with temporary stealth.
	if( m_framesGranted > 0 )
	{
		m_framesGranted--;

		//If the last AI command given was by the player... then LOSE the stealth now!
		AIUpdateInterface *ai = self->getAI();
		if( ai )
		{
			if( ai->getLastCommandSource() == CMD_FROM_PLAYER && !getStealthUpdateModuleData()->m_grantKeptOnCommands )
			{
				//No exploits :)
				receiveGrant( FALSE );
			}
		}
		if( m_framesGranted == 0 )
		{
			//Disable it now that it has officially expired.
			receiveGrant( FALSE );
		}
	}

	if( allowedToStealth( stealthOwner ) )
	{
		// If I can stealth, don't attempt to Stealth until the timer is zero.
		if( m_stealthAllowedFrame > now )
		{
			return calcSleepTime();
		}

		// OpenCNC (rules 4, E88 11-29, R41C-7; 4E33C0 / 4E6AF0, E1) nor before its reinvisibility frame (GGC_RA3_REINVIS_OLD=1: as before)
		if( ra3ReinvisWaits() )
		{
			return calcSleepTime();
		}

		// If we haven't stealthed yet( still destealthed ), play stealthOn here
		//if ( ( self->getStatusBits() && OBJECT_STATUS_STEALTHED ) == 0 )
		if( !self->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
		{
			AudioEventRTS soundEvent = *self->getTemplate()->getSoundStealthOn();
			soundEvent.setObjectID(self->getID());
			TheAudio->addAudioEvent( &soundEvent );
		}

		if( !self->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
			ra3FieldLog( "stealthed" );	// (E233 12-12, L7: prints only)
		// The timer is zero, so if we aren't stealthed, do so now!
		self->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ) );
	}
	else
	{
		// OpenCNC (rules 4, E88 11-29, R41C-7; 4DC260 / 4D8AF0 / 4E6AF0, E1) the frame it turns visible: its reinvisibility frame
		// (only then: not put back while it stays visible)
		if( self->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
			ra3NoteSeen();
		if( self->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
			ra3FieldLog( "seen" );	// (E233 12-12, L7: prints only)
		m_stealthAllowedFrame = now + stealthDelay;

		// if you are destealthing on your own free will, play sound for all to hear
		if( self->getStatusBits().test( OBJECT_STATUS_STEALTHED ) )
		{
			AudioEventRTS soundEvent = *self->getTemplate()->getSoundStealthOn();
			soundEvent.setObjectID(self->getID());
			TheAudio->addAudioEvent( &soundEvent );
		}

		self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ) );

		hintDetectableWhileUnstealthed();
	}

	// OpenCNC (rules 4, Phase 1C GLOBAL_SETTINGS_1C: InvisibilityManagerSettings CamouflageDetectorObjectFilter, 0x4DF5F0, E1 + E2)
	const StealthUpdateModuleData *camoData = getStealthUpdateModuleData();
	if (camoData->m_ra3Camouflage && RA3GlobalSettings1C::globalSettings1COn() &&
	    self->getStatusBits().test(OBJECT_STATUS_STEALTHED) && m_detectionExpiresFrame <= now && ThePartitionManager)
	{
		const Real revealDist = camoData->m_revealDistanceFromTarget > 0.0f ? camoData->m_revealDistanceFromTarget : self->getVisionRange();
		if (revealDist > 0.0f)
		{
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(self, revealDist, FROM_CENTER_2D, nullptr);
			MemoryPoolObjectHolder hold(iter);
			for (Object *other = iter->first(); other; other = iter->next())
			{
				if (RA3GlobalSettings1C::matchesCamouflageDetector(other, self))
				{
					markAsDetected();
					break;
				}
			}
		}
	}

	Bool detectedStatusChangedThisFrame = FALSE;
	if (m_detectionExpiresFrame > now)
	{
		// if this is the first time being detected, play stealth off sound
		if( !self->getStatusBits().test( OBJECT_STATUS_DETECTED ) )
		{
			detectedStatusChangedThisFrame = TRUE;
			AudioEventRTS soundEvent = *self->getTemplate()->getSoundStealthOff();
			soundEvent.setObjectID(self->getID());
			TheAudio->addAudioEvent( &soundEvent );
		}

		self->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DETECTED ) );
	}
	else
	{
		// if this is the first time your clearing the detected status, play the stealth on sound
		if( self->getStatusBits().test( OBJECT_STATUS_DETECTED ) )
		{
			detectedStatusChangedThisFrame = TRUE;
			//Only play sound effect if the selected object is controllable.
			if( self->isLocallyControlled() )
			{
				AudioEventRTS soundEvent = *self->getTemplate()->getSoundStealthOn();
				soundEvent.setObjectID(self->getID());
				TheAudio->addAudioEvent( &soundEvent );
			}
		}

		self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DETECTED ) );
	}

	if ( detectedStatusChangedThisFrame )
	{
		//do the trick where we tell our container to recals his apparent controlling player
		//since I may have just become either detected or undetected
		if ( self->isContained() )
		{
			Object *container = self->getContainedBy();
			if ( container )
			{
				ContainModuleInterface *contain = container->getContain();
				if( contain && contain->isGarrisonable() )
				{
					contain->recalcApparentControllingPlayer();
				}
			}
		}

	}



	if (draw)
	{
		StealthLookType stealthLook = calcStealthedStatusForPlayer( self, rts::getObservedOrLocalPlayer() );
		draw->setStealthLook( stealthLook );
	}

	return calcSleepTime();
}

//-------------------------------------------------------------------------------------------------
void setWakeupIfInRange( Object *obj, void *userData)
{
	Object *victim = (Object *)userData;
	AIUpdateInterface *ai = obj->getAI();
	if (!ai) {
		return;
	}

	Real vision = obj->getVisionRange();

	Coord3D srcpos = *obj->getPosition();
	Coord3D dstpos = *victim->getPosition();

	srcpos.sub(dstpos);
	if (srcpos.length() > vision)
		return;

	ai->wakeUpAndAttemptToTarget();

//	if( obj->isKindOf( KINDOF_SELECTABLE ) && ( obj->isAbleToAttack() || !obj->isKindOf( KINDOF_STRUCTURE ) )) {
//		Drawable *draw = obj->getDrawable();
//		if( draw ) {
//			draw->setEmoticon( "Emoticon_Alarm", 5000 );
//		}
//	}
}


//-------------------------------------------------------------------------------------------------
void StealthUpdate::markAsDetected(UnsignedInt numFrames)
{
	Object *self = getObject();
	Object *stealthOwner = calcStealthOwner();

	UnsignedInt stealthDelay, orderIdlesToAttack;
	if( self == stealthOwner )
	{
		const StealthUpdateModuleData *data = getStealthUpdateModuleData();
		//Use the standard module data information (because we stealth ourself)
		stealthDelay = data->m_stealthDelay;
		orderIdlesToAttack = data->m_orderIdleEnemiesToAttackMeUponReveal;
	}
	else
	{
		//Extract the rules from the rider's stealthupdate module data instead
		//of our own, because the rider determines if the container can stealth or not.
    const StealthUpdate *stealthUpdate = stealthOwner->getStealth();
		if( stealthUpdate )
		{
			stealthDelay = stealthUpdate->getStealthDelay();
			orderIdlesToAttack = stealthUpdate->getOrderIdleEnemiesToAttackMeUponReveal();
		}
	}


	Player *thisPlayer = self->getControllingPlayer();

	//If we are disguised, remove the disguise permanently!
	if( isDisguised() )
	{
		disguiseAsObject( nullptr );
	}

	UnsignedInt now = TheGameLogic->getFrame();
	if( !numFrames )
	{
		//Kris:
		//If numFrames is zero (the default value), use the stealth delay specified in the ini file.
		m_detectionExpiresFrame = now + stealthDelay;
	}
	else if ( m_detectionExpiresFrame < now + numFrames )
	{
		m_detectionExpiresFrame = now + numFrames;
	}

	if( orderIdlesToAttack )
	{
		// This can't be a partitionmanager thing, because we need to know which objects can see
		// us. Therefore, walk the play list, and for each player that considers us an enemy,
		// check if any of their units can see us.

		Int numPlayers = ThePlayerList->getPlayerCount();
		for (Int n = 0; n < numPlayers; ++n)
		{

			Player *player = ThePlayerList->getNthPlayer(n);
			if (!player)
				continue;

			if (player->getRelationship(thisPlayer->getDefaultTeam()) != ENEMIES)
				continue;

			player->iterateObjects(setWakeupIfInRange, self);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void StealthUpdate::disguiseAsObject( const Object *target )
{
	Object *self = getObject();
	const StealthUpdateModuleData *data = getStealthUpdateModuleData();
	if( target && target->getControllingPlayer() )
	{
    StealthUpdate* stealth = target->getStealth();
		if( stealth && stealth->getDisguisedTemplate() )
		{
			m_disguiseAsTemplate				= stealth->getDisguisedTemplate();
			m_disguiseAsPlayerIndex			= stealth->getDisguisedPlayerIndex();
		}
		else
		{
			m_disguiseAsTemplate				= target->getTemplate();
			m_disguiseAsPlayerIndex			= target->getControllingPlayer()->getPlayerIndex();
		}

		m_enabled										= true;
		m_transitioningToDisguise		= true; //Means we are gaining disguise over time.
		m_disguiseTransitionFrames	= data->m_disguiseTransitionFrames;
		m_disguiseHalfpointReached  = false;

		//Wake up so I can process!
		setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
		// OpenCNC (rules 4, E220 12-08, 10'-e DISGUISE_INSTANT: R48C-9, 7CA0D0 in the trigger frame) no transition: the disguise now
		if( ra3DisguiseInstantOn() )
			ra3DisguiseNow();

	}
	else if( m_disguised )
	{
		m_disguiseAsTemplate				= nullptr;
		m_disguiseAsPlayerIndex			= 0;
		m_disguiseTransitionFrames	= data->m_disguiseRevealTransitionFrames;
		m_transitioningToDisguise		= false; //Means we are losing the disguise over time.
		m_disguiseHalfpointReached  = false;
		// OpenCNC (rules 4, E238 12-12, the third cycle's group 2 no. 11 L5b DISGUISE_REVEAL_INSTANT: R50-26 (2) = r50_result_D-cont R50-26 2
		// (R50D-55), E2: 753BB0 clears the object's +0xC8 0x200 (disguised), sends 737980(module, 1) (its own look again), clears the
		// module's +0xC0..+0xD0, +0xD4 = -1, refreshes the drawing, then clears 0x1000, in the one call: no timer, no transition) a Red Alert 3
		// disguise (RA3DisguiseInstant) is taken off in the frame it is asked: what update's reveal transition does at its half-way point
		// (changeVisualDisguise: its own drawable again, DISGUISED and its model condition off, the reveal sound and FX) and at its end (the
		// update off, STEALTHED and DETECTED off), now. Only with a drawable, as there (STAND-IN: none, the transition as before). Under
		// DISGUISE_INSTANT's way (ra3DisguiseInstantOn: rules 4, not dying). STAND-IN: who asks it ours (detection, the AI states' exits, the
		// Mirage tank's move), not 753BB0's eight callers (753C70's event mask for non-infantry not built). GGC_RA3_DISGUISE_REVEAL_INSTANT_OLD=1:
		// Generals' 500 ms reveal (DISGUISED off at its half-way point, 4 frames; STEALTHED at its end, 8), as before
		// (rules 4, E256 12-14, DISGUISE_DISABLE_REVEAL: R51-80 = R51E-60, E2 + E1) 753C70's event mask is built now: a non-infantry disguised
		// unit put USER_PARALYZED / EMP / PARALYZED / UNMANNED loses its disguise here then (RA3DisguiseUpdate::ra3NoteDisabled from
		// Object::setDisabledUntil); the other askers still ours
		const char *revealOld = GGC_LOGIC_ENV( "GGC_RA3_DISGUISE_REVEAL_INSTANT_OLD" );
		if( ra3DisguiseInstantOn() && !( revealOld != nullptr && revealOld[0] == '1' ) && self->getDrawable() )
		{
			m_disguiseTransitionFrames = 0;
			m_disguiseHalfpointReached = true;
			changeVisualDisguise();
			if( Drawable *own = self->getDrawable() )
				own->setEffectiveOpacity( 1.0f, 1.0f );
			m_enabled = false;
			self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_STEALTHED ) );
			self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DETECTED ) );
			static const Bool revealLog = getenv("GGC_RA3_DISGUISE_LOG") != nullptr && getenv("GGC_RA3_DISGUISE_LOG")[0] == '1';
			if( revealLog )
				fprintf( stderr, "[ra3disguise] f%u %s %u: revealed now (no transition)\n", (unsigned)TheGameLogic->getFrame(),
					self->getTemplate()->getName().str(), (unsigned)self->getID() );
		}
	}

	Drawable *draw = self->getDrawable();
	if( draw && draw->isSelected() )
	{
		TheControlBar->markUIDirty();
	}

}

//-------------------------------------------------------------------------------------------------
// OpenCNC (Red Alert 3, R5.10): as disguiseAsObject, with the template and the player given (what a Mirage tank
// standing still looks like: a tree, the neutral player's)
//-------------------------------------------------------------------------------------------------
void StealthUpdate::disguiseAsTemplate( const ThingTemplate *tmpl, Int playerIndex )
{
	if( !tmpl || !ThePlayerList->getNthPlayer( playerIndex ) )
	{
		disguiseAsObject( nullptr );
		return;
	}
	const StealthUpdateModuleData *data = getStealthUpdateModuleData();
	m_disguiseAsTemplate				= tmpl;
	m_disguiseAsPlayerIndex			= playerIndex;
	m_enabled										= true;
	m_transitioningToDisguise		= true;
	m_disguiseTransitionFrames	= data->m_disguiseTransitionFrames;
	m_disguiseHalfpointReached  = false;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
	// OpenCNC (rules 4, E220 12-08, 10'-e DISGUISE_INSTANT) the prop's disguise without a transition too
	if( ra3DisguiseInstantOn() )
		ra3DisguiseNow();

	Drawable *draw = getObject()->getDrawable();
	if( draw && draw->isSelected() )
	{
		TheControlBar->markUIDirty();
	}
}

//-------------------------------------------------------------------------------------------------
void StealthUpdate::changeVisualDisguise()
{
	Object *self = getObject();
	const StealthUpdateModuleData *data = getStealthUpdateModuleData();

	Drawable *draw = self->getDrawable();
	// We need to maintain our selection across the un/disguise, so pull selected out here.
	Bool selected = draw->isSelected();

	if( m_disguiseAsTemplate )
	{
		Player *player = ThePlayerList->getNthPlayer( m_disguiseAsPlayerIndex );

		ModelConditionFlags flags = draw->getModelConditionFlags();

		// OpenCNC (Red Alert 3, R10.15; the user's issue 25): disguised as a prop (the Mirage tank as a tree: a
		// GameObject of no KindOf, PrimageDisguise_Tree01; the spy's and the Sudden transport's are units), it keeps
		// its own drawable for its own player and its allies (and the observers): its disguise draw (RA3ModelDraw,
		// InvertStealthOpacity) shows the tree with it, as in Red Alert 3; the others see the tree only. What reaches
		// the logic (its physics reset) is done either way
		const Player *viewer = ThePlayerList->getLocalPlayer();
		const Bool keepOwn = TheGlobalData->m_ra3Only && !m_disguiseAsTemplate->isKindOf( KINDOF_SELECTABLE ) && viewer &&
			!( self->getControllingPlayer()->getRelationship( viewer->getDefaultTeam() ) != ALLIES && viewer->isPlayerActive() );
		if( keepOwn )
		{
			if( self->getPhysics() )
				self->getPhysics()->resetDynamicPhysics();
		}
		else
		{

		//Get rid of the old instance!
		TheGameClient->destroyDrawable( draw );

		draw = TheThingFactory->newDrawable( m_disguiseAsTemplate );
		if( draw )
		{
			TheGameLogic->bindObjectAndDrawable(self, draw);
			draw->setPosition( self->getPosition() );
			draw->setOrientation( self->getOrientation() );
			draw->setModelConditionFlags( flags );
			draw->updateDrawable(TheFramePacer->getActualLogicTimeScaleOverFpsRatio());
			if( self->getPhysics() )	// (OpenCNC, R5.10: a Red Alert 3 object may have none)
				self->getPhysics()->resetDynamicPhysics();
			if( selected )
			{
				TheInGameUI->selectDrawable( draw );
			}
			Player *clientPlayer = ThePlayerList->getLocalPlayer();
			if( self->getControllingPlayer()->getRelationship( clientPlayer->getDefaultTeam() ) != ALLIES && clientPlayer->isPlayerActive() )
			{
				//Neutrals and enemies will see this disguised unit as the team it's disguised as.
				if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
					draw->setIndicatorColor( player->getPlayerNightColor() );
				else
					draw->setIndicatorColor( player->getPlayerColor() );
			}
			else
			{
				//If it's on our team or our ally's team, then show it's true colors.
				if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
					draw->setIndicatorColor( self->getNightIndicatorColor() );
				else
					draw->setIndicatorColor( self->getIndicatorColor() );
			}
		}
		}

		// OpenCNC (rules 4, E153 12-05, package 9B Lua: LUA-1; 737980 Disguise_sendOnDisguiseAs, strings C3F180, E2;
		// claude_docs/pkg9_1205.md) the object scripts' OnGenericEvent(self, "onDisguiseAs", <the disguise's asset id: instanceHash
		// of its name, decimal>): the Sudden transport's hides the disguise model's upgrade parts (drawn only, not in the CRC). On
		// the disguise's drawable (none for a prop disguise kept on its own). GGC_RA3_DISGUISE_LUA_OLD=1: none, as before
		if( !keepOwn && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!( GGC_LOGIC_ENV("GGC_RA3_DISGUISE_LUA_OLD") && GGC_LOGIC_ENV("GGC_RA3_DISGUISE_LUA_OLD")[0] == '1' ) )
		{
			char id[16];
			snprintf( id, sizeof(id), "%u", (unsigned)Sage::instanceHash( m_disguiseAsTemplate->getName().str() ) );
			RA3ObjectScripts::genericEvent2( self, "onDisguiseAs", id );
		}

		//Play a disguise sound!
		AudioEventRTS sound = *self->getTemplate()->getPerUnitSound( "DisguiseStarted" );
		sound.setObjectID( self->getID() );
		TheAudio->addAudioEvent( &sound );

		FXList::doFXPos( data->m_disguiseFX, self->getPosition() );

		m_disguised = true;
		self->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
		self->setModelConditionState( MODELCONDITION_DISGUISED );

		//33) Did the player ever build a "disguisable" unit and never used the disguise ability?
		self->getControllingPlayer()->getAcademyStats()->recordVehicleDisguised();
	}
	else if( m_disguiseAsPlayerIndex != -1 )
	{
		m_disguiseAsPlayerIndex = -1;
		ModelConditionFlags flags = draw->getModelConditionFlags();

		const ThingTemplate *tTemplate = self->getTemplate();

		// (R10.15) its own drawable kept (above): the same again; only what reaches the logic
		if( TheGlobalData->m_ra3Only && draw->getTemplate() == tTemplate )
		{
			if( self->getPhysics() )
				self->getPhysics()->resetDynamicPhysics();
			self->forceRefreshSubObjectUpgradeStatus();
		}
		else
		{

		//Get rid of the old instance!
		TheGameClient->destroyDrawable( draw );

		// TheSuperHackers @fix helmutbuhler 13/04/2025 Fixes missing pointer assignment for the new drawable.
		// This originally caused no runtime crash because the new drawable is allocated at the same address as the previously deleted drawable via the MemoryPoolBlob.
		draw = TheThingFactory->newDrawable( tTemplate );
		if( draw )
		{
			TheGameLogic->bindObjectAndDrawable(self, draw);
			draw->setPosition( self->getPosition() );
			draw->setOrientation( self->getOrientation() );
			draw->setModelConditionFlags( flags );
			draw->updateDrawable(TheFramePacer->getActualLogicTimeScaleOverFpsRatio());
			if( self->getPhysics() )	// (OpenCNC, R5.10: a Red Alert 3 object may have none)
				self->getPhysics()->resetDynamicPhysics();
			if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
				draw->setIndicatorColor( self->getNightIndicatorColor() );
			else
				draw->setIndicatorColor( self->getIndicatorColor() );
			if( selected )
			{
				TheInGameUI->selectDrawable( draw );
			}

			//UGH!
			//A concrete example is the bomb truck. Different payloads are displayed based on which upgrades have been
			//made. When the bomb truck disguises as something else, these subobjects are lost because the vector is
			//stored in W3DDrawModule. When we revert back to the original bomb truck, we call this function to
			//recalculate those upgraded subobjects.
			self->forceRefreshSubObjectUpgradeStatus();
		}
		}

		Bool successfulReveal = false;
		AIUpdateInterface *ai = self->getAI();
		if( ai )
		{
			Object *currTarget = ai->getCurrentVictim();
			if( currTarget )
			{
				successfulReveal = true;
			}
		}

		//Play a reveal sound!
		AudioEventRTS sound;
		if( successfulReveal )
		{
			sound = *self->getTemplate()->getPerUnitSound( "DisguiseRevealedSuccess" );
		}
		else
		{
			sound = *self->getTemplate()->getPerUnitSound( "DisguiseRevealedFailure" );
		}
		sound.setObjectID( self->getID() );
		TheAudio->addAudioEvent( &sound );

		FXList::doFXPos( data->m_disguiseRevealFX, self->getPosition() );
		m_disguised = false;
		self->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_DISGUISED ) );
		self->clearModelConditionState( MODELCONDITION_DISGUISED );
	}

	//Reset the radar (determines color on add)
	TheRadar->removeObject( self );
	TheRadar->addObject( self );

	// couldn't possibly need to restore a disguise now :)
	m_xferRestoreDisguise = FALSE;

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void StealthUpdate::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void StealthUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 3;	// (rules 4, E88 11-29, R41C-7: 3, m_ra3ReinvisFrame)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// stealth allowed frame
	xfer->xferUnsignedInt( &m_stealthAllowedFrame );

	// detection expires frame
	xfer->xferUnsignedInt( &m_detectionExpiresFrame );

	// enabled
	xfer->xferBool( &m_enabled );

	// pulse phase rate
	xfer->xferReal( &m_pulsePhaseRate );

	// pulse phase
	xfer->xferReal( &m_pulsePhase );

	// disguise as player index
	xfer->xferInt( &m_disguiseAsPlayerIndex );

	// disguise as template
	AsciiString name = m_disguiseAsTemplate ? m_disguiseAsTemplate->getName() : AsciiString::TheEmptyString;
	xfer->xferAsciiString( &name );
	if( xfer->getXferMode() == XFER_LOAD )
	{

		m_disguiseAsTemplate = nullptr;
		if( name.isEmpty() == FALSE )
		{

			m_disguiseAsTemplate = TheThingFactory->findTemplate( name );
			if( m_disguiseAsTemplate == nullptr )
			{

				DEBUG_CRASH(( "StealthUpdate::xfer - Unknown template '%s'", name.str() ));
				throw SC_INVALID_DATA;

			}

		}

	}

	// disguise transition frames
	xfer->xferUnsignedInt( &m_disguiseTransitionFrames );

	// disguise halfpoint reached
	xfer->xferBool( &m_disguiseHalfpointReached );

	// transitioning to disguise
	xfer->xferBool( &m_transitioningToDisguise );

	// disguised
	xfer->xferBool( &m_disguised );

	if( version >= 2 )
	{
		xfer->xferUnsignedInt( &m_framesGranted );
	}

	// OpenCNC (rules 4, E88 11-29, R41C-7) the reinvisibility frame
	if( version >= 3 )
	{
		xfer->xferUnsignedInt( &m_ra3ReinvisFrame );
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void StealthUpdate::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

	//
	// we will need to restore our disguise when the game is ready to run ... NOTE that we
	// cannot restore it here because if we called changeVisualDisguise() it would
	// destroy our drawable and create new stuff.  The destruction of a drawable during
	// a load is *very* bad ... it has a snapshot instance in the game state, other things
	// may be pointing at it etc.
	//
	if( isDisguised() )
		m_xferRestoreDisguise = TRUE;

}
