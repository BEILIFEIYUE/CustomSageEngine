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

// RA3ConstructionQueueOld.inl -- the yard's step as it was before 12-25

//-------------------------------------------------------------------------------------------------
void RA3ConstructionQueue::ra3StepQueuesOld()
{
	m_ra3StepFrame = TheGameLogic->getFrame();
	Player *player = getObject()->getControllingPlayer();
	if (!player)
		return;
	Money *money = player->getMoney();
	for (Int i = 0; i < m_slotCount; ++i)
	{
		Slot &s = m_slots[i];
		if (!s.what)
			continue;
		if (s.ra3Placed != INVALID_ID)
		{
			ra3StepPlaced(s, player);
			continue;
		}
		if (s.held || s.progress >= 1.0f)
			continue;
		const Int frames = s.what->calcTimeToBuild(player);
		Real next = s.ra3P + (frames <= 0 ? 100.0f : 100.0f / INT_TO_REAL(frames));
		if (next >= 100.0f)
			next = 100.0f;
		if (!(frames <= 0 && ra3YardUnpackOn()))
		{
			const Int due = ra3Due(s.ra3Cost, next);
			if ((Int)s.ra3Paid < due)
			{
				const UnsignedInt need = (UnsignedInt)due - s.ra3Paid;
				if (money->countMoney() < need)
					continue;
				money->withdraw(need, FALSE);
				RA3AIPlayer::notePayment(player, s.what, FALSE, need);
				s.ra3Paid += need;
			}
		}
		s.ra3P = next;
		s.progress = next / 100.0f;
		if (s.progress >= 1.0f)
		{
			s.progress = 1.0f;
			const char *evaOld = CSE_LOGIC_ENV("CSE_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
			const Bool deferOnSiteComplete = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!(evaOld != nullptr && evaOld[0] == '1') && (frames <= 0 && ra3YardUnpackOn());
			if (TheEva && !deferOnSiteComplete)
				RA3Eva::get()->playRA3Of(s.what, "productionComplete", player);
			tellFinished(s);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ConstructionQueue::ra3StepPlacedOld(Slot &s, Player *player)
{
	Object *b = TheGameLogic->findObjectByID(s.ra3Placed);
	if (!b || b->isEffectivelyDead() || b->testStatus(OBJECT_STATUS_SOLD))
	{
		leave(s);
		refreshConstructing();
		return;
	}
	RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b);
	Real p = (u ? u->ra3Fraction() : 1.0f) * 100.0f;
	if (p <= 0.0f)
		p = 0.0f;
	if (p >= 100.0f)
		p = 100.0f;
	const Bool aau = ra3ActivateAfterUnpack(b->getTemplate());
	const Int due = ra3Due(s.ra3Cost, p);
	if ((Int)s.ra3Paid < due)
	{
		const UnsignedInt need = (UnsignedInt)due - s.ra3Paid;
		Money *money = player->getMoney();
		if (money->countMoney() < need)
		{
			s.ra3Gate = 0;
			if (aau && u && !u->ra3YardPaused())
			{
				if (RA3WallPiece::wallBuilderConnectOn())
					if (RA3WallPiece *wp = RA3WallPiece::of(b))
						wp->pauseSpawnedSegments();
				u->ra3YardPause();
			}
			return;
		}
		money->withdraw(need, FALSE);
		RA3AIPlayer::notePayment(player, s.what, FALSE, need);
		s.ra3Paid += need;
	}
	s.ra3P = p;
	s.progress = p / 100.0f;
	if (aau && u && u->ra3YardPaused() && s.ra3Gate == 0)
	{
		if (RA3WallPiece::wallBuilderConnectOn())
			if (RA3WallPiece *wp = RA3WallPiece::of(b))
				wp->resumeSpawnedSegments();
		u->ra3YardResume();
		s.ra3Gate = s.ra3Entry;
	}
	if (p >= 100.0f)
	{
		const char *evaOld = CSE_LOGIC_ENV("CSE_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
		if (TheEva && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(evaOld != nullptr && evaOld[0] == '1') && RA3WallPiece::of(b) == nullptr)
			RA3Eva::get()->playRA3Of(b->getTemplate(), "productionComplete", player);
		tellFinished(s);
		leave(s);
		refreshConstructing();
	}
}
