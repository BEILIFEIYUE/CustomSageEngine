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

// RA3AutoDepositUpdateOld.inl -- RA3AutoDepositUpdate before its steps were Red Alert 3's own (GGC_RA3_DEPOSIT_STEPS_OLD=1), and Command & Conquer 3's
// and Kane's Wrath's. Part of RA3AutoDepositUpdate.cpp; to go with the switch

//-------------------------------------------------------------------------------------------------
void RA3AutoDepositUpdate::awardInitialCaptureBonusOld(Player *player)
{
	const RA3AutoDepositUpdateModuleData *d = getRA3AutoDepositUpdateModuleData();
	m_depositOnFrame = TheGameLogic->getFrame() + ra3AutoDepositIntervalFrames(d);
	if (!player || !m_awardInitialCaptureBonus || d->m_initialCaptureBonus <= 0)
		return;

	player->getMoney()->deposit(d->m_initialCaptureBonus);
	player->getScoreKeeper()->addMoneyEarned(d->m_initialCaptureBonus);

	if (d->m_initialCaptureBonus > 0)
	{
		UnicodeString moneyString;
		moneyString.format(TheGameText->fetch("GUI:AddCash"), d->m_initialCaptureBonus);
		Coord3D pos;
		pos.set(*getObject()->getPosition());
		pos.z += 10.0f;
		Color color = player->getPlayerColor() | GameMakeColor(0, 0, 0, 230);
		TheInGameUI->addFloatingText(moneyString, &pos, color);
	}

	m_awardInitialCaptureBonus = FALSE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3AutoDepositUpdate::updateOld()
{
	const RA3AutoDepositUpdateModuleData *modData = getRA3AutoDepositUpdateModuleData();
	const Bool ra3Parity = ra3AutoDepositParityOn();
	if (!ra3Parity && modData->m_onlyWhenGarrisoned)
		return UPDATE_SLEEP_NONE;

	if (TheGameLogic->getFrame() >= m_depositOnFrame)
	{
		if (!m_initialized)
		{
			m_awardInitialCaptureBonus = TRUE;
			m_initialized = TRUE;
		}
		m_depositOnFrame = TheGameLogic->getFrame() + ra3AutoDepositIntervalFrames(modData);

		Object *us = getObject();
		if (ra3Parity)
		{
			const Drawable *draw = us->getDrawable();
			if (modData->m_onlyWhenGarrisoned && (draw == nullptr || !draw->getModelConditionFlags().test(MODELCONDITION_GARRISONED)))
				return UPDATE_SLEEP_NONE;
			if (!modData->m_activeWhenRepairing && us->testStatus(OBJECT_STATUS_UNDERGOING_REPAIR))
				return UPDATE_SLEEP_NONE;
			if (draw != nullptr && (draw->getModelConditionFlags().test(MODELCONDITION_RUBBLE) || draw->getModelConditionFlags().test(MODELCONDITION_POST_COLLAPSE)))
				return UPDATE_SLEEP_NONE;
		}

		if (us->isNeutralControlled() || modData->m_depositAmount <= 0)
			return UPDATE_SLEEP_NONE;

		if (us->getConstructionPercent() != CONSTRUCTION_COMPLETE)
			return UPDATE_SLEEP_NONE;

		Int moneyAmount = modData->m_depositAmount + getUpgradedSupplyBoost();

		if (modData->m_isActualMoney)
		{
			RA3Player::of(us->getControllingPlayer())->depositRA3Category(moneyAmount, 4);
			us->getControllingPlayer()->getScoreKeeper()->addMoneyEarned(modData->m_depositAmount);
		}
		if (ra3Parity && !modData->m_giveNoXP)
		{
			RA3ExperienceTracker *xp = RA3ObjectExtension::experienceTracker(us);
			if (xp != nullptr && xp->isAcceptingExperiencePoints())
				xp->addExperiencePoints(modData->m_depositAmount, TRUE);
		}

		if (moneyAmount > 0 && getObject()->isLogicallyVisible())
		{
			const Object *owner = getObject();
			if (owner)
			{
				UnicodeString moneyString;
				moneyString.format(TheGameText->fetch("GUI:AddCash"), moneyAmount);
				Coord3D pos;
				pos.set(*getObject()->getPosition());
				pos.z += 10.0f;

				if (owner->isKindOf(KINDOF_STRUCTURE))
				{
					Real width = owner->getGeometryInfo().getMajorRadius() * 0.3f;
					Real depth = owner->getGeometryInfo().getMinorRadius() * 0.3f;
					pos.x += GameClientRandomValue(-width, width);
					pos.y += GameClientRandomValue(-depth, depth);
				}

				Color color = getObject()->getControllingPlayer()->getPlayerColor() | GameMakeColor(0, 0, 0, 230);
				TheInGameUI->addFloatingText(moneyString, &pos, color);
			}
		}
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
Int RA3AutoDepositUpdate::getUpgradedSupplyBoost() const
{
	Player *player = getObject()->getControllingPlayer();
	if (!player)
		return 0;

	const RA3AutoDepositUpdateModuleData *d = getRA3AutoDepositUpdateModuleData();
	for (std::list<upgradePair>::const_iterator it = d->m_upgradeBoost.begin(); it != d->m_upgradeBoost.end(); ++it)
	{
		const RA3UpgradeTemplate *upgradeTemplate = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(it->type.c_str()) : nullptr;
		if (upgradeTemplate && RA3Player::of(player)->hasRA3UpgradeComplete(upgradeTemplate))
			return it->amount;
	}

	return 0;
}
