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
// CC3KWContainExtensions.h -- Kane's Wrath 1.02 field extensions and runtime
// helpers for OpenContain, SlaughterHordeContain, TransportContain,
// HordeTransportContain, StatusBitsUpgrade, and HordeContain:
//
// 1. OpenContain & SlaughterHordeContain (CSE_KW_CONTAIN_UPGRADE_OLD):
//    - <UpgradeContainerOnContain> (ID, <UnitFilter>, <UpgradeList>):
//      KW 1.02 OpenContain::grantUpgradeContainerOnContain 0x0063F4D9,
//      OpenContain::getContainCount 0x006115BB, OpenContain::xfer 0x0067596E,
//      SlaughterHordeContain::onSlaughter 0x0068CAF6, refund query 0x0060AD15.
//    - <OpenContainUpgradeOverride> (UpgradeTriggeredBy, ObjectStatusOfContained):
//      KW 1.02 OpenContain::getObjectStatusOfContained 0x006336E2,
//      Object::hasUpgradeOrPlayerUpgrade 0x0062EC74.
//    - @ModelConditionsWhenNotEmpty (ModelConditionBitFlags):
//      KW 1.02 OpenContain::addToContain 0x00666FC6 (+0x0066702B),
//      OpenContain::removeFromContainInternal 0x006671D0 (+0x00667202).
//
// 2. TransportContain & HordeTransportContain (CSE_KW_CONTAIN_UPGRADE_OLD):
//    - <TransportContainUpgradeOverride> (UpgradeTriggeredBy, AdditionalSlots):
//      KW 1.02 TransportContain::getContainMax 0x0063372E.
//
// 3. StatusBitsUpgrade (CSE_KW_STATUS_CONTAINED_OLD):
//    - @ApplyToContained (SageBool, default false):
//      KW 1.02 StatusBitsUpgrade::upgradeImplementation 0x0065DF27,
//      StatusBitsUpgrade::undoUpgrade 0x0065DFB8.
//
// 4. HordeContain (CSE_KW_HORDE_EXT_OLD):
//    - <OnDeathBehavior> (RequiredStatus, <OCL>):
//      KW 1.02 HordeContain::triggerOnDeathBehaviors 0x00673B88,
//      called from HordeContain::onLastMemberRemovedOrDied 0x0068C2AB
//      (+0x0068C4C6) right before destroyObject(squad).
//    - @ExitBannerCarrierWithHorde (SageBool) & @BannerCarrierByUpgradeOnly:
//      KW 1.02 HordeContain::onBuildComplete 0x0068141F,
//      HordeContain::exitBannerCarrierViaFactory 0x00625AFE,
//      HordeContain::makeBannerCarrier 0x0069BAF2 (+0x0069BD25).
//    - <WiggleBehavior> (WiggleAmplitude, WiggleFrequency,
//      WiggleIdleAmplitude, WiggleIdleFrequency):
//      KW 1.02 HordeContain::ctor 0x00673729 (+0x0067393A),
//      HordeContain::update 0x0069364F (+0x006937E4),
//      HordeContain::getFormationSpot 0x00652891,
//      HordeContain::isBannerCarrier 0x005FD801.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/ModelState.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class RA3HordeContain;
class INI;
class Object;
class RA3OpenContain;
class RA3SlaughterHordeContainModuleData;

//-------------------------------------------------------------------------------------------------
/// KW 1.02 UpgradeContainerOnContain (OpenContainModuleData +0xBC count, +0xC0 ptr, stride 24 B):
/// +0x00 ID (unused at runtime), +0x08 UnitFilter list, +0x10 UpgradeList indexed by slot [0..ContainMax-1].
struct KWUpgradeContainerOnContainSpec
{
	AsciiString m_id;
	std::vector<WeaponObjectFilter> m_unitFilters;
	std::vector<AsciiString> m_upgradeNames;
};

//-------------------------------------------------------------------------------------------------
/// KW 1.02 OpenContainUpgradeOverride (OpenContainModuleData +0xC4 ptr, 28 B):
/// +0x00 UpgradeTriggeredBy, +0x04 ObjectStatusOfContained (complete replacement when triggered).
struct KWOpenContainUpgradeOverrideSpec
{
	AsciiString m_upgradeTriggeredBy;
	std::vector<AsciiString> m_statusOfContained;
	Bool m_hasOverride = FALSE;
};

