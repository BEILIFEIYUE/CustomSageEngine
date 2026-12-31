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
// CC3KWBodyFilterExtensions.cpp -- Kane's Wrath 1.02 Section III Part B
// runtime helpers (see CC3KWBodyFilterExtensions.h).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

namespace
{

// Strictly gated to Kane's Wrath 1.02 (zero effect on Zero Hour, RA3 1.12, Uprising 1.0, CC3 1.9).
Bool kwRuntimeActive(const char *oldEnvVal)
{
	if (Sage::currentGame() != Sage::Game::KanesWrath)
		return FALSE;
	if (TheGlobalData != nullptr && !TheGlobalData->m_ra3Only)
		return FALSE;
	return !(oldEnvVal != nullptr && oldEnvVal[0] == '1');
}

// KW 1.02 Object::hasUpgrade (0x0062EC74) + UpgradeManager check (0x00637FCF):
// Checks player tech upgrades when `upg` is a PLAYER upgrade, or object upgrades
// (including rider-change container delegation) when `upg` is an OBJECT upgrade.
Bool hasUpgradeOnObjectOrOwner(const Object *obj, const RA3UpgradeTemplate *upg)
{
	if (obj == nullptr || upg == nullptr)
		return FALSE;
	if (upg->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
	{
		const Player *player = obj->getControllingPlayer();
		return player != nullptr && RA3Player::of(player)->hasRA3UpgradeComplete(upg);
	}
	if (RA3ObjectExtension::hasUpgrade(obj, upg))
		return TRUE;
	if (const Object *container = obj->getContainedBy())
	{
		const ContainModuleInterface *contain = container->getContain();
		if (contain != nullptr && contain->isRiderChangeContain() && RA3ObjectExtension::hasUpgrade(container, upg))
			return TRUE;
	}
	return FALSE;
}

// Non-invasive runtime table for KW 1.02 Object capture fields (+0xF8 m_captureTargetID,
// +0x2A4 m_captureFinishFrame) so Object / RA3ObjectExtension require no layout growth.
struct EngineerCaptureTimerRecord
{
	ObjectID targetBuildingID = INVALID_ID;
	UnsignedInt finishFrame = 0;
	Bool usedAiFreeze = FALSE;
};

std::map<ObjectID, EngineerCaptureTimerRecord> s_captureTimers;

void freezeCaptorForChannel(Object *engineer, Bool &outUsedAiFreeze)
{
	outUsedAiFreeze = FALSE;
	if (engineer == nullptr)
		return;
	// KW 1.02 0x00671675 sets DisabledType 8 (TEMPORARILY_BUSY). In CustomSageEngine SAGE 2.0,
	// RA3AIUpdateInterface::ra3StartFreeze(FOREVER) implements TEMPORARILY_BUSY: it holds
	// the AI state machine in MOVE_TO_GOAL_AND_ENTER (keeping getEnterTarget() valid for
	// RA3EngineerContain::onCollide every frame) and queues player orders without playing
	// EMP/paralyzed tint FX.
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(engineer))
	{
		ra3Ai->ra3StartFreeze(FOREVER);
		outUsedAiFreeze = TRUE;
	}
	else
	{
		engineer->setDisabled(DISABLED_HELD);
	}
}

void unfreezeCaptorAfterChannel(Object *engineer, Bool usedAiFreeze)
{
	if (engineer == nullptr)
		return;
	if (usedAiFreeze)
	{
		if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(engineer))
			ra3Ai->ra3ClearFreeze();
	}
	else if (engineer->isDisabledByType(DISABLED_HELD))
	{
		engineer->clearDisabled(DISABLED_HELD);
	}
}

void setOrClearNamedModelCondition(Object *obj, const char *condName, Bool on)
{
	if (obj == nullptr || condName == nullptr)
		return;
	const Int bit = ModelConditionFlags::getSingleBitFromName(condName);
	if (bit < 0)
		return;
	if (on)
		obj->setModelConditionState(static_cast<ModelConditionFlagType>(bit));
	else
		obj->clearModelConditionState(static_cast<ModelConditionFlagType>(bit));
}

} // namespace

