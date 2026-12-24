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

// FILE: RA3ActiveBody.h //////////////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising ActiveBody module (ActiveBody.xsd, 1:1 with XML schema).
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>
#include "Common/AsciiString.h"
#include "Common/DamageFX.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

class SageFXList;
class ParticleSystemTemplate;

//-------------------------------------------------------------------------------------------------
struct RA3ActiveBodyDamageRangeModifier
{
	Real m_min = 0.0f;
	Real m_max = 0.0f;
	AsciiString m_attributeModifier;
};

//-------------------------------------------------------------------------------------------------
class RA3ActiveBodyModuleData : public BodyModuleData
{
public:
	Real m_maxHealth = 0.0f;
	Real m_initialHealth = -1.0f;
	Real m_maxHealthDamagedPercentage = 0.66666663f;
	Real m_maxHealthReallyDamagedPercentage = 0.33333331f;
	std::vector<RA3ActiveBodyDamageRangeModifier> m_damageRangeModifiers;
	Real m_dodgePercent = 0.0f;
	UnsignedInt m_enteringDamagedTransitionTime = 0;
	UnsignedInt m_enteringReallyDamagedTransitionTime = 0;
	AsciiString m_grabObject;
	const SageFXList *m_healingBuffFX = nullptr;
	AsciiString m_damagedAttributeModifier;
	AsciiString m_reallyDamagedAttributeModifier;
	Real m_cheerRadius = 200.0f;
	Bool m_removeUpgradesOnDeath = FALSE;
	Bool m_burningDeathBehavior = FALSE;
	const SageFXList *m_burningDeathFX = nullptr;

	RA3ActiveBodyModuleData() = default;

	static void parseDamageRangeModifier(INI *ini, void *instance, void *store, const void *userData);
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ActiveBody : public BodyModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ActiveBody, "RA3ActiveBody" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ActiveBody, RA3ActiveBodyModuleData )

public:
	RA3ActiveBody( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDelete() override;

	virtual void attemptDamage( DamageInfo *damageInfo ) override;
	virtual Real estimateDamage( DamageInfoInput &damageInfo ) const override;
	Real ra3ArmorStep( const DamageInfoInput &in, Bool estimate ) const;
	virtual void attemptHealing( DamageInfo *damageInfo ) override;
	virtual Real getHealth() const override;
	virtual BodyDamageType getDamageState() const override;
	virtual void setDamageState( BodyDamageType newState ) override;
	virtual void setAflame( Bool setting ) override;
	virtual UnsignedInt getSubdualDamageHealRate() const override { return 0; }
	virtual Real getSubdualDamageHealAmount() const override { return 0.0f; }
	virtual Bool hasAnySubdualDamage() const override { return FALSE; }
	virtual Real getCurrentSubdualDamageAmount() const override { return 0.0f; }

	virtual const DamageInfo *getLastDamageInfo() const override { return &m_lastDamageInfo; }
	virtual const UnsignedInt *getLastDamageTimestamp() const override;
	virtual const UnsignedInt *getLastHealingTimestamp() const override;
	virtual ObjectID getClearableLastAttacker() const override { return (m_lastDamageCleared ? INVALID_ID : m_lastDamageInfo.in.m_sourceID); }
	virtual void clearLastAttacker() override { m_lastDamageCleared = TRUE; }

	virtual void onVeterancyLevelChanged( VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback = TRUE ) override;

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

	virtual Real getMaxHealth() const override;
	virtual Real getInitialHealth() const override;
	virtual Real getPreviousHealth() const override { return m_prevHealth; }

	virtual void setIndestructible( Bool indestructible ) override;
	virtual Bool isIndestructible() const override { return m_indestructible; }

	virtual void internalChangeHealth( Real delta ) override;

	virtual void evaluateVisualCondition() override;
	virtual void updateBodyParticleSystems() override;

	const std::vector<RA3ActiveBodyDamageRangeModifier> &getDamageRangeModifiers() const { return getRA3ActiveBodyModuleData()->m_damageRangeModifiers; }

	static Real computeArmorStep( const Object *obj, const RA3Armor &armor, const DamageInfoInput &in, Bool estimate );
	static Bool healNoArmorOn();
	static void playObjectDamageFX( UnsignedInt damageFX, Int fxType, Real amount, const Object *source,
		const Object *victim, UnsignedInt &nextFrame, Int &lastType, const Coord3D *fallbackHitPos = nullptr );
	static void playGroundDamageFX( Int fxType, Real amount, const Object *source, const Coord3D &pos );
	static void applyStructureRubbleTransition( Object *obj );

protected:
	/// what is left of `amount` for its health (CC3ShieldBody: its shield takes some first)
	virtual Real absorbDamage( const DamageInfo * /*damageInfo*/, Real amount ) { return amount; }
	void validateArmorAndDamageFX() const;
	void doDamageFX( const DamageInfo *damageInfo );
	void createParticleSystems( const AsciiString &boneBaseName, const ParticleSystemTemplate *systemTemplate, Int maxSystems );
	void deleteAllParticleSystems();
	void setCorrectDamageState();
	BodyDamageType calcBodyDamageState( Real health, Real maxHealth ) const;

private:
	Real m_currentHealth;
	Real m_prevHealth;
	Real m_maxHealth;
	Real m_initialHealth;

	BodyDamageType m_curDamageState;
	UnsignedInt m_nextDamageFXTime;
	DamageType m_lastDamageFXDone;
	UnsignedInt m_nextRA3DamageFXFrame;
	Int m_lastRA3DamageFXType;
	DamageInfo m_lastDamageInfo;
	UnsignedInt m_lastDamageTimestamp;
	UnsignedInt m_lastHealingTimestamp;
	Bool m_frontCrushed;
	Bool m_backCrushed;
	Bool m_lastDamageCleared;
	Bool m_indestructible;

	std::vector<ParticleSystemID> m_particleSystems;

	RA3ArmorSetFlags m_curArmorSetFlags;
	mutable const RA3ArmorTemplateSet *m_curArmorSet;
	mutable RA3Armor m_curArmor;
	mutable const DamageFX *m_curDamageFX;
};
