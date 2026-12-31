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
// RA3ShieldSphereUpdate.h -- CustomSageEngine (Red Alert 3, R5.10): Red Alert 3's ShieldSphereUpdate (the Athena cannon's shield),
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
#include "GameLogic/Damage.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3ObjectFilter.h"

#include <vector>
#include <map>	// CustomSageEngine (rules 4, E178 12-06) the protected ones

class DamageInfo;
class RA3SpecialPowerTemplate;
class RA3ProjectileUpdate;
class RA3BezierProjectileUpdate;

//-------------------------------------------------------------------------------------------------
class RA3ShieldSphereUpdateModuleData : public UpdateModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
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
	RA3ObjectFilter m_filter;
	RA3ObjectFilter m_insideFilter;
	// CustomSageEngine (rules 4, E178 12-06, R44C-7 / NBM-12: 7245D0 / 78A160 / 7731D0 / 772C40, E1 + E2; the importer's ra3ShieldSphereLines)
	Real m_ra3DurationSeconds = -1.0f;	///< RA3DurationSeconds: Duration as the data holds it, seconds (below 0: not given)
	Real m_ra3ScanFrequency = -1.0f;	///< RA3ScanFrequency: ScanFrequency, seconds (below 0: not given)
	Coord3D m_ra3Offset = { 0.0f, 0.0f, 0.0f };	///< RA3PositionOffset: the sphere's middle from its owner's position (6F5C50)
	/// RA3InitiallyActive: (Uprising 0x754C40) up as soon as its owner is made. 1.12's (7245D0) only looks at itself each frame, not up, and none of its data has it
	Bool m_ra3InitiallyActive = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ShieldSphereUpdate : public UpdateModule,
                              public RA3SpecialPowerUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ShieldSphereUpdate, "RA3ShieldSphereUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ShieldSphereUpdate, RA3ShieldSphereUpdateModuleData )

public:
	RA3ShieldSphereUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// whether a shield that is up takes this damage to the victim (Object::attemptDamage): then it is not done
	static Bool absorbs(const Object *victim, const DamageInfo *damage);
	/// CSE_RA3_SHIELD_SWEEP_OLD=1 only (the falling bombs' then; every shot's by itself is ra3SweepShots): a projectile's step from -> to through a
	/// shield's sphere that is up, from outside, the shield not letting it through: where it went in (hit); the last such shield of the list
	static Bool ra3SweepHit(const Object *projectile, const Coord3D &from, const Coord3D &to, Coord3D &hit);
	/// CustomSageEngine (rules 4, E178 12-06: claude_docs/pkg_shield_1206.md) the shields and black hole armors package
	static Bool ra3SweepOn();	///< rules 4 and CSE_RA3_SHIELD_SWEEP_OLD not 1 (BOMB-9 / SYS-2 / CONST-3)
	static Bool ra3AbsorbOn();	///< rules 4 and CSE_RA3_SHIELD_ABSORB_OLD not 1 (R44C-7 / NBM-12)
	/// each frame after the commands, before the modules' updates (GameLogic::update): every object's pose (78E560's 6E0030; also with
	/// CSE_RA3_MAGNET_PULL_OLD not 1), then TheShieldSphereManager's sweep (773080: 772840 / 772EB0 / 772A30)
	static void ra3SavePoses(UnsignedInt now);	///< (segment 1's end)
	static void ra3SavePose(Object *obj, UnsignedInt now);	///< one's, unless it has this frame's
	static void ra3SweepShots();								///< (segment 2, after the contacts)
	/// 776A20's table: a projectile a weapon launched (DumbProjectileBehavior), up to 400; FALSE when not taken
	static Bool ra3RegisterShot(const Object *projectile);
	/// 7D2310's protector list: the shields (73EAE0) and black hole armors (770CC0) protecting the victim; TRUE: the damage is not done
	static Bool ra3Protect(Object *victim, DamageInfo *damage);
	/// (75B330, for 73EAE0's last question) while one lives, the damage dealt is that of a blast this wide, measured this way
	/// (PartitionFilterTestType); 0: none
	class Blast
	{
	public:
		Blast( Real radius, Int testType ) : m_outerRadius( s_blastRadius ), m_outerType( s_blastType ) { s_blastRadius = radius; s_blastType = testType; }
		~Blast() { s_blastRadius = m_outerRadius; s_blastType = m_outerType; }
	private:
		Real m_outerRadius;
		Int m_outerType;
	};

	// RA3SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_until != 0; }
	virtual Bool isPowerCurrentlyInUse() const override { return m_until != 0; }
	Bool ra3IsForPower( const RA3SpecialPowerTemplate *sp ) const { return sp != nullptr && getRA3ShieldSphereUpdateModuleData()->m_specialPowerTemplate == sp; }

	virtual UpdateSleepTime update() override;
	static void applyOnBirth(Object *obj);
	virtual void onDelete() override;
	/// CustomSageEngine (rules 4, E178 12-06, R44C-7: 78A160 runs for a disabled owner and drops its shield, E2)
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	static const RA3ShieldSphereUpdate *of(const Object *obj);
	Real getRadius() const;
	Real getAbsorbed() const { return m_absorbed; }
	/// (7730A0, E1; read only) where the way from -> to at one a shield protects ends: on the first shield it got that is a sphere now
	static Bool ra3EndsOnShield(const Object *target, const Coord3D &from, const Coord3D &to, Coord3D &hit);
	/// Retail 1.12 0x005285A0 / 0x00523F80: remaining shield fraction (0..1] while shield dome is active
	static Bool activeShieldRatioOf(const Object *obj, Real &outRatio);
	/// (R10.18) how big its dome is drawn now: ShieldSize at RadiusMax, as the radius grows (0: down); for the eye
	Real getDrawnSize() const;
	const AsciiString &getShieldBone() const { return getRA3ShieldSphereUpdateModuleData()->m_shieldBone; }
	/// CustomSageEngine (rules 4, E178 12-06) the sphere's middle: its owner's position + PositionOffset (772C40 / 6F5C50)
	Coord3D ra3Middle() const;
	/// (test aids, read only, not saved) the shots it caught; the largest |distance of the catch from its middle - its radius|
	UnsignedInt ra3Catches() const { return m_ra3Catches; }
	Real ra3CatchGap() const { return m_ra3CatchGap; }

