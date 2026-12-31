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
// CC3KWBodyFilterExtensions.h -- Kane's Wrath 1.02 Section III Part B field
// extensions and runtime helpers (E1 + E2 from kw_agent2.i64):
//   1. ActiveBody / ShieldBody: SecondChanceUpgrade (+0x4C), SecondChanceHeal
//      (+0x50), DamageTrigger (+0x60) [CSE_KW_BODY_SECOND_CHANCE_OLD]
//   2. HordeDispatchSpecialPower: MaxMembersToDispatchTo (+0x424, default 99)
//      [CSE_KW_HORDE_DISPATCH_MAX_OLD]
//   3. ObjectFilter: StatusBitFlags (+0x58), RejectStatusBitFlags (+0x70),
//      AcceptModelCondition (+0x88), RejectModelCondition (+0xDC)
//      [CSE_KW_OBJECT_FILTER_EXT_OLD]
//   4. GameObject.@CaptureTime (+0x18C -> ThingTemplate +0x404) & ObjectStatus
//      bit 151 CAPTURING [CSE_KW_CAPTURE_TIME_OLD]
//   5. ProductionUpdate.@DoorOpeningTimeMetaUnit (+0x14) & MetaUnit model
//      conditions, InvisibilityUpdate.<RequiresUpgrade> (+0x130 list), and
//      DeployStyleAIUpdate.@CannotUndeploy (+0x6C) [CSE_KW_PROD_DRAW_EXT_OLD]
// ---------------------------------------------------------------------------

#pragma once

#include <vector>
#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/SageGame.h"

class INI;
class Object;
class RA3SpecialPowerTemplate;
class RA3UpgradeTemplate;
class SpecialPowerTemplate;
class ThingTemplate;
class Xfer;

namespace Sage { class TokenObject; }

//-------------------------------------------------------------------------------------------------
// KW 1.02 ActiveBody DamageTriggerType (32 B, ActiveBodyModuleData +0x60, 0x00665155):
//   +0x00 HealthLevelBelowPercent (Real, e.g. 66.0f, 33.0f)
//   +0x04 RemoveUpgrade (UpgradeTemplateWeakRef -> engine upgrade name)
//   +0x08 RemoveStatus (24 B ObjectStatusBitFlags -> canonical status names)
//-------------------------------------------------------------------------------------------------
struct KWDamageTriggerSpec
{
	Real m_healthLevelBelowPercent = 0.0f;
	AsciiString m_removeUpgrade;
	std::vector<AsciiString> m_removeStatus;
};

//-------------------------------------------------------------------------------------------------
class CC3KWBodyFilterExtensions
{
public:
	// Pre-registered _OLD switch gates (Kane's Wrath 1.02 only; FALSE in ZH / RA3 / RAU / CC3)
	static Bool secondChanceGateOn();
	static Bool hordeDispatchMaxGateOn();
	static Bool objectFilterExtGateOn();
	static Bool captureTimeGateOn();
	static Bool prodDrawExtGateOn();

	// -------------------------------------------------------------------------
	// 1. ActiveBody / ShieldBody (KW 1.02: 0x0068AFED, 0x0068B9C6, 0x00665155,
	//    0x00623FE9, 0x005F4541, E1 + E2)
	// -------------------------------------------------------------------------

	/// INI parser for "KWDamageTrigger = <percent> <upgradeOrDash> [status1 status2 ...]"
	static void parseDamageTriggerINI(INI *ini, void *instance, void *store, const void *userData);

	/// KW 1.02 ActiveBody::attemptDamage (0x0068B1D2..0x0068B24E, E1 + E2):
	/// Called after shield absorption (0x0068B9C6) when `inOutPostShieldDamage >= currentHealth`.
	/// Checks SecondChanceUpgrade != empty, !CLONED (status 73, 0x0068B1E4), and
	/// !Object::hasUpgrade (0x0062EC74). Grants SecondChanceUpgrade FIRST (0x0068B211 ->
	/// 0x0063811F, running synchronous MaxHealthUpgrade +1500 on NODBunkerTruck), then
	/// recomputes `inOutPostShieldDamage` from post-upgrade health/maxHealth so the caller's
	/// `internalChangeHealth(-inOutPostShieldDamage)` lands on `SecondChanceHeal` (or full
	/// post-upgrade maxHealth when `secondChanceHeal == 0`).
	static Bool trySecondChance(
		Object *obj,
		const AsciiString &secondChanceUpgradeName,
		UnsignedInt secondChanceHeal,
		Real currentHealth,
		Real &inOutPostShieldDamage);