//=================================================================================================
// Switch Gates
//=================================================================================================

Bool CC3KWBodyFilterExtensions::secondChanceGateOn()
{
	return kwRuntimeActive(CSE_LOGIC_ENV("CSE_KW_BODY_SECOND_CHANCE_OLD"));
}

Bool CC3KWBodyFilterExtensions::hordeDispatchMaxGateOn()
{
	return kwRuntimeActive(CSE_LOGIC_ENV("CSE_KW_HORDE_DISPATCH_MAX_OLD"));
}

Bool CC3KWBodyFilterExtensions::objectFilterExtGateOn()
{
	return kwRuntimeActive(CSE_LOGIC_ENV("CSE_KW_OBJECT_FILTER_EXT_OLD"));
}

Bool CC3KWBodyFilterExtensions::captureTimeGateOn()
{
	return kwRuntimeActive(CSE_LOGIC_ENV("CSE_KW_CAPTURE_TIME_OLD"));
}

Bool CC3KWBodyFilterExtensions::prodDrawExtGateOn()
{
	return kwRuntimeActive(CSE_LOGIC_ENV("CSE_KW_PROD_DRAW_EXT_OLD"));
}

//=================================================================================================
// 1. ActiveBody & ShieldBody (SecondChanceUpgrade / SecondChanceHeal / DamageTrigger)
//=================================================================================================

void CC3KWBodyFilterExtensions::parseDamageTriggerINI(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	const char *pctTok = ini->getNextTokenOrNull();
	if (pctTok == nullptr)
		return;
	KWDamageTriggerSpec spec;
	spec.m_healthLevelBelowPercent = (Real)atof(pctTok);
	if (const char *upgTok = ini->getNextTokenOrNull())
	{
		if (strcmp(upgTok, "-") != 0 && _stricmp(upgTok, "None") != 0)
			spec.m_removeUpgrade = upgTok;
		while (const char *stTok = ini->getNextTokenOrNull())
			spec.m_removeStatus.push_back(AsciiString(stTok));
	}
	static_cast<std::vector<KWDamageTriggerSpec> *>(store)->push_back(std::move(spec));
}

Bool CC3KWBodyFilterExtensions::trySecondChance(
	Object *obj,
	const AsciiString &secondChanceUpgradeName,
	UnsignedInt secondChanceHeal,
	Real currentHealth,
	Real &inOutPostShieldDamage)
{
	// KW 1.02 ActiveBody::attemptDamage (0x0068AFED, body 0x0068B1D2..0x0068B24E, E1 + E2):
	// ShieldBody::attemptDamage (0x0068B9C6) absorbs shield damage before calling ActiveBody.
	// Note: both m_kill (which sets amount = currentHealth at 0x0068B1BC) and
	// DAMAGE_UNRESISTABLE reach 0x0068B1D2 (`comiss xmm2, xmm1; jb`).
	if (!secondChanceGateOn() || obj == nullptr || secondChanceUpgradeName.isEmpty())
		return FALSE;
	if (inOutPostShieldDamage < currentHealth)
		return FALSE;

	// 0x0068B1E4: `([obj + 0x84] >> 9) & 1 == 0` -> ObjectStatus bit 73 CLONED is exempt
	// (holographic decoy Reckoners cannot revive into real deployed bunkers).
	if (RA3WeaponStatuses::isOn(obj, "CLONED"))
		return FALSE;

	const RA3UpgradeTemplate *upg = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(secondChanceUpgradeName) : nullptr;
	if (upg == nullptr)
		return FALSE;

	// 0x0068B1FA -> Object::hasUpgrade (0x0062EC74): prevents infinite revival once deployed.
	if (hasUpgradeOnObjectOrOwner(obj, upg))
		return FALSE;

	// 0x0068B211 -> Object::giveUpgrade (0x0063811F): MUST execute BEFORE computing heal delta!
	// On NODBunkerTruck, Upgrade_DeployNODBunkerTruck runs MaxHealthUpgrade (+1500,
	// ADD_CURRENT_HEALTH_TOO), synchronously raising m_maxHealth (2200 -> 3700) and
	// m_currentHealth before 0x0068B21E reads them.
	RA3ObjectExtension::giveUpgrade(obj, upg);

	const BodyModuleInterface *body = obj->getBodyModule();
	const Real postHealth = body != nullptr ? body->getHealth() : currentHealth;
	const Real postMaxHealth = body != nullptr ? body->getMaxHealth() : currentHealth;

	// 0x0068B21E..0x0068B24E:
	// - SecondChanceHeal == 0: `amount = m_currentHealth - m_maxHealth` (full heal)
	// - SecondChanceHeal > 0:  `amount = m_currentHealth - (float)(UnsignedInt)SecondChanceHeal`
	// Caller then runs `internalChangeHealth(-inOutPostShieldDamage)`, setting health to
	// clamp(SecondChanceHeal, 0, postMaxHealth) (e.g. 1500 / 3700 -> BODY_DAMAGED).
	if (secondChanceHeal == 0u)
		inOutPostShieldDamage = postHealth - postMaxHealth;
	else
		inOutPostShieldDamage = postHealth - (Real)secondChanceHeal;

	return TRUE;
}

