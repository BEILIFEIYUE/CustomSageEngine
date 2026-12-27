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
// RA3SubObjectsUpgrade.h -- Red Alert 3's SubObjectsUpgrade (1:1 module per
// XML <SubObjectsUpgrade>, holding all <Nugget> entries in one instance with
// independent per-nugget activation/removal, matching retail 0x007124C0).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3SubObjectsUpgradeModuleData : public BehaviorModuleData
{
public:
	struct Nugget
	{
		AsciiString upgradeName;
		Bool hideOnRemove = FALSE;
		Bool unhideOnRemove = FALSE;
		std::vector<AsciiString> showNames;
		std::vector<AsciiString> hideNames;
		RA3UpgradeMuxData::CustomAnim customAnim;
		mutable RA3UpgradeMaskType mask;
		mutable Bool maskInit = FALSE;

		void resolveMask() const;	// RA3SubObjectsUpgradeOld.inl
	};

	RA3UpgradeMuxData m_upgradeMuxData;
	std::vector<Nugget> m_nuggets;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SubObjectsUpgrade : public BehaviorModule,
                             public RA3UpgradeMuxInterface,
                             public RA3UpgradeUndoInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SubObjectsUpgrade, "RA3SubObjectsUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SubObjectsUpgrade, RA3SubObjectsUpgradeModuleData )

public:
	RA3SubObjectsUpgrade( Thing *thing, const ModuleData *moduleData );

	static Int getInterfaceMask() { return 0; }

	// RA3UpgradeMuxInterface
	virtual Bool isAlreadyUpgraded() const override;
	virtual Bool attemptUpgrade( const RA3UpgradeMaskType &keyMask ) override;
	virtual Bool wouldUpgrade( const RA3UpgradeMaskType &keyMask ) const override;
	virtual Bool resetUpgrade( const RA3UpgradeMaskType &keyMask ) override;
	virtual Bool isSubObjectsUpgrade() override { return TRUE; }
	virtual void forceRefreshUpgrade() override;
	virtual Bool testUpgradeConditions( const RA3UpgradeMaskType &keyMask ) const override;
	virtual Bool isPermanent() const override { return getRA3SubObjectsUpgradeModuleData()->m_upgradeMuxData.m_permanent; }
	virtual void undoUpgrade() override;
	virtual void takeBack() override;

private:
	const AsciiString &firstHeld() const;
	template <class F> void eachNuggetOf(const AsciiString &upgrade, F f) const;
	void show(const RA3SubObjectsUpgradeModuleData::Nugget &n, Bool on);
	void showNuggets();

	Bool m_executed = FALSE;
	AsciiString m_upgrade;	///< the one it stands for

	// RA3SubObjectsUpgradeOld.inl
	Bool isAlreadyUpgradedOld() const;
	Bool attemptUpgradeOld( const RA3UpgradeMaskType &keyMask );
	Bool wouldUpgradeOld( const RA3UpgradeMaskType &keyMask ) const;
	Bool resetUpgradeOld( const RA3UpgradeMaskType &keyMask );
	void forceRefreshUpgradeOld();
	Bool testUpgradeConditionsOld( const RA3UpgradeMaskType &keyMask ) const;
	Bool outerGateAllows( const RA3UpgradeMaskType &keyMask ) const;
	std::vector<Bool> m_nuggetActive;
};