	/// KW 1.02 ActiveBody::evaluateDamageTriggers (vt0[28] = 0x00665155, called from
	/// ActiveBody::internalChangeHealth 0x00623FE9 @ 0x006240D1 after setCorrectDamageState
	/// and before evaluateVisualCondition, E1 + E2):
	/// Fires on strict downward crossing `prevHealth > thresh && thresh > currentHealth`
	/// where `thresh = m_healthLevelBelowPercent * (maxHealth * 0.01f)`.
	static void evaluateDamageTriggers(
		Object *obj,
		Real prevHealth,
		Real currentHealth,
		Real maxHealth,
		const std::vector<KWDamageTriggerSpec> &triggers);

	// -------------------------------------------------------------------------
	// 2. HordeDispatchSpecialPower (KW 1.02: 0x0061D6C2, 0x00668E78,
	//    0x00668D42, 0x00668C19, E1 + E2)
	// -------------------------------------------------------------------------
	static constexpr UnsignedInt kDefaultMaxMembersToDispatchTo = 99u;

	static UnsignedInt effectiveMaxMembersToDispatch(UnsignedInt configuredMax);

	static void dispatchPowerToHordeMembers(
		Object *squadObj,
		const RA3SpecialPowerTemplate *powerTemplate,
		UnsignedInt configuredMaxMembers,
		UnsignedInt commandOptions);

	static void dispatchPowerAtObjectToHordeMembers(
		Object *squadObj,
		const RA3SpecialPowerTemplate *powerTemplate,
		Object *targetObj,
		UnsignedInt configuredMaxMembers,
		UnsignedInt commandOptions);

	static void dispatchPowerAtLocationToHordeMembers(
		Object *squadObj,
		const RA3SpecialPowerTemplate *powerTemplate,
		const Coord3D *loc,
		Real angle,
		UnsignedInt configuredMaxMembers,
		UnsignedInt commandOptions);

	// -------------------------------------------------------------------------
	// 3. ObjectFilter (KW 1.02: 0x004CDDFD, 0x004C6021, 0x004C29E8,
	//    0x004C2A2B, 0x00477371, 0x0047734E, E1 + E2)
	// -------------------------------------------------------------------------

	/// Loads KW `RejectStatusBitFlags` (+0x70, 24 B) from a binary ObjectFilter TokenObject.
	static void loadTokenRejectStatusesKw(
		const Sage::TokenObject &tok,
		ObjectStatusMaskType &outEngExcludeMask,
		std::vector<AsciiString> &outRa3ExcludeStatuses);

	/// Loads KW `AcceptModelCondition` (+0x88, 84 B) or `RejectModelCondition` (+0xDC, 84 B)
	/// into engine ModelConditionFlagType indices (-1 pushed when a non-empty bit is unmapped
	/// so non-empty AcceptModelCondition cannot vacuously pass).
	static void loadTokenModelConditionsKw(
		const Sage::TokenObject &tok,
		const char *fieldName,
		std::vector<Int> &outConditionBits);

	/// Parses `+ACC_COND:<ModelCondition>` token in RA3ObjectFilter::parseString.
	static Bool parseAcceptConditionTokenKw(
		const char *tokenWithoutSign,
		std::vector<Int> &outAcceptConditionBits);

	/// Evaluates model conditions on `victim`:
	/// - `allRequiredConditions` (`+CONDITION:`): ALL bits required (existing CustomSageEngine rule)
	/// - `anyAcceptConditions` (`AcceptModelCondition` / `+ACC_COND:`): ANY bit overlap
	///   required when non-empty (KW 1.02 0x004C2A2B -> 0x0049DBD8 -> 0x0047734E, E1 + E2)
	/// - `anyRejectConditions` (`RejectModelCondition` / `-CONDITION:`): ANY bit overlap
	///   rejects (KW 1.02 0x004C2A2B -> 0x0047734E, E1 + E2)
	static Bool modelConditionsAllowKw(
		const Object *victim,
		const std::vector<Int> &allRequiredConditions,
		const std::vector<Int> &anyAcceptConditions,
		const std::vector<Int> &anyRejectConditions);

	// -------------------------------------------------------------------------
	// 4. GameObject.@CaptureTime & ObjectStatus 151 CAPTURING (KW 1.02:
	//    0x006AD68E, 0x00666CA0, 0x0069BE67, 0x00671618, 0x00662115,
	//    0x0068728F, 0x00687294, 0x0066FA06, E1 + E2)
	// -------------------------------------------------------------------------

	/// Exact KW 1.02 retail frame calculation (0x006AD68E __ftol2 integer-seconds truncation
	/// at ThingTemplate +0x404, followed by 0x006716A1..0x006716C8 -> 0x00472FBB
	/// `DurationToFrames((float)wholeSec, false)` = `(UnsignedInt)(Int)(15.0f * wholeSec)`).
	static UnsignedInt captureTimeFramesFromSeconds(Real captureTimeSeconds);

