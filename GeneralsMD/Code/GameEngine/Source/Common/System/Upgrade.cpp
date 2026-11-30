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

// FILE: Upgrade.cpp //////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, March 2002
// Desc:   Upgrade system for players
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_VETERANCY_NAMES
#include "Common/Upgrade.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/GlobalData.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"	// (rules 4, E83 11-29, UG-2: ra3PowerRate)
#include "Common/LogicSwitch.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, MC-1: Pathfinder::ra3Rules4Game)
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3Upgrades.h"	// (rules 4, E91 11-29, GD-5: RA3TechUpgradeReceiver::ra3SourceBrokenFor)
#include "Common/Xfer.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Image.h"


const char *const TheUpgradeTypeNames[] =
{
	"PLAYER",
	"OBJECT",
	nullptr
};
static_assert(ARRAY_SIZE(TheUpgradeTypeNames) == NUM_UPGRADE_TYPES + 1, "Incorrect array size");

// PUBLIC /////////////////////////////////////////////////////////////////////////////////////////
class UpgradeCenter *TheUpgradeCenter = nullptr;

///////////////////////////////////////////////////////////////////////////////////////////////////
// UPGRADE ////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Upgrade::Upgrade( const UpgradeTemplate *upgradeTemplate )
{

	m_template = upgradeTemplate;
	m_status = UPGRADE_STATUS_INVALID;
	m_next = nullptr;
	m_prev = nullptr;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Upgrade::~Upgrade()
{

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void Upgrade::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void Upgrade::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// status
	xfer->xferUser( &m_status, sizeof( UpgradeStatusType ) );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Upgrade::loadPostProcess()
{

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// UPGRADE TEMPLATE ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
const FieldParse UpgradeTemplate::m_upgradeFieldParseTable[] =
{

	{ "DisplayName",				INI::parseAsciiString,		nullptr, offsetof( UpgradeTemplate, m_displayNameLabel ) },
	{ "Type",								INI::parseIndexList,			TheUpgradeTypeNames, offsetof( UpgradeTemplate, m_type ) },
	{ "BuildTime",					INI::parseReal,						nullptr, offsetof( UpgradeTemplate, m_buildTime ) },
	{ "BuildCost",					INI::parseInt,						nullptr, offsetof( UpgradeTemplate, m_cost ) },
	{ "ButtonImage",				INI::parseAsciiString,		nullptr, offsetof( UpgradeTemplate, m_buttonImageName ) },
	{ "ResearchSound",			INI::parseAudioEventRTS,	nullptr, offsetof( UpgradeTemplate, m_researchSound ) },
	{ "UnitSpecificSound",	INI::parseAudioEventRTS,	nullptr, offsetof( UpgradeTemplate, m_unitSpecificSound ) },
	{ "AcademyClassify",		INI::parseIndexList,			TheAcademyClassificationTypeNames, offsetof( UpgradeTemplate, m_academyClassificationType ) },
	{ "RA3RequiredObjects",	INI::parseAsciiStringVector,	nullptr, offsetof( UpgradeTemplate, m_ra3RequiredObjects ) },
	{ "RA3NeededUpgrades",	INI::parseAsciiStringVector,	nullptr, offsetof( UpgradeTemplate, m_ra3NeededUpgrades ) },
	{ "RA3DepForbiddenUpgrades",	INI::parseAsciiStringVector,	nullptr, offsetof( UpgradeTemplate, m_ra3DepForbiddenUpgrades ) },	// (rules 4, MC-1 L1)
	{ "RA3DepForbiddenConditions",	INI::parseAsciiStringVector,	nullptr, offsetof( UpgradeTemplate, m_ra3DepForbiddenConditions ) },
	{ "RA3DepRequiredConditionsAny",	INI::parseAsciiStringVector,	nullptr, offsetof( UpgradeTemplate, m_ra3DepRequiredConditionsAny ) },
	{ "RA3DepRequiredStatusAny",	INI::parseAsciiStringVector,	nullptr, offsetof( UpgradeTemplate, m_ra3DepRequiredStatusAny ) },
	{ "RA3DepNeedsItself",	INI::parseBool,	nullptr, offsetof( UpgradeTemplate, m_ra3DepNeedsItself ) },
	{ "RA3UpgradeOptions",	INI::parseInt,	nullptr, offsetof( UpgradeTemplate, m_ra3Options ) },	// (E83 11-29, UG-6)
	{ nullptr,						nullptr,												 nullptr, 0 }

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpgradeTemplate::UpgradeTemplate()
{
	m_cost = 0;
	m_type = UPGRADE_TYPE_PLAYER;
	m_nameKey = NAMEKEY_INVALID;
	m_buildTime = 0.0f;
	m_next = nullptr;
	m_prev = nullptr;
	m_buttonImage = nullptr;
	m_academyClassificationType = ACT_NONE;
	m_ra3DepNeedsItself = FALSE;
	m_ra3Options = 0;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpgradeTemplate::~UpgradeTemplate()
{

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, 2026-10-30): see Upgrade.h */
//-------------------------------------------------------------------------------------------------
Bool UpgradeTemplate::ra3Allows( const Object *producer ) const
{
	if( !hasRA3Prerequisites() )
		return TRUE;
	const Player *player = producer ? producer->getControllingPlayer() : nullptr;
	if( !player )
		return FALSE;
	// OpenCNC (rules 4, MC-1 L1: GD-3 / GD-7 / GD-8; 4E2C10's order, E2) ForbiddenUpgrade, NeededUpgrade (itself too), RequiredObject,
	// then the model conditions and the statuses of `producer`, the one object researching it. GGC_RA3_DEP_FORBIDMC_OLD=1: as
	// before (below)
	if( ra3DepOn() )
	{
		if( !ra3DepNoneOf( producer, m_ra3DepForbiddenUpgrades ) )
			return FALSE;
		for( const AsciiString &name : m_ra3NeededUpgrades )
		{
			const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade( name ) : nullptr;
			if( !u || ( u->getUpgradeType() == UPGRADE_TYPE_PLAYER ? !player->hasUpgradeComplete( u ) : !producer->hasUpgrade( u ) ) )
				return FALSE;
			// (rules 4, E91 11-29, GD-5; 4D7C00's 6, E1) an object one there whose tech source is broken: not met either (the
			// asking again cancels an upgrade for it as for any other: 779470). GGC_RA3_DEP_TECH_SOURCE_OLD=1: met
			if( u->getUpgradeType() == UPGRADE_TYPE_OBJECT && RA3TechUpgradeReceiver::ra3SourceBrokenFor( producer, u ) )
				return FALSE;
		}
		if( m_ra3DepNeedsItself && ( m_type == UPGRADE_TYPE_PLAYER ? !player->hasUpgradeComplete( this ) : !producer->hasUpgrade( this ) ) )
			return FALSE;
		for( const AsciiString &name : m_ra3RequiredObjects )
		{
			const ThingTemplate *t = TheThingFactory ? TheThingFactory->findTemplate( name ) : nullptr;
			Int count = 0;
			if( t )
				player->ra3DepCountObjects( 1, &t, &count, false, !TheGlobalData->m_ra3Only );	// (rules 4, GD-1: 83B740)
			if( count == 0 )
				return FALSE;
		}
		return ra3DepConditionsAllow( producer, m_ra3DepForbiddenConditions, m_ra3DepRequiredConditionsAny, m_ra3DepRequiredStatusAny );
	}
	for( const AsciiString &name : m_ra3RequiredObjects )
	{
		const ThingTemplate *t = TheThingFactory ? TheThingFactory->findTemplate( name ) : nullptr;
		if( !t )
			return FALSE;
		Int count = 0;
		player->ra3DepCountObjects( 1, &t, &count, false, !TheGlobalData->m_ra3Only );	// (rules 4, GD-1: 83B740)
		if( count == 0 )
			return FALSE;
	}
	for( const AsciiString &name : m_ra3NeededUpgrades )
	{
		const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade( name ) : nullptr;
		if( !u )
			return FALSE;
		if( u->getUpgradeType() == UPGRADE_TYPE_PLAYER ? !player->hasUpgradeComplete( u ) : !producer->hasUpgrade( u ) )
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1 L1): see Upgrade.h */
//-------------------------------------------------------------------------------------------------
Bool UpgradeTemplate::ra3DepOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEP_FORBIDMC_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1 L1): see Upgrade.h */
//-------------------------------------------------------------------------------------------------
Bool UpgradeTemplate::ra3DepNoneOf( const Object *o, const std::vector<AsciiString> &forbidden )
{
	const Player *player = o ? o->getControllingPlayer() : nullptr;
	for( const AsciiString &name : forbidden )
	{
		const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade( name ) : nullptr;
		if( u && ( u->getUpgradeType() == UPGRADE_TYPE_PLAYER ? player && player->hasUpgradeComplete( u ) : o && o->hasUpgrade( u ) ) )
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, MC-1 L1): see Upgrade.h */
//-------------------------------------------------------------------------------------------------
Bool UpgradeTemplate::ra3DepConditionsAllow( const Object *o, const std::vector<AsciiString> &forbiddenConditions,
                                            const std::vector<AsciiString> &requiredConditionsAny,
                                            const std::vector<AsciiString> &requiredStatusAny )
{
	if( forbiddenConditions.empty() && requiredConditionsAny.empty() && requiredStatusAny.empty() )
		return TRUE;
	const Drawable *d = o ? o->getDrawable() : nullptr;
	for( const AsciiString &name : forbiddenConditions )
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName( name.str() );
		if( bit >= 0 && d && d->getModelConditionFlags().test( (ModelConditionFlagType)bit ) )
			return FALSE;
	}
	if( !requiredConditionsAny.empty() )
	{
		Bool any = FALSE;
		for( const AsciiString &name : requiredConditionsAny )
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName( name.str() );
			if( bit >= 0 && d && d->getModelConditionFlags().test( (ModelConditionFlagType)bit ) )
				any = TRUE;
		}
		if( !any )
			return FALSE;
	}
	if( !requiredStatusAny.empty() )
	{
		Bool any = FALSE;
		for( const AsciiString &st : requiredStatusAny )
			if( o && RA3WeaponStatuses::isOn( o, st.str() ) )
				any = TRUE;
		if( !any )
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Calculate the time it takes (in logic frames) for a player to build this UpgradeTemplate */
//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E83 11-29, UG-2; 83B0C0, E1 + E2: SSE floats) the player's power rate as the original's: the ratio =
	production / consumption, at most 1 (1 with no consumption; 0 while its power is sabotaged: STAND-IN for 83B0C0's list
	at the power's +0x20 not empty); rate = 1 - (1 - ratio) x LowEnergyPenaltyModifier, at least MinLowEnergyProductionSpeed,
	at most MaxLowEnergyProductionSpeed when the ratio is under 1; 0.01 when not over 0. The units' (ThingTemplate::
	calcTimeToBuild) as before */
static Real ra3PowerRate( const Player *player )
{
	const Energy *energy = player->getEnergy();
	Real ratio = 1.0f;
	if( TheGameLogic->getFrame() < energy->getPowerSabotagedTillFrame() )
		ratio = 0.0f;
	else if( energy->getConsumption() != 0 )
	{
		ratio = INT_TO_REAL( energy->getProduction() ) / INT_TO_REAL( energy->getConsumption() );
		if( ratio > 1.0f )
			ratio = 1.0f;
	}
	Real rate = 1.0f - ( 1.0f - ratio ) * TheGlobalData->m_LowEnergyPenaltyModifier;
	if( rate <= TheGlobalData->m_MinLowEnergyProductionSpeed )
		rate = TheGlobalData->m_MinLowEnergyProductionSpeed;
	if( ratio < 1.0f && TheGlobalData->m_MaxLowEnergyProductionSpeed <= rate )
		rate = TheGlobalData->m_MaxLowEnergyProductionSpeed;
	if( rate <= 0.0f )
		return 0.01f;
	return rate;
}

//-------------------------------------------------------------------------------------------------
Int UpgradeTemplate::calcTimeToBuild( Player *player ) const
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if( player->buildsInstantly() )
	{
		return 1;
	}
#endif

	// OpenCNC (rules 4, E83 11-29, UG-2; 547090, E1 + E2: t = BuildTime / 83B0C0(the player's power), then x (GameLogic+0x1BC
	// x 15), fistp truncating, the x87 at single precision: r32 C) low power slows research as it slows units (UnitAISettings:
	// Min 0.3, Max 0.5); asked again every update (ProductionUpdate). STAND-IN: GameLogic+0x1BC = 1 (C37-14). At full power
	// the same as below. GGC_RA3_UPGRADE_POWER_OLD=1: as before
	const char *powerOld = GGC_LOGIC_ENV( "GGC_RA3_UPGRADE_POWER_OLD" );
	if( player != nullptr && Pathfinder::ra3Rules4Game() && !( powerOld != nullptr && powerOld[0] == '1' ) )
	{
		const Real seconds = m_buildTime / ra3PowerRate( player );
		const Real frames = seconds * ( 1.0f * LOGICFRAMES_PER_SECOND );
		return (Int)frames;
	}
	///@todo modify this by power state of player
	return m_buildTime * LOGICFRAMES_PER_SECOND;

}

//-------------------------------------------------------------------------------------------------
/** Calculate the cost takes this player to build this upgrade */
//-------------------------------------------------------------------------------------------------
Int UpgradeTemplate::calcCostToBuild( Player *player ) const
{

	///@todo modify this by any player handicaps
	return m_cost;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static AsciiString getVetUpgradeName(VeterancyLevel v)
{
	AsciiString tmp;
	tmp = "Upgrade_Veterancy_";
	tmp.concat(TheVeterancyNames[v]);
	return tmp;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void UpgradeTemplate::friend_makeVeterancyUpgrade(VeterancyLevel v)
{
	m_type = UPGRADE_TYPE_OBJECT;	// veterancy "upgrades" are always per-object, not per-player
	m_name = getVetUpgradeName(v);
	m_nameKey = TheNameKeyGenerator->nameToKey( m_name );
	m_displayNameLabel.clear();	// should never be displayed
	m_buildTime = 0.0f;
	m_cost = 0.0f;
	// leave this alone.
	//m_upgradeMask = ???;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void UpgradeTemplate::cacheButtonImage()
{
	if( m_buttonImageName.isNotEmpty() )
	{
		m_buttonImage = TheMappedImageCollection->findImageByName( m_buttonImageName );
		DEBUG_ASSERTCRASH( m_buttonImage, ("UpgradeTemplate: %s is looking for button image %s but can't find it. Skipping...", m_name.str(), m_buttonImageName.str() ) );
		m_buttonImageName.clear();	// we're done with this, so nuke it
	}
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// UPGRADE CENTER /////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpgradeCenter::UpgradeCenter()
{

	m_upgradeList = nullptr;
	m_nextTemplateMaskBit = 0;
	buttonImagesCached = FALSE;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpgradeCenter::~UpgradeCenter()
{

	// delete all the upgrades loaded from the INI database
	UpgradeTemplate *next;
	while( m_upgradeList )
	{

		// get next
		next = m_upgradeList->friend_getNext();

		// delete head of list
		deleteInstance(m_upgradeList);

		// set head to next element
		m_upgradeList = next;

	}

}

//-------------------------------------------------------------------------------------------------
/** Upgrade center initialization */
//-------------------------------------------------------------------------------------------------
void UpgradeCenter::init()
{
	UpgradeTemplate* up;

	// name will be overridden by friend_makeVeterancyUpgrade

// no, there ISN'T an upgrade for this one...
//up = newUpgrade("");
//up->friend_makeVeterancyUpgrade(LEVEL_REGULAR);

	up = newUpgrade("");
	up->friend_makeVeterancyUpgrade(LEVEL_VETERAN);

	up = newUpgrade("");
	up->friend_makeVeterancyUpgrade(LEVEL_ELITE);

	up = newUpgrade("");
	up->friend_makeVeterancyUpgrade(LEVEL_HEROIC);

}

//-------------------------------------------------------------------------------------------------
/** Upgrade center system reset */
//-------------------------------------------------------------------------------------------------
void UpgradeCenter::reset()
{
	if( TheMappedImageCollection && !buttonImagesCached )
	{
		UpgradeTemplate *upgrade;
		for( upgrade = m_upgradeList; upgrade; upgrade = upgrade->friend_getNext() )
		{
			upgrade->cacheButtonImage();
		}
		buttonImagesCached = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
/** Find upgrade by veterancy level */
//-------------------------------------------------------------------------------------------------
const UpgradeTemplate *UpgradeCenter::findVeterancyUpgrade( VeterancyLevel level ) const
{
	AsciiString tmp = getVetUpgradeName(level);
	return findUpgrade(tmp);
}

//-------------------------------------------------------------------------------------------------
/** Find upgrade by name key */
//-------------------------------------------------------------------------------------------------
UpgradeTemplate *UpgradeCenter::findNonConstUpgradeByKey( NameKeyType key )
{
	UpgradeTemplate *upgrade;

	// search list
	for( upgrade = m_upgradeList; upgrade; upgrade = upgrade->friend_getNext() )
		if( upgrade->getUpgradeNameKey() == key )
			return upgrade;

	// item not found
	return nullptr;

}

// ------------------------------------------------------------------------------------------------
/** Return the first upgrade template */
// ------------------------------------------------------------------------------------------------
UpgradeTemplate *UpgradeCenter::firstUpgradeTemplate()
{

	return m_upgradeList;

}

//-------------------------------------------------------------------------------------------------
/** Find upgrade by name key */
//-------------------------------------------------------------------------------------------------
const UpgradeTemplate *UpgradeCenter::findUpgradeByKey( NameKeyType key ) const
{
	const UpgradeTemplate *upgrade;

	// search list
	for( upgrade = m_upgradeList; upgrade; upgrade = upgrade->friend_getNext() )
		if( upgrade->getUpgradeNameKey() == key )
			return upgrade;

	// item not found
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** Find upgrade by name */
//-------------------------------------------------------------------------------------------------
const UpgradeTemplate *UpgradeCenter::findUpgrade( const AsciiString& name ) const
{
	return findUpgradeByKey( TheNameKeyGenerator->nameToKey( name ) );
}

//-------------------------------------------------------------------------------------------------
/** Find upgrade by name */
//-------------------------------------------------------------------------------------------------
const UpgradeTemplate *UpgradeCenter::findUpgrade( const char* name ) const
{
	return findUpgradeByKey( TheNameKeyGenerator->nameToKey( name ) );
}

//-------------------------------------------------------------------------------------------------
/** Allocate a new upgrade template */
//-------------------------------------------------------------------------------------------------
UpgradeTemplate *UpgradeCenter::newUpgrade( const AsciiString& name )
{
	UpgradeTemplate *newUpgrade = newInstance(UpgradeTemplate);

	// copy data from the default upgrade
	const UpgradeTemplate *defaultUpgrade = findUpgrade( "DefaultUpgrade" );
	if( defaultUpgrade )
		*newUpgrade = *defaultUpgrade;

	// assign name and starting data
	newUpgrade->setUpgradeName( name );
	newUpgrade->setUpgradeNameKey( TheNameKeyGenerator->nameToKey( name ) );

	// Make a unique bitmask for this new template by keeping track of what bits have been assigned
	// damn MSFT! proper ANSI syntax for a proper 64-bit constant is "1LL", but MSVC doesn't recognize it
	UpgradeMaskType newMask;
	newMask.set( m_nextTemplateMaskBit );
	//Int64 newMask = 1i64 << m_nextTemplateMaskBit;
	m_nextTemplateMaskBit++;
	DEBUG_ASSERTCRASH( m_nextTemplateMaskBit < UPGRADE_MAX_COUNT, ("Can't have over %d types of Upgrades and have a Bitfield function.", UPGRADE_MAX_COUNT) );
	newUpgrade->friend_setUpgradeMask( newMask );

	// link upgrade
	linkUpgrade( newUpgrade );

	// return new upgrade
	return newUpgrade;

}

//-------------------------------------------------------------------------------------------------
/** Link an upgrade to our list */
//-------------------------------------------------------------------------------------------------
void UpgradeCenter::linkUpgrade( UpgradeTemplate *upgrade )
{

	// sanity
	if( upgrade == nullptr )
		return;

	// link
	upgrade->friend_setPrev( nullptr );
	upgrade->friend_setNext( m_upgradeList );
	if( m_upgradeList )
		m_upgradeList->friend_setPrev( upgrade );
	m_upgradeList = upgrade;

}

//-------------------------------------------------------------------------------------------------
/** Unlink an upgrade from our list */
//-------------------------------------------------------------------------------------------------
void UpgradeCenter::unlinkUpgrade( UpgradeTemplate *upgrade )
{

	// sanity
	if( upgrade == nullptr )
		return;

	if( upgrade->friend_getNext() )
		upgrade->friend_getNext()->friend_setPrev( upgrade->friend_getPrev() );
	if( upgrade->friend_getPrev() )
		upgrade->friend_getPrev()->friend_setNext( upgrade->friend_getNext() );
	else
		m_upgradeList = upgrade->friend_getNext();

}

//-------------------------------------------------------------------------------------------------
/** does this player have all the necessary things to make this upgrade */
//-------------------------------------------------------------------------------------------------
Bool UpgradeCenter::canAffordUpgrade( Player *player, const UpgradeTemplate *upgradeTemplate, Bool displayReason ) const
{

	// sanity
	if( player == nullptr || upgradeTemplate == nullptr )
		return FALSE;

	// money check
	Money *money = player->getMoney();
	if( money->countMoney() < upgradeTemplate->calcCostToBuild( player ) )
	{
		//Post reason why we can't make upgrade!
		if( displayReason )
		{
			TheInGameUI->message( "GUI:NotEnoughMoneyToUpgrade" );
		}
		return FALSE;
	}

	/// @todo maybe have prereq checks for upgrades???

	return TRUE;  // all is well

}

//-------------------------------------------------------------------------------------------------
/** generate a list of upgrade names for WorldBuilder */
//-------------------------------------------------------------------------------------------------
std::vector<AsciiString> UpgradeCenter::getUpgradeNames() const
{
	std::vector<AsciiString> upgradeNames;

	for( UpgradeTemplate *upgrade = m_upgradeList; upgrade; upgrade = upgrade->friend_getNext() )
		upgradeNames.push_back(upgrade->getUpgradeName());

	return upgradeNames;

}

//-------------------------------------------------------------------------------------------------
/** Parse an upgrade definition */
//-------------------------------------------------------------------------------------------------
void UpgradeCenter::parseUpgradeDefinition( INI *ini )
{
	// read the name
	const char* name = ini->getNextToken();

	// find existing item if present
	UpgradeTemplate* upgrade = TheUpgradeCenter->findNonConstUpgradeByKey( NAMEKEY(name) );
	if( upgrade == nullptr )
	{

		// allocate a new item
		upgrade = TheUpgradeCenter->newUpgrade( name );

	}

	// sanity
	DEBUG_ASSERTCRASH( upgrade, ("parseUpgradeDefinition: Unable to allocate upgrade '%s'", name) );

	// parse the ini definition
	ini->initFromINI( upgrade, upgrade->getFieldParse() );

}