void CC3KWBodyFilterExtensions::evaluateDamageTriggers(
	Object *obj,
	Real prevHealth,
	Real currentHealth,
	Real maxHealth,
	const std::vector<KWDamageTriggerSpec> &triggers)
{
	// KW 1.02 ActiveBody::evaluateDamageTriggers (ActiveBody_vt0[28] = 0x00665155, called from
	// ActiveBody::internalChangeHealth 0x00623FE9 @ 0x006240D1, E1 + E2):
	if (!secondChanceGateOn() || obj == nullptr || triggers.empty())
		return;

	const Real onePct = maxHealth * 0.01f;
	for (const KWDamageTriggerSpec &trig : triggers)
	{
		const Real threshold = trig.m_healthLevelBelowPercent * onePct;
		// 0x00665183..0x00665193: `comiss prevHealth, thresh; jbe` and `comiss thresh, curHealth; jbe`
		// Strict `>` on both comparisons (exact boundary equality does NOT fire).
		if (prevHealth > threshold && threshold > currentHealth)
		{
			if (!trig.m_removeUpgrade.isEmpty())
			{
				if (const RA3UpgradeTemplate *upg = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(trig.m_removeUpgrade) : nullptr)
					RA3ObjectExtension::removeUpgrade(obj, upg);
			}
			for (const AsciiString &statusName : trig.m_removeStatus)
			{
				if (!statusName.isEmpty())
					RA3WeaponStatuses::setByData(obj, statusName.str(), FALSE);
			}
		}
	}
}

//=================================================================================================
// 2. HordeDispatchSpecialPower (@MaxMembersToDispatchTo)
//=================================================================================================

UnsignedInt CC3KWBodyFilterExtensions::effectiveMaxMembersToDispatch(UnsignedInt configuredMax)
{
	return hordeDispatchMaxGateOn() ? configuredMax : ~0u;
}

void CC3KWBodyFilterExtensions::dispatchPowerToHordeMembers(
	Object *squadObj,
	const RA3SpecialPowerTemplate *powerTemplate,
	UnsignedInt configuredMaxMembers,
	UnsignedInt commandOptions)
{
	// KW 1.02 HordeDispatchSpecialPower::doSpecialPower (0x00668E78, E1 + E2):
	// Iterates HordeContain members in contain-list order while `count < MaxMembersToDispatchTo`,
	// incrementing `count` on every member iterated (0x00668EEA).
	const RA3HordeContain *squad = RA3HordeContain::of(squadObj);
	if (squad == nullptr || powerTemplate == nullptr || TheGameLogic == nullptr)
		return;
	const UnsignedInt limit = effectiveMaxMembersToDispatch(configuredMaxMembers);
	UnsignedInt count = 0;
	for (Int i = 0; i < squad->getMemberCount() && count < limit; ++i)
	{
		Object *member = TheGameLogic->findObjectByID(squad->getMember(i));
		if (member == nullptr)
			continue;
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(member, powerTemplate))
			spm->doSpecialPower(commandOptions);
		++count;
	}
}

