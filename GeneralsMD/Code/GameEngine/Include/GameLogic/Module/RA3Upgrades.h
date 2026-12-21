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
// RA3Upgrades.h -- Red Alert 3's object upgrade modules the engine has no counterpart for (R5.7). Like the engine's,
// each waits for its upgrades (TriggeredBy, ConflictsWith, RequiresAllTriggers):
//
//   RA3LevelUpUpgrade              Red Alert 3's LevelUpUpgrade: the object gains LevelsToGain veterancy levels (the
//                                  experience for them), not past LevelCap (Red Alert 3's ranks: 1 regular .. 4
//                                  heroic). A unit made at a building with the veterancy upgrades starts veteran.
//     LevelsToGain = 1
//     LevelCap = 4
//   RA3AttributeModifierUpgrade    Red Alert 3's AttributeModifierUpgrade: that AttributeModifier on the object
//                                  (RA3AttributeModifierPool), for as long as it lasts (0: for good).
//     AttributeModifier = AttributeMod_AlliedHighTechnologyAttribute
//   RA3StatusBitsUpgrade           Red Alert 3's StatusBitsUpgrade: sets and clears statuses (Red Alert 3's names): for
//                                  the object's weapons (RA3WeaponStatuses: WEAPON_UPGRADED_01..03, the heroic weapons),
//                                  and the engine's status of that name, if it has one.
//     StatusToSet = WEAPON_UPGRADED_01
//     StatusToClear = ...
//   RA3WeaponSetUpgrade            (R5.8) its weapons that need an upgrade (a WeaponSetUpdate's Weapon Upgrade=...): the
//                                  engine weapon sets for "this upgrade" have the flags RA3_UPGRADE_BIT0..4 of its
//                                  Index (1..31) in binary, which this sets while the object has the upgrade; the
//                                  IFV's and the Multigunner turret's weapon for who is inside (the passengers give the
//                                  upgrades: OpenContain's PassengerUpgrade)
//     Index = 3
//   RA3TechUpgrade                 (R6.5) Red Alert 3's TechUpgrade: the upgrade that starts it (the Allied construction
//                                  yard's security clearance, Upgrade_AlliedTech2) goes to those Objects of its own or
//                                  its allies within Radius (Rectangular: a square, |dx| and |dy|), the factories.
//     TriggeredBy = RA3_Upgrade_AlliedTech2
//     Radius = 600
//     Rectangular = Yes
//     Objects = AlliedBarracks AlliedWarFactory ...
//   RA3TechUpgradeReceiver         (R6.5) Red Alert 3's TechUpgradeReceiver (a create module): finished, the factory
//                                  takes Upgrade when one of the Sources within Radius has it
//     Upgrade = RA3_Upgrade_AlliedTech2
//     Radius = 600
//     Rectangular = Yes
//     Sources = AlliedConstructionYard AlliedOutpost
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/UpgradeModule.h"
#include "Common/DisabledTypes.h"	// (rules 4, E91 11-29, GD-5: RA3TechUpgrade::ra3NoteDisabled)

#include <vector>

class Player;
class UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class RA3LevelUpUpgradeModuleData : public UpgradeModuleData
{
public:
	Int m_levelsToGain;
	Int m_levelCap;

