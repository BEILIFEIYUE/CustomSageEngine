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

// RA3AIPowersOld.inl -- what CSE_RA3_AI_RED_ALERT_OLD=1 brings back: a red alert called at once, its units sent to hunt later; and
// CSE_RA3_AI_PLAYER_POWERS_OLD=1: the player's powers by what is in the spell book and the buildings. Included at the end of RA3AIPowers.cpp

/// (E259 12-14, round 51 made it the original's, comment only: R51-53 = R51D-29, E2: 882FF0 sets +0x28 = (int64)(G x 15 x 6.0) = 90 and
/// +0x2C its making frame, 87FDD0 counts +0x28 down by the time gone at each beat, 8A5B10 drops the record once it is spent: our
/// now - made > 90, beat for beat; E1 -> E2)
/// (rules 4, E149 12-05, spec E; 896F50, E1) the first of the player's living objects of that template (the registry's set 48,
/// AI_NEEDS_PLAYER_POWER_UPDATE, whose template is the record's UpdateObject; STAND-IN: the object list's order, one another record
/// holds not left out, E0); INVALID_ID: none
ObjectID updatableObjectOf(const Player *p, const ThingTemplate *t)
{
	if (p == nullptr || t == nullptr)
		return INVALID_ID;
	for (Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
		if (o->getControllingPlayer() == p && !o->isEffectivelyDead() && RA3AI::same(o->getTemplate(), t))
			return o->getID();
	return INVALID_ID;
}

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

/** CustomSageEngine (rules 4, E132 12-01, STP-19 / STP-21, R44B-4 / R44B-11: r44_result_B 2-(c) / (i), E1; CSE_RA3_AI_PLAYERPOWER_SPOT_OLD)
	* where a player's power goes, as the original's computer chooses (it looks at no fog: the targets its units fight, its own
	* units, or every enemy not stealthed out of sight). R = the larger of its radius (83C7B0), its weapon's damage radius and
	* SearchRadius. The registry's sets by the layout's RegisteredObjectSetId order (E2): 13 UNITS, 15 UNITS_AND_STRUCTURES, 10
	* STRUCTURES, 4 ORE_MINES. A candidate is taken only when it passes the minimums, then the strictly largest (STAND-IN: the order of
	* those tests E0); the first on a tie:
	*   PLAYER_AOE_DEBUFF (898930): its units whose team's micromanager is in COMBAT and that attack something (their victim, else
	*     the target their team gave them): that target's place, the most enemies within R (TargetObjectInclude / Exclude), at least
	*     MinTargetsHit;
	*   PLAYER_AOE_ATTACK (898220), the magnetic satellite (898BF0: STAND-IN the same): every enemy not stealthed out of sight (7185B0,
	*     STAND-IN without "fired lately") nor faster than MaxTargetSpeed (one at an object: the per-unit check takes it, STAND-IN for
	*     4D8D60): the cost of the enemies within R (RequireKillTargets: only those its weapon would kill, not faster), at least
	*     MinKillValue and MinTargetsHit of them;
	*   PLAYER_AOE_BUFF (8986C0): its units whose team is in COMBAT with MinEnemiesNearby hostile targets: the most of its units within
	*     its radius, at least MinTargetsHit;
	*   PLAYER_AOE_SHROUD_CLEAR (8B9630 / 8ADC90 / 899060): the enemy it goes for first's structures (none: the ore mines) it does not
	*     see, not stealthed: at least two; three: Rand_rangeInt(1, 2) = k, the pair (k - 1, k); more: sorted (STAND-IN: by the distance
	*     from its base, 891390 E0), Rand_rangeInt(0, n - 2) = k, the pair (k, k + 1) (logic random); the pair's first (STAND-IN: the
	*     logic takes one point)
	*   CustomSageEngine (rules 4, E198 12-07, the AI small package 8a): CSE_RA3_AI_MAGSAT_OLD unset: the magnetic satellite as 898BF0 itself
	*     (its own branch below: no kill test, SearchRadius, MinKillValue, the costliest in the circle); CSE_RA3_AI_PAIR_SHUFFLE_OLD
	*     unset: four or more places shuffled (891390), not sorted
	*   CustomSageEngine (rules 4, E259 12-14, the fourth cycle's no. 9): CSE_RA3_AI_PAIR_ORDER_OLD unset: the sweep's places every target player's
	*     (AIEnemyManager's table from its end: ra3EnemyTable), each one's by their object ID up (8ADC90, R51-01)
	* Not PLAYER_POSITION_SWAP (as before). */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::aimPowerR4( const RA3AI::AbilityDef &a, const Object *source, Coord3D &at, Object *&target, Real &value,
							  Coord3D *second )
{
	target = nullptr;
	value = 0.0f;
	const Real weaponR = a.weapon != nullptr ? std::max(a.weapon->getPrimaryDamageRadius(WeaponBonus()),
														 a.weapon->getSecondaryDamageRadius(WeaponBonus())) : 0.0f;
	const Real R = std::max(std::max(a.powerRadius, weaponR), a.searchRadius);
	auto cost = [](const Object *o) { return static_cast<Real>(RA3ObjectResourceInfo::of(o->getTemplate()).getBuildCost()); };
	// its units' teams: the micromanager's state, the target it gave the unit, its hostile targets
	struct UnitTeam
	{
		Int state;
		ObjectID assigned;
		Int hostiles;
	};
	std::map<ObjectID, UnitTeam> teams;
	for (const Operation &op : m_ops)
		for (const Team &t : op.teams)
			for (ObjectID id : t.members)
			{
				auto as = t.micro.assigned.find(id);
				teams[id] = {t.micro.state, as != t.micro.assigned.end() ? as->second.target : INVALID_ID,
							 static_cast<Int>(t.micro.hostileIds.size())};
			}
	switch (a.use)
	{
		case RA3AI::PU_PLAYER_AOE_DEBUFF:
		{
			Object *best = nullptr;
			Int bestN = 0;
			for (Object *u : m_mine)
			{
				auto it = teams.find(u->getID());
				if (it == teams.end() || it->second.state != 2)
					continue;
				Object *t = u->getAI() != nullptr ? u->getAI()->getCurrentVictim() : nullptr;
				if (t == nullptr && it->second.assigned != INVALID_ID)
					t = TheGameLogic->findObjectByID(it->second.assigned);
				if (t == nullptr || t->isEffectivelyDead())
					continue;
				Int n = 0;
				for (const Seen *s : m_foes)
					if (!s->obj->isEffectivelyDead() && s->obj->getContainedBy() == nullptr && kindsAllow(a, s->obj) &&
						dist3(*s->obj->getPosition(), *t->getPosition()) <= R * R)
						++n;
				if (n >= a.minTargetsHit && n > bestN)
				{
					best = t;
					bestN = n;
				}
			}
			if (best == nullptr)
				return FALSE;
			target = best;
			at = *best->getPosition();
			value = static_cast<Real>(bestN);
			return TRUE;
		}
		case RA3AI::PU_PLAYER_AOE_ATTACK:
		case RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE:
		{
			// CustomSageEngine (rules 4, E198 12-07, the AI small package 8a of the 12-07 order; R47B-30 = r47_result_B (cont. 2) 11-6: 898BF0
			// (8B91D0's), E1, round 27; the AISpecialPowerInfo layout (+116 MinKillValue, +140 SearchRadius, +160 SpecialPowerWeapon),
			// E2; 4D8D60, E1, round 47; CSE_RA3_AI_MAGSAT_OLD) the magnetic satellite as the original's computer aims it. 898BF0 has no
			// "would its weapon kill it" (ours has none either: its weapon has no nugget and is not in our weapon store, so the
			// branch below had no kill test to make). 898BF0 asks for its SpecialPowerWeapon (+160): the data's three ranks have it (E2);
			// not asked here (STAND-IN: AbilityDef's weapon is null for it). What changes: a candidate is an enemy (C1CBCC) it sees
			// (C202E4: hiddenFromUs, STAND-IN as above), not inside another (STAND-IN as above), of TargetObjectInclude / Exclude
			// (546490; before: any enemy, a Peacekeeper too, e198ca2), the command
			// allowed (4D8D60: at an object 838500, STAND-IN the per-unit object check; at a place 838460: the per-unit place check at
			// its place). Round it within SearchRadius (9977E0; 3D, STAND-IN as 898220's) the cost (7DF7E0: STAND-IN the build cost,
			// the player's cost modifiers not applied, as 898220's) of those passing the same filters, the candidate too; the strictly
			// largest sum at least MinKillValue (898BF0's own test: no MinTargetsHit, no MaxTargetSpeed); the target is the costliest
			// in that circle (strictly costlier than the candidate, else the candidate; on a tie the first: STAND-IN our list's order
			// for 9977E0's). STAND-IN: its beam is not steered after it comes down (AIP4: 8A5AA0 / 8A58D0 / 532, E0, round 49), as
			// before. CSE_RA3_AI_MAGSAT_OLD=1: as before (as PLAYER_AOE_ATTACK below: any enemy the centre, R the largest radius, the
			// target the centre)
			if (a.use == RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE && magsatNew())
			{
				// CustomSageEngine (rules 4, E220 12-08, 10'-e WEAPON_NONUGGET) 898BF0 asks for its SpecialPowerWeapon (+160) first: none, not used (the
				// data's three ranks have it, E2: imported now, RA3Game::prepareMap; the substitute above gone). =1: not asked, as before
				if (weaponNonuggetNew() && a.weapon == nullptr)
					return FALSE;
				auto passes = [&a, this](const Object *o)
				{
					return !o->isEffectivelyDead() && o->getContainedBy() == nullptr && !hiddenFromUs(o, m_player) && kindsAllow(a, o);
				};
				const Real r = a.searchRadius;
				Object *best = nullptr;
				Real bestV = 0.0f;
				for (const Seen *s : m_foes)
				{
					Object *o = s->obj;
					if (!passes(o))
						continue;
					const char *why = nullptr;
					if (a.atObject ? !RA3SpecialPowerModule::ra3TargetValid(source, a.power, nullptr, o, &why)
								   : a.atPosition && !RA3SpecialPowerModule::ra3TargetValid(source, a.power, o->getPosition(), nullptr, &why))
						continue;
					Object *costliest = o;
					Real top = cost(o);
					Real v = 0.0f;
					for (const Seen *s2 : m_foes)
					{
						Object *o2 = s2->obj;
						if (!passes(o2) || dist3(*o2->getPosition(), *o->getPosition()) > r * r)
							continue;
						const Real c2 = cost(o2);
						v += c2;
						if (c2 > top)
						{
							top = c2;
							costliest = o2;
						}
					}
					if (v > bestV && v >= a.minKillValue)
					{
						best = costliest;
						bestV = v;
					}
				}
				if (best == nullptr)
					return FALSE;
				target = best;
				at = *best->getPosition();
				value = bestV;
				if (reportFrames())
					say("%s: the magnetic satellite (898BF0): %s %u at %.0f %.0f, the circle worth %.0f", nameOf(m_player),
						best->getTemplate()->getName().str(), (unsigned)best->getID(), at.x, at.y, bestV);
				return TRUE;
			}
			const Bool kill = a.requireKill && a.weapon != nullptr;
			Object *best = nullptr;
			Real bestV = 0.0f;
			for (const Seen *s : m_foes)
			{
				Object *o = s->obj;
				if (o->isEffectivelyDead() || o->getContainedBy() != nullptr || hiddenFromUs(o, m_player) || speedOf(o) > a.maxTargetSpeed + 0.01f)
					continue;
				if (a.targetType == 2)
				{
					const char *why = nullptr;
					if (!RA3SpecialPowerModule::ra3TargetValid(source, a.power, nullptr, o, &why))
						continue;
				}
				Real v = 0.0f;
				Int n = 0;
				for (const Seen *s2 : m_foes)
				{
					const Object *o2 = s2->obj;
					if (o2->isEffectivelyDead() || o2->getContainedBy() != nullptr || !kindsAllow(a, o2) ||
						dist3(*o2->getPosition(), *o->getPosition()) > R * R)
						continue;
					if (kill)
					{
						if (speedOf(o2) > a.maxTargetSpeed + 0.01f)
							continue;
						const BodyModuleInterface *body = o2->getBodyModule();
						if (body == nullptr || body->getHealth() > a.weapon->estimateWeaponTemplateDamage(source, o2, nullptr, WeaponBonus()))
							continue;
					}
					v += cost(o2);
					++n;
				}
				if (v > bestV && v >= a.minKillValue && n >= a.minTargetsHit)
				{
					best = o;
					bestV = v;
				}
			}
			if (best == nullptr)
				return FALSE;
			target = best;
			at = *best->getPosition();
			value = bestV;
			return TRUE;
		}
		case RA3AI::PU_PLAYER_AOE_BUFF:
		{
			Object *best = nullptr;
			Int bestN = 0;
			for (Object *u : m_mine)
			{
				auto it = teams.find(u->getID());
				if (it == teams.end() || it->second.state != 2 || it->second.hostiles < a.minEnemiesNearby || u->getContainedBy() != nullptr)
					continue;
				Int n = 0;
				for (Object *m : m_mine)
					if (!m->isEffectivelyDead() && m->getContainedBy() == nullptr && kindsAllow(a, m) &&
						dist3(*m->getPosition(), *u->getPosition()) <= a.powerRadius * a.powerRadius)
						++n;
				if (n >= a.minTargetsHit && n > bestN)
				{
					best = u;
					bestN = n;
				}
			}
			if (best == nullptr)
				return FALSE;
			at = *best->getPosition();
			value = static_cast<Real>(bestN);
			return TRUE;
		}
		case RA3AI::PU_PLAYER_AOE_SHROUD_CLEAR:
		{
			// CustomSageEngine (rules 4, E259 12-14, AI_PAIR_ORDER: R51-01 = R51A-1..-5, R50-40, E2) 8ADC90's collection: the target players' table
			// (ra3EnemyTable) from its end (the highest score first; a tie: the earlier put in first), each player's structures (CD8D08's
			// set: by the object ID up) it does not see, not stealthed; none: the ore mines as before (STAND-IN). =1: the first enemy's in
			// m_seen's order (the object list's, the newest first), as before
			const Bool byTable = pairOrderNew() && m_ra3EnemyMode >= 0;
			const Player *enemy = !m_enemies.empty() ? ThePlayerList->getNthPlayer(m_enemies.front()) : nullptr;
			if (enemy == nullptr && !byTable)
				return FALSE;
			const Int me = m_player->getPlayerIndex();
			std::vector<Object *> c;
			for (const Seen &s : m_seen)
				if (s.obj->getControllingPlayer() == enemy && s.obj->isKindOf(KINDOF_STRUCTURE) && !hiddenFromUs(s.obj, m_player) &&
					s.obj->getShroudedStatus(me) != OBJECTSHROUD_CLEAR)
					c.push_back(s.obj);
			if (byTable)
			{
				c.clear();
				for (size_t n = m_ra3EnemyTable.size(); n-- > 0;)
				{
					const Player *p = ThePlayerList->getNthPlayer(m_ra3EnemyTable[n].player);
					if (p == nullptr)
						continue;
					const size_t from = c.size();
					for (const Seen &s : m_seen)
						if (s.obj->getControllingPlayer() == p && s.obj->isKindOf(KINDOF_STRUCTURE) && !hiddenFromUs(s.obj, m_player) &&
							s.obj->getShroudedStatus(me) != OBJECTSHROUD_CLEAR)
							c.push_back(s.obj);
					std::sort(c.begin() + from, c.end(), [](const Object *x, const Object *y) { return x->getID() < y->getID(); });
				}
				if (reportFrames())
					for (size_t n = 0; n < c.size(); ++n)
						say("%s: the sweep's place %d as 8ADC90 collects them: %s %u (player %d) at %.0f %.0f", nameOf(m_player), (int)n,
							c[n]->getTemplate()->getName().str(), (unsigned)c[n]->getID(),
							c[n]->getControllingPlayer() != nullptr ? (int)c[n]->getControllingPlayer()->getPlayerIndex() : -1,
							c[n]->getPosition()->x, c[n]->getPosition()->y);
			}
			if (c.empty())
				for (const Object *n : m_nodes)
					if (!n->isEffectivelyDead() && n->getShroudedStatus(me) != OBJECTSHROUD_CLEAR)
						c.push_back(const_cast<Object *>(n));
			if (c.size() < 2)
				return FALSE;
			size_t k = 0;
			size_t k2 = 1;    // CustomSageEngine (rules 4, E149 12-05) the pair's second (899060's place table's second; two: c1)
			if (c.size() == 3)
			{
				// (rules 4, E149 12-05; 899060, E1; CSE_RA3_AI_SWEEP_PAIR_OLD) three: the first and Rand_rangeInt(1, 2) (not
				// adjacent, not sorted); =1: E132's (j - 1, j)
				const size_t j = static_cast<size_t>(GameLogicRandomValue(1, 2));
				k = sweepPairNew() ? 0 : j - 1;
				k2 = j;
			}
			else if (c.size() >= 4)
			{
				Coord3D home;
				if (!baseCenter(home))
					home = *c.front()->getPosition();
				// CustomSageEngine (rules 4, E198 12-07, the AI small package 8a; R47B-31: 891390 E1 (ai47) + 899060 E1 (the pseudocode
				// package); CSE_RA3_AI_PAIR_SHUFFLE_OLD) 899060 shuffles them (891390: i = 1 .. n - 1, j = Rand_rangeInt(0, i) of the
				// logic stream, a[i] and a[j] swapped: n - 1 draws), not sorted; then k as before. STAND-IN: their order before it (the
				// original's collection by 8B9630 / 8ADC90, E0): ours (m_seen's; the ore mines'). =1: sorted by the distance from its
				// base (E132's reading of 891390), as before
				if (pairShuffleNew())
				{
					for (size_t n = 1; n < c.size(); ++n)
					{
						const size_t j = static_cast<size_t>(GameLogicRandomValue(0, static_cast<Int>(n)));
						std::swap(c[n], c[j]);
					}
					if (reportFrames())
						for (size_t n = 0; n < c.size(); ++n)
							say("%s: the sweep's place %d after the shuffle (891390): %s %u at %.0f %.0f", nameOf(m_player), (int)n,
								c[n]->getTemplate()->getName().str(), (unsigned)c[n]->getID(), c[n]->getPosition()->x, c[n]->getPosition()->y);
				}
				else    // (=1)
				std::stable_sort(c.begin(), c.end(), [&home](const Object *x, const Object *y)
								 { return distance2(*x->getPosition(), home) < distance2(*y->getPosition(), home); });
				k = static_cast<size_t>(GameLogicRandomValue(0, static_cast<Int>(c.size()) - 2));
				k2 = k + 1;    // (E149 12-05) more: the sorted neighbours (k, k + 1)
			}
			at = *c[k]->getPosition();
			if (second != nullptr)
				*second = *c[k2]->getPosition();    // (rules 4, E149 12-05) the pair's second (sent with the first: sendPlayerPowerR4)
			value = 1.0f;
			return TRUE;
		}
		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::usePlayerPowersOld()
{
	look();
	Object *book = TheGameLogic->findObjectByID(RA3Player::of(m_player)->getRA3SpellBook());
	// what may carry out its powers: its spell book, its buildings (a superweapon's)
	std::vector<Object *> sources;
	if (book)
		sources.push_back(book);
	for (const Seen &s : m_seen)
		if (s.relation == 8 && s.obj != book && s.obj->isKindOf(KINDOF_STRUCTURE) &&
		    !s.obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			sources.push_back(s.obj);
	// the powers (the skirmish AI's), each with what has it (one that may use it)
	struct Have
	{
		const RA3AI::AbilityDef *a;
		Object *source;
		std::string base;
		Int rank;
	};
	std::vector<Have> have;
	for (Object *from : sources)
		for (const RA3AI::AbilityDef &a : RA3AI::abilitiesOf(from->getTemplate()))
		{
			if (a.manager != RA3AI::PM_SKIRMISH_AI || !a.power)
				continue;
			Bool known = FALSE;
			for (const Have &h : have)
				known = known || h.a->power == a.power;
			if (known)
				continue;
			// (what has it: this one, else a building of its: the spell book's superweapons)
			Object *by = RA3ObjectExtension::specialPowerModule(from, a.power) ? from : nullptr;
			for (size_t k = 0; !by && k < sources.size(); ++k)
				if (RA3ObjectExtension::specialPowerModule(sources[k], a.power))
					by = sources[k];
			if (a.playerPower && powerSourceNew())
			{
				const Bool inBook = book != nullptr && RA3ObjectExtension::specialPowerModule(book, a.power) != nullptr;
				by = inBook ? book : nullptr;
				for (size_t k = 0; !inBook && k < m_seen.size(); ++k)
					if (m_seen[k].relation == 8 && RA3ObjectExtension::specialPowerModule(m_seen[k].obj, a.power) &&
						(by == nullptr || m_seen[k].obj->getID() < by->getID()))
						by = m_seen[k].obj;
			}
			if (!by || !TheRA3SpecialPowerStore || !TheRA3SpecialPowerStore->canUseSpecialPower(by, a.power))
				continue;
			Have h{&a, by, std::string(), 0};
			h.rank = rankOf(a.power->getName().str(), h.base);
			have.push_back(h);
		}
	if (have.empty())
		return;
	std::vector<Coord3D> taken;
	for (size_t i = 0; i < have.size(); ++i)
	{
		const Have &h = have[i];
		// (of several ranks: the highest)
		Bool higher = FALSE;
		for (const Have &o : have)
			higher = higher || (o.rank > h.rank && h.rank > 0 && o.base == h.base);
		if (higher)
			continue;
		RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(h.source, h.a->power);
		if (!spm || !spm->isReady() || h.a->use == RA3AI::PU_PLAYER_POSITION_SWAP)
			continue;
		// (a superweapon carrying out the last one: it is ready till it fires)
		if (h.source != book && RA3AI::usingPower(h.source))
			continue;
		// CustomSageEngine (rules 4, E132 12-01, R44B-8: 8893D0 / 889230, E1; CSE_RA3_AI_MAXUPDATABLES_OLD) the magnetic satellite: never
		// without MaxUpdatables; else fewer of its effects going than that (STAND-IN: one goes while its target lives)
		if (h.a->use == RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE && maxUpdatablesNew())
		{
			if (!h.a->hasMaxUpdatables)
				continue;
			// CustomSageEngine (rules 4, E149 12-05, spec E: 896F50, E1; CSE_RA3_AI_UPDATABLE_LIFE_OLD) a record not holding its beam yet (state
			// 0) takes the first of its player's living objects of its UpdateObject (MagneticSatelliteEffectLvl1..3: KindOf
			// AI_NEEDS_PLAYER_POWER_UPDATE, E2; made by the spawner's death, about 30 frames after the power)
			// CustomSageEngine (rules 4, E230 12-12, L4 AI_UPDATABLE_BEAT) the records are updated on every beat after its powers (updatePowers),
			// not here; CSE_RA3_AI_UPDATABLE_BEAT_OLD=1: here, as before
			if (!updatableBeatNew())
			{
			if (updatableLifeNew())
				for (Updatable &e : m_updatables)
					if (e.controlled == INVALID_ID)
						e.controlled = updatableObjectOf(m_player, e.updateObject);
			m_updatables.erase(std::remove_if(m_updatables.begin(), m_updatables.end(),
				[](const Updatable &e)
				{
					// CustomSageEngine (rules 4, E149 12-05, spec E: 8A5AA0 / 87FDD0, E1; CSE_RA3_AI_UPDATABLE_LIFE_OLD) holding its beam: gone with
					// it (state 3); not yet: gone once more than 90 frames went by since it was made; its target's life not asked (the
					// original asks each time it is called, E0 how often: ours when the power is next looked at)
					if (updatableLifeNew())
					{
						if (e.controlled != INVALID_ID)
						{
							const Object *b = TheGameLogic->findObjectByID(e.controlled);
							return b == nullptr || b->isEffectivelyDead();
						}
						return TheGameLogic->getFrame() - e.made > UPDATABLE_LIFE_FRAMES;
					}
					const Object *o = TheGameLogic->findObjectByID(e.target);
					return o == nullptr || o->isEffectivelyDead();
				}), m_updatables.end());
			}
			Int going = 0;
			for (const Updatable &e : m_updatables)
				going += e.power == h.a->power ? 1 : 0;
			if (going >= h.a->maxUpdatables)
				continue;
		}
		Coord3D second;    // (rules 4, E149 12-05) the sweep's second place (aimPowerR4)
		second.zero();
		const Bool r4 = playerPowerSpotNew();    // (E132 12-01)
		Coord3D at;
		Object *target = nullptr;
		Real value = 0.0f;
		if (!(r4 ? aimPowerR4(*h.a, h.source, at, target, value, &second) : aimPower(*h.a, h.source, taken, at, target, value)))
			continue;
		if (r4)
			sendPlayerPowerR4(h.source, spm, *h.a, at, target, h.a->use == RA3AI::PU_PLAYER_AOE_SHROUD_CLEAR ? &second : nullptr);
		else if (target)
			RA3Orders::aiPlayerPowerAtObject(h.source, spm, target, 0);
		else if (h.a->atPosition)
		{
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			RA3Orders::aiPlayerPowerAtLocation(h.source, spm, &at, INVALID_ANGLE, 0);
		}
		else
			RA3Orders::aiPlayerPower(h.source, spm, 0);
		taken.push_back(at);
		if (h.a->use == RA3AI::PU_PLAYER_POWER_MAGNETIC_SATELLITE && maxUpdatablesNew() && target != nullptr)
			m_updatables.push_back({h.a->power, target->getID(), TheGameLogic->getFrame(), h.a->updateObject, INVALID_ID});    // (E149 12-05)
		if (reportFrames())
			say("%s: uses %s (%s) at %.0f %.0f%s%s, worth %.0f", nameOf(m_player), h.a->power->getName().str(),
			    RA3AI::powerUseName(h.a->use), at.x, at.y, target ? " on " : "", target ? target->getTemplate()->getName().str() : "",
			    value);
	}
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_AI_PLAYER_POWERS_OLD=1: the beams, after a beat's powers
void RA3AIPlayer::steerBeamsOld()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	// CustomSageEngine (rules 4, E230 12-12, the third cycle's L4 AI_UPDATABLE_BEAT: R49-27 (1) = R46A-17, r49_result_C 4 (1); R50-41,
	// r50_result_D (cont.): 8C34E0 sets +0x8A4 = now + trunc(15 x G) and calls 8B8ED0 (its only caller), which sends this beat's powers
	// (8B8F83 call 8970C0) and then updates the records (8B8FA6 call 8AD9F0: each one's vt+0x18 in the list's order, taken away when it
	// says no), E1 + E2) its magnetic satellites' records are updated on the powers' beat (ours m_nextPowers), every beat, after this
	// beat's powers (a record made now is updated now too); not with the magnetic satellite's next look while it is ready (the HEAD's:
	// left out there, usePlayerPowers). A record: its beam found (8A5B10's state 0: 896F50, as UPDATABLE_LIFE); gone with its beam
	// (8A5AA0's 3), never found: once more than 90 frames went by (87FDD0); CSE_RA3_AI_UPDATABLE_LIFE_OLD=1: its target gone, as there.
	// AI_MAGSAT_STEER steers each beam held here. CSE_RA3_AI_UPDATABLE_BEAT_OLD=1: as before (the records looked at with the power);
	// the steering (AI_MAGSAT_STEER unset) still here then, the records not taken away here
	if (m_personality->usePlayerPowers && maxUpdatablesNew() && !m_updatables.empty() && (updatableBeatNew() || magsatSteerNew()))
	{
		look();
		const Bool beat = updatableBeatNew();
		const Bool steer = magsatSteerNew() && updatableLifeNew();
		Object *book = TheGameLogic->findObjectByID(RA3Player::of(m_player)->getRA3SpellBook());
		for (size_t k = 0; k < m_updatables.size();)
		{
			Updatable &e = m_updatables[k];
			if (updatableLifeNew() && e.controlled == INVALID_ID)
				e.controlled = updatableObjectOf(m_player, e.updateObject);
			if (beat)
			{
				Bool gone;
				if (updatableLifeNew())
				{
					const Object *b = e.controlled != INVALID_ID ? TheGameLogic->findObjectByID(e.controlled) : nullptr;
					gone = e.controlled != INVALID_ID ? (b == nullptr || b->isEffectivelyDead()) : (now - e.made > UPDATABLE_LIFE_FRAMES);
				}
				else
				{
					const Object *o = TheGameLogic->findObjectByID(e.target);
					gone = o == nullptr || o->isEffectivelyDead();
				}
				if (gone)
				{
					if (reportFrames())
						say("%s: the record of %s (made at %u) gone on the beat (8AD9F0)", nameOf(m_player), e.power->getName().str(),
							(unsigned)e.made);
					m_updatables.erase(m_updatables.begin() + k);
					continue;
				}
			}
			Object *beam = steer && e.controlled != INVALID_ID ? TheGameLogic->findObjectByID(e.controlled) : nullptr;
			if (beam != nullptr && !beam->isEffectivelyDead() && beam->getAI() != nullptr)
			{
				// CustomSageEngine (rules 4, E230 12-12, the third cycle's L4 AI_MAGSAT_STEER: R49-09, r49_result_B (cont.) 8: 8A5AA0 (team36, E1):
				// 8A5A10 / 8A58D0 (sm27, E1) its target, 888DD0 (ai46, E1 + E2) the point, 883210 (r37, E1 + E2: 501 the beam selected,
				// 532 a move to the point, on the command list CE2FC0 for the next frame's first segment) or 896DC0 (no target)) the beam
				// is steered as a player steers it: its target the nearest (Query_mid0's distance kind 1 = 2-D to the outer edge: ours
				// FROM_BOUNDINGSPHERE_2D, STAND-IN which radii) within 10000 of the beam of the enemies (C1CBCC) it sees (C202E4:
				// hiddenFromUs, STAND-IN as 898BF0's), not inside another, of the record's TargetObjectInclude / Exclude (8A58D0's filter
				// from the AISpecialPowerInfo +16 / +52: kindsAllow); the first on a tie (STAND-IN the query's order: m_foes'); one
				// effectively dead is no candidate (8A5A10 says "none" for it: STAND-IN, look() leaves them out). Sent as a move from the
				// AI player (RA3Orders' list: run the next frame after the players' commands, CMD_FROM_PLAYER as 532; STAND-IN: no
				// selection made). Not checked (STAND-IN): 8A58D0's SpecialPowerWeapon (+160) and its other two pointers (3 when null)
				// (E259 12-14, round 51 made two of these the original's, comment only: R51-44 (r51_result_D 4 / D-cont, E2): Query_mid0's
				// kind 1 takes the candidate's radius only, ours the beam's as well: the same constant off every candidate, so the ranking
				// and "within 10000" alike; R51D-11 (E2): its filter BE8FCC = 6DE800 leaves the effectively dead out, as ours. The tie
				// order still E0)
				const RA3AI::AbilityDef *a = book != nullptr ? RA3AI::playerPowerOf(book, e.power) : nullptr;
				Object *target = nullptr;
				Real best = 0.0f;
				for (const Seen *s : m_foes)
				{
					Object *o = s->obj;
					if (o->isEffectivelyDead() || o->getContainedBy() != nullptr || hiddenFromUs(o, m_player) || (a != nullptr && !kindsAllow(*a, o)))
						continue;
					const Real d2 = ThePartitionManager->getDistanceSquared(beam, o, FROM_BOUNDINGSPHERE_2D);
					if (d2 > MAGSAT_FIND_RADIUS * MAGSAT_FIND_RADIUS || (target != nullptr && d2 >= best))
						continue;
					target = o;
					best = d2;
				}
				const Real frames = static_cast<Real>(m_nextPowers - now);
				const Coord3D at = target != nullptr ? magsatLead(*beam->getPosition(), target, frames) : magsatOnward(beam);
				e.target = target != nullptr ? target->getID() : INVALID_ID;
				RA3Orders::aiMoveToPosition(beam->getAI(), RA3Orders::ORIGIN_AI_PLAYER, &at, CMD_FROM_AI);
				if (reportFrames())
				{
					const Coord3D &bp = *beam->getPosition();
					if (target != nullptr)
					{
						const Coord3D tv = velocityOf(target);
						say("%s: the beam %u at %.1f %.1f steered (8A5AA0): %s %u at %.1f %.1f %.1f moving %.2f %.2f %.2f, %.0f frames: to %.1f %.1f %.1f",
							nameOf(m_player), (unsigned)beam->getID(), bp.x, bp.y, target->getTemplate()->getName().str(),
							(unsigned)target->getID(), target->getPosition()->x, target->getPosition()->y, target->getPosition()->z, tv.x, tv.y,
							tv.z, frames, at.x, at.y, at.z);
					}
					else
						say("%s: the beam %u at %.1f %.1f sent on (896DC0): to %.1f %.1f %.1f", nameOf(m_player), (unsigned)beam->getID(), bp.x,
							bp.y, at.x, at.y, at.z);
				}
			}
			++k;
		}
	}
}
