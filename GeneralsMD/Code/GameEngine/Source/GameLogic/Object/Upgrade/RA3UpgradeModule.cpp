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
// RA3UpgradeModule.cpp -- Standalone Red Alert 3 RA3UpgradeMuxData,
// RA3UpgradeMux, and abstract RA3UpgradeModule base implementation.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/RA3UpgradeModule.h"

#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own steps (759D80, 6DBE30, 78B5A0); GGC_RA3_UPGRADE_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath: the Old.inl files
Bool RA3UpgradeMuxData::ownSteps()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_STEPS_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (6E8580, 7279C0; 7BDD40, 79AAF0, 79AB80, E1) a SubObjectsUpgrade is taken back like the others, and a modifier or a command set only if
/// its module had given it. GGC_RA3_UPGRADE_TAKEBACK_OLD=1: the parts stay as they are, and what another gave goes too
Bool RA3UpgradeMuxData::ownTakeBack()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UPGRADE_TAKEBACK_OLD");
	return ownSteps() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (759CF0, E1) the model's condition of an upgrade, for its frames, or, without any, until it is undone (Flag_clear40)
void RA3UpgradeMuxData::CustomAnim::show(Object *obj, Bool on) const
{
	if (condition < 0)
		return;
	if (!on)
		obj->clearModelConditionState(static_cast<ModelConditionFlagType>(condition));
	else if (frames > 0)
		RA3WeaponStatuses::setTimedCondition(obj, condition, TheGameLogic->getFrame() + frames);
	else
		obj->setModelConditionState(static_cast<ModelConditionFlagType>(condition));
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMuxData::performUpgradeFX(Object *obj) const
{
	if (m_fxListUpgrade)
		SageFXList::doFXObj(m_fxListUpgrade, obj);
}

//-------------------------------------------------------------------------------------------------
/// (6F8850, E1) among its TriggeredBy
Bool RA3UpgradeMuxData::isTriggeredBy(const std::string &upgrade) const
{
	const auto same = [&upgrade](const AsciiString &name) { return name.compareNoCase(upgrade.c_str()) == 0; };
	return std::any_of(m_triggerUpgradeNames.begin(), m_triggerUpgradeNames.end(), same);
}

//-------------------------------------------------------------------------------------------------
/// the data's names as our masks, once (the original compares the names' numbers: 728DC0)
static void namesToMask(std::vector<AsciiString> &names, RA3UpgradeMaskType &mask)
{
	mask.clear();
	for (const AsciiString &name : names)
	{
		if (TheRA3UpgradeCenter == nullptr)
			break;
		const RA3UpgradeTemplate *known = TheRA3UpgradeCenter->findUpgrade(name);
		if (known == nullptr)
			known = TheRA3UpgradeCenter->createOrGet(name.str());
		if (known != nullptr)
			mask.set(known->getUpgradeMask());
	}
	names.clear();
}

void RA3UpgradeMuxData::getUpgradeActivationMasks(RA3UpgradeMaskType &activation, RA3UpgradeMaskType &conflicting) const
{
	if (!m_activationUpgradeNames.empty() || !m_conflictingUpgradeNames.empty())
	{
		m_triggerUpgradeNames = m_activationUpgradeNames;
		namesToMask(m_activationUpgradeNames, m_activationMask);
		namesToMask(m_conflictingUpgradeNames, m_conflictingMask);
	}
	activation = m_activationMask;
	conflicting = m_conflictingMask;
}

//-------------------------------------------------------------------------------------------------
/// (759D80, E1) none of those it conflicts with; any of those that start it (747F40: with RequiresAllTriggers all of them); without a
/// TriggeredBy never. (RequiresAllConflictingTriggers: nothing in the data has it)
Bool RA3UpgradeMuxData::allows(const RA3UpgradeMaskType &held) const
{
	RA3UpgradeMaskType start, conflict;
	getUpgradeActivationMasks(start, conflict);
	if (!start.any() || held.testForAny(conflict))
		return FALSE;
	return m_requiresAllTriggers ? held.testForAll(start) : held.testForAny(start);
}

//=================================================================================================
// RA3UpgradeMux
//=================================================================================================

RA3UpgradeMux::RA3UpgradeMux()
	: m_upgradeExecuted(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMux::forceRefreshUpgrade()
{
	if (m_upgradeExecuted)
		upgradeImplementation();
}

//-------------------------------------------------------------------------------------------------
/// (6DBE30, E1) what it does, then that it is done. (Its two steps before that are empty in every module of 1.12: no FXListUpgrade, no
/// RemovesUpgrades)
void RA3UpgradeMux::giveSelfUpgrade()
{
	if (!RA3UpgradeMuxData::ownSteps())
	{
		performUpgradeFX();
		processUpgradeRemoval();
	}
	upgradeImplementation();
	setUpgradeExecuted(TRUE);
}

//-------------------------------------------------------------------------------------------------
/// (6DBE30, E1)
Bool RA3UpgradeMux::attemptUpgrade(const RA3UpgradeMaskType &keyMask)
{
	const Bool start = RA3UpgradeMuxData::ownSteps() ? wouldUpgrade(keyMask) : testUpgradeConditions(keyMask);
	if (start)
		giveSelfUpgrade();
	return start;
}

//-------------------------------------------------------------------------------------------------
/// (759D80, E1) RA3UpgradeMuxData::allows, of one that is not done yet
Bool RA3UpgradeMux::wouldUpgrade(const RA3UpgradeMaskType &keyMask) const
{
	RA3UpgradeMaskType start, conflict;
	getUpgradeActivationMasks(start, conflict);
	if (!start.any() || m_upgradeExecuted || keyMask.testForAny(conflict))
		return FALSE;
	return requiresAllActivationUpgrades() ? keyMask.testForAll(start) : keyMask.testForAny(start);
}

//-------------------------------------------------------------------------------------------------
/// (78B5A0, E1; its caller 75D4B0) done, and by one of these. Then its caller undoes it, and it is not done
Bool RA3UpgradeMux::resetUpgrade(const RA3UpgradeMaskType &keyMask)
{
	RA3UpgradeMaskType start, conflict;
	getUpgradeActivationMasks(start, conflict);
	const Bool gone = m_upgradeExecuted && keyMask.testForAny(start);
	if (gone)
		setUpgradeExecuted(FALSE);
	return gone;
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMux::upgradeMuxCRC(Xfer *xfer)
{
	xfer->xferBool(&m_upgradeExecuted);
}

//-------------------------------------------------------------------------------------------------
/** (UpgradeModule_xfer, E1: a version of its own, its base's, whether it is done) The two versions here are one each in our files:
	* Version Info:
	* 1: Initial version */
void RA3UpgradeMux::upgradeMuxXfer(Xfer *xfer)
{
	XferVersion one = 1;
	xfer->xferVersion(&one, one);
	xfer->xferBool(&m_upgradeExecuted);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeMux::upgradeMuxLoadPostProcess()
{
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeModule::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
	RA3UpgradeMux::upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
/** Version Info:
	* 1: Initial version */
void RA3UpgradeModule::xfer(Xfer *xfer)
{
	XferVersion one = 1;
	xfer->xferVersion(&one, one);
	BehaviorModule::xfer(xfer);
	upgradeMuxXfer(xfer);
}

//-------------------------------------------------------------------------------------------------
/// (6F8130, E1: the one function that Armor-, AttributeModifier-, CommandSet-, LevelUp-, ModelCondition-, Power-, RemoveUpgrade-,
/// StatusBits- and TechUpgrade save themselves with) a version, 1, and what every upgrade module saves
void RA3UpgradeModule::xferPlain(Xfer *xfer)
{
	XferVersion one = 1;
	xfer->xferVersion(&one, one);
	RA3UpgradeModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
/// (75D4B0, E1) a Permanent one is neither undone nor open again
Bool RA3UpgradeModule::resetUpgrade(const RA3UpgradeMaskType &keyMask)
{
	return !((RA3UpgradeMuxData::ownSteps() || CC3KWBodyFilterExtensions::secondChanceGateOn()) && isPermanent()) && RA3UpgradeMux::resetUpgrade(keyMask);
}

//-------------------------------------------------------------------------------------------------
void RA3UpgradeModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
	RA3UpgradeMux::upgradeMuxLoadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// GGC_RA3_UPGRADE_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3UpgradeModuleOld.inl"
