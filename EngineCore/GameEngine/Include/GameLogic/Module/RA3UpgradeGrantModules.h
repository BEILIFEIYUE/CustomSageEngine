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

// RA3UpgradeGrantModules.h -- upgrades given with a unit, taken as it dies, and one that takes others away
// (GrantUpgradeCreate, UpgradeDie, RemoveUpgradeUpgrade; Red Alert 3 1.12: 783640, 7692A0, 79ADA0: none of its units has them;
// the same in Command & Conquer 3 1.9: 6182B2, 64065F, 644817)

#pragma once

#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/RA3UpgradeModule.h"

//-------------------------------------------------------------------------------------------------
class RA3GrantUpgradeCreateModuleData : public CreateModuleData
{
public:
	AsciiString m_upgrade;	///< UpgradeToGrant
	Bool m_exemptUnderConstruction = FALSE;	///< ExemptStatus has UNDER_CONSTRUCTION (the only one looked at)
	Bool m_giveOnBuildComplete = FALSE;	///< GiveOnBuildComplete

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3GrantUpgradeCreate : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GrantUpgradeCreate, "RA3GrantUpgradeCreate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GrantUpgradeCreate, RA3GrantUpgradeCreateModuleData )

public:
	RA3GrantUpgradeCreate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onCreate() override;
	virtual void onBuildComplete() override;

private:
	void grant();
};

//-------------------------------------------------------------------------------------------------
class RA3UpgradeDieModuleData : public RA3DieModuleData
{
public:
	AsciiString m_upgrade;	///< UpgradeId

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3UpgradeDie : public RA3DieModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UpgradeDie, "RA3UpgradeDie" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3UpgradeDie, RA3UpgradeDieModuleData )

public:
	RA3UpgradeDie( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDie( const DamageInfo *damageInfo ) override;
};

//-------------------------------------------------------------------------------------------------
class RA3RemoveUpgradeUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	std::vector<AsciiString> m_remove;	///< UpgradeToRemove
	Bool m_fromAllPlayerObjects = FALSE;	///< RemoveFromAllPlayerObjects

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3RemoveUpgradeUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RemoveUpgradeUpgrade, "RA3RemoveUpgradeUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RemoveUpgradeUpgrade, RA3RemoveUpgradeUpgradeModuleData )

public:
	RA3RemoveUpgradeUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (636E32 / 79B0C0) what it took away does not come back
	virtual void undoUpgrade() override { }

protected:
	virtual void upgradeImplementation() override;
};