void CC3KWBodyFilterExtensions::dispatchPowerAtObjectToHordeMembers(
	Object *squadObj,
	const RA3SpecialPowerTemplate *powerTemplate,
	Object *targetObj,
	UnsignedInt configuredMaxMembers,
	UnsignedInt commandOptions)
{
	// KW 1.02 HordeDispatchSpecialPower::doSpecialPowerAtObject (0x00668D42, E1 + E2):
	const RA3HordeContain *squad = RA3HordeContain::of(squadObj);
	if (squad == nullptr || powerTemplate == nullptr || targetObj == nullptr || TheGameLogic == nullptr)
		return;
	const UnsignedInt limit = effectiveMaxMembersToDispatch(configuredMaxMembers);
	UnsignedInt count = 0;
	for (Int i = 0; i < squad->getMemberCount() && count < limit; ++i)
	{
		Object *member = TheGameLogic->findObjectByID(squad->getMember(i));
		if (member == nullptr)
			continue;
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(member, powerTemplate))
			spm->doSpecialPowerAtObject(targetObj, commandOptions);
		++count;
	}
}

void CC3KWBodyFilterExtensions::dispatchPowerAtLocationToHordeMembers(
	Object *squadObj,
	const RA3SpecialPowerTemplate *powerTemplate,
	const Coord3D *loc,
	Real angle,
	UnsignedInt configuredMaxMembers,
	UnsignedInt commandOptions)
{
	// KW 1.02 HordeDispatchSpecialPower::doSpecialPowerAtLocation (0x00668C19, E1 + E2):
	// Each member aims at `*memberPos + (*loc - *squadPos)` (0x00668CA7..0x00668CEB).
	const RA3HordeContain *squad = RA3HordeContain::of(squadObj);
	if (squad == nullptr || powerTemplate == nullptr || loc == nullptr || TheGameLogic == nullptr)
		return;
	const Coord3D at = *loc;
	const Coord3D from = *squadObj->getPosition();
	const UnsignedInt limit = effectiveMaxMembersToDispatch(configuredMaxMembers);
	UnsignedInt count = 0;
	for (Int i = 0; i < squad->getMemberCount() && count < limit; ++i)
	{
		Object *member = TheGameLogic->findObjectByID(squad->getMember(i));
		if (member == nullptr)
			continue;
		if (RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(member, powerTemplate))
		{
			Coord3D own = *member->getPosition();
			own.x += at.x - from.x;
			own.y += at.y - from.y;
			own.z += at.z - from.z;
			spm->doSpecialPowerAtLocation(&own, angle, commandOptions);
		}
		++count;
	}
}

//=================================================================================================
// 3. ObjectFilter (RejectStatusBitFlags, AcceptModelCondition, RejectModelCondition)
//=================================================================================================

void CC3KWBodyFilterExtensions::loadTokenRejectStatusesKw(
	const Sage::TokenObject &tok,
	ObjectStatusMaskType &outEngExcludeMask,
	std::vector<AsciiString> &outRa3ExcludeStatuses)
{
	// KW 1.02 ObjectFilter::RejectStatusBitFlags (+0x70, 24 B, 0x004C29E8 -> 0x00477371, E1 + E2)
	if (!objectFilterExtGateOn() || !tok.valid() || !tok.has("RejectStatusBitFlags"))
		return;
	const std::vector<uint32_t> words = tok.getFlags("RejectStatusBitFlags", Sage::ObjectStatusWords);
	for (size_t w = 0; w < words.size(); ++w)
	{
		if (!words[w])
			continue;
		for (Int b = 0; b < 32; ++b)
		{
			if (!((words[w] >> b) & 1u))
				continue;
			const Int bitIdx = (Int)(w * 32 + b);
			const char *sname = Sage::enumName(Sage::ObjectStatusNames, bitIdx);
			if (!sname)
				continue;
			const Int engBit = ObjectStatusMaskType::getSingleBitFromName(sname);
			if (engBit >= 0)
				outEngExcludeMask.set(engBit);
			else if (RA3WeaponStatuses::statusIndex(sname) >= 0)
				outRa3ExcludeStatuses.push_back(AsciiString(sname));
		}
	}
}

