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
// RA3SalvageCrateCollide.cpp -- 1:1 Red Alert 3 module for
// SalvageCrateCollide.xsd (retail 0x0077E2E0 / 0x006E6F80 / RAU 0x0078FE80).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/RA3SalvageCrateCollide.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/KindOf.h"
#include "Common/LogicSwitch.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
RA3SalvageCrateCollide::RA3SalvageCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3SalvageCrateCollide::~RA3SalvageCrateCollide()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3SalvageCrateCollide::isValidToExecute(const Object *other) const
{
	if (!RA3CrateCollide::isValidToExecute(other))
		return FALSE;

	const RA3SalvageCrateCollideModuleData *md = getRA3SalvageCrateCollideModuleData();
	if (md && !md->m_allowAIPickup && other->getControllingPlayer() && other->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN)
		return FALSE;

	if ((!md || !md->m_anyUnitPickup) && !other->getTemplate()->isKindOf(KINDOF_SALVAGER))
		return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SalvageCrateCollide::executeCrateBehavior(Object *other)
{
	const char *crateOld = GGC_LOGIC_ENV("GGC_RA3_CRATE_PARITY_OLD");
	if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(crateOld != nullptr && crateOld[0] == '1'))
	{
		const RA3SalvageCrateCollideModuleData *md = getRA3SalvageCrateCollideModuleData();
		const Real roll = GameLogicRandomValueReal(0.0f, 1.0f);
		if (roll < md->m_levelChance)
		{
			if (eligibleForLevel(other))
				doLevelGain(other);
		}
		else
		{
			doMoney(other);
			if (TheAudio != nullptr)
			{
				AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_crateMoney;
				soundToPlay.setObjectID(other->getID());
				TheAudio->addAudioEvent(&soundToPlay);
			}
		}
		if (other && other->getControllingPlayer())
			other->getControllingPlayer()->getAcademyStats()->recordSalvageCollected();
		return TRUE;
	}

	if (eligibleForLevel(other) && testLevelChance())
	{
		doLevelGain(other);
	}
	else
	{
		doMoney(other);
		if (TheAudio != nullptr)
		{
			AudioEventRTS soundToPlay = TheAudio->getMiscAudio()->m_crateMoney;
			soundToPlay.setObjectID(other->getID());
			TheAudio->addAudioEvent(&soundToPlay);
		}
	}

	if (other && other->getControllingPlayer())
		other->getControllingPlayer()->getAcademyStats()->recordSalvageCollected();

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SalvageCrateCollide::eligibleForLevel(Object *other) const
{
	if (other == nullptr || RA3ObjectExtension::experienceTracker(other) == nullptr)
		return FALSE;
	if (RA3ObjectExtension::experienceTracker(other)->getVeterancyLevel() == LEVEL_HEROIC)
		return FALSE;
	if (!RA3ObjectExtension::experienceTracker(other)->isTrainable())
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SalvageCrateCollide::testLevelChance() const
{
	const RA3SalvageCrateCollideModuleData *md = getRA3SalvageCrateCollideModuleData();
	if (md->m_levelChance == 1.0f)
		return TRUE;
	return GameLogicRandomValueReal(0, 1) < md->m_levelChance ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3SalvageCrateCollide::doLevelGain(Object *other)
{
	if (other && RA3ObjectExtension::experienceTracker(other))
		RA3ObjectExtension::experienceTracker(other)->gainExpForLevel(1);
}

//-------------------------------------------------------------------------------------------------
void RA3SalvageCrateCollide::doMoney(Object *other)
{
	const RA3SalvageCrateCollideModuleData *md = getRA3SalvageCrateCollideModuleData();
	const Int money = (md->m_minimumMoney != md->m_maximumMoney)
		? GameLogicRandomValue(md->m_minimumMoney, md->m_maximumMoney)
		: md->m_minimumMoney;

	if (money > 0 && other->getControllingPlayer() != nullptr)
	{
		other->getControllingPlayer()->getMoney()->deposit(money);
		other->getControllingPlayer()->getScoreKeeper()->addMoneyEarned(money);

		UnicodeString moneyString;
		moneyString.format(TheGameText->fetch("GUI:AddCash"), money);
		Coord3D pos;
		pos.set(*getObject()->getPosition());
		pos.z += 10.0f;
		const Color color = other->getControllingPlayer()->getPlayerColor() | GameMakeColor(0, 0, 0, 230);
		TheInGameUI->addFloatingText(moneyString, &pos, color);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SalvageCrateCollide::crc(Xfer *xfer)
{
	RA3CrateCollide::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3SalvageCrateCollide::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3CrateCollide::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3SalvageCrateCollide::loadPostProcess()
{
	RA3CrateCollide::loadPostProcess();
}
