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

// RA3AIPowersOld.inl -- what GGC_RA3_AI_RED_ALERT_OLD=1 brings back: a red alert called at once, its units sent to hunt later. Included at the
// end of RA3AIPowers.cpp

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::updateRedAlertOld()
{
	if (m_campaignMode && RA3AI::campaignSkirmishAINew())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const RA3AI::Personality &p = *m_personality;
	look();
	if (m_redAlertFrame == 0)
	{
		if (!m_openingDone || RA3Player::of(m_player)->isRA3RedAlert())
			return;
		// weak, no income, (almost) nothing to make anything with
		RA3AI::Heuristic all;
		const Real mine = power(TRUE, all), theirs = power(FALSE, all);
		const Real advantage = theirs > 0.0f ? mine / theirs : 1.0e9f;
		const Real income = static_cast<Real>(m_player->getMoney()->getCashPerMinute());
		// (its factories, construction yards, and its MCVs: yards to be)
		const ThingTemplate *yard = m_army ? RA3AI::unpacksOf(m_army->mcv).building : nullptr;
		Int production = 0;
		for (const Seen &s : m_seen)
		{
			if (s.relation != 8)
				continue;
			Object *o = s.obj;
			if (o->isKindOf(KINDOF_STRUCTURE) ? !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
			                                    (o->isKindOf(KINDOF_FS_FACTORY) || RA3ConstructionQueue::of(o) ||
			                                     o->getProductionUpdateInterface())
			                                  : yard && RA3AI::same(RA3AI::unpacksOf(o->getTemplate()).building, yard))
				++production;
		}
		if (advantage >= p.view.real("RedAlertPowerAdvantage", 0.5f) || income >= p.view.real("RedAlertIncome", 50.0f) ||
		    production >= p.view.integer("RedAlertProductionBuildings", 2))
			return;
		RA3Player::of(m_player)->activateRA3RedAlert();
		if (!RA3Player::of(m_player)->isRA3RedAlert())
			return;
		m_redAlertFrame = now;
		if (reportFrames())
			say("%s: red alert (strength %.2f of the enemies', income %.0f a minute, %d production buildings)", nameOf(m_player),
			    advantage, income, production);
		return;
	}
	// RedAlertAttackTime on: everything goes for the enemy
	if (now < m_redAlertFrame + static_cast<UnsignedInt>(p.view.real("RedAlertAttackTime", 15.0f) * LOGICFRAMES_PER_SECOND))
		return;
	Int sent = 0;
	for (Object *u : m_mine)
	{
		AIUpdateInterface *ai = u->getAI();
		if (!ai || !u->isKindOf(KINDOF_CAN_ATTACK) || u->isKindOf(KINDOF_HARVESTER) || u->getContainedBy() || !ai->isIdle() ||
		    RA3AI::unpacksOf(u->getTemplate()).building)
			continue;
		RA3Orders::aiHuntOld(ai, RA3Orders::ORIGIN_AI_PLAYER, CMD_FROM_AI);
		++sent;
	}
	if (sent && reportFrames())
		say("%s: red alert: %d units go for the enemy", nameOf(m_player), sent);
}
