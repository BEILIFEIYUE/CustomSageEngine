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
// RA3AutoDepositUpdate.cpp -- 1:1 Red Alert 3 module for AutoDepositUpdate.xsd
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/BuildAssistant.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Color.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3InGameUI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AutoDepositUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
Bool ra3AutoDepositParityOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AUTODEPOSIT_PARITY_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool cc3AutoDepositStepsOn()
{
	return TheGlobalData && TheGlobalData->m_ra3Only && Sage::cc3AutoDepositOn();
}

UnsignedInt ra3AutoDepositIntervalFrames(const RA3AutoDepositUpdateModuleData *d)
{
	return ((ra3AutoDepositParityOn() || cc3AutoDepositStepsOn()) && d->m_hasDepositFrameR4) ? d->m_depositFrameR4 : d->m_depositFrame;
}

Bool cc3OwnerHasFilterMatch(const Player *owner, const RA3ObjectFilter &filter)
{
	if (owner == nullptr || TheGameLogic == nullptr)
		return FALSE;
	for (const Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
	{
		if (!o->isEffectivelyDead() && o->getControllingPlayer() == owner && filter.matchesForPlayer(o, owner))
			return TRUE;
	}
	return FALSE;
}
} // namespace

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own steps (798390, 7982D0) and CC3 1.9 / KW 1.02's (0x00634EFE, 0x005F1471);
/// GGC_RA3_DEPOSIT_STEPS_OLD=1 / GGC_CC3_AUTODEPOSIT_OLD=1: RA3AutoDepositUpdateOld.inl
static Bool ownStepsOn()
{
	if (cc3AutoDepositStepsOn())
		return TRUE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DEPOSIT_STEPS_OLD");
	return Sage::isRedAlert3Family() && ra3AutoDepositParityOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (8493A0, E1: its v15) what he has got of it himself, after a computer's cheat, his allies' shares and the cap: that is what his score has.
/// GGC_RA3_DEPOSIT_GOT_OLD=1: the data's amount, whatever he got
static Int depositTo(Player *player, Int amount, Int category)
{
	const UnsignedInt before = player->getMoney()->countMoney();
	RA3Player::of(player)->depositRA3Category(amount, category);
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DEPOSIT_GOT_OLD");
	const Int got = old != nullptr && old[0] == '1' ? amount : (Int)(player->getMoney()->countMoney() - before);
	player->getScoreKeeper()->addMoneyEarned(got);
	return got;
}

//-------------------------------------------------------------------------------------------------
RA3AutoDepositUpdate *RA3AutoDepositUpdate::of(Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3AutoDepositUpdate");
	return obj ? static_cast<RA3AutoDepositUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3AutoDepositUpdate::RA3AutoDepositUpdate(Thing *thing, const ModuleData *moduleData) : UpdateModule(thing, moduleData)
{
	m_depositOnFrame = TheGameLogic->getFrame() + ra3AutoDepositIntervalFrames(getRA3AutoDepositUpdateModuleData());
	m_awardInitialCaptureBonus = FALSE;
	m_initialized = FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3AutoDepositUpdate::~RA3AutoDepositUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// 798380 -> 7982D0 (E1): who takes it waits a whole interval for its next deposit. The first to take it after its first one was due has the
/// bonus (transaction category 3), once
void RA3AutoDepositUpdate::awardInitialCaptureBonus(Player *player)
{
	if (!ownStepsOn())
	{
		awardInitialCaptureBonusOld(player);
		return;
	}
	const RA3AutoDepositUpdateModuleData *d = getRA3AutoDepositUpdateModuleData();
	m_depositOnFrame = TheGameLogic->getFrame() + ra3AutoDepositIntervalFrames(d);
	if (player == nullptr || !m_awardInitialCaptureBonus || d->m_initialCaptureBonus <= 0)
		return;
	const Int got = depositTo(player, d->m_initialCaptureBonus, 3);
	RA3InGameUI::addCashFloatingText(getObject(), got, player);		// (79835D, E1) what he got, not the data's
	m_awardInitialCaptureBonus = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 798390 (E1): every interval, whatever comes of it. The first time makes the capture bonus good. Then the money (7880A0; no object of the
/// data's has a ResourceCap): with OnlyWhenGarrisoned only while it looks GARRISONED; not a neutral one's; finished, or ACTIVE_WHEN_REPAIRING;
/// not a ruin. And its worth in experience, but for GiveNoXP
UpdateSleepTime RA3AutoDepositUpdate::update()
{
	if (!ownStepsOn())
		return updateOld();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_depositOnFrame)
		return UPDATE_SLEEP_NONE;
	if (!m_initialized)
		m_awardInitialCaptureBonus = m_initialized = TRUE;
	const RA3AutoDepositUpdateModuleData *d = getRA3AutoDepositUpdateModuleData();
	m_depositOnFrame = now + ra3AutoDepositIntervalFrames(d);

	const Object *us = getObject();
	const Drawable *draw = us->getDrawable();
	const ModelConditionFlags look = draw != nullptr ? draw->getModelConditionFlags() : ModelConditionFlags();
	if (d->m_onlyWhenGarrisoned && !look.test(MODELCONDITION_GARRISONED))
		return UPDATE_SLEEP_NONE;
	if (us->isNeutralControlled() || d->m_depositAmount <= 0)
		return UPDATE_SLEEP_NONE;
	if (!d->m_activeWhenRepairing && us->getConstructionPercent() != CONSTRUCTION_COMPLETE)
		return UPDATE_SLEEP_NONE;
	if (look.test(MODELCONDITION_RUBBLE) || look.test(MODELCONDITION_POST_RUBBLE) || look.test(MODELCONDITION_POST_COLLAPSE))
		return UPDATE_SLEEP_NONE;

	Player *owner = us->getControllingPlayer();
	if (cc3AutoDepositStepsOn())
	{
		// KW 1.02 0x00634EFE: fold PRODUCTION attribute modifiers (category 13) + UpgradeBonusScalar (with optional ObjectFilter)
		Real mult = 1.0f;
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(us))
			pool->fold(SageAttributeModifierPool::PRODUCTION, mult);
		if (d->m_cc3Upgrade.isNotEmpty() && owner != nullptr)
		{
			const RA3UpgradeTemplate *upg = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(d->m_cc3Upgrade.str()) : nullptr;
			if (upg != nullptr && RA3Player::of(owner)->hasRA3UpgradeComplete(upg) &&
			    (!d->m_hasCC3ObjectFilter || cc3OwnerHasFilterMatch(owner, d->m_cc3ObjectFilter)))
			{
				mult *= d->m_cc3UpgradeBonusScalar;
			}
		}
		const Int depositAmount = (Int)((double)d->m_depositAmount * (double)mult);
		Int got = depositAmount;
		if (d->m_isActualMoney && owner != nullptr &&
		    (owner->isPlayableSide() || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DEPOSIT_SIDE_OLD"))))
		{
			got = depositTo(owner, depositAmount, 4);
		}
		RA3ExperienceTracker *tracker = d->m_giveNoXP ? nullptr : RA3ObjectExtension::experienceTracker(us);
		if (tracker != nullptr && tracker->isAcceptingExperiencePoints())
			tracker->addExperiencePoints((Int)((Real)d->m_depositAmount * mult), TRUE);
		if (d->m_depositAmount > 0 && got > 0)
			RA3InGameUI::addCashFloatingText(us, got, owner);
		return UPDATE_SLEEP_NONE;
	}
	// (7880A0 -> 83BCF0, E1) a side nobody plays, the civilians', gets no money; the rest of it goes on. GGC_RA3_DEPOSIT_SIDE_OLD=1: it does, as before
	if (d->m_isActualMoney && (owner->isPlayableSide() || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DEPOSIT_SIDE_OLD"))))
		depositTo(owner, d->m_depositAmount, 4);
	RA3ExperienceTracker *tracker = d->m_giveNoXP ? nullptr : RA3ObjectExtension::experienceTracker(us);
	if (tracker != nullptr && tracker->isAcceptingExperiencePoints())
		tracker->addExperiencePoints(d->m_depositAmount, TRUE);
	RA3InGameUI::addCashFloatingText(us, d->m_depositAmount, owner);
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3AutoDepositUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/** 7984E0's three (its fourth, what is left of the ResourceCaps, nothing has). Version Info:
	* 2: whether the first deposit was due yet */
void RA3AutoDepositUpdate::xfer(Xfer *xfer)
{
	const XferVersion newest = 2;
	XferVersion version = newest;
	xfer->xferVersion(&version, newest);
	UpdateModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_depositOnFrame);
	xfer->xferBool(&m_awardInitialCaptureBonus);
	if (version >= 2)
		xfer->xferBool(&m_initialized);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoDepositUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// GGC_RA3_DEPOSIT_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3AutoDepositUpdateOld.inl"
