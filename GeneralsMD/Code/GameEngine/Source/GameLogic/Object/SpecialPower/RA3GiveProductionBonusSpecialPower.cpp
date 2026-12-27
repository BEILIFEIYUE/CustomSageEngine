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

// ---------------------------------------------------------------------------
// RA3GiveProductionBonusSpecialPower.cpp -- 1:1 module for GiveProductionBonusSpecialPower.xsd
// (retail GiveProductionBonusSpecialPower ctor 0x007363C0, hash 0x8ED33E53).
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "Common/RA3Player.h"
#include "Common/Player.h"

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3GiveProductionBonusSpecialPower.h"

//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "BuildCostBonus",       INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_buildCostBonus) },
		{ "BuildCostBonusAllies", INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_buildCostBonusAllies) },
		{ "BuildTimeBonus",       INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_buildTimeBonus) },
		{ "BuildTimeBonusAllies", INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_buildTimeBonusAllies) },
		{ "HarvesterBonus",       INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_harvesterBonus) },
		{ "HarvesterBonusAllies", INI::parseReal, nullptr, offsetof(RA3GiveProductionBonusSpecialPowerModuleData, m_harvesterBonusAllies) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3GiveProductionBonusSpecialPower::RA3GiveProductionBonusSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3GiveProductionBonusSpecialPower::~RA3GiveProductionBonusSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
/// GGC_RA3_PRODUCTION_BONUS_POWER_OLD=1, and Command & Conquer 3's games: used, it gives nothing
static Bool ownSteps()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_PRODUCTION_BONUS_POWER_OLD" );
	return TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

void RA3GiveProductionBonusSpecialPower::onTriggerSpecialPower( const Coord3D * /*location*/ )
{
	if( !ownSteps() )
		m_activated = TRUE;
}

/** (7C7C20, 8529B0) the ordinary power; then its six numbers are what its player gives, himself and his allies, in place of what his technologies
	* give. In the data a player has them from the start of its technology (TechProductionBonuses), the same numbers: used, it changes nothing */
void RA3GiveProductionBonusSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
	if( !ownSteps() )
		return;
	m_activated = TRUE;
	give();
}

void RA3GiveProductionBonusSpecialPower::give()
{
	const RA3GiveProductionBonusSpecialPowerModuleData *d = getRA3GiveProductionBonusSpecialPowerModuleData();
	const Real mine[] = { d->m_buildCostBonus, d->m_buildTimeBonus, d->m_harvesterBonus };
	const Real allies[] = { d->m_buildCostBonusAllies, d->m_buildTimeBonusAllies, d->m_harvesterBonusAllies };
	Player *player = getObject()->getControllingPlayer();
	if( RA3PlayerTechManager *techs = player != nullptr ? RA3Player::techManagerOf( player ) : nullptr )
		techs->giveProductionBonus( mine, allies );
}

/// (6D7510, 6D7470) with a target or a place: the same, that is dropped
void RA3GiveProductionBonusSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if( ownSteps() )
		doSpecialPower( commandOptions );
	else
		RA3SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
}

void RA3GiveProductionBonusSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if( ownSteps() )
		doSpecialPower( commandOptions );
	else
		RA3SpecialPowerModule::doSpecialPowerAtLocation( loc, angle, commandOptions );
}


//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
	xfer->xferBool( &m_activated );
}

//-------------------------------------------------------------------------------------------------
void RA3GiveProductionBonusSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
	if( m_activated && ownSteps() )
		give();
}
