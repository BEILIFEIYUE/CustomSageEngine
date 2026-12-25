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
// SalvageCrateCollide.xsd (1.12: vtable C40738).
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

#include "RA3SalvageCrateCollideOld.inl"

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
/// (6E6F40, E2: IDA has no function there) as any crate, and it thinks and is not IMMOBILE. AllowAIPickup is asked later, by 77E2E0
Bool RA3SalvageCrateCollide::isValidToExecute(const Object *other) const
{
	if (!ownPickup())
		return isValidToExecuteOld(other);
	return RA3CrateCollide::isValidToExecute(other) && other->getAIUpdateInterface() != nullptr && !other->isKindOf(KINDOF_IMMOBILE);
}

//-------------------------------------------------------------------------------------------------
/// (77E2E0, E1) not for a computer's unless AllowAIPickup; then one draw: under LevelUpChance the collector's next rank, else money.
/// 1.12 chooses no other way (PorterChance, BannerChance, LevelUpRadius, ResourceChance and Upgrade are read by nobody that gets
/// there); no sound of its own
Bool RA3SalvageCrateCollide::executeCrateBehavior(Object *other)
{
	if (!ownEffect())
		return executeCrateBehaviorOld(other);

	const RA3SalvageCrateCollideModuleData *d = getRA3SalvageCrateCollideModuleData();
	const Player *player = other->getControllingPlayer();
	if (!d->m_allowAIPickup && player != nullptr && player->getPlayerType() == PLAYER_COMPUTER)
		return FALSE;

	if (GameLogicRandomValueReal(0.0f, 1.0f) < d->m_levelChance)
	{
		if (RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker(other))
			tracker->gainExpForLevel(1, FALSE);
	}
	else
	{
		doMoney(other);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (6E6F80, E1) by chance between MinimumResource and MaximumResource, no draw when they are the same; to the collector's player,
/// counted as earned, and told to the display (86A780: ours is Generals' floating text)
void RA3SalvageCrateCollide::doMoney(Object *other)
{
	const RA3SalvageCrateCollideModuleData *d = getRA3SalvageCrateCollideModuleData();
	Int money = d->m_minimumMoney;
	if (money != d->m_maximumMoney)
		money = GameLogicRandomValue(money, d->m_maximumMoney);
	Player *player = other->getControllingPlayer();
	if (money <= 0 || player == nullptr)
		return;

	player->getMoney()->deposit(money);
	player->getScoreKeeper()->addMoneyEarned(money);

	UnicodeString text;
	text.format(TheGameText->fetch("GUI:AddCash"), money);
	Coord3D above = *getObject()->getPosition();
	above.z += 10.0f;
	TheInGameUI->addFloatingText(text, &above, player->getPlayerColor() | GameMakeColor(0, 0, 0, 230));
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