//-------------------------------------------------------------------------------------------------
/// KW 1.02 TransportContainUpgradeOverride (TransportContainModuleData +0x1D4 ptr, 8 B):
/// +0x00 UpgradeTriggeredBy, +0x04 AdditionalSlots.
struct KWTransportUpgradeOverrideSpec
{
	AsciiString m_upgradeTriggeredBy;
	Int m_additionalSlots = 0;
};

//-------------------------------------------------------------------------------------------------
/// KW 1.02 HordeContain OnDeathBehavior (HordeContainModuleData +0x284 count, +0x288 ptr, stride 32 B):
/// +0x00 RequiredStatus (24 B ObjectStatusBitFlags), +0x18 OCL list.
struct KWHordeOnDeathBehaviorSpec
{
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_oclNames;
};

//-------------------------------------------------------------------------------------------------
/// KW 1.02 HordeContain WiggleBehavior (HordeContainModuleData +0x294 ptr, 16 B):
/// +0x00 WiggleAmplitude, +0x04 WiggleFrequency, +0x08 WiggleIdleAmplitude, +0x0C WiggleIdleFrequency.
struct KWHordeWiggleSpec
{
	Real m_wiggleAmplitude = 0.0f;
	Real m_wiggleFrequency = 0.0f;
	Real m_wiggleIdleAmplitude = 0.0f;
	Real m_wiggleIdleFrequency = 0.0f;
	Bool m_enabled = FALSE;
};

//-------------------------------------------------------------------------------------------------
class CC3KWContainExtensions
{
public:
	// -------------------------------------------------------------------------
	// Pre-registered logic switch gates (active in Tiberium SAGE 2.0 games)
	// -------------------------------------------------------------------------
	static Bool kwContainUpgradeOn();   ///< CSE_KW_CONTAIN_UPGRADE_OLD
	static Bool kwStatusContainedOn();  ///< CSE_KW_STATUS_CONTAINED_OLD
	static Bool kwHordeExtOn();         ///< CSE_KW_HORDE_EXT_OLD

	// -------------------------------------------------------------------------
	// INI FieldParse callbacks for ModuleData::buildFieldParse
	// -------------------------------------------------------------------------
	/// Syntax: KWUpgradeOnContain = <ID|-> <Upgrade1,Upgrade2,...> [FilterTokens...]
	static void parseUpgradeContainerOnContain( INI *ini, void *instance, void *store, const void *userData );
	/// Syntax: KWUpgradeOnContainFilter = <FilterTokens...> (appends UnitFilter to last entry)
	static void parseUpgradeContainerOnContainFilter( INI *ini, void *instance, void *store, const void *userData );
	/// Syntax: KWOpenContainUpgradeOverride = <UpgradeName> [Status1 Status2 ... | NONE]
	static void parseOpenContainUpgradeOverride( INI *ini, void *instance, void *store, const void *userData );
	/// Syntax: KWTransportUpgradeOverride = <UpgradeName> <AdditionalSlots>
	static void parseTransportUpgradeOverride( INI *ini, void *instance, void *store, const void *userData );
	/// Syntax: OnDeathBehavior = <Status1,Status2|NONE> <OCL1,OCL2,...>
	static void parseHordeOnDeathBehavior( INI *ini, void *instance, void *store, const void *userData );
	/// Syntax: WiggleBehavior = <WiggleAmplitude> <WiggleFrequency> <WiggleIdleAmplitude> <WiggleIdleFrequency>
	static void parseHordeWiggleBehavior( INI *ini, void *instance, void *store, const void *userData );

	// -------------------------------------------------------------------------
	// Shared Upgrade Query (KW 1.02 0x0062EC74: player upgrade OR object upgrade)
	// -------------------------------------------------------------------------
	static Bool hasTriggerUpgrade( const Object *obj, const AsciiString &upgradeName );

