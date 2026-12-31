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

// RA3RandomCrateCollideOld.inl -- what a crate did before 1.12's was read: Command & Conquer 3's, and Red Alert 3's
// with CSE_RA3_CRATE_PICKUP_OLD=1 (who may have it) or CSE_RA3_CRATE_EFFECT_OLD=1 (what it does).
// Included by RA3RandomCrateCollide.cpp.

#pragma once

//-------------------------------------------------------------------------------------------------
Bool RA3RandomCrateCollide::isValidToExecuteOld(const Object *other) const
{
	if (!RA3CrateCollide::isValidToExecute(other))
		return FALSE;
	const RA3RandomCrateCollideModuleData *d = getRA3RandomCrateCollideModuleData();
	if (!d->m_allowAIPickup && other->getControllingPlayer() && other->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN)
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3RandomCrateCollide::executeCrateBehaviorOld(Object *other)
{
	const RA3RandomCrateCollideModuleData *d = getRA3RandomCrateCollideModuleData();
	const char *crateOld = CSE_LOGIC_ENV("CSE_RA3_CRATE_PARITY_OLD");
	const Bool ra3Crate = TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(crateOld != nullptr && crateOld[0] == '1');
	const Real chances[7] = {
		d->m_attrChance, d->m_unitChance, d->m_bombChance, d->m_healChance,
		d->m_moneyChance, d->m_shroudChance, d->m_vetChance
	};
	Real total = 0.0f;
	for (int i = 0; i < 7; ++i)
		total += std::max(0.0f, chances[i]);
	int chosen = ra3Crate ? 1 : 4; // 7B20C0: default UnitCrate (1) when all weights are 0; old: MoneyCrate (4)
	if (total > 0.0f)
	{
		Real roll = GameLogicRandomValueReal(0.0f, total);
		for (int i = 0; i < 7; ++i)
		{
			roll -= std::max(0.0f, chances[i]);
			if (ra3Crate ? (roll < 0.0f) : (roll <= 0.0f))
			{
				chosen = i;
				break;
			}
		}
	}
	if (chosen >= 0 && (size_t)chosen < d->m_randomTemplates.size())
	{
		if (const ThingTemplate *tmpl = TheThingFactory->findTemplate(d->m_randomTemplates[chosen]))
		{
			Team *spawnTeam = (ra3Crate && other && other->getControllingPlayer())
				? other->getControllingPlayer()->getDefaultTeam()
				: getObject()->getTeam();
			if (Object *spawned = TheThingFactory->newObject(tmpl, spawnTeam))
			{
				spawned->setPosition(getObject()->getPosition());
				if (ra3Crate)
				{
					for (BehaviorModule **m = spawned->getBehaviorModules(); m && *m; ++m)
					{
						if (CollideModuleInterface *cm = (*m)->getCollide())
						{
							if (RA3CrateCollide *cc = dynamic_cast<RA3CrateCollide *>(*m))
							{
								cc->executeDirect(other);
								break;
							}
							(void)cm;
						}
					}
					TheGameLogic->destroyObject(spawned);
				}
				else
				{
					spawned->onCollide(other, getObject()->getPosition(), nullptr);
				}
			}
		}
	}
	return TRUE;
}
