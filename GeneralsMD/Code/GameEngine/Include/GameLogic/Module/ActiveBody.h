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

// FILE: ActiveBody.h /////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   Active bodies have health, they can die and are affected by health
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/DamageFX.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class BodyParticleSystem;
class ParticleSystemTemplate;

//-------------------------------------------------------------------------------------------------
/** Active body module */
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
class ActiveBodyModuleData : public BodyModuleData
{
public:
	Real m_maxHealth;
	Real m_initialHealth;

	Real m_subdualDamageCap;								///< Subdual damage will never accumulate past this
	UnsignedInt m_subdualDamageHealRate;		///< Every this often, we drop subdual damage...
	Real m_subdualDamageHealAmount;					///< by this much.

	// OpenCNC (rules 4, E138 12-01, NBM-2 / GOC-1 / R44C-1: PropBody's body interface 7A32D0, E1 + E2) a Red Alert 3 PropBody: a hit
	// counts only with its kill flag (DamageInfoInput::m_kill: Object::kill, the vehicle-style crush, the topple), nothing else
	// (no damage, no healing): an object's RA3PropBody (GGC_RA3_PROPBODY_OLD), a projectile's RA3ProjectilePropBody
	// (GGC_RA3_PROJ_BODY_OLD); (NBM-2 (b) / R34-20) a projectile's own health, RA3ProjectileMaxHealth / RA3ProjectileInitialHealth
	// (0: none; GGC_RA3_PROJ_BODY_OLD). Read only under rules 4
	Bool m_ra3PropBody = FALSE;
	Bool m_ra3ProjPropBody = FALSE;
	Real m_ra3ProjMaxHealth = 0.0f;
	Real m_ra3ProjInitialHealth = 0.0f;

	ActiveBodyModuleData();

	static void buildFieldParse(MultiIniFieldParse& p);
};

//-------------------------------------------------------------------------------------------------
class ActiveBody : public BodyModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ActiveBody, "ActiveBody" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( ActiveBody, ActiveBodyModuleData )

