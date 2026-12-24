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
// CC3ShieldBody.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.15): the Scrin's force field (the games'
// ShieldBody and ShieldBodyUpdate: the Annihilator tripod, the Devastator warship, the Planetary assault carrier; Kane's
// Wrath's Seeker, Gun walker...). A CC3ActiveBody with a shield of ShieldAmount while the object has Red Alert 3's status
// SHIELDBODY_ENABLED (the reactor's Forcefield generator upgrade sets it: StatusBitsUpgrade):
//   - what would be taken off its health (after its armor: while the shield is up its armor set SHIELDBODY_ENABLED) goes
//     to the shield first, as ShieldArmor has it; what the shield cannot take, in proportion, to its health;
//   - up: ShieldActiveModelCondition (USER_1: the shield's model), the armor set condition SHIELDBODY_ENABLED; ShieldEnabledFX
//     when it comes up, ShieldTakeDamageFX when hit, ShieldDepleteFX when it is gone;
//   - full again when it has not been hit (up or down) for ShieldRechargeIdleTime (ShieldRechargeEndFX).
// A kill, unresistable damage (scripts) and healing do not go through the shield. CC3ShieldBodyUpdate looks at the status
// and the recharge every second.
//
//   Body = CC3ShieldBody ModuleTag_RA3Body
//     MaxHealth = 7500
//     InitialHealth = 7500
//     ShieldAmount = 2500
//     ShieldArmor = CC3_ForcefieldFilterDamageArmor
//     ShieldRechargeIdleTime = 120000
//     ShieldActiveModelCondition = USER_1
//     ShieldEnabledFX = CC3FX_FX_AlienShieldEnabled
//     ShieldDepleteFX = CC3FX_FX_AlienShieldDeplete
//     ShieldTakeDamageFX = CC3FX_FX_AlienShieldHit
//   End
//   Behavior = CC3ShieldBodyUpdate ModuleTag_CC3ShieldUpdate
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/CC3ActiveBody.h"
#include "GameLogic/Module/UpdateModule.h"

class SageFXList;
//-------------------------------------------------------------------------------------------------
class CC3ShieldBodyModuleData : public RA3ActiveBodyModuleData
{
public:
	Real m_shieldAmount = 0.0f;
	AsciiString m_shieldArmor;               ///< an ArmorTemplate (none: all of it)
	UnsignedInt m_rechargeIdleTime = 0;      ///< frames (0: not again)
	Int m_activeCondition = -1;              ///< a ModelConditionFlagType (-1: none)
	const SageFXList *m_enabledFX = nullptr;
	const SageFXList *m_depleteFX = nullptr;
	const SageFXList *m_rechargeEndFX = nullptr;
	const SageFXList *m_takeDamageFX = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3ShieldBody : public CC3ActiveBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3ShieldBody, "CC3ShieldBody" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3ShieldBody, CC3ShieldBodyModuleData )

public:
	CC3ShieldBody( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if its body is one
	static CC3ShieldBody *of(const Object *obj);

	Real getShield() const { return m_shield; }
	Bool isShieldEnabled() const { return m_enabled; }
	/// (CC3ShieldBodyUpdate) every second: the status that turns it on or off; the recharge
	void think();

protected:
	virtual Real absorbDamage( const DamageInfo *damageInfo, Real amount ) override;

private:
	Real m_shield;                   ///< what the shield has now
	Bool m_enabled;                  ///< the object has the status
	Bool m_up;                       ///< its model condition and armor set are on
	UnsignedInt m_lastHitFrame;      ///< the shield was last hit then

	void setUp(Bool up);
};

//-------------------------------------------------------------------------------------------------
/** (the games' ShieldBodyUpdate) the shield's status and recharge, every second */
class CC3ShieldBodyUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3ShieldBodyUpdate, "CC3ShieldBodyUpdate" )
	MAKE_STANDARD_MODULE_MACRO( CC3ShieldBodyUpdate )

public:
	CC3ShieldBodyUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
};
