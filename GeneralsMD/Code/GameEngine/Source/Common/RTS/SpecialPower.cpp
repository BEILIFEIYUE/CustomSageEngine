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

// FILE: SpecialPower.cpp /////////////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2002
// Desc:   Special power templates and the system that holds them
// Edited: Kris Morness -- July 2002 (added BitFlag system)
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/WeaponEffect.h"
#include "Common/GlobalData.h"
#include "Common/BitFlagsIO.h"
#include "Common/SageGame.h"
#include "GameLogic/AIPathfind.h"	// (S-A5: Pathfinder::ra3Rules4Game)
#include "Common/Upgrade.h"	// (rules 4, MC-1: UpgradeTemplate::ra3DepOn)


// GLOBAL /////////////////////////////////////////////////////////////////////////////////////////
SpecialPowerStore *TheSpecialPowerStore = nullptr;

#define DEFAULT_DEFECTION_DETECTION_PROTECTION_TIME_LIMIT (LOGICFRAMES_PER_SECOND * 10)

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// Externs ////////////////////////////////////////////////////////////////////////////////////////
template<>
const char* const SpecialPowerMaskType::s_bitNameList[] =
{
	"SPECIAL_INVALID",

	//Superweapons
	"SPECIAL_DAISY_CUTTER",
	"SPECIAL_PARADROP_AMERICA",
	"SPECIAL_CARPET_BOMB",
	"SPECIAL_CLUSTER_MINES",
	"SPECIAL_EMP_PULSE",
	"SPECIAL_NAPALM_STRIKE",
	"SPECIAL_CASH_HACK",
	"SPECIAL_NEUTRON_MISSILE",
	"SPECIAL_SPY_SATELLITE",
	"SPECIAL_DEFECTOR",
	"SPECIAL_TERROR_CELL",
	"SPECIAL_AMBUSH",
	"SPECIAL_BLACK_MARKET_NUKE",
	"SPECIAL_ANTHRAX_BOMB",
	"SPECIAL_SCUD_STORM",
#ifdef ALLOW_DEMORALIZE
	"SPECIAL_DEMORALIZE",
#else
	"SPECIAL_DEMORALIZE_OBSOLETE",
#endif
	"SPECIAL_CRATE_DROP",
	"SPECIAL_A10_THUNDERBOLT_STRIKE",
	"SPECIAL_DETONATE_DIRTY_NUKE",
	"SPECIAL_ARTILLERY_BARRAGE",

	//Special abilities
	"SPECIAL_MISSILE_DEFENDER_LASER_GUIDED_MISSILES",
	"SPECIAL_REMOTE_CHARGES",
	"SPECIAL_TIMED_CHARGES",
	"SPECIAL_HELIX_NAPALM_BOMB",
	"SPECIAL_HACKER_DISABLE_BUILDING",
	"SPECIAL_TANKHUNTER_TNT_ATTACK",
	"SPECIAL_BLACKLOTUS_CAPTURE_BUILDING",
	"SPECIAL_BLACKLOTUS_DISABLE_VEHICLE_HACK",
	"SPECIAL_BLACKLOTUS_STEAL_CASH_HACK",
	"SPECIAL_INFANTRY_CAPTURE_BUILDING",
	"SPECIAL_RADAR_VAN_SCAN",
	"SPECIAL_SPY_DRONE",
	"SPECIAL_DISGUISE_AS_VEHICLE",
	"SPECIAL_BOOBY_TRAP",
	"SPECIAL_REPAIR_VEHICLES",
	"SPECIAL_PARTICLE_UPLINK_CANNON",
	"SPECIAL_CASH_BOUNTY",
	"SPECIAL_CHANGE_BATTLE_PLANS",
	"SPECIAL_CIA_INTELLIGENCE",
	"SPECIAL_CLEANUP_AREA",
	"SPECIAL_LAUNCH_BAIKONUR_ROCKET",
  "SPECIAL_SPECTRE_GUNSHIP",
  "SPECIAL_GPS_SCRAMBLER",
	"SPECIAL_FRENZY",
	"SPECIAL_SNEAK_ATTACK",

	"SPECIAL_CHINA_CARPET_BOMB",
	"EARLY_SPECIAL_CHINA_CARPET_BOMB",
	"SPECIAL_LEAFLET_DROP",
	"EARLY_SPECIAL_LEAFLET_DROP",
	"EARLY_SPECIAL_FRENZY",
	"SPECIAL_COMMUNICATIONS_DOWNLOAD",
	"EARLY_SPECIAL_REPAIR_VEHICLES",
	"SPECIAL_TANK_PARADROP",
	"SUPW_SPECIAL_PARTICLE_UPLINK_CANNON",
	"AIRF_SPECIAL_DAISY_CUTTER",
	"NUKE_SPECIAL_CLUSTER_MINES",
	"NUKE_SPECIAL_NEUTRON_MISSILE",
	"AIRF_SPECIAL_A10_THUNDERBOLT_STRIKE",
	"AIRF_SPECIAL_SPECTRE_GUNSHIP",
	"INFA_SPECIAL_PARADROP_AMERICA",
	"SLTH_SPECIAL_GPS_SCRAMBLER",
	"AIRF_SPECIAL_CARPET_BOMB",
	"SUPR_SPECIAL_CRUISE_MISSILE",
	"LAZR_SPECIAL_PARTICLE_UPLINK_CANNON",
	"SUPW_SPECIAL_NEUTRON_MISSILE",

	"SPECIAL_BATTLESHIP_BOMBARDMENT",

	nullptr
};
static_assert(ARRAY_SIZE(SpecialPowerMaskType::s_bitNameList) == SpecialPowerMaskType::NumBits + 1, "Incorrect array size");

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SpecialPowerStore::parseSpecialPowerDefinition( INI *ini )
{
	// read the name
	AsciiString name = ini->getNextToken();

	SpecialPowerTemplate* specialPower = TheSpecialPowerStore->findSpecialPowerTemplatePrivate( name );

	if ( ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES )
	{
		if (specialPower)
		{
			SpecialPowerTemplate* child = (SpecialPowerTemplate*)specialPower->friend_getFinalOverride();
			specialPower = newInstance(SpecialPowerTemplate);
			*specialPower = *child;
			child->setNextOverride(specialPower);
			specialPower->markAsOverride();
			//TheSpecialPowerStore->m_specialPowerTemplates.push_back(specialPower); // nope, do NOT do this
		}
		else
		{
			specialPower = newInstance(SpecialPowerTemplate);
			const SpecialPowerTemplate *defaultTemplate = TheSpecialPowerStore->findSpecialPowerTemplate( "DefaultSpecialPower" );
			if( defaultTemplate )
				*specialPower = *defaultTemplate;
			specialPower->friend_setNameAndID(name, ++TheSpecialPowerStore->m_nextSpecialPowerID);
			specialPower->markAsOverride();
			TheSpecialPowerStore->m_specialPowerTemplates.push_back(specialPower);
		}
	}
	else
	{
		if (specialPower)
		{
			throw INI_INVALID_DATA;
		}
		else
		{
			specialPower = newInstance(SpecialPowerTemplate);
			const SpecialPowerTemplate *defaultTemplate = TheSpecialPowerStore->findSpecialPowerTemplate( "DefaultSpecialPower" );
			if( defaultTemplate )
				*specialPower = *defaultTemplate;
			specialPower->friend_setNameAndID(name, ++TheSpecialPowerStore->m_nextSpecialPowerID);
			TheSpecialPowerStore->m_specialPowerTemplates.push_back(specialPower);
		}
	}

	// parse the ini definition
	if (specialPower)
		ini->initFromINI( specialPower, specialPower->getFieldParse() );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/* static */ const FieldParse SpecialPowerTemplate::m_specialPowerFieldParse[] =
{

	{ "ReloadTime",								INI::parseDurationUnsignedInt,		nullptr,	offsetof( SpecialPowerTemplate, m_reloadTime ) },
	{ "RequiredScience",					INI::parseScience,								nullptr, offsetof( SpecialPowerTemplate, m_requiredScience ) },
	{ "InitiateSound",						INI::parseAudioEventRTS,					nullptr,	offsetof( SpecialPowerTemplate, m_initiateSound ) },
	{ "InitiateAtLocationSound",	INI::parseAudioEventRTS,					nullptr,	offsetof( SpecialPowerTemplate, m_initiateAtLocationSound ) },
	{ "PublicTimer",							INI::parseBool,										nullptr, offsetof( SpecialPowerTemplate, m_publicTimer ) },
	{ "Enum",											INI::parseIndexList,							SpecialPowerMaskType::getBitNames(), offsetof( SpecialPowerTemplate, m_type ) },
	{ "DetectionTime",						INI::parseDurationUnsignedInt,		nullptr,	offsetof( SpecialPowerTemplate, m_detectionTime ) },
	{ "SharedSyncedTimer",				INI::parseBool,										nullptr, offsetof( SpecialPowerTemplate, m_sharedNSync ) },
	{ "ViewObjectDuration",				INI::parseDurationUnsignedInt,		nullptr,	offsetof( SpecialPowerTemplate, m_viewObjectDuration ) },
	{ "ViewObjectRange",					INI::parseReal,										nullptr,	offsetof( SpecialPowerTemplate, m_viewObjectRange ) },
	{ "RadiusCursorRadius",				INI::parseReal,										nullptr,	offsetof( SpecialPowerTemplate, m_radiusCursorRadius ) },
	{ "ShortcutPower",						INI::parseBool,										nullptr, offsetof( SpecialPowerTemplate, m_shortcutPower ) },
	{ "AcademyClassify",					INI::parseIndexList,			TheAcademyClassificationTypeNames, offsetof( SpecialPowerTemplate, m_academyClassificationType ) },
	{ "RA3Money",									INI::parseInt,										nullptr,	offsetof( SpecialPowerTemplate, m_ra3Money ) },
	{ "RA3ForbiddenSciences",			INI::parseScienceVector,					nullptr,	offsetof( SpecialPowerTemplate, m_ra3ForbiddenSciences ) },
	{ "RA3RequiredObjects",				INI::parseAsciiStringVector,			nullptr,	offsetof( SpecialPowerTemplate, m_ra3RequiredObjects ) },
	{ "RA3EvaInitiateOwner",			INI::parseAsciiString,						nullptr,	offsetof( SpecialPowerTemplate, m_ra3EvaInitiateOwner ) },
	{ "RA3EvaInitiateAlly",				INI::parseAsciiString,						nullptr,	offsetof( SpecialPowerTemplate, m_ra3EvaInitiateAlly ) },
	{ "RA3EvaInitiateEnemy",			INI::parseAsciiString,						nullptr,	offsetof( SpecialPowerTemplate, m_ra3EvaInitiateEnemy ) },
	{ "RA3EvaSuccess",						INI::parseAsciiString,						nullptr,	offsetof( SpecialPowerTemplate, m_ra3EvaSuccess ) },
	{ "RA3EvaSelectingTarget",		INI::parseAsciiString,						nullptr,	offsetof( SpecialPowerTemplate, m_ra3EvaSelectingTarget ) },
	{ "RA3PublicTimer",						INI::parseBool,										nullptr,	offsetof( SpecialPowerTemplate, m_ra3PublicTimer ) },
	{ "RA3TimerImage",						INI::parseAsciiString,						nullptr,	offsetof( SpecialPowerTemplate, m_ra3TimerImage ) },
	{ "RA3PreventConditions",			INI::parseAsciiStringVector,			nullptr,	offsetof( SpecialPowerTemplate, m_ra3PreventConditions ) },
	{ "RA3RequiredConditions",		INI::parseAsciiStringVector,			nullptr,	offsetof( SpecialPowerTemplate, m_ra3RequiredConditions ) },
	{ "RA3RequiredTargetStatus",	INI::parseAsciiStringVector,			nullptr,	offsetof( SpecialPowerTemplate, m_ra3RequiredTargetStatus ) },
	{ "RA3DisallowedTargetStatus",	INI::parseAsciiStringVector,		nullptr,	offsetof( SpecialPowerTemplate, m_ra3DisallowedTargetStatus ) },
	{ "RA3ObjectFilter",					SpecialPowerTemplate::parseRA3ObjectFilter,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3ObjectFilter ) },
	{ "RA3CannotBeScrambled",		INI::parseBool,										nullptr,	offsetof( SpecialPowerTemplate, m_ra3CannotBeScrambled ) },	// (S-A5)
	{ "RA3DoNotReacquireTarget", INI::parseBool, nullptr, offsetof( SpecialPowerTemplate, m_ra3DoNotReacquireTarget ) },	// (E268 12-16, ABILITY_REACQUIRE)
	{ "RA3DepForbiddenUpgrades",	INI::parseAsciiStringVector,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DepForbiddenUpgrades ) },	// (rules 4, MC-1 L1)
	{ "RA3DepNeededUpgrades",	INI::parseAsciiStringVector,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DepNeededUpgrades ) },
	{ "RA3DepRequiredObjects",	INI::parseAsciiStringVector,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DepRequiredObjects ) },
	{ "RA3DepForbiddenConditions",	INI::parseAsciiStringVector,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DepForbiddenConditions ) },
	{ "RA3DepRequiredConditionsAny",	INI::parseAsciiStringVector,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DepRequiredConditionsAny ) },
	{ "RA3DepRequiredStatusAny",	INI::parseAsciiStringVector,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DepRequiredStatusAny ) },
	{ "RA3DepObjectFilter",	SpecialPowerTemplate::parseRA3ObjectFilter,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DepObjectFilter ) },
	{ "RA3TargetType",	INI::parseInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3TargetType ) },	// (rules 4, E114 11-30: ra3TargetValid)
	{ "RA3FoggedCellsOK",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3FoggedCellsOK ) },
	{ "RA3NotInNanoswarm",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3NotInNanoswarm ) },
	{ "RA3CannotLeaveEnclosure",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3CannotLeaveEnclosure ) },
	{ "RA3NotWhileBeneathBridge",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3NotWhileBeneathBridge ) },
	{ "RA3NotOnBridge",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3NotOnBridge ) },
	{ "RA3NotBeneathBridge",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3NotBeneathBridge ) },
	{ "RA3IgnoreMapExtents",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3IgnoreMapExtents ) },
	{ "RA3WaterOK",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3WaterOK ) },
	{ "RA3PathableOnly",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3PathableOnly ) },
	{ "RA3PathableOnlyNoLoco",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3PathableOnlyNoLoco ) },
	{ "RA3NotCliffCell",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3NotCliffCell ) },
	{ "RA3NotOnObstacles",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3NotOnObstacles ) },
	{ "RA3NoForbiddenModelStates",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3NoForbiddenModelStates ) },
	{ "RA3CannotTargetSelf",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3CannotTargetSelf ) },
	{ "RA3RadiusLogic",	INI::parseReal,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3RadiusLogic ) },
	{ "RA3ReachableTargetsRadius",	INI::parseReal,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3ReachableTargetsRadius ) },
	{ "RA3ForbiddenObjectFilter",	SpecialPowerTemplate::parseRA3ObjectFilter,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3ForbiddenObjectFilter ) },
	{ "RA3ForbiddenObjectRange",	INI::parseReal,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3ForbiddenObjectRange ) },
	{ "RA3DisallowedTargetModelStates",	INI::parseAsciiStringVector,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DisallowedTargetModelStates ) },
	{ "RA3CastRange",	SpecialPowerTemplate::parseRA3CastRange,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3CastRange ) },
	{ "RA3ReloadSeconds",	INI::parseReal,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3ReloadSeconds ) },
	{ "RA3SharedSync",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3SharedSync ) },
	{ "RA3RespectRechargeDiscount",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3RespectRechargeDiscount ) },
	{ "RA3FindReachableTargets",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3FindReachableTargets ) },
	{ "RA3IgnoreSelfInFilter",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3IgnoreSelfInFilter ) },
	{ "RA3DisableForMultipleSelection",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DisableForMultipleSelection ) },
	{ "RA3TreatBridgesAsLocations",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3TreatBridgesAsLocations ) },
	{ "RA3IsPlayerPower",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3IsPlayerPower ) },
	{ "RA3KillSpecialObjects",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3KillSpecialObjects ) },
	{ "RA3CheckSpecialPowerStoreCanUse",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3CheckSpecialPowerStoreCanUse ) },
	{ "RA3UseChainedCommandMoney",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3UseChainedCommandMoney ) },
	{ "RA3DisplayName",	INI::parseAsciiString,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3DisplayName ) },
	{ "RA3Description",	INI::parseAsciiString,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3Description ) },
	{ "RA3NumTargets",	INI::parseInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3NumTargets ) },
	{ "RA3RestrictionType",	INI::parseInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3RestrictionType ) },
	{ "RA3WaypointModeTerminal",	INI::parseBool,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3WaypointModeTerminal ) },
	{ "RA3VoiceInitiate",	INI::parseUnsignedInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3VoiceHashes[0] ) },
	{ "RA3VoiceInitiateAfterMove",	INI::parseUnsignedInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3VoiceHashes[1] ) },
	{ "RA3VoiceInitiateUnderAttack",	INI::parseUnsignedInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3VoiceHashes[2] ) },
	{ "RA3VoiceInitiateAfterMoveUnderAttack",	INI::parseUnsignedInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3VoiceHashes[3] ) },
	{ "RA3VoiceEnterState",	INI::parseUnsignedInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3VoiceHashes[4] ) },
	{ "RA3VoiceEnterStateAfterMove",	INI::parseUnsignedInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3VoiceHashes[5] ) },
	{ "RA3VoiceEnterStateUnderAttack",	INI::parseUnsignedInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3VoiceHashes[6] ) },
	{ "RA3VoiceEnterStateAfterMoveUnderAttack",	INI::parseUnsignedInt,	nullptr,	offsetof( SpecialPowerTemplate, m_ra3VoiceHashes[7] ) },
	{ nullptr,	nullptr, nullptr,	0 }

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SpecialPowerTemplate::SpecialPowerTemplate()
{
	m_id = 0;
	m_type = SPECIAL_INVALID;
	m_reloadTime = 0;
	m_requiredScience = SCIENCE_INVALID;
	m_publicTimer = FALSE;
	m_detectionTime = DEFAULT_DEFECTION_DETECTION_PROTECTION_TIME_LIMIT;
	m_sharedNSync = FALSE;
	m_viewObjectDuration = 0;
	m_viewObjectRange = 0;
	m_radiusCursorRadius = 0;
	m_shortcutPower = FALSE;
	m_ra3Money = 0;
	m_ra3PublicTimer = FALSE;
	m_ra3ObjectFilter = nullptr;
	m_ra3CannotBeScrambled = FALSE;	// (S-A5)
	m_ra3DoNotReacquireTarget = FALSE;	// (E268 12-16, ABILITY_REACQUIRE)
	m_ra3DepObjectFilter = nullptr;
	// (rules 4, E114 11-30) ra3TargetValid's fields and the recharge's: not given
	m_ra3TargetType = -1;
	m_ra3FoggedCellsOK = FALSE;
	m_ra3NotInNanoswarm = FALSE;
	m_ra3CannotLeaveEnclosure = FALSE;
	m_ra3NotWhileBeneathBridge = FALSE;
	m_ra3NotOnBridge = FALSE;
	m_ra3NotBeneathBridge = FALSE;
	m_ra3IgnoreMapExtents = FALSE;
	m_ra3WaterOK = FALSE;
	m_ra3PathableOnly = FALSE;
	m_ra3PathableOnlyNoLoco = FALSE;
	m_ra3NotCliffCell = FALSE;
	m_ra3NotOnObstacles = FALSE;
	m_ra3NoForbiddenModelStates = FALSE;
	m_ra3CannotTargetSelf = FALSE;
	m_ra3RadiusLogic = 0.0f;
	m_ra3ReachableTargetsRadius = 0.0f;
	m_ra3ForbiddenObjectFilter = nullptr;
	m_ra3ForbiddenObjectRange = 0.0f;
	m_ra3CastRange[0] = -1.0f;
	m_ra3CastRange[1] = 0.0f;
	m_ra3ReloadSeconds = -1.0f;
	m_ra3SharedSync = FALSE;
	m_ra3RespectRechargeDiscount = FALSE;
	m_ra3FindReachableTargets = FALSE;
	m_ra3IgnoreSelfInFilter = FALSE;
	m_ra3DisableForMultipleSelection = FALSE;
	m_ra3TreatBridgesAsLocations = FALSE;
	m_ra3IsPlayerPower = FALSE;
	m_ra3KillSpecialObjects = FALSE;
	m_ra3CheckSpecialPowerStoreCanUse = FALSE;
	m_ra3UseChainedCommandMoney = FALSE;
	m_ra3NumTargets = 1;
	m_ra3RestrictionType = 0;
	m_ra3WaypointModeTerminal = TRUE;
	for (int i = 0; i < 8; ++i)
		m_ra3VoiceHashes[i] = 0u;

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, 2026-10-30): RA3ObjectFilter = <a WeaponObjectFilter> */
//-------------------------------------------------------------------------------------------------
void SpecialPowerTemplate::parseRA3ObjectFilter( INI *ini, void *, void *store, const void * )
{
	WeaponObjectFilter *filter = new WeaponObjectFilter;
	filter->parse( ini );
	*static_cast<const WeaponObjectFilter **>( store ) = filter;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E114 11-30, SPT-7): RA3CastRange = <MaxCastRange> <MinCastRange> */
