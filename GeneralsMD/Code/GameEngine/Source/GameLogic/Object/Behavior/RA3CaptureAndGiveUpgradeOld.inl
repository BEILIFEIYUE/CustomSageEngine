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

// RA3CaptureAndGiveUpgradeOld.inl -- RA3CaptureAndGiveUpgrade before its steps were Red Alert 3's own (GGC_RA3_UNIFY_STEPS_OLD=1), and Command & Conquer 3's and
// Kane's Wrath's. Part of RA3CaptureAndGiveUpgrade.cpp; to go with the switch

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgrade::recount(const Object *gone) const
{
	const RA3CaptureAndGiveUpgradeModuleData *d = getRA3CaptureAndGiveUpgradeModuleData();
	if (!ThePlayerList || !TheGameLogic || !TheRA3UpgradeCenter || d->m_grants.empty())
		return;
	const ThingTemplate *kind = getObject()->getTemplate();
	const Int players = ThePlayerList->getPlayerCount();
	// the buildings of this kind each player has (built, alive, not the one that is going)
	std::vector<Int> own(players, 0);
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o == gone || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !o->getTemplate()->isEquivalentTo(kind))
			continue;
		const Player *p = o->getControllingPlayer();
		if (p && p->getPlayerIndex() >= 0 && p->getPlayerIndex() < players)
			++own[p->getPlayerIndex()];
	}
	for (Int i = 0; i < players; ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || !p->isPlayableSide())
			continue;
		Int total = own[i];
		if (d->m_allies)
			for (Int j = 0; j < players; ++j)
			{
				const Player *q = ThePlayerList->getNthPlayer(j);
				if (j != i && q && q->isPlayableSide() && p->getRelationship(q->getDefaultTeam()) == ALLIES &&
				    q->getRelationship(p->getDefaultTeam()) == ALLIES)
					total += own[j];
			}
		for (const RA3CaptureAndGiveUpgradeModuleData::Grant &g : d->m_grants)
		{
			const RA3UpgradeTemplate *up = TheRA3UpgradeCenter->findUpgrade(g.upgrade);
			if (!up || up->getUpgradeType() != RA3_UPGRADE_TYPE_PLAYER)
				continue;
			const Bool want = total >= g.count;
			const Bool has = RA3Player::of(p)->hasRA3UpgradeComplete(up);
			if (want && !has)
				RA3Player::of(p)->addRA3Upgrade(up, RA3_UPGRADE_STATUS_COMPLETE);
			else if (!want && has)
				RA3Player::of(p)->removeRA3Upgrade(up);
		}
	}
}