void CC3KWBodyFilterExtensions::loadTokenModelConditionsKw(
	const Sage::TokenObject &tok,
	const char *fieldName,
	std::vector<Int> &outConditionBits)
{
	// KW 1.02 ObjectFilter::AcceptModelCondition (+0x88, 84 B) & RejectModelCondition (+0xDC, 84 B),
	// evaluated at 0x004C2A2B -> 0x0049DBD8 -> BitFlags<656>::testForAny (0x0047734E, E1 + E2).
	if (!objectFilterExtGateOn() || !tok.valid() || fieldName == nullptr || !tok.has(fieldName))
		return;
	const std::vector<uint32_t> words = tok.getFlags(fieldName, Sage::ModelConditionWords);
	for (size_t w = 0; w < words.size(); ++w)
	{
		if (!words[w])
			continue;
		for (Int b = 0; b < 32; ++b)
		{
			if (!((words[w] >> b) & 1u))
				continue;
			const Int bitIdx = (Int)(w * 32 + b);
			const char *cname = Sage::enumName(Sage::ModelConditionNames, bitIdx);
			const Int engBit = cname ? ModelConditionFlags::getSingleBitFromName(cname) : -1;
			outConditionBits.push_back(engBit);
		}
	}
}

Bool CC3KWBodyFilterExtensions::parseAcceptConditionTokenKw(
	const char *tokenWithoutSign,
	std::vector<Int> &outAcceptConditionBits)
{
	if (tokenWithoutSign == nullptr || _strnicmp(tokenWithoutSign, "ACC_COND:", 9) != 0)
		return FALSE;
	const Int bit = ModelConditionFlags::getSingleBitFromName(tokenWithoutSign + 9);
	outAcceptConditionBits.push_back(bit);
	return TRUE;
}

Bool CC3KWBodyFilterExtensions::modelConditionsAllowKw(
	const Object *victim,
	const std::vector<Int> &allRequiredConditions,
	const std::vector<Int> &anyAcceptConditions,
	const std::vector<Int> &anyRejectConditions)
{
	const Bool checkKwAccept = objectFilterExtGateOn() && !anyAcceptConditions.empty();
	if (allRequiredConditions.empty() && !checkKwAccept && anyRejectConditions.empty())
		return TRUE;
	const Drawable *d = victim != nullptr ? victim->getDrawable() : nullptr;
	if (d == nullptr)
		return allRequiredConditions.empty() && !checkKwAccept;

	const ModelConditionFlags &flags = d->getModelConditionFlags();
	for (Int bit : allRequiredConditions)
	{
		if (bit < 0 || !flags.test(bit))
			return FALSE;
	}
	if (checkKwAccept)
	{
		// KW 1.02 0x004C2A2B -> 0x0049DBD8 -> 0x0047734E: BitFlags<656>::testForAny (ANY bit overlap)
		Bool matchedAny = FALSE;
		for (Int bit : anyAcceptConditions)
		{
			if (bit >= 0 && flags.test(bit))
			{
				matchedAny = TRUE;
				break;
			}
		}
		if (!matchedAny)
			return FALSE;
	}
	for (Int bit : anyRejectConditions)
	{
		if (bit >= 0 && flags.test(bit))
			return FALSE;
	}
	return TRUE;
}

//=================================================================================================
// 4. GameObject.@CaptureTime & ObjectStatus 151 (CAPTURING)
//=================================================================================================

