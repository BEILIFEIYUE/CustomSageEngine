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

// RA3StructureSellUpdateOld.inl -- RA3StructureSellUpdate before its steps were Red Alert 3's own (CSE_RA3_SELL_STEPS_OLD=1), and Command & Conquer 3's and
// Kane's Wrath's. Part of RA3StructureSellUpdate.cpp; to go with the switch

//-------------------------------------------------------------------------------------------------
static Bool ra3RefundHealthPay( Object *obj )
{
	if (!ra3RefundHealthOn())
		return FALSE;
	Player *player = obj->getControllingPlayer();
	if (player == nullptr)
		return TRUE;
	// the base as update's: its refund value, else the SellPercentage of its cost; the data's RefundValue under rules 4 (M-08)
	const Real recordedCost = RA3ObjectExtension::purchasePriceOn() ? RA3ObjectExtension::purchasePrice(obj) : (Real)obj->getTemplate()->calcCostToBuild(player);
	UnsignedInt base = obj->getTemplate()->getRefundValue() != 0 ? obj->getTemplate()->getRefundValue() :
	                 REAL_TO_UNSIGNEDINT(recordedCost * SageUnitAISettings::get().m_sellPercentage);
	if (RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue() != 0 && ra3RefundValueNew())
		base = RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue();
	Real share = 1.0f;
	if (const BodyModuleInterface *body = obj->getBodyModule())
		if (body->getMaxHealth() > 0.0f)
			share = body->getHealth() / body->getMaxHealth();
	const UnsignedInt refund = REAL_TO_UNSIGNEDINT((Real)base * share);
	player->getMoney()->deposit(refund, TRUE, FALSE);
	// CustomSageEngine (Soviet Playtest-20 S20b: retail 0x0054E400 -> 0x007524C0 -> 0x0086A630 "+$%d" floating callout on structure sell)
	if (refund > 0 && TheInGameUI)
		RA3InGameUI::addCashFloatingText(obj, (Int)refund, player);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3StructureSellUpdate::beginOld()
{
	if (m_doneFrame != 0)
		return FALSE;
	const RA3StructureSellUpdateModuleData *d = getRA3StructureSellUpdateModuleData();
	Object *obj = getObject();
	CC3KWBodyFilterExtensions::onCaptureTargetInvalidated(obj);
	const UnsignedInt sellTime = RA3StructureUnpackUpdate::truncTime(d->m_sellTime, d->m_sellTimeR4);	// (S-A3)
	m_doneFrame = TheGameLogic->getFrame() + (sellTime > 0 ? sellTime : 1);
	// (R6.9 (3)) the announcer: sold (its EvaEventArray)
	if (TheEva)
		RA3Eva::get()->playRA3Of(getObject()->getTemplate(), "soldOwner", getObject()->getControllingPlayer());
	const Int bit = d->m_activeCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_activeCondition.str());
	if (bit >= 0)
		obj->setModelConditionState((ModelConditionFlagType)bit);
	// (what a yard was building: its money back now; a repair stops)
	if (RA3ConstructionQueue *cq = RA3ConstructionQueue::of(obj))
		cq->cancelAll();
	// CustomSageEngine (rules 4, G2-6) the money now, by its health (ra3RefundHealthPay; CSE_RA3_REFUND_HEALTH_OLD=1: at the end, as before)
	ra3RefundHealthPay(obj);
	setWakeFrame(obj, UPDATE_SLEEP(m_doneFrame - TheGameLogic->getFrame()));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3StructureSellUpdate::updateOld()
{
	if (m_doneFrame == 0)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_doneFrame)
		return UPDATE_SLEEP(m_doneFrame - now);
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (as BuildAssistant gives back a sold building's money: its refund value, else the SellPercentage of its cost)
	// (rules 4, G2-6) not when it was paid at the order (begin: ra3RefundHealthPay)
	if (Player *player = ra3RefundHealthOn() ? nullptr : obj->getControllingPlayer())
	{
		const Real recordedCost = RA3ObjectExtension::purchasePriceOn() ? RA3ObjectExtension::purchasePrice(obj) : (Real)obj->getTemplate()->calcCostToBuild(player);
		UnsignedInt refund = obj->getTemplate()->getRefundValue() != 0 ? obj->getTemplate()->getRefundValue() :
		                     REAL_TO_UNSIGNEDINT(recordedCost * SageUnitAISettings::get().m_sellPercentage);
		// (XSD fixes package 1, M-08) the data's RefundValue, under rules 4
		if (RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue() != 0 && ra3RefundValueNew())
			refund = RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue();
		player->getMoney()->deposit(refund, TRUE, FALSE);
		if (refund > 0 && TheInGameUI)
			RA3InGameUI::addCashFloatingText(obj, (Int)refund, player);
	}
	if (ProductionUpdateInterface *pui = obj->getProductionUpdateInterface())
		pui->cancelAndRefundAllProduction();
	// (Red Alert 3 ends a sale as a death of its own, SUICIDED: the building's "suicide" CreateObjectDie lets out an
	// infantryman -- the construction yard an engineer --, its BuildingDestruction does not happen)
	obj->kill(DAMAGE_UNRESISTABLE, DEATH_SUICIDED);
	// (V3 of the comparison with the original) and then it is gone: nothing of a sold building stays. It stayed dead in
	// the world, drawn as its RUBBLE state -- on the water the packed crate, floating there for good (the original's
	// test2: the naval yard's crate gone 32 frames after the order, ours never). CSE_RA3_SOLDRUBBLE=1: as before
	const Bool soldRubble = CSE_LOGIC_ENV("CSE_RA3_SOLDRUBBLE") && CSE_LOGIC_ENV("CSE_RA3_SOLDRUBBLE")[0] == '1';
	if (!soldRubble)
		TheGameLogic->destroyObject(obj);
	return UPDATE_SLEEP_FOREVER;
}
