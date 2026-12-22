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
// RA3WeaponSetUpdate.h -- Red Alert 3's WeaponSetUpdate (1:1 module per XML
// <WeaponSetUpdate>, handling all weapon-slot upgrade switching in one module
// instance without synthetic RA3WeaponSetUpgrade modules, matching retail 0x0079A2D0).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpgradeModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3WeaponSetUpdateModuleData : public BehaviorModuleData
{
public:
	struct Entry
	{
		AsciiString upgradeName;
		mutable UpgradeMaskType mask;
		mutable Bool maskInit = FALSE;

		void resolveMask() const;
	};

	std::vector<Entry> m_weaponUpgrades;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3WeaponSetUpdate : public BehaviorModule,
                           public UpgradeModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WeaponSetUpdate, "RA3WeaponSetUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WeaponSetUpdate, RA3WeaponSetUpdateModuleData )

public:
	RA3WeaponSetUpdate( Thing *thing, const ModuleData *moduleData );

	static Int getInterfaceMask() { return MODULEINTERFACE_UPGRADE; }
	virtual UpgradeModuleInterface *getUpgrade() override { return this; }

	// UpgradeModuleInterface
	virtual Bool isAlreadyUpgraded() const override { return m_activeIndex > 0; }
	virtual Bool attemptUpgrade( const UpgradeMaskType &keyMask ) override;
	virtual Bool wouldUpgrade( const UpgradeMaskType &keyMask ) const override;
	virtual Bool resetUpgrade( const UpgradeMaskType &keyMask ) override;
	virtual Bool isSubObjectsUpgrade() override { return FALSE; }
	virtual void forceRefreshUpgrade() override;
	virtual Bool testUpgradeConditions( const UpgradeMaskType &keyMask ) const override;

private:
	Int m_activeIndex = 0; ///< 1-based active weapon upgrade index (0 = none)
};