UnsignedInt CC3KWBodyFilterExtensions::captureTimeFramesFromSeconds(Real captureTimeSeconds)
{
	// KW 1.02 ThingTemplate ctor (0x006ACC70 @ 0x006AD68E, E1 + E2):
	// Truncates GameObject::CaptureTime (+0x18C float) via __ftol2 into uint32_t m_captureTime
	// (+0x404 whole seconds); Object::updateCaptureTimer (0x00671618 @ 0x006716A1..0x006716C8)
	// converts that uint32_t back to float and calls DurationToFrames(sec, false) (0x00472FBB)
	// = (Int)(15.0f * (float)wholeSec). For 3.0s -> 45 frames.
	if (captureTimeSeconds <= 0.0f)
		return 0u;
	const UnsignedInt wholeSeconds = (UnsignedInt)(Int)captureTimeSeconds;
	return (UnsignedInt)(Int)((Real)LOGICFRAMES_PER_SECOND * (Real)wholeSeconds);
}

Bool CC3KWBodyFilterExtensions::isEngineerCapturing(const Object *engineer)
{
	if (engineer == nullptr)
		return FALSE;
	return RA3WeaponStatuses::has(engineer, "CAPTURING") ||
		s_captureTimers.find(engineer->getID()) != s_captureTimers.end();
}

ObjectID CC3KWBodyFilterExtensions::captureTargetOf(const Object *engineer)
{
	if (engineer == nullptr)
		return INVALID_ID;
	const auto it = s_captureTimers.find(engineer->getID());
	return it != s_captureTimers.end() ? it->second.targetBuildingID : INVALID_ID;
}

Bool CC3KWBodyFilterExtensions::updateEngineerCaptureTimer(
	Object *engineer,
	Object *building,
	Real captureTimeSeconds)
{
	// KW 1.02 Object::updateCaptureTimer (0x00671618, called by EngineerContain::onContaining
	// 0x0069BE67 case 3 on hostile/neutral capture when !trapKeepsOut, E1 + E2):
	if (!captureTimeGateOn() || engineer == nullptr || building == nullptr || TheGameLogic == nullptr)
		return TRUE;

	const UnsignedInt now = TheGameLogic->getFrame();
	const ObjectID engID = engineer->getID();
	const ObjectID bldID = building->getID();

	auto it = s_captureTimers.find(engID);
	if (it != s_captureTimers.end() && it->second.targetBuildingID != bldID)
	{
		clearEngineerCapturing(engineer);
		it = s_captureTimers.end();
	}

	if (!RA3WeaponStatuses::has(engineer, "CAPTURING") || it == s_captureTimers.end())
	{
		EngineerCaptureTimerRecord rec;
		rec.targetBuildingID = bldID;
		rec.finishFrame = now + captureTimeFramesFromSeconds(captureTimeSeconds);
		freezeCaptorForChannel(engineer, rec.usedAiFreeze);
		RA3WeaponStatuses::setByData(engineer, "CAPTURING", TRUE);
		engineer->setModelConditionState(MODELCONDITION_CAPTURING);
		RA3ObjectExtension::setCaptor(building, engID);
		it = s_captureTimers.insert_or_assign(engID, rec).first;
	}

	if (now < it->second.finishFrame)
		return FALSE;

	clearEngineerCapturing(engineer);
	return TRUE;
}

void CC3KWBodyFilterExtensions::clearEngineerCapturing(Object *engineer)
{
	// KW 1.02 Object::clearCapturing (0x00662115, E1 + E2):
	if (engineer == nullptr)
		return;
	const ObjectID engID = engineer->getID();
	Bool usedAiFreeze = TRUE;
	ObjectID targetID = INVALID_ID;
	const auto it = s_captureTimers.find(engID);
	if (it != s_captureTimers.end())
	{
		usedAiFreeze = it->second.usedAiFreeze;
		targetID = it->second.targetBuildingID;
		s_captureTimers.erase(it);
	}
	else if (!RA3WeaponStatuses::has(engineer, "CAPTURING"))
	{
		return;
	}

	unfreezeCaptorAfterChannel(engineer, usedAiFreeze);
	RA3WeaponStatuses::setByData(engineer, "CAPTURING", FALSE);
	engineer->clearModelConditionState(MODELCONDITION_CAPTURING);

	if (targetID != INVALID_ID && TheGameLogic != nullptr)
	{
		if (Object *building = TheGameLogic->findObjectByID(targetID))
		{
			if (RA3ObjectExtension::captorOf(building) == engID)
				RA3ObjectExtension::setCaptor(building, INVALID_ID);
		}
	}
}