	static Bool isEngineerCapturing(const Object *engineer);
	static ObjectID captureTargetOf(const Object *engineer);

	/// KW 1.02 Object::updateCaptureTimer (0x00671618, called by EngineerContain::onContaining
	/// 0x0069BE67 case 3 on hostile/neutral capture when !trapKeepsOut, E1 + E2):
	/// - Starts timer (`TEMPORARILY_BUSY` AI freeze, status `CAPTURING`, `MODELCONDITION_CAPTURING`,
	///   `RA3ObjectExtension::setCaptor(building, engineer->getID())`) when not yet active.
	/// - Returns `FALSE` while `now < finishFrame` (engineer channels outside building).
	/// - Calls `clearEngineerCapturing(engineer)` and returns `TRUE` once `now >= finishFrame`
	///   (including immediately on the first frame when `captureTimeSeconds <= 0.0f`).
	static Bool updateEngineerCaptureTimer(
		Object *engineer,
		Object *building,
		Real captureTimeSeconds);

	/// KW 1.02 Object::clearCapturing (0x00662115, E1 + E2)
	static void clearEngineerCapturing(Object *engineer);

	/// KW 1.02 EngineerContain::onCollide (0x00666CA0 @ 0x00666CEF): clears capturing if
	/// the engineer was capturing `building` and `isValidContainerFor` becomes false.
	static void onEngineerCollideInvalidated(Object *engineer, const Object *building);

	/// KW 1.02 Object::onDie (0x0068728F) & StructureSell (0x0066FA06): building died or sold.
	static void onCaptureTargetInvalidated(Object *building);

	/// KW 1.02 Object::onDie (0x00687294): capturing engineer died or was destroyed.
	static void onCaptorInvalidated(Object *engineer);

	static void xferCaptureTimerForObject(Xfer *xfer, const Object *obj);
	static void resetAllCaptureTimers();

	// -------------------------------------------------------------------------
	// 5. ProductionUpdate.@DoorOpeningTimeMetaUnit, InvisibilityUpdate
	//    <RequiresUpgrade>, DeployStyleAIUpdate.@CannotUndeploy (KW 1.02:
	//    0x0067B7B9, 0x006164F3, 0x0061FCD5, 0x00645CE2, 0x0061E383, E1 + E2)
	// -------------------------------------------------------------------------

	/// KW 1.02 KindOf bit 269 `METAUNIT` (+324 mask 0x2000).
	static Bool isMetaUnitTemplate(const ThingTemplate *tt);

	/// KW 1.02 ProductionUpdate::update (0x0067B83F..0x0067B87F) & cleanup (0x0061FD78):
	/// Sets/clears `CONSTRUCTING_A_METAUNIT` (KW bit 365) on `factory` based on whether the
	/// active head production entry is a `PRODUCTION_UNIT` with `KINDOF_METAUNIT`.
	static void syncMetaUnitQueueModelCondition(Object *factory, const ThingTemplate *activeUnitTemplate);

	/// KW 1.02 ProductionUpdate::update (0x0067BDE2) & cleanup:
	/// Sets/clears `BUILDING_A_METAUNIT` (KW bit 364) when a unit finishes construction.
	static void syncMetaUnitDoorBuildModelCondition(Object *factory, const ThingTemplate *completedUnitTemplate);

	/// KW 1.02 ProductionUpdate::updateDoors (0x006164F3 @ 0x0061652C..0x00616548, E1 + E2):
	/// Selects `metaUnitOpeningFrames` when `CONSTRUCTING_A_METAUNIT` is set on `factory`
	/// (or `activeUnitTemplate` is a `METAUNIT`), else `normalOpeningFrames`.
	static UnsignedInt selectDoorOpeningFrames(
		const Object *factory,
		UnsignedInt normalOpeningFrames,
		UnsignedInt metaUnitOpeningFrames,
		const ThingTemplate *activeUnitTemplate = nullptr);

	/// KW 1.02 InvisibilityUpdate::canInvisibilityBeActive (0x00645CE2 -> 0x00637FCF ->
	/// 0x0062EC74, E1 + E2): returns TRUE when `requiredUpgrades` is empty or `obj` (or its
	/// controlling player / upgrade-sharing container) possesses ALL upgrades in the list.
	static Bool invisibilityRequiresUpgradesSatisfied(
		const Object *obj,
		const std::vector<AsciiString> &requiredUpgrades);

	/// KW 1.02 DeployStyleAIUpdate::shouldStayDeployed (0x0061E383 @ 0x0061E39B, called by
	/// DeployStyleAIUpdate::aiDoCommand 0x006792E9, E1 + E2): returns TRUE when
	/// `configuredCannotUndeploy` is set, preventing AIUnDeployState transition on commands.
	static Bool deployStyleCannotUndeploy(Bool configuredCannotUndeploy);
};