public:

	ActiveBody( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDelete() override;

	virtual void attemptDamage( DamageInfo *damageInfo ) override;		///< try to damage this object
	virtual Real estimateDamage( DamageInfoInput& damageInfo ) const override;
	/// OpenCNC (rules 4, E92 11-30, AM-19; 75BF70) the original's armor step: what a hit of `in` comes to (estimate: for a guess,
	/// no side scalar, no ARMOR); attemptDamage's unless GGC_RA3_ATTRMOD_ARMORSTEP_OLD=1. Shared with the armor package (six-3)
	Real ra3ArmorStep( const DamageInfoInput &in, Bool estimate ) const;
	virtual void attemptHealing( DamageInfo *damageInfo ) override;		///< try to heal this object
	virtual Real getHealth() const override;													///< get current health
	virtual BodyDamageType getDamageState() const override;
	virtual void setDamageState( BodyDamageType newState ) override;	///< control damage state directly.  Will adjust hitpoints.
	virtual void setAflame( Bool setting ) override;///< This is a major change like a damage state.
	virtual UnsignedInt getSubdualDamageHealRate() const override;
	virtual Real getSubdualDamageHealAmount() const override;
	virtual Bool hasAnySubdualDamage() const override;
	virtual Real getCurrentSubdualDamageAmount() const override { return m_currentSubdualDamage; }

	virtual const DamageInfo *getLastDamageInfo() const override { return &m_lastDamageInfo; }	///< return info on last damage dealt to this object
	virtual const UnsignedInt *getLastDamageTimestamp() const override;	///< return frame of last damage, or nullptr if none
	virtual const UnsignedInt *getLastHealingTimestamp() const override;	///< return frame of last healing, or nullptr if none
	virtual ObjectID getClearableLastAttacker() const override { return (m_lastDamageCleared ? INVALID_ID : m_lastDamageInfo.in.m_sourceID); }
	virtual void clearLastAttacker() override { m_lastDamageCleared = true; }

	virtual void onVeterancyLevelChanged( VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback = TRUE ) override;

	virtual void setArmorSetFlag(ArmorSetType ast) override { m_curArmorSetFlags.set(ast, 1); }
	virtual void clearArmorSetFlag(ArmorSetType ast) override { m_curArmorSetFlags.set(ast, 0); }
	virtual Bool testArmorSetFlag(ArmorSetType ast) override { return m_curArmorSetFlags.test(ast); }

	virtual void setInitialHealth(Int initialPercent) override; ///< Sets the initial load health %.
	virtual void setMaxHealth( Real maxHealth, MaxHealthChangeType healthChangeType = SAME_CURRENTHEALTH ) override; ///< Sets the initial max health

	virtual Bool getFrontCrushed() const override { return m_frontCrushed; }
	virtual Bool getBackCrushed() const override { return m_backCrushed; }

	virtual void setFrontCrushed(Bool v) override { m_frontCrushed = v; }
	virtual void setBackCrushed(Bool v) override { m_backCrushed = v; }

	virtual Real getMaxHealth() const override;  ///< return max health
	virtual Real getInitialHealth() const override;  // return initial health

	virtual Real getPreviousHealth() const override { return m_prevHealth; }

	virtual void setIndestructible( Bool indestructible ) override;
	virtual Bool isIndestructible() const override { return m_indestructible; }

	virtual void internalChangeHealth( Real delta ) override;								///< change health

	virtual void evaluateVisualCondition() override;
	virtual void updateBodyParticleSystems() override;// made public for topple anf building collapse updates -ML

	// Subdual Damage
	virtual Bool isSubdued() const;
	virtual Bool canBeSubdued() const;
	virtual void onSubdualChange( Bool isNowSubdued );///< Override this if you want a totally different effect than DISABLED_SUBDUED

	/// OpenCNC (rules 4, RA3 1.12 parity E11: 0x00744D30 -> GroundDamageFX): client-only 0-CRC ground impact FX
	static void ra3PlayGroundDamageFX( Int fxType, Real amount, const Object *source, const Coord3D &pos );

protected:

	void validateArmorAndDamageFX() const;
	void doDamageFX( const DamageInfo *damageInfo );

	void createParticleSystems( const AsciiString &boneBaseName,
															const ParticleSystemTemplate *systemTemplate,
															Int maxSystems );
	void deleteAllParticleSystems();
	void setCorrectDamageState();

	Bool shouldRetaliate(Object *obj);
	Bool shouldRetaliateAgainstAggressor(Object *obj, Object *damager);

	virtual void internalAddSubdualDamage( Real delta );								///< change health
	/// (OpenCNC, multi-game 1.3.15) of `amount` (after the armor) what is left for its health: a shield takes it first
	/// (CC3ShieldBody); here all of it
	virtual Real absorbDamage( const DamageInfo * /*damageInfo*/, Real amount ) { return amount; }

private:

	Real									m_currentHealth;				///< health of the object
	Real									m_prevHealth;						///< previous health value before current health change op
  Real									m_maxHealth;						///< max health this object can have
  Real									m_initialHealth;				///< starting health for this object
	Real									m_currentSubdualDamage;	///< Starts at zero and goes up.  Inherited modules will do something when "subdued".

	BodyDamageType				m_curDamageState;				///< last known damage state
	UnsignedInt						m_nextDamageFXTime;
	DamageType						m_lastDamageFXDone;
	UnsignedInt						m_ra3NextDamageFXFrame;	///< (OpenCNC, Red Alert 3, R10.16) its DamageFX's throttle (not saved: what is seen)
	Int										m_ra3LastDamageFXType;
	DamageInfo						m_lastDamageInfo;				///< store the last DamageInfo object that we received
	UnsignedInt						m_lastDamageTimestamp; 	///< frame of last damage dealt
	UnsignedInt						m_lastHealingTimestamp; ///< frame of last healing dealt
	Bool									m_frontCrushed;
	Bool									m_backCrushed;
	Bool									m_lastDamageCleared;
	Bool									m_indestructible;				///< is this object indestructible?

	BodyParticleSystem *m_particleSystems;				///< particle systems created and attached to this object

	/*
		Note, you MUST call validateArmorAndDamageFX() before accessing these fields.
	*/
	ArmorSetFlags											m_curArmorSetFlags;
	mutable const ArmorTemplateSet*		m_curArmorSet;
	mutable Armor											m_curArmor;
	mutable const DamageFX*						m_curDamageFX;

};