void CC3KWBodyFilterExtensions::onEngineerCollideInvalidated(Object *engineer, const Object *building)
{
	// KW 1.02 EngineerContain::onCollide (0x00666CA0 @ 0x00666CEF, E1 + E2):
	if (!captureTimeGateOn() || engineer == nullptr || building == nullptr)
		return;
	const auto it = s_captureTimers.find(engineer->getID());
	if (it != s_captureTimers.end() && it->second.targetBuildingID == building->getID())
		clearEngineerCapturing(engineer);
}

void CC3KWBodyFilterExtensions::onCaptureTargetInvalidated(Object *building)
{
	// KW 1.02 Object::onDie (0x0068728F) & StructureSell (0x0066FA06, E1 + E2):
	if (building == nullptr || TheGameLogic == nullptr)
		return;
	const ObjectID bldID = building->getID();
	const ObjectID captorID = RA3ObjectExtension::captorOf(building);
	if (captorID != INVALID_ID)
	{
		RA3ObjectExtension::setCaptor(building, INVALID_ID);
		if (Object *captor = TheGameLogic->findObjectByID(captorID))
			clearEngineerCapturing(captor);
	}
	for (auto it = s_captureTimers.begin(); it != s_captureTimers.end();)
	{
		if (it->second.targetBuildingID == bldID)
		{
			const ObjectID engID = it->first;
			++it;
			if (Object *eng = TheGameLogic->findObjectByID(engID))
				clearEngineerCapturing(eng);
			else
				s_captureTimers.erase(engID);
		}
		else
		{
			++it;
		}
	}
}

void CC3KWBodyFilterExtensions::onCaptorInvalidated(Object *engineer)
{
	// KW 1.02 Object::onDie (0x00687294, E1 + E2):
	if (engineer == nullptr)
		return;
	clearEngineerCapturing(engineer);
}

void CC3KWBodyFilterExtensions::xferCaptureTimerForObject(Xfer *xfer, const Object *obj)
{
	if (xfer == nullptr || obj == nullptr)
		return;
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	const ObjectID id = obj->getID();
	auto it = s_captureTimers.find(id);
	Bool active = it != s_captureTimers.end();
	xfer->xferBool(&active);
	if (loading && it != s_captureTimers.end())
		s_captureTimers.erase(it);
	if (!active)
		return;
	EngineerCaptureTimerRecord rec = (!loading && it != s_captureTimers.end()) ? it->second : EngineerCaptureTimerRecord();
	xfer->xferObjectID(&rec.targetBuildingID);
	xfer->xferUnsignedInt(&rec.finishFrame);
	xfer->xferBool(&rec.usedAiFreeze);
	if (loading)
		s_captureTimers[id] = rec;
}

void CC3KWBodyFilterExtensions::resetAllCaptureTimers()
{
	s_captureTimers.clear();
}

//=================================================================================================
// 5. ProductionUpdate.@DoorOpeningTimeMetaUnit, InvisibilityUpdate.<RequiresUpgrade>,
//    DeployStyleAIUpdate.@CannotUndeploy
//=================================================================================================

Bool CC3KWBodyFilterExtensions::isMetaUnitTemplate(const ThingTemplate *tt)
{
	// KW 1.02 KindOf bit 269 METAUNIT (KindOf word 8 mask 0x2000)
	if (tt == nullptr)
		return FALSE;
	const Int bit = RA3GameObjectTemplate::kindOfBit("METAUNIT");
	return RA3GameObjectTemplate::of(tt).hasGameKindOfBit(bit) || RA3GameObjectTemplate::isNamedKindOf(tt, "METAUNIT");
}

