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

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierAuraUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_modifier;
	UnsignedInt m_refreshDelay = 3;   ///< frames
	Real m_range = 0.0f;
	WeaponObjectFilter m_filter;
	Bool m_allowSelf = FALSE;
	Bool m_allowPowerWhenAttacking = TRUE;	///< CustomSageEngine (RAU 0x00756520, +104 AllowPowerWhenAttacking)
	// CustomSageEngine (rules 4, E101 11-30, the garrison aura package) the original's other fields (read only under rules 4)
	Bool m_ra3ContainedOnly = FALSE;      ///< AffectContainedOnly (CSE_RA3_AURA_CONTAINED_OLD)
	Bool m_ra3AttacheeOnly = FALSE;       ///< AffectAttacheeOnly (CSE_RA3_AURA_CONTAINED_OLD)
	Bool m_ra3HordeMembersOnly = FALSE;   ///< AffectHordeMembersOnly (CSE_RA3_AURA_CONTAINED_OLD)
	std::vector<AsciiString> m_ra3RequiredStatus;   ///< RequiredObjectStatusFlags, Red Alert 3's names (CSE_RA3_AURA_COND_OLD)
	Bool m_ra3RunWhileDead = FALSE;       ///< RunWhileDead (CSE_RA3_AURA_COND_OLD)
	Int m_ra3MaxActiveRank = 0;           ///< MaxActiveRank, 0: none (CSE_RA3_AURA_COND_OLD)
	UnsignedInt m_ra3AntiCategory = 0;    ///< AntiCategory, bit c: category c (CSE_RA3_AURA_COND_OLD)
	Real m_ra3RefreshSeconds = -1.0f;     ///< RefreshDelay in seconds as the data holds it, -1: not given (CSE_RA3_AURA_STAGGER_OLD)
	Bool m_ra3ShowDebugCircle = FALSE;    ///< ShowDebugCircle
	Bool m_startsActive = TRUE;           ///< (+97) InitiallyActive
	RA3UpgradeMuxData m_upgradeMuxData;   ///< what starts it otherwise

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierAuraUpdate : public UpdateModule,
                                       public RA3UpgradeMux
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AttributeModifierAuraUpdate, "RA3AttributeModifierAuraUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AttributeModifierAuraUpdate, RA3AttributeModifierAuraUpdateModuleData )

public:
	RA3AttributeModifierAuraUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual void takeBack() override { setUpgradeExecuted( FALSE ); }		///< (70DB90) all its undoing: the next look finds it off

	/// (rules 4, E101 11-30, the garrison aura package) its parts: the new way in a Red Alert 3 game of rules 4 unless their
	/// _OLD switch is 1
	static Bool containedOn();   ///< CSE_RA3_AURA_CONTAINED_OLD
	static Bool condOn();        ///< CSE_RA3_AURA_COND_OLD
	static Bool staggerOn();     ///< CSE_RA3_AURA_STAGGER_OLD

private:
	/// (rules 4, E101 11-30: 722860) its modifier on one target, when its filter takes it (and, the conditions on, 722860's)
	void ra3Affect(Object *target);
	static void ra3AffectRider(Object *rider, void *aura);   ///< (CONTAINED) ra3Affect for each rider
	/// (rules 4, E101 11-30: 6D9C10) the sleep till the next refresh
	UpdateSleepTime ra3AuraSleep() const;

	virtual void upgradeImplementation() override { setWakeFrame( getObject(), UPDATE_SLEEP( 1 ) ); }		///< (6F0C00)
	virtual void performUpgradeFX() override { }
	virtual void processUpgradeRemoval() override { }
	virtual Bool requiresAllActivationUpgrades() const override { return getRA3AttributeModifierAuraUpdateModuleData()->m_upgradeMuxData.m_requiresAllTriggers; }
	virtual void getUpgradeActivationMasks( RA3UpgradeMaskType &activation, RA3UpgradeMaskType &conflicting ) const override
	{
		getRA3AttributeModifierAuraUpdateModuleData()->m_upgradeMuxData.getUpgradeActivationMasks( activation, conflicting );
	}
};
