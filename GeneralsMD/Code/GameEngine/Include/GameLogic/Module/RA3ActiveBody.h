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
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

class SageFXList;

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
	AsciiString m_secondChanceUpgrade;
	UnsignedInt m_secondChanceHeal = 0;
	std::vector<KWDamageTriggerSpec> m_kwDamageTriggers;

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

	virtual void attemptDamage( DamageInfo *damageInfo ) override;
	virtual Real estimateDamage( DamageInfoInput &damageInfo ) const override;
	Real ra3ArmorStep( const DamageInfoInput &in, Bool estimate ) const;
	virtual void attemptHealing( DamageInfo *damageInfo ) override;
	virtual Real getHealth() const override;
	virtual BodyDamageType getDamageState() const override;
	virtual void setDamageState( BodyDamageType newState ) override;
	virtual void setAflame( Bool ) override {}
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

	void setRA3ArmorSetFlag(RA3ArmorSetType ast, Bool on = TRUE) { m_curArmorSetFlags.set((Int)ast, on ? 1 : 0); m_armorValid = FALSE; }	///< (71DE50, 71DE80)
	Bool testRA3ArmorSetFlag(RA3ArmorSetType ast) const { return m_curArmorSetFlags.test((Int)ast); }
	/// (vt+184) the armor it wears now
	const RA3ArmorTemplate *getRA3ArmorNow() const { validateArmorAndDamageFX(); return m_curArmorSet != nullptr ? m_curArmorSet->getArmorTemplate() : nullptr; }

	virtual void setInitialHealth(Int initialPercent) override;
	virtual void setMaxHealth( Real maxHealth, MaxHealthChangeType healthChangeType = SAME_CURRENTHEALTH ) override;

	virtual Bool getFrontCrushed() const override { return m_frontCrushed; }
	virtual Bool getBackCrushed() const override { return m_backCrushed; }

	virtual void setFrontCrushed(Bool v) override { m_frontCrushed = v; }
	virtual void setBackCrushed(Bool v) override { m_backCrushed = v; }

	virtual Real getMaxHealth() const override;
	virtual Real getInitialHealth() const override;
	Real getDataMaxHealth() const { return getRA3ActiveBodyModuleData()->m_maxHealth; }	///< (vt+76, 6D5BF0) MaxHealth as the data has it
	virtual Real getPreviousHealth() const override { return m_prevHealth; }

	virtual void setIndestructible( Bool indestructible ) override;
	virtual Bool isIndestructible() const override { return m_indestructible; }

	virtual void internalChangeHealth( Real delta ) override;

	virtual void evaluateVisualCondition() override;

	const std::vector<RA3ActiveBodyDamageRangeModifier> &getDamageRangeModifiers() const { return getRA3ActiveBodyModuleData()->m_damageRangeModifiers; }

	static Real computeArmorStep( const Object *obj, const RA3Armor &armor, const DamageInfoInput &in, Bool estimate );
	static Bool healNoArmorOn();
	static void playObjectDamageFX( UnsignedInt damageFX, Int fxType, Real amount, const Object *source,
		const Object *victim, UnsignedInt &nextFrame, Int &lastType, const Coord3D *fallbackHitPos = nullptr );
	/// CSE_RA3_HURT_FX_OLD=1 (display only): the hurt effect at a point of the victim's side worked out here (playObjectDamageFX)
	static Bool ownHurtFX();
	/// (72F410, 60F310) the hurt effect of the hit being dealt, by the victim's DamageFX
	static void playHurtFX( UnsignedInt damageFX, Real dealt, const Object *attacker, const Object *victim, UnsignedInt &nextFrame, Int &lastType );
	static void playGroundDamageFX( Int fxType, Real amount, const Object *source, const Coord3D &pos );
	static void applyStructureRubbleTransition( Object *obj );

	/** VIRTUAL_DAMAGE: the hits on their way here from weapons with VirtualDamage, so that no more shots go at one that will be dead (765270,
		765360, 74DB90, 74DB30, 74DC10, E1 + E2). A projectile sent at it adds one for each damage of its warhead (776A20, 776950); a hit takes
		one of the same shooter off, that of its projectile or of its size (765190); one that begins to attack it takes its own off
		(7F4930); ten seconds take off any. CSE_RA3_VIRTUAL_DAMAGE_OLD=1: none are kept */
	static RA3ActiveBody *ra3Of( const Object *obj );
	static Bool ra3VirtualDamageOn();
	void ra3ExpectHit( ObjectID shot, const DamageInfoInput &hit );
	/// whether what is on its way kills it: from that one alone, or from everybody (SHARE)
	Bool ra3IsAsGoodAsDead( ObjectID by, Bool fromAll );
	void ra3ForgetHitsOf( ObjectID by );
	void ra3ForgetAllHits() { m_ra3OnItsWay.clear(); }		///< 74DAF0 (E1)

	/// KILL_NOTICE (75B330, 7D2310; E1): while one lives, a hit that lands leaves its shooter here to be told of the death, whoever brings it.
	/// CSE_RA3_KILL_NOTICE_OLD=1: told only of what that hit itself kills
	class TellOfDeath
	{
	public:
		explicit TellOfDeath( ObjectID shooter ) : m_outer( s_tellOfDeath ) { s_tellOfDeath = shooter; }
		~TellOfDeath() { s_tellOfDeath = m_outer; }
	private:
		ObjectID m_outer;
	};
	static Bool ra3KillNoticeOn();

protected:
	/// what is left of `amount` for its health (CC3ShieldBody: its shield takes some first)
	virtual Real absorbDamage( const DamageInfo * /*damageInfo*/, Real amount ) { return amount; }
	void validateArmorAndDamageFX() const;
	virtual void doDamageFX( const DamageInfo *damageInfo );
	UnsignedInt getCurDamageFXId() const { return m_curArmorSet != nullptr ? m_curArmorSet->getDamageFX() : 0; }
	UnsignedInt &nextDamageFXFrame() { return m_nextRA3DamageFXFrame; }
	Int &lastDamageFXType() { return m_lastRA3DamageFXType; }
	void noteHit( const DamageInfo &hit );
	void tellNewState( const DamageInfo *damageInfo, BodyDamageType oldState );
	void voiceOfFear() const;
	void setCorrectDamageState();
	BodyDamageType calcBodyDamageState( Real health, Real maxHealth ) const;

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
	struct OnItsWay
	{
		ObjectID by;
		ObjectID shot;
		Real amount;
		UnsignedInt goneAt;
	};
	void ra3DropDueHits();
	void ra3SettleHit( Real delta );
	std::vector<OnItsWay> m_ra3OnItsWay;
	const DamageInfo *m_ra3HitNow = nullptr;	///< the one that changes its health now
	ObjectID m_ra3TellDeathTo = INVALID_ID;
	static ObjectID s_tellOfDeath;
	mutable Bool m_armorValid;	///< (+284) the flags are the same since it was looked for
};