void CC3KWBodyFilterExtensions::syncMetaUnitQueueModelCondition(
	Object *factory,
	const ThingTemplate *activeUnitTemplate)
{
	// KW 1.02 ProductionUpdate::update (0x0067B83F..0x0067B87F) & cleanup (0x0061FD78, E1 + E2):
	// Sets CONSTRUCTING_A_METAUNIT (KW bit 365) iff head production entry is a METAUNIT.
	if (!prodDrawExtGateOn() || factory == nullptr)
		return;
	setOrClearNamedModelCondition(factory, "CONSTRUCTING_A_METAUNIT", isMetaUnitTemplate(activeUnitTemplate));
}

void CC3KWBodyFilterExtensions::syncMetaUnitDoorBuildModelCondition(
	Object *factory,
	const ThingTemplate *completedUnitTemplate)
{
	// KW 1.02 ProductionUpdate::update (0x0067BDE2, E1 + E2):
	// Sets BUILDING_A_METAUNIT (KW bit 364) when a METAUNIT finishes construction.
	if (!prodDrawExtGateOn() || factory == nullptr)
		return;
	setOrClearNamedModelCondition(factory, "BUILDING_A_METAUNIT", isMetaUnitTemplate(completedUnitTemplate));
}

UnsignedInt CC3KWBodyFilterExtensions::selectDoorOpeningFrames(
	const Object *factory,
	UnsignedInt normalOpeningFrames,
	UnsignedInt metaUnitOpeningFrames,
	const ThingTemplate *activeUnitTemplate)
{
	// KW 1.02 ProductionUpdate::updateDoors (0x006164F3 @ 0x0061652C..0x00616548, E1 + E2):
	if (!prodDrawExtGateOn())
		return normalOpeningFrames;
	Bool useMeta = FALSE;
	const Int bit = ModelConditionFlags::getSingleBitFromName("CONSTRUCTING_A_METAUNIT");
	if (bit >= 0 && factory != nullptr && factory->getDrawable() != nullptr)
		useMeta = factory->getDrawable()->getModelConditionFlags().test(bit);
	else if (activeUnitTemplate != nullptr)
		useMeta = isMetaUnitTemplate(activeUnitTemplate);
	return useMeta ? metaUnitOpeningFrames : normalOpeningFrames;
}

Bool CC3KWBodyFilterExtensions::invisibilityRequiresUpgradesSatisfied(
	const Object *obj,
	const std::vector<AsciiString> &requiredUpgrades)
{
	// KW 1.02 InvisibilityUpdate::canInvisibilityBeActive (0x00645CE2 -> 0x00637FCF ->
	// 0x0062EC74, E1 + E2): empty list -> TRUE; each entry is one non-broadcast
	// InvisibilityUpdate module's comma-joined <RequiresUpgrade> list (ALL listed
	// upgrades in that module required; satisfied if any module's clause is satisfied).
	if (!prodDrawExtGateOn() || requiredUpgrades.empty())
		return TRUE;
	if (obj == nullptr || TheRA3UpgradeCenter == nullptr)
		return FALSE;
	Bool hasAnyClause = FALSE;
	for (const AsciiString &clauseStr : requiredUpgrades)
	{
		if (clauseStr.isEmpty())
			continue;
		hasAnyClause = TRUE;
		Bool clauseOk = TRUE;
		const char *p = clauseStr.str();
		while (*p != '\0')
		{
			const char *comma = strchr(p, ',');
			const size_t len = (comma != nullptr) ? (size_t)(comma - p) : strlen(p);
			if (len > 0)
			{
				std::string item(p, len);
				const RA3UpgradeTemplate *upg = TheRA3UpgradeCenter->findUpgrade(AsciiString(item.c_str()));
				if (upg == nullptr || !hasUpgradeOnObjectOrOwner(obj, upg))
				{
					clauseOk = FALSE;
					break;
				}
			}
			if (comma == nullptr)
				break;
			p = comma + 1;
		}
		if (clauseOk)
			return TRUE;
	}
	return !hasAnyClause;
}

Bool CC3KWBodyFilterExtensions::deployStyleCannotUndeploy(Bool configuredCannotUndeploy)
{
	// KW 1.02 DeployStyleAIUpdate::shouldStayDeployed (0x0061E383 @ 0x0061E39B, E1 + E2)
	return prodDrawExtGateOn() && configuredCannotUndeploy;
}