protected:
	virtual Bool isYurikoReflectShield() const { return FALSE; }
	virtual void onShieldAbsorbedDamage(Object * /*source*/, const DamageInfo & /*damage*/) const {}
	/// TRUE: it dealt with the shot itself (it does not go off)
	virtual Bool onShieldCaughtShot(Object * /*shot*/, const Coord3D & /*hitPos*/) const { return FALSE; }
	/// (Uprising 0x7843F0) where the way from -> to meets the sphere. FALSE: nowhere
	Bool rauSurfaceHit(const Coord3D &from, const Coord3D &to, Coord3D &hit) const;

private:
	Bool takes(const Object *victim, const DamageInfo *damage) const;
	void setStatus(Bool on);
	void up();
	void down();
	// CustomSageEngine (rules 4, E178 12-06: claude_docs/pkg_shield_1206.md)
	Real ra3Max() const;		///< 7245D0: MaxDamage, at least 1
	Real ra3Rate() const;		///< 7245D0: what it takes a frame, MaxDamage / (Duration x 15)
	UnsignedInt ra3ScanFrames() const;	///< 7245D0: trunc(ScanFrequency x 15)
	void ra3Scan();				///< 7731D0: the ones it protects now
	void ra3DropProtected();	///< 73E9F0: all of them let go
	Bool ra3Absorb(const Object *victim, DamageInfo *damage, ObjectID shot, Bool shotHitShield);	///< 73EAE0
	static Bool ra3StopsShortOfOwner( const Object *shot );		///< the blast of a shot a shield caught does not reach that shield's owner
	static ObjectID s_caughtFor;		///< whose shield has caught the shot that goes off now
	static Real s_blastRadius;
	static Int s_blastType;
	static void ra3SweepShot(Object *shot, RA3ProjectileUpdate *proj, RA3BezierProjectileUpdate *bezier);	///< 772C40

	UnsignedInt m_started;
	UnsignedInt m_until;                ///< up till then; 0 down
	Real m_absorbed;
	UnsignedInt m_ra3ScanCount = 0;	///< (rules 4, E178) frames since its last scan (+0x58; saved, version 2)
	std::map<ObjectID, UnsignedInt> m_ra3Protected;	///< (rules 4, E178) the ones it protects, the frame each was last seen (+0x2C; saved, version 2)
	UnsignedInt m_ra3Catches = 0;	///< (E178, a test aid) not saved
	Real m_ra3CatchGap = 0.0f;		///< (E178, a test aid) not saved
};