	RA3LevelUpUpgradeModuleData() : m_levelsToGain(1), m_levelCap(4) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LevelUpUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LevelUpUpgrade, "RA3LevelUpUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LevelUpUpgrade, RA3LevelUpUpgradeModuleData );

public:
	RA3LevelUpUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierUpgradeModuleData : public UpgradeModuleData
{
public:
	AsciiString m_attributeModifier;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AttributeModifierUpgrade, "RA3AttributeModifierUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AttributeModifierUpgrade, RA3AttributeModifierUpgradeModuleData );

public:
	RA3AttributeModifierUpgrade( Thing *thing, const ModuleData *moduleData );
	/// (rules 4, E104 UG-4: 79AAF0, E1) its modifier taken off by name (STAND-IN: our pool's remove, one layer)
	virtual void ra3UndoUpgrade() override;
	// virtual destructor prototype defined by MemoryPoolObject

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3StatusBitsUpgradeModuleData : public UpgradeModuleData
{
public:
	std::vector<AsciiString> m_statusToSet;
	std::vector<AsciiString> m_statusToClear;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StatusBitsUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StatusBitsUpgrade, "RA3StatusBitsUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StatusBitsUpgrade, RA3StatusBitsUpgradeModuleData );

public:
	RA3StatusBitsUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	/// sets or clears a status by Red Alert 3's name (a weapon set flag RA3_<name>, else the engine's status)
	static void setStatus(Object *obj, const AsciiString &name, Bool on);
	/// (rules 4, E104 UG-4: 79B140, E1) StatusToSet cleared, then StatusToClear set
	virtual void ra3UndoUpgrade() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3WeaponSetUpgradeModuleData : public UpgradeModuleData
{
public:
	Int m_index;

	RA3WeaponSetUpgradeModuleData() : m_index(0) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3WeaponSetUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WeaponSetUpgrade, "RA3WeaponSetUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WeaponSetUpgrade, RA3WeaponSetUpgradeModuleData );

public:
	RA3WeaponSetUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	/// the upgrade is gone (Object::removeUpgrade): its weapons too, when they are the ones on
	virtual Bool resetUpgrade( const UpgradeMaskType& keyMask ) override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3TechUpgradeModuleData : public UpgradeModuleData
{
public:
	Real m_radius;
	Bool m_rectangular;
	std::vector<AsciiString> m_objects;
	AsciiString m_fxLineBoneName;

	RA3TechUpgradeModuleData() : m_radius(0), m_rectangular(FALSE) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3TechUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TechUpgrade, "RA3TechUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TechUpgrade, RA3TechUpgradeModuleData );

public:
	RA3TechUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	/// whether a place is within its reach of that object (a circle, or a square)
	static Bool within(const Object *from, const Coord3D &pos, Real radius, Bool rectangular);
	const AsciiString &fxLineBoneName() const { return getRA3TechUpgradeModuleData()->m_fxLineBoneName; }
	static const AsciiString &sourceBoneNameFor( const Object *sourceObj, const UpgradeTemplate *u );

	/// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11; 7ACFD0 / 7AD0D0, E1) `obj`'s disable of that type came on or went off
	/// (Object::setDisabledUntil / clearDisabled): a tech source (one with this module) EMP'd or paralysed: the receivers whose
	/// source it is look again (none found: the upgrade kept, the source broken); well again: those within its reach without the
	/// upgrade or with a broken source look again. Only under RA3TechUpgradeReceiver::ra3TechSourceOn
	static void ra3NoteDisabled( Object *obj, DisabledType type, Bool on );
	/// (GD-5; 79B360, its slot 9 = onDelete by Generals' order of the slots, E0) gone (destroyed, sold): every receiver of its
	/// player within its reach loses what it hands on (UG-4's undoing not done: STAND-IN), those whose source it was none; none
	/// looks again
	virtual void onDelete() override;
	/// (GD-5; its slot 10, E0) taken: as gone for the old player's receivers, as handed on (79B240) for the new player's
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

private:
	/// (GD-5) the objects of `player` within its reach that it hands on to (STAND-IN: its ObjectFilter as the import's Objects)
	std::vector<Object *> ra3InReach( const Player *player ) const;
	/// (GD-5) what it hands on that its object has (the object upgrades of its activation mask)
	std::vector<const UpgradeTemplate *> ra3Gives() const;
	/// (GD-5; 79B240, E1) to the receivers of `player` within its reach: one without it, or whose source is broken and not this,
	/// takes it and this as its source
	void ra3HandOn( const Player *player );
	/// (GD-5; 79B360, E1) every receiver of `player` within its reach loses them; those whose source this was none
	void ra3TakeBack( const Player *player );
	/// (GD-5; 7AD0D0, E1) well again: the receivers within its reach without the upgrade or with a broken source look again
	void ra3SourceWell();

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3TechUpgradeReceiverModuleData : public BehaviorModuleData
{
public:
	AsciiString m_upgrade;
	Real m_radius;
	Bool m_rectangular;
	std::vector<AsciiString> m_sources;
	AsciiString m_fxLineBoneName;
	AsciiString m_radarDrawModule;
	Real m_radarRotateSpeed;
	Real m_radarRotateOffset;

	RA3TechUpgradeReceiverModuleData() : m_radius(0), m_rectangular(FALSE), m_radarRotateSpeed(0.1f), m_radarRotateOffset(0.0f) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3TechUpgradeReceiver : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TechUpgradeReceiver, "RA3TechUpgradeReceiver" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TechUpgradeReceiver, RA3TechUpgradeReceiverModuleData );

public:
	RA3TechUpgradeReceiver( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	/// OpenCNC (rules 4, E91 11-29, GD-5; 79B7D0, E1) taken: its source let go, the upgrade taken off, a source looked for again
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	/// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11) rules 4 and GGC_RA3_DEP_TECH_SOURCE_OLD not set: a receiver notes the source it
	/// took its upgrade from (79B450 / 79B240), looks again when it is EMP'd or paralysed (7ACFD0) or well again (7AD0D0), loses it
	/// when it is gone (79B360), and NeededUpgrade's code 6 (4D7C00) passes over what needs it while the source is broken
	static Bool ra3TechSourceOn();
	/// (GD-5; 6F8620) the receiver of `obj` that takes `u` (its Upgrade); none: null
	static RA3TechUpgradeReceiver *ra3ReceiverFor( const Object *obj, const UpgradeTemplate *u );
	/// (GD-5; 4D7C00's 6, E1) `obj` has `u`, u's Options & 3 (OBJECT_UPGRADE_PROJECTED: the Allied clearances), and its receiver of
	/// `u` has a broken source (741E70); FALSE unless ra3TechSourceOn
	static Bool ra3SourceBrokenFor( const Object *obj, const UpgradeTemplate *u );
	/// (GD-5) its Upgrade (an object upgrade), none: null
	const UpgradeTemplate *ra3Upgrade() const;
	/// (GD-5; 741E70, E1) its source none (0), gone, or disabled USER_PARALYZED / EMP (+0x26C & 6; ours: PARALYZED, EMP)
	Bool ra3SourceBroken() const;
	/// (GD-5; 79B450, E1) a source looked for: its own player's object within its reach (Radius; Rectangular: a square, STAND-IN:
	/// not turned with it), one of its Sources (STAND-IN: BE8FCC's filter as those names), not EMP'd (EMP, status 141
	/// POWERED_DOWN_EMP) nor frozen (206 UNDER_FROZEN), that has the upgrade: the first (its player's objects' order: STAND-IN
	/// for the area scan's) gives it the upgrade (if it has not got it) and is noted; none: as it was
	Bool ra3FindSource();
	ObjectID ra3SourceID() const { return m_ra3SourceID; }
	void ra3SetSource( ObjectID id ) { m_ra3SourceID = id; }
	const AsciiString &fxLineBoneName() const { return getRA3TechUpgradeReceiverModuleData()->m_fxLineBoneName; }
	struct TechConnectionLine
	{
		ObjectID sourceID;
		ObjectID receiverID;
		AsciiString sourceBone;
		AsciiString receiverBone;
	};
	static void collectActiveConnectionLines( std::vector<TechConnectionLine> &out );
	static Bool stepRadarForDrawModule( const Object *obj, const char *drawModuleTag, AsciiString &outBone, Real &outAngle );

private:
	ObjectID m_ra3SourceID;	///< (GD-5; the module's +0x34) where it took its upgrade from; INVALID_ID: none
	mutable Real m_radarAngle = 0.0f;
	mutable Real m_radarPrevSign = 0.0f;
	mutable ObjectID m_radarTrackID = INVALID_ID;
	mutable UnsignedInt m_radarStepFrame = 0;
};
