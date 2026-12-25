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

// FILE: RA3PropBody.h ////////////////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising PropBody module (PropBody.xsd, retail IDA 0x007A32D0).
// Props, trees, collapse/dying hulks, and non-interceptable projectiles ignore non-kill hits and
// die only when DamageInfoInput::m_kill is set (Object::kill, vehicle crush, topple, detonation).
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/DamageFX.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

//-------------------------------------------------------------------------------------------------
class RA3PropBodyModuleData : public BodyModuleData
{
public:
	RA3PropBodyModuleData() = default;

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		BodyModuleData::buildFieldParse(p);
	}
};

//-------------------------------------------------------------------------------------------------
class RA3PropBody : public BodyModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PropBody, "RA3PropBody" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3PropBody, RA3PropBodyModuleData )

public:
	RA3PropBody( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void attemptDamage( DamageInfo *damageInfo ) override;
	virtual void attemptHealing( DamageInfo *damageInfo ) override;
	virtual Real estimateDamage( DamageInfoInput &damageInfo ) const override;

	/// (C24238: 73F680 in all of them, E1) it has none
	virtual Real getHealth() const override { return hasNoHealth() ? 0.0f : m_currentHealth; }
	virtual Real getMaxHealth() const override { return hasNoHealth() ? 0.0f : m_maxHealth; }
	virtual Real getInitialHealth() const override { return hasNoHealth() ? 0.0f : m_initialHealth; }
	virtual Real getPreviousHealth() const override { return hasNoHealth() ? 0.0f : m_prevHealth; }

	virtual BodyDamageType getDamageState() const override { return m_curDamageState; }
	virtual void setDamageState( BodyDamageType newState ) override;
	virtual void setAflame( Bool ) override {}

	virtual const DamageInfo *getLastDamageInfo() const override { return &m_lastDamageInfo; }
	virtual const UnsignedInt *getLastDamageTimestamp() const override;
	virtual const UnsignedInt *getLastHealingTimestamp() const override;
	virtual ObjectID getClearableLastAttacker() const override { return (m_lastDamageCleared ? INVALID_ID : m_lastDamageInfo.in.m_sourceID); }
	virtual void clearLastAttacker() override { m_lastDamageCleared = TRUE; }

	virtual void onVeterancyLevelChanged( VeterancyLevel, VeterancyLevel, Bool = TRUE ) override {}

	virtual void setArmorSetFlag(ArmorSetType) override {}
	virtual void clearArmorSetFlag(ArmorSetType) override {}
	virtual Bool testArmorSetFlag(ArmorSetType) override { return FALSE; }

	void setRA3ArmorSetFlag(RA3ArmorSetType ast, Bool on = TRUE) { m_curArmorSetFlags.set((Int)ast, on ? 1 : 0); }
	Bool testRA3ArmorSetFlag(RA3ArmorSetType ast) const { return m_curArmorSetFlags.test((Int)ast); }

	virtual void setInitialHealth(Int initialPercent) override;
	virtual void setMaxHealth( Real maxHealth, MaxHealthChangeType healthChangeType = SAME_CURRENTHEALTH ) override;

	virtual Bool getFrontCrushed() const override { return m_frontCrushed; }
	virtual Bool getBackCrushed() const override { return m_backCrushed; }
	virtual void setFrontCrushed(Bool v) override { m_frontCrushed = v; }
	virtual void setBackCrushed(Bool v) override { m_backCrushed = v; }

	virtual void setIndestructible( Bool indestructible ) override { m_indestructible = indestructible; }
	virtual Bool isIndestructible() const override { return m_indestructible; }

	virtual void internalChangeHealth( Real delta ) override;
	virtual void evaluateVisualCondition() override;

protected:
	void validateArmorAndDamageFX() const;
	void doDamageFX( const DamageInfo *damageInfo );
	void attemptDamageOld( DamageInfo *damageInfo );
	static Bool hasNoHealth();

private:
	Real m_currentHealth;
	Real m_prevHealth;
	Real m_maxHealth;
	Real m_initialHealth;
	BodyDamageType m_curDamageState;
	UnsignedInt m_nextRA3DamageFXFrame;
	Int m_lastRA3DamageFXType;
	DamageInfo m_lastDamageInfo;
	UnsignedInt m_lastDamageTimestamp;
	UnsignedInt m_lastHealingTimestamp;
	Bool m_frontCrushed;
	Bool m_backCrushed;
	Bool m_lastDamageCleared;
	Bool m_indestructible;

	RA3ArmorSetFlags m_curArmorSetFlags;
	mutable const RA3ArmorTemplateSet *m_curArmorSet;
	mutable RA3Armor m_curArmor;
};
