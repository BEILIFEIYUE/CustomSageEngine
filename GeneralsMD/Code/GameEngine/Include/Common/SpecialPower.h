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

// FILE: SpecialPower.h ///////////////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2002
// Desc:   Special power templates and the system that holds them
// Edited: Kris Morness -- July 2002 (added BitFlag system)
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "Common/AudioEventRTS.h"
#include "Common/GameMemory.h"
#include "Common/SubsystemInterface.h"
#include "Common/BitFlags.h"
#include "Common/Overridable.h"
#include "Common/Override.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class ObjectCreationList;
class Object;
class WeaponObjectFilter;
enum ScienceType CPP_11(: Int);
struct FieldParse;
enum AcademyClassificationType CPP_11(: Int);

// For SpecialPowerType and SpecialPowerMaskType::s_bitNameList. Part of detangling.
#include "Common/SpecialPowerType.h"

// For SpecialPowerMaskType. Part of detangling.
#include "Common/SpecialPowerMaskType.h"

#define MAKE_SPECIALPOWER_MASK(k) SpecialPowerMaskType(SpecialPowerMaskType::kInit, (k))

inline Bool TEST_SPECIALPOWERMASK(const SpecialPowerMaskType& m, SpecialPowerType t)
{
	return m.test(t);
}
inline Bool TEST_SPECIALPOWERMASK_ANY(const SpecialPowerMaskType& m, const SpecialPowerMaskType& mask)
{
	return m.anyIntersectionWith(mask);
}
inline Bool TEST_SPECIALPOWERMASK_MULTI(const SpecialPowerMaskType& m, const SpecialPowerMaskType& mustBeSet, const SpecialPowerMaskType& mustBeClear)
{
	return m.testSetAndClear(mustBeSet, mustBeClear);
}
inline Bool SPECIALPOWERMASK_ANY_SET(const SpecialPowerMaskType& m)
{
	return m.any();
}
inline void CLEAR_SPECIALPOWERMASK(SpecialPowerMaskType& m)
{
	m.clear();
}
inline void SET_SPECIALPOWERMASK( SpecialPowerMaskType& m, SpecialPowerType t, Int val = 1 )
{
	m.set( t, val );
}
inline void SET_ALL_SPECIALPOWERMASK_BITS(SpecialPowerMaskType& m)
{
	m.clear();
	m.flip();
}
inline void FLIP_SPECIALPOWERMASK(SpecialPowerMaskType& m)
{
	m.flip();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class SpecialPowerTemplate : public Overridable
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( SpecialPowerTemplate, "SpecialPowerTemplate" )
	friend class SageBinaryBinder;

public:

  SpecialPowerTemplate();
	// virtual destructor prototype provided by MemoryPoolObject

	static const FieldParse* getFieldParse() { return m_specialPowerFieldParse; }

	void friend_setNameAndID(const AsciiString& name, UnsignedInt id)
	{
		m_name = name;
		m_id = id;
	}

	AsciiString getName() const { return getFO()->m_name; }
	UnsignedInt getID() const { return getFO()->m_id; }
	SpecialPowerType getSpecialPowerType() const { return getFO()->m_type; }
	UnsignedInt getReloadTime() const { return getFO()->m_reloadTime; }
	ScienceType getRequiredScience() const { return getFO()->m_requiredScience; }
	const AudioEventRTS *getInitiateSound() const { return &getFO()->m_initiateSound; }
	const AudioEventRTS *getInitiateAtTargetSound() const { return &getFO()->m_initiateAtLocationSound; }
	Bool hasPublicTimer() const { return getFO()->m_publicTimer; }
	Bool isSharedNSync() const { return getFO()->m_sharedNSync; }
	UnsignedInt getDetectionTime() const { return getFO()->m_detectionTime; }
	UnsignedInt getViewObjectDuration() const { return getFO()->m_viewObjectDuration; }
	Real getViewObjectRange() const { return getFO()->m_viewObjectRange; }
	Real getRadiusCursorRadius() const { return getFO()->m_radiusCursorRadius; }
	Bool isShortcutPower() const { return getFO()->m_shortcutPower; }
	AcademyClassificationType getAcademyClassificationType() const { return m_academyClassificationType; }
	Int getRA3Money() const { return getFO()->m_ra3Money; }	///< OpenCNC (Red Alert 3, R5.9): the money it gives when used (< 0: costs; the spy's bribe -1000)
	/// OpenCNC (Red Alert 3, R6.7): a secret protocol's power is not used once a higher rank of it is bought (ForbiddenPlayerTech)
	const std::vector<ScienceType> &getRA3ForbiddenSciences() const { return getFO()->m_ra3ForbiddenSciences; }
	/// OpenCNC (Red Alert 3, R6.7): the objects the player must have to use it, every one (GameDependency's RequiredObject:
	/// a protocol's power needs the faction's construction yard)
	const std::vector<AsciiString> &getRA3RequiredObjects() const { return getFO()->m_ra3RequiredObjects; }
	/// OpenCNC (Red Alert 3, R6.8 (2)): its announcements (EvaEvents): when it is used, to its owner, an ally, an enemy
	/// (EvaEventToPlayOnInitiateOwner/Ally/Enemy); to its owner once it is done (EvaEventToPlayOnSuccess); when the
	/// player is to pick its target (EvaEventToPlayWhenSelectingTarget)
	const AsciiString &getRA3EvaInitiate(Int toWhom) const { return toWhom == 0 ? getFO()->m_ra3EvaInitiateOwner : toWhom == 1 ? getFO()->m_ra3EvaInitiateAlly : getFO()->m_ra3EvaInitiateEnemy; }
	const AsciiString &getRA3EvaSuccess() const { return getFO()->m_ra3EvaSuccess; }
	const AsciiString &getRA3EvaSelectingTarget() const { return getFO()->m_ra3EvaSelectingTarget; }
	/// OpenCNC (Red Alert 3, R7.6): its countdown is shown to all (the interface's timers: Flags HAS_PUBLIC_TIMER; not
	/// the engine's own PublicTimer, its Generals interface), with this picture (TimerImage, a PackedTextureImage)
	Bool hasRA3PublicTimer() const { return getFO()->m_ra3PublicTimer; }
	const AsciiString &getRA3TimerImage() const { return getFO()->m_ra3TimerImage; }
	/// OpenCNC (Red Alert 3, R11.2 (7)): the conditions on its user, Red Alert 3's statuses (RA3WeaponStatuses::isOn):
	/// not while one of PreventConditions is on; only while one of RequiredConditions is (when it has any). The original's
	/// check (0x83FA00), where the power is used, its button, the target picked. GGC_RA3_SPCOND_OLD=1: none of these
	Bool ra3UserAllows( const Object *user ) const;
	/// OpenCNC (rules 4, MC-1 L1: GD-3 / GD-8 / GD-9; 70A610 -> 4E2C10, E1 + E2) its GameDependency's other fields on its user
	/// (the one object using it) and its player, in the original's order: ForbiddenUpgrade, NeededUpgrade, RequiredObject (when it
	/// has no RequiredPlayerTech: canUseSpecialPower asks those with one), ForbiddenModelConditions (SpecialPower_UnpackReplaceSelf
	/// / PackReplaceSelf: UNPACKING), RequiredModelConditionsAny, RequiredObjectStatusAny. TRUE outside rules 4 and with
	/// GGC_RA3_DEP_FORBIDMC_OLD=1 (UpgradeTemplate::ra3DepOn)
	Bool ra3DepAllows( const Object *user ) const;
	/// OpenCNC (rules 4, S-A5 SCRAMBLE_ABILITY; r35 B R35-08, E2: 6FB480, read by the power modules' checks 7204C0 /
	/// 7D9910 / 7D9C50 / 7D9DB0 and state 96's 7EDA50) its user may not use it: NO_SPECIAL_ABILITY on, or SCRAMBLED on and
	/// its Flags without CAN_NOT_BE_SCRAMBLED. FALSE outside rules 4 and with GGC_RA3_SCRAMBLE_ABILITY_OLD=1
	Bool ra3ScrambleBlocks( const Object *user ) const;
	/// (S-A5) its Flags have CAN_NOT_BE_SCRAMBLED (0x10000000: the toggles, the disguises, the jumps, the transforms ...)
	Bool ra3CannotBeScrambled() const { return getFO()->m_ra3CannotBeScrambled; }
	/// OpenCNC (rules 4, E268 12-16, the fifth cycle's no. 4 ABILITY_REACQUIRE: R52A-27, 7F56E0 reads the template's flag bit 26
	/// DO_NOT_REACQUIRE_TARGET, E2; the data: the two disguises) the importer's RA3DoNotReacquireTarget: 96's entry writes no target
	Bool ra3DoNotReacquireTarget() const { return getFO()->m_ra3DoNotReacquireTarget; }
	/// (S-A5) GGC_RA3_SCRAMBLE_ABILITY_OLD=1: as before (the scrambled one blocked in state 96 only, every power)
	static Bool ra3ScrambleAbilityOld();
	/// OpenCNC (Red Alert 3, R11.2 (7)): the conditions on its target (only with Flags TARGET_NEEDS_OBJECT_STATUS, as the
	/// original's 0x6EC6D0: the importer writes them then): every one of RequiredTargetObjectStatus on, none of
	/// DisallowedTargetObjectStatus
	Bool ra3TargetAllows( const Object *target ) const;
	/// OpenCNC (Red Alert 3, 2026-10-30, test6): what it may be aimed at, when its Flags have NEEDS_OBJECT_FILTER (its
	/// ObjectFilter: the Cryocopter's Shrink ray takes any vehicle, its own side's too); null: none
	const WeaponObjectFilter *getRA3ObjectFilter() const { return getFO()->m_ra3ObjectFilter; }
	/// OpenCNC (rules 4, E114 11-30, the special-power target validity package; claude_docs/sptpkg_1130.md, r43_result_A 4.x)
	/// what the original's per-unit check of a power command reads (7D9910 / 7D9C50 / 7D9DB0, 70A610), as the importer writes
	/// it; read only under rules 4 (SpecialPowerModule::ra3TargetValid, the recharge): its TargetType (0 LOCATION, 1
	/// LOCATION_AND_ANGLE, 2 OBJECT, 3 OBJECT_OR_LOCATION, 4 NONE; -1: not given, then nothing is asked), its Flags'
	/// FOGGED_SHROUDED_CELLS_OK, NOT_IN_NANOSWARM, CANNOT_LEAVE_ENCLOSURE, NOT_WHILE_BENEATH_BRIDGE, IGNORE_MAP_EXTENTS, WATER_OK,
	/// PATHABLE_ONLY, NOT_CLIFF_CELL, NOT_ON_OBSTACLES, NO_FORBIDDEN_MODEL_STATES, CANNOT_TARGET_SELF, its RadiusCursorRadius as
	/// it is (the logic's: 6EBEE0 / 6EBF70 / 6EC330 / 83C7B0), its ForbiddenObjectFilter and ForbiddenObjectRange (with
	/// NO_FORBIDDEN_OBJECTS; null: none), its DisallowedTargetModelStates (with NO_FORBIDDEN_MODEL_STATES), its Max / MinCastRange
	/// (with LIMIT_DISTANCE), its ReloadTime in seconds as it is (-1: not given)
	Int getRA3TargetType() const { return getFO()->m_ra3TargetType; }
	Bool ra3FoggedCellsOK() const { return getFO()->m_ra3FoggedCellsOK; }
	Bool ra3NotInNanoswarm() const { return getFO()->m_ra3NotInNanoswarm; }
	Bool ra3CannotLeaveEnclosure() const { return getFO()->m_ra3CannotLeaveEnclosure; }
	Bool ra3NotWhileBeneathBridge() const { return getFO()->m_ra3NotWhileBeneathBridge; }
	Bool ra3NotOnBridge() const { return getFO()->m_ra3NotOnBridge; }
	Bool ra3NotBeneathBridge() const { return getFO()->m_ra3NotBeneathBridge; }
	Bool ra3IgnoreMapExtents() const { return getFO()->m_ra3IgnoreMapExtents; }
	Bool ra3WaterOK() const { return getFO()->m_ra3WaterOK; }
	Bool ra3PathableOnly() const { return getFO()->m_ra3PathableOnly; }
	Bool ra3PathableOnlyNoLoco() const { return getFO()->m_ra3PathableOnlyNoLoco; }
	Bool ra3NotCliffCell() const { return getFO()->m_ra3NotCliffCell; }
	Bool ra3NotOnObstacles() const { return getFO()->m_ra3NotOnObstacles; }
	Bool ra3NoForbiddenModelStates() const { return getFO()->m_ra3NoForbiddenModelStates; }
	Bool ra3CannotTargetSelf() const { return getFO()->m_ra3CannotTargetSelf; }
	Real getRA3RadiusLogic() const { return getFO()->m_ra3RadiusLogic; }
	Real getRA3SearchRadius() const { return getFO()->m_ra3FindReachableTargets ? getFO()->m_ra3ReachableTargetsRadius : getFO()->m_ra3RadiusLogic; }
	Bool ra3RespectRechargeDiscount() const { return getFO()->m_ra3RespectRechargeDiscount; }
	Bool ra3FindReachableTargets() const { return getFO()->m_ra3FindReachableTargets; }
	Bool ra3IgnoreSelfInFilter() const { return getFO()->m_ra3IgnoreSelfInFilter; }
	Bool ra3DisableForMultipleSelection() const { return getFO()->m_ra3DisableForMultipleSelection; }
	Bool ra3TreatBridgesAsLocations() const { return getFO()->m_ra3TreatBridgesAsLocations; }
	Bool ra3IsPlayerPower() const { return getFO()->m_ra3IsPlayerPower; }
	Bool ra3KillSpecialObjects() const { return getFO()->m_ra3KillSpecialObjects; }
	Bool ra3CheckSpecialPowerStoreCanUse() const { return getFO()->m_ra3CheckSpecialPowerStoreCanUse; }
	Bool ra3UseChainedCommandMoney() const { return getFO()->m_ra3UseChainedCommandMoney; }
	const AsciiString &getRA3DisplayName() const { return getFO()->m_ra3DisplayName; }
	const AsciiString &getRA3Description() const { return getFO()->m_ra3Description; }
	Int getRA3NumTargets() const { return getFO()->m_ra3NumTargets; }
	Int getRA3RestrictionType() const { return getFO()->m_ra3RestrictionType; }
	Bool getRA3WaypointModeTerminal() const { return getFO()->m_ra3WaypointModeTerminal; }
	UnsignedInt getRA3VoiceHash(Int slot) const { return (slot >= 0 && slot < 8) ? getFO()->m_ra3VoiceHashes[slot] : 0u; }
	const WeaponObjectFilter *getRA3ForbiddenObjectFilter() const { return getFO()->m_ra3ForbiddenObjectFilter; }
	Real getRA3ForbiddenObjectRange() const { return getFO()->m_ra3ForbiddenObjectRange; }
	const std::vector<AsciiString> &getRA3DisallowedTargetModelStates() const { return getFO()->m_ra3DisallowedTargetModelStates; }
	Bool ra3HasCastRange() const { return getFO()->m_ra3CastRange[0] >= 0.0f; }
	Real getRA3MaxCastRange() const { return getFO()->m_ra3CastRange[0]; }
	Real getRA3MinCastRange() const { return getFO()->m_ra3CastRange[1]; }
	Real getRA3ReloadSeconds() const { return getFO()->m_ra3ReloadSeconds; }
	/// (SPT-10 / R43A-6) its timer is its player's, one for all its objects with it (SHARED_SYNC: the importer's RA3SharedSync, not
	/// Generals' SharedSyncedTimer, which rules 3 would read too): under rules 4, unless GGC_RA3_SP_SHAREDSYNC_OLD=1
	Bool ra3SharedSync() const;

private:

	const SpecialPowerTemplate* getFO() const { return (const SpecialPowerTemplate*)friend_getFinalOverride(); }

	AsciiString				m_name;								///< name
	UnsignedInt				m_id;									///< unique identifier
	SpecialPowerType	m_type;								///< enum allowing for fast type checking for ability processing.
	UnsignedInt				m_reloadTime;					///< (frames) after using special power, how long it takes to use again
	ScienceType				m_requiredScience;		///< science required (if any) to actually execute this power
	AudioEventRTS			m_initiateSound;			///< sound to play when initiated
	AudioEventRTS			m_initiateAtLocationSound;		///< sound to play at target location (if any)
	AcademyClassificationType m_academyClassificationType; ///< A value used by the academy to evaluate advice based on what players do.
	UnsignedInt				m_detectionTime;			///< (frames) after using infiltration power (defection, etc.),
																					///< how long it takes for ex comrades to realize it on their own
	UnsignedInt				m_viewObjectDuration;	///< Lifetime of a looking object we slap down so you can watch the effect
	Real							m_viewObjectRange;		///< And how far that object can see.
	Real							m_radiusCursorRadius;	///< size of radius cursor, if any
	Bool							m_publicTimer;				///< display a countdown timer for this special power for all to see
	Bool							m_sharedNSync;				///< If true, this is a special that is shared between all of a player's command centers
	Bool							m_shortcutPower;		///< Is this shortcut power capable of being fired by the side panel?
	Int								m_ra3Money;					///< OpenCNC (Red Alert 3): getRA3Money
	std::vector<ScienceType> m_ra3ForbiddenSciences;	///< OpenCNC (Red Alert 3): getRA3ForbiddenSciences
	std::vector<AsciiString> m_ra3RequiredObjects;	///< OpenCNC (Red Alert 3): getRA3RequiredObjects
	AsciiString				m_ra3EvaInitiateOwner;	///< OpenCNC (Red Alert 3): getRA3EvaInitiate
	AsciiString				m_ra3EvaInitiateAlly;
	AsciiString				m_ra3EvaInitiateEnemy;
	AsciiString				m_ra3EvaSuccess;				///< OpenCNC (Red Alert 3): getRA3EvaSuccess
	AsciiString				m_ra3EvaSelectingTarget;	///< OpenCNC (Red Alert 3): getRA3EvaSelectingTarget
	Bool							m_ra3PublicTimer;			///< OpenCNC (Red Alert 3): hasRA3PublicTimer
	AsciiString				m_ra3TimerImage;			///< OpenCNC (Red Alert 3): getRA3TimerImage
	std::vector<AsciiString> m_ra3PreventConditions;		///< OpenCNC (Red Alert 3, R11.2 (7)): ra3UserAllows
	std::vector<AsciiString> m_ra3RequiredConditions;
	std::vector<AsciiString> m_ra3RequiredTargetStatus;	///< OpenCNC (Red Alert 3, R11.2 (7)): ra3TargetAllows
	std::vector<AsciiString> m_ra3DisallowedTargetStatus;
	const WeaponObjectFilter *m_ra3ObjectFilter;	///< OpenCNC (Red Alert 3): getRA3ObjectFilter (never freed: one per power)
	Bool							m_ra3CannotBeScrambled;	///< OpenCNC (Red Alert 3, S-A5): ra3CannotBeScrambled
	Bool m_ra3DoNotReacquireTarget;	///< OpenCNC (rules 4, E268 12-16, ABILITY_REACQUIRE): ra3DoNotReacquireTarget
	std::vector<AsciiString> m_ra3DepForbiddenUpgrades;	///< OpenCNC (rules 4, MC-1 L1): ra3DepAllows
	std::vector<AsciiString> m_ra3DepNeededUpgrades;
	std::vector<AsciiString> m_ra3DepRequiredObjects;
	std::vector<AsciiString> m_ra3DepForbiddenConditions;	///< (model conditions, the engine's names)
	std::vector<AsciiString> m_ra3DepRequiredConditionsAny;
	std::vector<AsciiString> m_ra3DepRequiredStatusAny;	///< (Red Alert 3's statuses)
	const WeaponObjectFilter *m_ra3DepObjectFilter;	///< GameDependency/ObjectFilter (Uprising 15 player powers)
	Int	m_ra3TargetType;	///< OpenCNC (rules 4, E114 11-30): getRA3TargetType and the others after it
	Bool	m_ra3FoggedCellsOK;
	Bool	m_ra3NotInNanoswarm;
	Bool	m_ra3CannotLeaveEnclosure;
	Bool	m_ra3NotWhileBeneathBridge;
	Bool	m_ra3NotOnBridge;
	Bool	m_ra3NotBeneathBridge;
	Bool	m_ra3IgnoreMapExtents;
	Bool	m_ra3WaterOK;
	Bool	m_ra3PathableOnly;
	Bool	m_ra3PathableOnlyNoLoco;
	Bool	m_ra3NotCliffCell;
	Bool	m_ra3NotOnObstacles;
	Bool	m_ra3NoForbiddenModelStates;
	Bool	m_ra3CannotTargetSelf;
	Real	m_ra3RadiusLogic;
	Real	m_ra3ReachableTargetsRadius;
	const WeaponObjectFilter *m_ra3ForbiddenObjectFilter;	///< (never freed: one per power)
	Real	m_ra3ForbiddenObjectRange;
	std::vector<AsciiString> m_ra3DisallowedTargetModelStates;	///< (model conditions, the engine's names)
	Real	m_ra3CastRange[2];	///< MaxCastRange, MinCastRange (max < 0: not given)
	Real	m_ra3ReloadSeconds;
	Bool	m_ra3SharedSync;
	Bool	m_ra3RespectRechargeDiscount;
	Bool	m_ra3FindReachableTargets;
	Bool	m_ra3IgnoreSelfInFilter;
	Bool	m_ra3DisableForMultipleSelection;
	Bool	m_ra3TreatBridgesAsLocations;
	Bool	m_ra3IsPlayerPower;
	Bool	m_ra3KillSpecialObjects;
	Bool	m_ra3CheckSpecialPowerStoreCanUse;
	Bool	m_ra3UseChainedCommandMoney;
	AsciiString	m_ra3DisplayName;
	AsciiString	m_ra3Description;
	Int	m_ra3NumTargets;
	Int	m_ra3RestrictionType;
	Bool	m_ra3WaypointModeTerminal;
	UnsignedInt	m_ra3VoiceHashes[8];

	static const FieldParse m_specialPowerFieldParse[];		///< the parse table
	static void parseRA3ObjectFilter( INI *ini, void *instance, void *store, const void *userData );
	static void parseRA3CastRange( INI *ini, void *instance, void *store, const void *userData );	///< (rules 4, E114) "<max> <min>"

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class SpecialPowerStore : public SubsystemInterface
{
	friend class SageBinaryBinder;

public:

	SpecialPowerStore();
	virtual ~SpecialPowerStore() override;

	virtual void init() override { };
	virtual void update() override { };
	virtual void reset() override;

	const SpecialPowerTemplate *findSpecialPowerTemplate( AsciiString name ) { return findSpecialPowerTemplatePrivate(name); }
	const SpecialPowerTemplate *findSpecialPowerTemplateByID( UnsignedInt id );
	const SpecialPowerTemplate *getSpecialPowerTemplateByIndex( UnsignedInt index ); // for WorldBuilder

	/// does the object (and therefore the player) meet all the requirements to use this power
	Bool canUseSpecialPower( Object *obj, const SpecialPowerTemplate *specialPowerTemplate );

	Int getNumSpecialPowers(); // for WorldBuilder

	static void parseSpecialPowerDefinition( INI *ini );

private:

protected:
	SpecialPowerTemplate *findSpecialPowerTemplatePrivate( AsciiString name );

	typedef std::vector<SpecialPowerTemplate *> SpecialPowerTemplatePtrVector;
	SpecialPowerTemplatePtrVector m_specialPowerTemplates;			///< the special power templates

	UnsignedInt m_nextSpecialPowerID;

};

// EXTERNAL ///////////////////////////////////////////////////////////////////////////////////////
extern SpecialPowerStore *TheSpecialPowerStore;