	// -------------------------------------------------------------------------
	// 1. OpenContain & SlaughterHordeContain KW Extensions
	// -------------------------------------------------------------------------
	/// KW 1.02 0x0063F4D9 (vt0[34] +0x88): matches enteringUnit against UnitFilter list and
	/// grants UpgradeList[inOutNumUpgradesGranted++] to container if < containMax.
	static Bool grantUpgradeContainerOnContain(
		Object *container,
		const std::vector<KWUpgradeContainerOnContainSpec> &specs,
		Int containMax,
		UnsignedInt &inOutNumUpgradesGranted,
		const Object *enteringUnit );

	/// KW 1.02 0x006115BB (vt40[81] +0x144): returns max(containListSize, numUpgradesGranted)
	/// so Epic units display occupied slot pips and enforce ContainMax after slaughtering riders.
	static UnsignedInt effectiveContainCount( UnsignedInt containListSize, UnsignedInt numUpgradesGranted );

	/// KW 1.02 0x00627068 / 0x005ECDEB: validates candidate entry into Tiberium SlaughterHordeContain
	/// (including Epic METAUNIT slot capacity m_numUpgradesGranted < ContainMax).
	static Bool canTiberiumSlaughterAccept(
		const Object *container,
		const RA3SlaughterHordeContainModuleData *data,
		const Object *candidate,
		Bool checkCapacity,
		UnsignedInt numUpgradesGranted,
		const std::vector<KWUpgradeContainerOnContainSpec> &specs );

	/// KW 1.02 0x0068CAF6 + 0x0060AD15(obj, 1): slaughters entering solo unit, HORDE_MEMBER, or
	/// CC3HordeContain squad in Tiberium games; uses RefundValue (0 on infantry) rather than BuildCost,
	/// and grants <UpgradeContainerOnContain> once per solo unit or once per squad on METAUNITs.
	static Bool slaughterTiberiumObject(
		Object *container,
		const RA3SlaughterHordeContainModuleData *data,
		Object *enteringObj,
		UnsignedInt &inOutNumUpgradesGranted,
		const std::vector<KWUpgradeContainerOnContainSpec> &specs );

	/// KW 1.02 0x006336E2 (vt40[51] +0xCC): returns &overrideSpec.m_statusOfContained when
	/// overrideSpec.m_upgradeTriggeredBy is active on container (or its player); else baseStatuses.
	static const std::vector<AsciiString> *resolveStatusOfContained(
		const Object *container,
		const KWOpenContainUpgradeOverrideSpec &overrideSpec,
		const std::vector<AsciiString> *baseStatuses );

	/// Returns TRUE if statuses is non-null and contains "CAN_ATTACK".
	static Bool statusListHasCanAttack( const std::vector<AsciiString> *statuses );

	/// Applies or clears active ObjectStatusOfContained (including OpenContainUpgradeOverride
	/// CAN_ATTACK on deployed Reckoner) when a passenger enters or leaves a container.
	static void syncRiderContainedStatuses(
		Object *container,
		Object *rider,
		const std::vector<AsciiString> *activeStatuses,
		Bool entering );

	/// KW 1.02 0x00666FC6 (+0x0066702B): sets ModelConditionsWhenNotEmpty on container upon addToContain.
	static void onContainAddedModelConditions( Object *container, const ModelConditionFlags &flags );

	/// KW 1.02 0x006671D0 (+0x00667202): clears ModelConditionsWhenNotEmpty when getContainCount() == 0.
	static void onContainRemovedModelConditions(
		Object *container,
		UnsignedInt remainingContainCount,
		const ModelConditionFlags &flags );

	// -------------------------------------------------------------------------
	// 2. TransportContain & HordeTransportContain KW Extension
	// -------------------------------------------------------------------------
	/// KW 1.02 0x0063372E (vt40[35] +0x8C): returns baseSlots + overrideSpec.m_additionalSlots
	/// when overrideSpec.m_upgradeTriggeredBy is active on container (or its player); else baseSlots.
	static Int resolveTransportContainMax(
		const Object *container,
		Int baseSlots,
		const KWTransportUpgradeOverrideSpec &overrideSpec );

