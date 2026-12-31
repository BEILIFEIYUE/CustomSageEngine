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

// RA3TemporaryOwnerSpecialPower.cpp -- Red Alert 3, Command & Conquer 3: mind control (RA3TemporaryOwnerSpecialPower.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"

#include <algorithm>
#include <vector>

namespace
{
/// the modules there are, for onDefecting
std::vector<RA3TemporaryOwnerSpecialPower *> &all()
{
	static std::vector<RA3TemporaryOwnerSpecialPower *> s_all;
	return s_all;
}

/// (7CB280, 7B6410; 6664DE, 660B84: the kind STRUCTURE) whoever is in a building comes out of it
void emptyBuilding( Object *obj )
{
	if (obj->isKindOf( KINDOF_STRUCTURE ))
		if (ContainModuleInterface *contain = obj->getContain())
			contain->orderAllPassengersToExit( CMD_FROM_AI, FALSE );
}

/// (7AEDB0; 650DC4) it defects; a squad's members with it (654499: its container's part)
void defectTo( Object *obj, Team *team )
{
	std::vector<ObjectID> members;
	if (const RA3HordeContain *squad = RA3HordeContain::of( obj ))
		for (Int i = 0; i < squad->getMemberCount(); ++i)
			members.push_back( squad->getMember( i ) );
	obj->defect( team, 0 );
	for (ObjectID id : members)
		if (Object *member = TheGameLogic->findObjectByID( id ))
			if (!member->isEffectivelyDead())
				member->defect( team, 0 );
}

void parseStatusNames( INI *ini, void *, void *store, const void * )
{
	std::vector<AsciiString> *names = static_cast<std::vector<AsciiString> *>( store );
	names->clear();
	for (const char *token = ini->getNextTokenOrNull(); token != nullptr; token = ini->getNextTokenOrNull())
		names->push_back( AsciiString( token ) );
}
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPowerModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3SpecialPowerModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "SlaveStatus", parseStatusNames, nullptr, offsetof( RA3TemporaryOwnerSpecialPowerModuleData, m_slaveStatus ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3TemporaryOwnerSpecialPower::RA3TemporaryOwnerSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData ), m_controlled( INVALID_ID ), m_ownerBefore( -1 )
{
	all().push_back( this );
}

//-------------------------------------------------------------------------------------------------
RA3TemporaryOwnerSpecialPower::~RA3TemporaryOwnerSpecialPower()
{
	std::vector<RA3TemporaryOwnerSpecialPower *> &modules = all();
	modules.erase( std::remove( modules.begin(), modules.end(), this ), modules.end() );
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	Player *player = getObject()->getControllingPlayer();
	if (obj == nullptr || player == nullptr)
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
	Object *target = obj;
	if (Object *squad = RA3HordeMemberUpdate::squadOf( obj ))
		target = squad;
	release();
	const Player *before = target->getControllingPlayer();
	if (before == nullptr)
		return;
	m_ownerBefore = before->getPlayerIndex();
	emptyBuilding( target );
	defectTo( target, RA3Player::givenTeam( player ) );
	// (one in a container, being built or sold stays as it is, 7AEDB0 / 650DC4; the originals go on all the same: held, and
	// giving it back does nothing, it is its first player's still)
	if (AIUpdateInterface *ai = target->getAI())
		{
			const RA3Orders::AsCommand asCommand;	// (7CB280 -> 787500)
			RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_PLAYER );
		}
	// (7CB280's +780 -> +52; 5CC361) one that was its player's to begin with stays
	if (RA3ObjectExtension::firstOwner( target ) != player->getPlayerIndex())
		m_controlled = target->getID();
	RA3FXListBehavior::playEventFX( target, RA3FXListBehaviorModuleData::EVENT_ON_BECOMING_TEMPORARY_SLAVE );
	RA3FXListBehavior::playEventFX( getObject(), RA3FXListBehaviorModuleData::EVENT_ON_BECOMING_TEMPORARY_OWNER );
	setSlaveStatus( target, TRUE );
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::setSlaveStatus( Object *obj, Bool on ) const
{
	for (const AsciiString &status : getRA3TemporaryOwnerSpecialPowerModuleData()->m_slaveStatus)
		RA3WeaponStatuses::setByData( obj, status.str(), on );
}

//-------------------------------------------------------------------------------------------------
Bool RA3TemporaryOwnerSpecialPower::hidesConnectionLine() const
{
	return RA3WeaponStatuses::isOn( getObject(), "UNDER_FROZEN" ) || RA3WeaponStatuses::isOn( getObject(), "POWERED_DOWN_EMP" );
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::addConnectionLines( std::vector<RA3TechUpgradeReceiver::TechConnectionLine> &out )
{
	for (const RA3TemporaryOwnerSpecialPower *m : all())
	{
		const Object *user = m->getObject();
		const Object *held = m->m_controlled != INVALID_ID ? TheGameLogic->findObjectByID( m->m_controlled ) : nullptr;
		if (held == nullptr || user->isEffectivelyDead() || held->isEffectivelyDead())
			continue;
		if (m->hidesConnectionLine())
			continue;
		RA3TechUpgradeReceiver::TechConnectionLine line;
		line.sourceID = user->getID();
		line.receiverID = held->getID();
		out.push_back( line );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::release()
{
	Object *held = m_controlled != INVALID_ID ? TheGameLogic->findObjectByID( m_controlled ) : nullptr;
	m_controlled = INVALID_ID;
	if (held == nullptr || held->isEffectivelyDead())
		return;
	const Player *now = held->getControllingPlayer();
	if (now == nullptr || now->getPlayerIndex() == m_ownerBefore)
		return;
	Player *before = ThePlayerList->getNthPlayer( m_ownerBefore );
	if (before == nullptr)
		return;
	if (!before->isPlayerActive())
	{
		held->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
		return;
	}
	// (7B6410, E1) who sits in it by then stays there, whosever he is; only a building is emptied (below). CSE_RA3_RETURN_RIDERS_OLD=1: they
	// are turned out
	const Bool ridersStay = RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_RETURN_RIDERS_OLD" ) );
	// one in a building: out of it, once it is its first player's again
	Object *in = held->getContainedBy();
	if (in != nullptr && in->isKindOf( KINDOF_STRUCTURE ))
	{
		if (RA3ObjectExtension::keepsItsOrders())		// (7B6410: it defects there too)
			RA3ObjectExtension::defectWith( held, RA3Player::givenTeam( before ), 0, TRUE, FALSE, !ridersStay );
		else
			held->setTeam( before->getDefaultTeam() );
		if (const RA3HordeContain *squad = RA3HordeContain::of( held ))
			for (Int i = 0; i < squad->getMemberCount(); ++i)
				if (Object *member = TheGameLogic->findObjectByID( squad->getMember( i ) ))
					member->setTeam( before->getDefaultTeam() );
		setSlaveStatus( held, FALSE );
		if (AIUpdateInterface *ai = held->getAI())
			{
				const RA3Orders::AsCommand asCommand;	// (7B6410 -> 787500)
				RA3Orders::aiExit( ai, RA3Orders::ORIGIN_EFFECT, in, CMD_FROM_AI );
			}
	}
	else
	{
		if (ridersStay)
			RA3ObjectExtension::defectWith( held, RA3Player::givenTeam( before ), 0, FALSE, FALSE, FALSE );
		else
			defectTo( held, before->getDefaultTeam() );
		setSlaveStatus( held, FALSE );
	}
	emptyBuilding( held );
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::onDefecting( const Object *obj )
{
	for (RA3TemporaryOwnerSpecialPower *m : all())
		if (obj != nullptr && m->m_controlled != INVALID_ID && m->m_controlled == obj->getID())
		{
			m->m_controlled = INVALID_ID;
			RA3FXListBehavior::playEventFX( obj, RA3FXListBehaviorModuleData::EVENT_ON_ENDING_TEMPORARY_SLAVE );
			RA3FXListBehavior::playEventFX( m->getObject(), RA3FXListBehaviorModuleData::EVENT_ON_ENDING_TEMPORARY_OWNER );
		}
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::onDie( const DamageInfo * )
{
	release();
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::onDelete()
{
	if (!TheGameLogic->isClearingGameData())
		release();
	RA3SpecialPowerModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
	xfer->xferObjectID( &m_controlled );
	xfer->xferInt( &m_ownerBefore );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
	xfer->xferObjectID( &m_controlled );
	xfer->xferInt( &m_ownerBefore );
}

//-------------------------------------------------------------------------------------------------
void RA3TemporaryOwnerSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