//-------------------------------------------------------------------------------------------------
void SpecialPowerTemplate::parseRA3CastRange( INI *ini, void *, void *store, const void * )
{
	Real *range = static_cast<Real *>( store );
	range[0] = INI::scanReal( ini->getNextToken() );
	range[1] = INI::scanReal( ini->getNextToken() );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E114 11-30, SPT-10 / R43A-6): see SpecialPower.h */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerTemplate::ra3SharedSync() const
{
	if( !getFO()->m_ra3SharedSync || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() )
		return FALSE;
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_SP_SHAREDSYNC_OLD" );
	return !( v != nullptr && v[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SpecialPowerTemplate::~SpecialPowerTemplate()
{

}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SpecialPowerStore::SpecialPowerStore()
{

	m_nextSpecialPowerID = 0;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SpecialPowerStore::~SpecialPowerStore()
{

	// delete all templates
	for( size_t i = 0; i < m_specialPowerTemplates.size(); ++i )
		deleteInstance(m_specialPowerTemplates[ i ]);

	// erase the list
	m_specialPowerTemplates.clear();

	// set our count to zero
	m_nextSpecialPowerID = 0;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SpecialPowerTemplate* SpecialPowerStore::findSpecialPowerTemplatePrivate( AsciiString name )
{

	// search the template list for matching name
	for( size_t i = 0; i < m_specialPowerTemplates.size(); ++i )
		if( m_specialPowerTemplates[ i ]->getName() == name )
			return m_specialPowerTemplates[ i ];

	return nullptr;  // not found

}

//-------------------------------------------------------------------------------------------------
/** Find a special power template given unique ID */
//-------------------------------------------------------------------------------------------------
const SpecialPowerTemplate *SpecialPowerStore::findSpecialPowerTemplateByID( UnsignedInt id )
{

	// search the template list for matching name
	for( size_t i = 0; i < m_specialPowerTemplates.size(); ++i )
		if( m_specialPowerTemplates[ i ]->getID() == id )
			return m_specialPowerTemplates[ i ];

	return nullptr;  // not found

}

//-------------------------------------------------------------------------------------------------
/** Find a special power template given index (WB) */
//-------------------------------------------------------------------------------------------------
const SpecialPowerTemplate *SpecialPowerStore::getSpecialPowerTemplateByIndex( UnsignedInt index )
{

	if (index >= 0 && index < m_specialPowerTemplates.size())
		return m_specialPowerTemplates[ index ];

	return nullptr;  // not found

}

//-------------------------------------------------------------------------------------------------
/** Return the size of the store (WB) */
//-------------------------------------------------------------------------------------------------
Int SpecialPowerStore::getNumSpecialPowers()
{

	return m_specialPowerTemplates.size();

}

//-------------------------------------------------------------------------------------------------
/** does the object (and therefore the player) meet all the requirements to use this power */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerStore::canUseSpecialPower( Object *obj, const SpecialPowerTemplate *specialPowerTemplate )
{

	// sanity
	if( obj == nullptr || specialPowerTemplate == nullptr )
		return FALSE;

	// as a first sanity check, the object must have a module capable of executing the power
	if( obj->getSpecialPowerModule( specialPowerTemplate ) == nullptr )
		return FALSE;

	//
	// in order to execute the special powers we have attached special power modules to the objects
	// that can use them.  However, just because an object has a module that is capable of
	// doing the power, does not mean the object and the player can actually execute the
	// power because some powers require a specialized science that the player must select and
	// they cannot have all of them.
	//

	// check for required science
	ScienceType requiredScience = specialPowerTemplate->getRequiredScience();
	if( requiredScience != SCIENCE_INVALID )
	{
		Player *player = obj->getControllingPlayer();

		if( player->hasScience( requiredScience ) == FALSE )
			return FALSE;

	}

	// OpenCNC (Red Alert 3, R6.7): not once a higher rank of the protocol is bought; only with the objects it needs (the
	// faction's construction yard), finished
	if( !specialPowerTemplate->getRA3ForbiddenSciences().empty() || !specialPowerTemplate->getRA3RequiredObjects().empty() )
	{
		Player *player = obj->getControllingPlayer();
		if( player == nullptr )
			return FALSE;
		for( ScienceVec::const_iterator it = specialPowerTemplate->getRA3ForbiddenSciences().begin();
				 it != specialPowerTemplate->getRA3ForbiddenSciences().end(); ++it )
			if( player->hasScience( *it ) )
				return FALSE;
		for( std::vector<AsciiString>::const_iterator it = specialPowerTemplate->getRA3RequiredObjects().begin();
				 it != specialPowerTemplate->getRA3RequiredObjects().end(); ++it )
		{
			const ThingTemplate *tt = TheThingFactory->findTemplate( *it, FALSE );
			Int count = 0;
			if( tt )
				player->ra3DepCountObjects( 1, &tt, &count, TRUE, TRUE );	// (rules 4, GD-1: 83B740)
			if( count == 0 )
				return FALSE;
		}
	}


	// OpenCNC (rules 4, MC-1 L1; 70A610, E1) its GameDependency's other fields, on this object (ra3DepAllows)
	if( !specialPowerTemplate->ra3DepAllows( obj ) )
		return FALSE;
	// OpenCNC (Red Alert 3, R11.2 (7)): not while its PreventConditions are on, only while its RequiredConditions are
	if( !specialPowerTemplate->ra3UserAllows( obj ) )
		return FALSE;

	// I THINK THIS IS WHERE WE BAIL OUT IF A DIFFERENT CONYARD IS ALREADY CHARGING THIS SPECIAL RIGHT NOW //LORENZEN


	// all is well
	return TRUE;

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R11.2 (7)): the conditions of the original's 0x83FA00 (its user) and 0x6EC6D0 (its target) */
//-------------------------------------------------------------------------------------------------
static Bool ra3ConditionsOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_SPCOND_OLD") != nullptr;
	return old;
}

/** OpenCNC (rules 4, MC-1 L1): see SpecialPower.h */
Bool SpecialPowerTemplate::ra3DepAllows( const Object *user ) const
{
	if( user == nullptr || !UpgradeTemplate::ra3DepOn() )
		return TRUE;
	const SpecialPowerTemplate *t = getFO();
	if( !UpgradeTemplate::ra3DepNoneOf( user, t->m_ra3DepForbiddenUpgrades ) )
		return FALSE;
	const Player *player = user->getControllingPlayer();
	for( const AsciiString &name : t->m_ra3DepNeededUpgrades )
	{
		const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade( name ) : nullptr;
		if( !u || ( u->getUpgradeType() == UPGRADE_TYPE_PLAYER ? !( player && player->hasUpgradeComplete( u ) ) : !user->hasUpgrade( u ) ) )
			return FALSE;
	}
	for( const AsciiString &name : t->m_ra3DepRequiredObjects )
	{
		const ThingTemplate *tt = TheThingFactory->findTemplate( name, FALSE );
		Int count = 0;
		if( tt && player )
			player->ra3DepCountObjects( 1, &tt, &count, TRUE, TRUE );	// (rules 4, GD-1: 83B740)
		if( count == 0 )
			return FALSE;
	}
	if( t->m_ra3DepObjectFilter != nullptr && ProductionPrerequisite::ra3DepObjFilterOn() )
	{
		if( player == nullptr )
			return FALSE;
		struct SpDepFilterCtx
		{
			const WeaponObjectFilter *filter;
			Int mine;
			Bool found;
			static void each( Object *obj, void *userData )
			{
				SpDepFilterCtx *a = static_cast<SpDepFilterCtx *>( userData );
				if( a->found || obj->isEffectivelyDead() || obj->getStatusBits().test( OBJECT_STATUS_DESTROYED ) )
					return;
				const ThingTemplate *ot = obj->getTemplate();
				if( ot->hasRA3KindOf() ? a->mine >= 0 && ot->hasRA3KindOfBit( a->mine ) : obj->isKindOf( KINDOF_MINE ) )
					return;
				if( obj->isDisabledByType( DISABLED_UNDERPOWERED ) )
					return;
				if( a->filter->matches( obj, nullptr ) )
					a->found = TRUE;
			}
		};
		SpDepFilterCtx ctx = { t->m_ra3DepObjectFilter, ThingTemplate::ra3KindOfBit( "MINE" ), FALSE };
		player->iterateObjects( SpDepFilterCtx::each, &ctx );
		if( !ctx.found && ( t->m_ra3DepObjectFilter->getRA3Relationships() & 1 ) != 0 && ThePlayerList != nullptr )
		{
			for( Int i = 0; i < ThePlayerList->getPlayerCount() && !ctx.found; ++i )
			{
				Player *p = ThePlayerList->getNthPlayer( i );
				if( p != nullptr && p != player && player->getRelationship( p->getDefaultTeam() ) == ALLIES )
					p->iterateObjects( SpDepFilterCtx::each, &ctx );
			}
		}
		if( !ctx.found )
			return FALSE;
	}
	return UpgradeTemplate::ra3DepConditionsAllow( user, t->m_ra3DepForbiddenConditions, t->m_ra3DepRequiredConditionsAny,
	                                              t->m_ra3DepRequiredStatusAny );
}
Bool SpecialPowerTemplate::ra3UserAllows( const Object *user ) const
{
	if( ra3ScrambleBlocks( user ) )	// (S-A5) 6FB480, before the conditions (its own switch)
		return FALSE;
	if( user == nullptr || !TheGlobalData->m_ra3Only || !Sage::isRedAlert3Family() || ra3ConditionsOld() )
		return TRUE;
	const SpecialPowerTemplate *t = getFO();
	for( const AsciiString &st : t->m_ra3PreventConditions )
		if( RA3WeaponStatuses::isOn( user, st.str() ) )
			return FALSE;
	if( t->m_ra3RequiredConditions.empty() )
		return TRUE;
	for( const AsciiString &st : t->m_ra3RequiredConditions )
		if( RA3WeaponStatuses::isOn( user, st.str() ) )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, S-A5 SCRAMBLE_ABILITY; r35 B R35-08 / r22 B 22.4.1, E1 + E2) the original's 6FB480(object, power):
	status 6 NO_SPECIAL_ABILITY (+0x80 bit 6) -> not usable; status 215 SCRAMBLED (+0x98 bit 23) and the template's
	Flags (+8 -> +0x1C) without bit 28 CAN_NOT_BE_SCRAMBLED -> not usable. Its readers: the power modules' own checks
	(7204C0 / 7D9910 / 7D9C50 / 7D9DB0 on four module vtables) and 7EDA50 (state 96 -> 0). Not usable: not started at
	all (no recharge, no busy time), the player's and the AI player's alike. Ours: where the user's conditions are
	asked (ra3UserAllows). STAND-IN: which module classes the four vtables are is not named (r36 10 (b)): every power
	of ours asks. GGC_RA3_SCRAMBLE_ABILITY_OLD=1: never */
//-------------------------------------------------------------------------------------------------
Bool SpecialPowerTemplate::ra3ScrambleAbilityOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_SCRAMBLE_ABILITY_OLD") && GGC_LOGIC_ENV("GGC_RA3_SCRAMBLE_ABILITY_OLD")[0] == '1';
	return old;
}

Bool SpecialPowerTemplate::ra3ScrambleBlocks( const Object *user ) const
{
	if( user == nullptr || !TheGlobalData->m_ra3Only || !Sage::isRedAlert3Family() || !Pathfinder::ra3Rules4Game() ||
	    ra3ScrambleAbilityOld() )
		return FALSE;
	if( RA3WeaponStatuses::isOn( user, "NO_SPECIAL_ABILITY" ) )
		return TRUE;
	return RA3WeaponStatuses::isOn( user, "SCRAMBLED" ) && !ra3CannotBeScrambled();
}

Bool SpecialPowerTemplate::ra3TargetAllows( const Object *target ) const
{
	if( target == nullptr || !TheGlobalData->m_ra3Only || !Sage::isRedAlert3Family() || ra3ConditionsOld() )
		return TRUE;
	const SpecialPowerTemplate *t = getFO();
	for( const AsciiString &st : t->m_ra3RequiredTargetStatus )
		if( !RA3WeaponStatuses::isOn( target, st.str() ) )
			return FALSE;
	for( const AsciiString &st : t->m_ra3DisallowedTargetStatus )
		if( RA3WeaponStatuses::isOn( target, st.str() ) )
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Reset */
//-------------------------------------------------------------------------------------------------
void SpecialPowerStore::reset()
{
	for (SpecialPowerTemplatePtrVector::iterator it = m_specialPowerTemplates.begin(); it != m_specialPowerTemplates.end(); /*++it*/)
	{
		SpecialPowerTemplate* si = *it;
		Overridable* temp = si->deleteOverrides();
		if (temp == nullptr)
		{
			it = m_specialPowerTemplates.erase(it);
		}
		else
		{
			++it;
		}
	}
}
