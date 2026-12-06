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
// RA3ShieldSphereUpdate.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's ShieldSphereUpdate (the Athena cannon's shield),
// switched on by its ActivateModuleSpecialPower (SpecialPowerTemplate). For Duration a sphere around the object (its
// radius RadiusMax at first, shrinking to RadiusMin over Duration: V4) keeps off what comes from outside it: the damage to an
// object inside it that Filter takes, from a source outside it (or one InsideFilter takes, wherever it is: the Athena's
// satellite strike), is taken by the shield, but for DamageTypes not to absorb (NotAbsorbed) and, with AlliesPass, the
// shots of the shield's owner's allies. It goes down once it has taken MaxDamage (0: no limit). While it is up the
// object has Status (Red Alert 3's statuses or the engine's).
//
//   Behavior = RA3ShieldSphereUpdate ModuleTag_RA3ShieldSphere
//     SpecialPowerTemplate = RA3_SpecialPower_ToggleShieldSphere
//     RadiusMin = 50
//     RadiusMax = 200
//     Duration = 20000
//     MaxDamage = 2000
//     NotAbsorbed = HEALING RADIATION
//     Status = GENERIC_TOGGLE_STATE IGNORING_STEALTH
//     AlliesPass = Yes
//     Filter = ANY +INFANTRY +VEHICLE +STRUCTURE ALLIES
//     InsideFilter = NONE +THING:AlliedAntiStructureVehicleCannonEffect
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class DamageInfo;
class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3ShieldSphereUpdateModuleData : public UpdateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	Real m_radiusMin = 10.0f;
	Real m_radiusMax = 40.0f;
	UnsignedInt m_duration = 300;       ///< frames
	Real m_maxDamage = 0.0f;
	std::vector<AsciiString> m_notAbsorbed;
	std::vector<AsciiString> m_status;
	std::vector<AsciiString> m_modelConditions;	///< (R10.18) set while it is up (the Athena's LOCOMOTOR_NORMAL_UPGRADED: its dome shown)
	AsciiString m_shieldBone;           ///< (R10.18) what of the model is the dome: what hangs off this bone (for the eye)
	Real m_shieldSize = 1.0f;           ///< the dome drawn this many times its size at RadiusMax (for the eye)
	Bool m_alliesPass = FALSE;
	WeaponObjectFilter m_filter;
	WeaponObjectFilter m_insideFilter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ShieldSphereUpdate : public SpecialPowerUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ShieldSphereUpdate, "RA3ShieldSphereUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ShieldSphereUpdate, RA3ShieldSphereUpdateModuleData )

public:
	RA3ShieldSphereUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// whether a shield that is up takes this damage to the victim (Object::attemptDamage): then it is not done
	static Bool absorbs(const Object *victim, const DamageInfo *damage);
	/// OpenCNC (rules 4, E169 12-06, bomb47; 772EB0 / 772C40, E1 + E2) a projectile's step from -> to through a shield's sphere that is up,
	/// from outside, the shield not letting it through: where it went in (hit); the last such shield of the list (as 772C40)
	static Bool ra3SweepHit(const Object *projectile, const Coord3D &from, const Coord3D &to, Coord3D &hit);

	virtual SpecialPowerUpdateInterface *getSpecialPowerUpdateInterface() override { return this; }

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_until != 0; }
	virtual CommandOption getCommandOption() const override { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const override { return FALSE; }
	virtual Bool doesSpecialPowerHaveOverridableDestination() const override { return FALSE; }
	virtual void setSpecialPowerOverridableDestination( const Coord3D * ) override {}
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return m_until != 0; }

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

	Real getRadius() const;
	Real getAbsorbed() const { return m_absorbed; }
	/// (R10.18) how big its dome is drawn now: ShieldSize at RadiusMax, as the radius grows (0: down); for the eye
	Real getDrawnSize() const;
	const AsciiString &getShieldBone() const { return getRA3ShieldSphereUpdateModuleData()->m_shieldBone; }

private:
	Bool takes(const Object *victim, const DamageInfo *damage) const;
	void setStatus(Bool on);
	void down();

	UnsignedInt m_started;
	UnsignedInt m_until;                ///< up till then; 0 down
	Real m_absorbed;
};
