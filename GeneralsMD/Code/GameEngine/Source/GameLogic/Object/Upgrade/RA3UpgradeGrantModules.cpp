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

// RA3UpgradeGrantModules.cpp -- upgrades given, taken back, taken away (RA3UpgradeGrantModules.h)

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/RA3Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3UpgradeGrantModules.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3UpgradeTemplate.h"

//-------------------------------------------------------------------------------------------------
void RA3GrantUpgradeCreateModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	CreateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "UpgradeToGrant", INI::parseAsciiString, nullptr, offsetof( RA3GrantUpgradeCreateModuleData, m_upgrade ) },
		{ "ExemptUnderConstruction", INI::parseBool, nullptr, offsetof( RA3GrantUpgradeCreateModuleData, m_exemptUnderConstruction ) },
		{ "GiveOnBuildComplete", INI::parseBool, nullptr, offsetof( RA3GrantUpgradeCreateModuleData, m_giveOnBuildComplete ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3GrantUpgradeCreate::RA3GrantUpgradeCreate( Thing *thing, const ModuleData *moduleData ) : CreateModule( thing, moduleData ) { }
RA3GrantUpgradeCreate::~RA3GrantUpgradeCreate() { }
void RA3GrantUpgradeCreate::crc( Xfer *xfer ) { CreateModule::crc( xfer ); }
//-------------------------------------------------------------------------------------------------
/// (6D6DF0, E1) its version, and its base's
void RA3GrantUpgradeCreate::xfer( Xfer *xfer )
{
	XferVersion one = 1;
	xfer->xferVersion( &one, one );
	CreateModule::xfer( xfer );
}
void RA3GrantUpgradeCreate::loadPostProcess() { CreateModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (6182B2, 783640) as it is made, only with ExemptStatus UNDER_CONSTRUCTION, and one that is not being built
void RA3GrantUpgradeCreate::onCreate()
{
	const RA3GrantUpgradeCreateModuleData *d = getRA3GrantUpgradeCreateModuleData();
	if (!d->m_giveOnBuildComplete && d->m_exemptUnderConstruction &&
	    !getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ))
		grant();
}

//-------------------------------------------------------------------------------------------------
/// (618316, 7836B0)
void RA3GrantUpgradeCreate::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	grant();
}

//-------------------------------------------------------------------------------------------------
/// (783640, 7836B0, E1) an OBJECT upgrade is its own (779650), a PLAYER one its player's, done at once (84D7C0)
void RA3GrantUpgradeCreate::grant()
{
	Object *us = getObject();
	const AsciiString &name = getRA3GrantUpgradeCreateModuleData()->m_upgrade;
	const RA3UpgradeTemplate *upgrade = TheRA3UpgradeCenter != nullptr ? TheRA3UpgradeCenter->findUpgrade( name ) : nullptr;
	RA3Player *owner = RA3Player::of( us->getControllingPlayer() );
	if (upgrade != nullptr && upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT)
		RA3ObjectExtension::giveUpgrade( us, upgrade );
	else if (upgrade != nullptr && owner != nullptr)
		owner->addRA3Upgrade( upgrade, RA3_UPGRADE_STATUS_COMPLETE );
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeDieModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3DieModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "UpgradeId", INI::parseAsciiString, nullptr, offsetof( RA3UpgradeDieModuleData, m_upgrade ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3UpgradeDie::RA3UpgradeDie( Thing *thing, const ModuleData *moduleData ) : RA3DieModule( thing, moduleData ) { }
RA3UpgradeDie::~RA3UpgradeDie() { }
void RA3UpgradeDie::crc( Xfer *xfer ) { RA3DieModule::crc( xfer ); }
//-------------------------------------------------------------------------------------------------
/// (6D7020, E1) its version, and its base's
void RA3UpgradeDie::xfer( Xfer *xfer )
{
	XferVersion one = 1;
	xfer->xferVersion( &one, one );
	RA3DieModule::xfer( xfer );
}
void RA3UpgradeDie::loadPostProcess() { RA3DieModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/// (64065F, 7692A0) the producer's, if it has it, or, a PLAYER upgrade, its player's
void RA3UpgradeDie::onDie( const DamageInfo *damageInfo )
{
	if (!isDieApplicable( damageInfo ))
		return;
	const RA3UpgradeTemplate *upgrade = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( getRA3UpgradeDieModuleData()->m_upgrade ) : nullptr;
	if (upgrade == nullptr)
		return;
	if (upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT)
	{
		Object *producer = TheGameLogic->findObjectByID( getObject()->getProducerID() );
		if (producer != nullptr && RA3ObjectExtension::hasUpgrade( producer, upgrade ))
			RA3ObjectExtension::removeUpgrade( producer, upgrade );
	}
	else if (RA3Player *player = RA3Player::of( getObject()->getControllingPlayer() ))
		player->removeRA3Upgrade( upgrade );
}

//-------------------------------------------------------------------------------------------------
void RA3RemoveUpgradeUpgradeModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	RA3UpgradeModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "UpgradeToRemove", INI::parseAsciiStringVector, nullptr, offsetof( RA3RemoveUpgradeUpgradeModuleData, m_remove ) },
		{ "RemoveFromAllPlayerObjects", INI::parseBool, nullptr, offsetof( RA3RemoveUpgradeUpgradeModuleData, m_fromAllPlayerObjects ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3RemoveUpgradeUpgrade::RA3RemoveUpgradeUpgrade( Thing *thing, const ModuleData *moduleData ) : RA3UpgradeModule( thing, moduleData ) { }
RA3RemoveUpgradeUpgrade::~RA3RemoveUpgradeUpgrade() { }
void RA3RemoveUpgradeUpgrade::crc( Xfer *xfer ) { RA3UpgradeModule::crc( xfer ); }
/** Xfer method: version 1, initial version */
/// (6F8130, E1) its version, and what every upgrade module saves
void RA3RemoveUpgradeUpgrade::xfer( Xfer *xfer ) { xferPlain(xfer); }
void RA3RemoveUpgradeUpgrade::loadPostProcess() { RA3UpgradeModule::loadPostProcess(); }

//-------------------------------------------------------------------------------------------------
/** (644817, 79ADA0) each one: from it, or, a PLAYER upgrade, from its player; with RemoveFromAllPlayerObjects one of its
	* own from its player as well. (UpradesGroupsToRemove, no unit of the games has: not read) */
//-------------------------------------------------------------------------------------------------
void RA3RemoveUpgradeUpgrade::upgradeImplementation()
{
	const RA3RemoveUpgradeUpgradeModuleData *d = getRA3RemoveUpgradeUpgradeModuleData();
	Object *obj = getObject();
	for (const AsciiString &name : d->m_remove)
	{
		const RA3UpgradeTemplate *upgrade = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade( name ) : nullptr;
		if (upgrade == nullptr)
			continue;
		const Bool own = upgrade->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT;
		if (own)
			RA3ObjectExtension::removeUpgrade( obj, upgrade );
		if (!own || d->m_fromAllPlayerObjects)
			if (RA3Player *player = RA3Player::of( obj->getControllingPlayer() ))
				player->removeRA3Upgrade( upgrade );
	}
}