	// -------------------------------------------------------------------------
	// 3. StatusBitsUpgrade @ApplyToContained KW Extension
	// -------------------------------------------------------------------------
	/// KW 1.02 0x0065DF27 (upgradeImplementation) & 0x0065DFB8 (undoUpgrade):
	/// applies StatusToSet / StatusToClear (or reverses them when isUndo == TRUE) to every
	/// passenger currently contained inside container (including squad members), and refreshes
	/// container passenger fire permissions & garrison seats when CAN_ATTACK changes.
	static void applyStatusBitsToContained(
		Object *container,
		const std::vector<AsciiString> &statusToSet,
		const std::vector<AsciiString> &statusToClear,
		Bool applyToContained,
		Bool isUndo );

	/// Legacy mask overload for StatusBitsUpgradeModuleData if ever invoked in Tiberium mode.
	static void applyStatusMasksToContained(
		Object *container,
		ObjectStatusMaskType statusToSet,
		ObjectStatusMaskType statusToClear,
		Bool applyToContained,
		Bool isUndo );

	// -------------------------------------------------------------------------
	// 4. HordeContain Remaining KW Extensions
	// -------------------------------------------------------------------------
	/// KW 1.02 0x00673B88 (called at 0x0068C4C6 in 0x0068C2AB when the entire squad dies):
	/// checks RequiredStatus on squad (with fallback check on lastDeadMember for per-soldier
	/// area weapon nuggets in CustomSageEngine) and spawns each OCL owned by squad's Team at death position.
	static void triggerHordeOnDeathBehaviors(
		Object *squad,
		const Object *lastDeadMember,
		const std::vector<KWHordeOnDeathBehaviorSpec> &specs );

	/// KW 1.02 0x0068141F / 0x0069BAF2: returns TRUE if initial banner carrier creation should
	/// proceed during makeMembers / onBuildComplete (blocks free BannerCarrierByUpgradeOnly
	/// carriers such as NODConfessor unless ExitBannerCarrierWithHorde is true).
	static Bool shouldSpawnInitialBannerCarrier(
		const Object *squad,
		Bool bannerCarrierByUpgradeOnly,
		Bool exitBannerCarrierWithHorde );

	/// KW 1.02 0x0068141F / 0x00625AFE: immediately materializes ExitBannerCarrierWithHorde
	/// banner carrier on build completion so AlienMillipedeHead exits the factory on frame 0.
	static void onHordeBuildCompleteExitBanner(
		RA3HordeContain *horde,
		Bool exitBannerCarrierWithHorde );

	/// KW 1.02 0x0069364F (+0x006937E4): advances per-horde sinusoidal phase by WiggleFrequency.
	static void advanceHordeWigglePhase( const KWHordeWiggleSpec &spec, Real &inOutPhase );

	/// KW 1.02 0x00652AB6..0x00652B81: moving head / banner carrier sinusoidal heading offset
	/// squadHeading + clamp(curSpeed / maxSpeed, 0, 1) * sin(phase) * WiggleAmplitude.
	static Real computeMovingHeadWiggleAngle(
		Real squadHeading,
		Real curSpeed,
		Real maxSpeed,
		Real phase,
		const KWHordeWiggleSpec &spec );

	/// KW 1.02 0x006529EC..0x00652A4A: stationary body segment lateral sinusoidal offset
	/// sin((bodySlotIndex + 1) * WiggleIdleFrequency + phase) * WiggleIdleAmplitude
	/// with exact retail damping constants 0.33000001f (slot 0) and 0.66000003f (slot 1).
	static Real computeIdleSegmentWiggleOffset(
		Int bodySlotIndex,
		Real phase,
		const KWHordeWiggleSpec &spec );

	/// KW 1.02 0x00651F31 + 0x00652891: FollowTheLeader + WiggleBehavior placement driver.
	/// Returns TRUE when FollowTheLeader + WiggleBehavior handled member placement for this frame.
	static Bool placeFollowTheLeaderWithWiggle(
		RA3HordeContain *horde,
		const KWHordeWiggleSpec &spec,
		Real phase );

private:
	template <typename H>
	static Bool placeFollowTheLeaderWithWiggleImpl(
		H *horde,
		const KWHordeWiggleSpec &spec,
		Real phase );
};
