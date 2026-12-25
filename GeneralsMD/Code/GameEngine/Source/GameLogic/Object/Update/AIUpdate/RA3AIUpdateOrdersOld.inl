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

// RA3AIUpdateOrdersOld.inl -- the orders' old ways, which only a switch at 1 reaches (included by RA3AIUpdateOrders.cpp)

/// GGC_RA3_YIELD_OLD=1: a path out of its way for ten seconds
void RA3AIUpdateInterface::ra3OldMoveAway( Object *unit )
{
	const ObjectID id = unit->getID();
	if (m_stateMachine->aiStateTypeOf( m_stateMachine->getTemporaryState() ) == AI_MOVE_OUT_OF_THE_WAY && (m_moveOutOfWay1 == id || m_moveOutOfWay2 == id))
	{
		if (m_isBlocked)
			setIgnoreCollisionTime(LOGICFRAMES_PER_SECOND*2);
		return;
	}
	m_moveOutOfWay2 = m_moveOutOfWay1;
	m_moveOutOfWay1 = id;
	Object *before = TheGameLogic->findObjectByID(m_moveOutOfWay2);
	Path *pathBefore = before != nullptr && before->getAI() != nullptr ? before->getAI()->getPath() : nullptr;
	Path *unitPath = unit->getAI() != nullptr ? unit->getAI()->getPath() : nullptr;
	if (unitPath == nullptr)
		return;
	Path *newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, before, pathBefore);
	if (newPath == nullptr && !canPathThroughUnits())
	{
		setCanPathThroughUnits(TRUE);
		newPath = TheAI->pathfinder()->getMoveAwayFromPath(getObject(), unit, unitPath, before, pathBefore);
	}
	if (newPath == nullptr)
		return;
	destroyPath();
	m_path = newPath;
	wakeUpNow();
	m_stateMachine->setTemporaryState(AI_MOVE_OUT_OF_THE_WAY, 10*LOGICFRAMES_PER_SECOND);
	if (m_path != nullptr && !getObject()->isKindOf(KINDOF_NO_COLLIDE))
		TheAI->pathfinder()->moveAllies(getObject(), m_path);
}

/// GGC_RA3_ATTACKSET_AIM_OLD=1: the ATTACKING set while it attacks, and for the locomotor's ResubmergeDelay after its last shot
UpdateSleepTime RA3AIUpdateInterface::ra3OldAttackingSet()
{
	const Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (isAttacking())
	{
		if (m_curLocomotorSet != LOCOMOTORSET_ATTACKING)
			chooseLocomotorSet(LOCOMOTORSET_ATTACKING);
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_curLocomotorSet != LOCOMOTORSET_ATTACKING)
		return UPDATE_SLEEP_FOREVER;
	UnsignedInt lastShot = 0;
	for (Int i = 0; i < obj->getWeaponSlotCount(); ++i)
		if (const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
			lastShot = max(lastShot, w->getLastShotFrame());
	const UnsignedInt until = lastShot + getCurLocomotorResubmergeDelay();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now >= until)
	{
		chooseLocomotorSet(LOCOMOTORSET_NORMAL);
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(until - now);
}

/// GGC_RA3_TURRET_TIMER_OLD=1, GGC_RA3_MOOD_RESET_OLD=1, and Command & Conquer 3's: the first look ForceIdleFramesCount after it idles
void RA3AIUpdateInterface::ra3OldRestartLook()
{
	m_nextMoodCheckTime = TheGameLogic->getFrame() + TheAI->getAiData()->m_forceIdleFramesCount;
	m_randomlyOffsetMoodCheck = TRUE;
}
