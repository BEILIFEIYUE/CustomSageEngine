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

// RA3AIBaseOld.inl -- where a building or an unpacking unit goes, as the computers chose it before RA3AIBuild (CSE_RA3_AI_BUILD_OLD=1) and as those of the
// other games still do. Included by RA3AIBase.cpp. Their STAND-INs are not settled: Red Alert 3's own way is RA3AIBuildPlace.cpp

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E82 11-29, BASE1-4 / R41B-10 / R41B-11; CSE_RA3_AI_REFINERY_SPOT_OLD; claude_docs/oredump_1129.md) the
	* original's refinery place (8C2370, E1: place37.c; 8A95E0, E1: ref41.c), for the three refineries' SkirmishAIInformation
	* (BaseBuildingLocation NEAR_RESOURCE_NODE, ORE). Over the ore mines (STAND-IN: openNodes' nearest five, in its order; the
	* original's key 8A9780 not read) a first pass: each mine's suggested place (a refinery with AssistedPlacementBehavior: the
	* mine's transform x its AssistedPlacementInfoBehavior's SuggestedOffset, 180 ahead of it), facing the mine (PlacementHint
	* FACING_TOWARDS), snapped (544E30 / 544E40; STAND-IN our centre snap, as the rings) and legal without nudges (8C2290). Then
	* the rings, k = 0 .. N - 1 (RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp; the old way went to N), at the radius as
	* before (the mine's radius + the refinery's + RefineryPlacementStartDistanceDelta + k x RefineryPlacementIncreaseTickAmount),
	* at the mine's own facing -/+ i pi / 16 (i = 0 .. 3, each first -, then +: 7 angles, 0 tried twice), facing the nearest ore
	* mine from there (8A95E0, NEAR_RESOURCE_NODE; pi without one; its AdditionalRotation not imported: none in the data),
	* snapped as before. STAND-IN: every mine's first pass before any ring (the original puts a mine whose suggested place fails
	* back into its sorted tree for its second pass; where it sorts, E0); no nudges (8C2140, BaseBuildingMaxNudges). Its other
	* buildings (not refineries) keep off the refinery places (88BD30: ra3OnRefinerySpot). CSE_RA3_AI_REFINERY_SPOT_OLD=1, or not
	* rules 4: as before (16 directions round from the base's way, facing it, one ring more; nothing kept off the places) */
static Bool ra3RefinerySpotOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_REFINERY_SPOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AIPlayer::ra3RefinerySpot( const ThingTemplate *t, const Object *builder, Bool atYard, const std::vector<const Object *> &nodes,
                                  Coord3D &pos, Real &angle, const Coord3D *avoid, Int pass )
{
	const RA3AI::Personality &p = *m_personality;
	const Real startDelta = p.view.real("RefineryPlacementStartDistanceDelta");
	const Real tick = p.view.real("RefineryPlacementIncreaseTickAmount", 60.0f);
	const Int ticks = p.view.integer("RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp", 3);
	const Real mine = radiusOf(t);
	// a place tried: snapped from a yard (IDA round 12: the original's grid, 45 + 90 n degrees), on the ground, not where a
	// nanocore could not unpack, where it may stand
	auto take = [&](Coord3D c, Real turned, const Object *node, const char *how) -> Bool
	{
		if (atYard)
			snapBuilding(t, c, turned);
		c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
		if (avoid && distance2(c, *avoid) < mine * mine)
			return FALSE;
		if (!placeAllowed(t, builder, atYard, c, turned))
			return FALSE;
		pos = c;
		angle = turned;
		if (reportFrames())
			say("%s: a refinery place by ore mine %u (%s) at %.0f %.0f facing %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
			    (unsigned)node->getID(), how, pos.x, pos.y, angle * 180.0f / PI);
		return TRUE;
	};
	// the first pass: each mine's suggested place
	for (const Object *node : nodes)
	{
		// (rules 4, E104 R42A-13: ra3RefineryOrdered) only the rings
		if (pass == 2)
			break;
		Coord3D c;
		Real turned = 0.0f;
		if (ra3SuggestedSpot(t, node, c, turned) && take(c, turned, node, "its suggested place"))
			return TRUE;
	}
	// the second pass: the rings at each mine's facing
	for (const Object *node : nodes)
	{
		// (rules 4, E104 R42A-13: ra3RefineryOrdered) only the suggested place
		if (pass == 1)
			break;
		const Coord3D &np = *node->getPosition();
		const Real facing = node->getOrientation();
		for (Int k = 0; k < ticks; ++k)
		{
			const Real d = radiusOf(node) + mine + startDelta + k * tick;
			for (Int i = 0; i < 4; ++i)
				for (Int s = -1; s <= 1; s += 2)
				{
					const Real a = (Real)s * (PI / 16) * (Real)i + facing;
					Coord3D c = np;
					c.x += d * DETMATH_cosf(a);
					c.y += d * DETMATH_sinf(a);
					c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
					// facing the nearest ore mine from there (8A95E0; pi without one)
					Real turned = PI;
					const Object *best = nullptr;
					Real bestD = 0.0f;
					for (const Object *n : m_nodes)
					{
						const Real dn = distance2(*n->getPosition(), c);
						if (!best || dn < bestD)
						{
							best = n;
							bestD = dn;
						}
					}
					if (best)
					{
						const Real dx = best->getPosition()->x - c.x, dy = best->getPosition()->y - c.y, dz = best->getPosition()->z - c.z;
						if (dx * dx + dy * dy + dz * dz > 0.0001f)
							turned = DETMATH_atan2f(dy, dx);
					}
					if (take(c, turned, node, "a ring"))
						return TRUE;
				}
		}
	}
	return FALSE;
}

/** CustomSageEngine (rules 4, E104 11-30, R42A-13; CSE_RA3_AI_REFINERY_ORDER_OLD; claude_docs/undoref_1130.md; corrects OD-6 (1)(2) of
	* the refinery-spot package) the original's candidates (8C2370 -> 882550 over the AI's ore mines (+1796) with 8A9780, E1):
	* every ore mine of its (m_nodes; not the nearest five), less those with SKIRMISH_AI_DO_NOT_TAKE (194) and those with
	* anything within the request's +68 (R1, its name E0; STAND-IN: our nodeTaken (a refinery / a nanocore's place there) and
	* not empty (R8.9), as before); sorted (8915F0's compare, 89FED0's head, E1): within the base radius first
	* ([[player+0x8B0][0]+76]: the AI personality's +76 = ResourceNodeSearchRadius by the compiled layout, its +0xE4 =
	* SkirmishTimeTillGreeting the period 8CC130 reads, E2; the base: 893320 with the refinery's
	* ResourceNodeBaseClosenessTestSelectionCriteria (PREFER_CLOSEST, not CAPTURED): STAND-IN its nearest of bases()) ->
	* the first pass before the second -> none of its own list-42 objects within 200 (CB26EC = 40000.0, E2; STAND-IN its own
	* refineries) -> the nearer a base (distance squared; no base: last). Each time the head: its first pass (the suggested
	* place); failing, it goes back in for its second pass (8A0F30: b13 = 1), so a mine in the base radius rings before a mine
	* out of it is tried at all. Equal keys: the older mine first (E0). CSE_RA3_AI_REFINERY_ORDER_OLD=1: the refinery-spot
	* package's way (openNodes' nearest five, every first pass before any second) */
static Bool ra3RefineryOrderOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_REFINERY_ORDER_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AIPlayer::ra3RefineryOrdered( const ThingTemplate *t, const Object *builder, Bool atYard, Coord3D &pos, Real &angle,
                                     const Coord3D *avoid )
{
	const std::vector<Object *> &all = bases();
	const Real baseRadius = m_personality->view.real("ResourceNodeSearchRadius", 500.0f);
	struct Candidate
	{
		const Object *node;
		Bool inBase;    // b14
		Bool second;    // b13
		Bool nearOwn;   // b12
		Real d;         // to its nearest base, squared
	};
	std::vector<Candidate> list;
	for (const Object *n : m_nodes)
	{
		if (RA3WeaponStatuses::isOn(n, "SKIRMISH_AI_DO_NOT_TAKE"))
			continue;
		if (nodeTaken(n, atYard ? nullptr : builder) || RA3AI::oreLeft(n) <= 0)
			continue;
		Candidate c;
		c.node = n;
		c.second = FALSE;
		Real best = -1.0f;
		for (const Object *b : all)
		{
			const Real d = distance2(*b->getPosition(), *n->getPosition());
			if (best < 0.0f || d < best)
				best = d;
		}
		c.inBase = best >= 0.0f && best < baseRadius * baseRadius;
		c.d = best >= 0.0f ? best : 1.0e30f;
		c.nearOwn = FALSE;
		for (const Object *r : m_refineries)
			if (r->getControllingPlayer() == m_player && distance2(*r->getPosition(), *n->getPosition()) < 200.0f * 200.0f)
			{
				c.nearOwn = TRUE;
				break;
			}
		list.push_back(c);
	}
	auto first = [](const Candidate &a, const Candidate &b) -> Bool
	{
		if (a.inBase != b.inBase)
			return a.inBase;
		if (a.second != b.second)
			return !a.second;
		if (a.nearOwn != b.nearOwn)
			return !a.nearOwn;
		if (a.d != b.d)
			return a.d < b.d;
		return a.node->getID() < b.node->getID();
	};
	while (!list.empty())
	{
		size_t head = 0;
		for (size_t i = 1; i < list.size(); ++i)
			if (first(list[i], list[head]))
				head = i;
		Candidate c = list[head];
		list.erase(list.begin() + head);
		const std::vector<const Object *> one(1, c.node);
		if (ra3RefinerySpot(t, builder, atYard, one, pos, angle, avoid, c.second ? 2 : 1))
			return TRUE;
		if (!c.second)
		{
			c.second = TRUE;
			list.push_back(c);
		}
	}
	return FALSE;
}

const ThingTemplate *RA3AIPlayer::ra3RefinerySpots( std::vector<RefinerySpot> &out ) const
{
	out.clear();
	if (!ra3RefinerySpotOn())
		return nullptr;
	// a refinery of its own (STAND-IN for 8B71D0's table: filled with a refinery template when it is first used)
	const ThingTemplate *refinery = nullptr;
	for (const Object *r : m_refineries)
		if (r->getControllingPlayer() == m_player)
		{
			refinery = r->getTemplate();
			break;
		}
	if (!refinery)
		return nullptr;
	// (8B2330) every ore mine's suggested place for it, snapped (544E30 / 544E40: STAND-IN our centre snap), on the ground
	for (const Object *node : m_nodes)
	{
		RefinerySpot s;
		if (!ra3SuggestedSpot(refinery, node, s.at, s.angle))
			continue;
		snapBuilding(refinery, s.at, s.angle);
		s.at.z = TheTerrainLogic->getGroundHeight(s.at.x, s.at.y);
		out.push_back(s);
	}
	return out.empty() ? nullptr : refinery;
}

Bool RA3AIPlayer::ra3OnRefinerySpot( const ThingTemplate *refinery, const std::vector<RefinerySpot> &spots, const ThingTemplate *t,
                                    const Coord3D &at, Real angle ) const
{
	// (88BD30, E1) for each place: nearer than the two radii (the templates' +60: their bounding circles) and the two
	// footprints meet (9881D0; STAND-IN the partition manager's geometry test); or within R of the point (the refinery's radius
	// + 20) ahead of the place, towards its mine. R: 150 (300 under a condition read from the player's AI, [[[this+48]+144]+1512],
	// E0: STAND-IN always 150)
	const GeometryInfo &rg = refinery->getTemplateGeometryInfo();
	const GeometryInfo &tg = t->getTemplateGeometryInfo();
	const Real rr = rg.getBoundingCircleRadius();
	const Real touch = tg.getBoundingCircleRadius() + rr;
	for (const RefinerySpot &s : spots)
	{
		if (distance2(at, s.at) < touch * touch && ThePartitionManager->geomCollidesWithGeom(&s.at, rg, s.angle, &at, tg, angle))
			return TRUE;
		Coord3D ahead = s.at;
		ahead.x += DETMATH_cosf(s.angle) * (rr + 20.0f);
		ahead.y += DETMATH_sinf(s.angle) * (rr + 20.0f);
		if (distance2(at, ahead) < 150.0f * 150.0f)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E149 12-05, the computer package: claude_docs/aipkg_1205.md, spec F / AP17 / R46A-19; the original's 8A5DB0 (the
	* DEPLOY record's vt+4, C65094), 883650, 838460: E1, the recovered pseudocode; the distances its power's MaxCastRange (+228) and
	* MinCastRange (+232): E2, the layout; CSE_RA3_AI_DEPLOY_SPOT_OLD) where the computer sends a DEPLOY power:
	*   0 NumTargets not 1: none (FALSE); no power: the unit's place;
	*   1 R: its team's place (team +1097 / +516: STAND-IN not made, E0 which of ours) else the end of its AI's path (+0x374 -> +0x150
	*     -> +20: STAND-IN the path's last node, E0 whether the original's is its head); none of them: 4;
	*   2 d = R - the unit (3D), L = |d|: Mn <= L <= Mx: R itself ("path"); else L > 1e-4: along d at (L <= Mx ? Mn : Mx) ("along");
	*   3 m = min(Mx, L), s = m x 0.16666667: down from m - s by s while not below Mn ("down"); then up from (L <= Mn ? Mn : L) + s by s
	*     while not above Mx, at most 6 ("up"); each along d (883650: the unit + d x (r / L), z the ground's);
	*   4 at most 5 tries: r = Random(Mn, max(min(Mx, 300), Mn)), a = Random(0, 2 pi) (the logic stream, two draws a try; lo >= hi:
	*     none, E131), the unit + (cos a, sin a) x r, z the ground's ("random"); none passes: the unit's place ("self").
	* A place passes (838460: the power module's vt+0x6C there) by the per-unit check, SpecialPowerModule::ra3TargetValid (STAND-IN, as
	* E132's AOE candidates); not finite (L 0): fails. Original bug: the down sweep never ends when s is 0 and Mn <= 0 (L 0); no DEPLOY
	* power of the data has Mn 0 (the Bullfrog's eject: 15); ours skips it then. Not used by our computer (the TACTIC manager's half,
	* when to deploy, E0): the scenario verb "aideploy" only */
//-------------------------------------------------------------------------------------------------
Bool RA3AI::deploySpotOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_DEPLOY_SPOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool RA3AI::deployPoint( Object *unit, const AbilityDef &a, Coord3D &out, const char **how )
{
	const char *said = "none";
	if (how != nullptr)
		*how = said;
	if (unit == nullptr || a.numTargets != 1)
		return FALSE;
	const Coord3D me = *unit->getPosition();
	auto give = [&](const Coord3D &p, const char *branch) -> Bool
	{
		out = p;
		if (how != nullptr)
			*how = branch;
		return TRUE;
	};
	if (a.power == nullptr)
		return give(me, "self");
	const Real mx = a.maxCastRange, mn = a.minCastRange;
	static const Bool tell = getenv("CSE_RA3_ORDERS_LOG") != nullptr && getenv("CSE_RA3_ORDERS_LOG")[0] == '1';    // (prints only)
	auto passes = [&](const Coord3D &p) -> Bool
	{
		if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
			return FALSE;
		const char *why = nullptr;
		const Bool ok = RA3SpecialPowerModule::ra3TargetValid(unit, a.power, &p, nullptr, &why);
		if (tell && !ok)
			fprintf(stderr, "[aideploy] f%u %u %s: %.2f %.2f %.2f refused: %s\n", TheGameLogic->getFrame(), (UnsignedInt)unit->getID(),
					unit->getTemplate()->getName().str(), p.x, p.y, p.z, why != nullptr ? why : "?");
		return ok;
	};
	// 1 R: the end of its AI's path
	AIUpdateInterface *ai = unit->getAI();
	Path *path = ai != nullptr ? ai->getPath() : nullptr;
	PathNode *end = path != nullptr ? path->getLastNode() : nullptr;
	if (end != nullptr)
	{
		const Coord3D r = *end->getPosition();
		Coord3D d;
		d.x = r.x - me.x;
		d.y = r.y - me.y;
		d.z = r.z - me.z;
		const double ld = sqrt((double)d.x * d.x + (double)d.y * d.y + (double)d.z * d.z);
		const Real l = static_cast<Real>(ld);
		// 883650: the unit + d x (r / L), on the ground
		auto along = [&](Real dist, Coord3D &p) -> Bool
		{
			const Real f = dist / l;
			p.x = me.x + d.x * f;
			p.y = me.y + d.y * f;
			p.z = me.z + d.z * f;
			if (std::isfinite(p.x) && std::isfinite(p.y))
				p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			return passes(p);
		};
		Coord3D p;
		// 2 in range: R itself; else along d at Mn (nearer) or Mx (farther)
		if ((double)mx < ld || l < mn)
		{
			if (l > 0.000099999997f && along(l <= mx ? mn : mx, p))
				return give(p, "along");
		}
		else if (passes(r))
			return give(r, "path");
		// 3 the sweeps down and up
		const Real m = mx > l ? l : mx;
		const Real s = m * 0.16666667f;
		Real down = m - s;
		while (s > 0.0f && down >= mn)
		{
			if (along(down, p))
				return give(p, "down");
			down = down - s;
		}
		Real up = (l <= mn ? mn : l) + s;
		for (Int k = 0; mx >= up && k < 6; ++k)
		{
			if (along(up, p))
				return give(p, "up");
			up = s + up;
		}
	}
	// 4 at most 5 random places round it (two draws each), then its own
	const Real cap = mx <= 300.0f ? mx : 300.0f;
	const Real hi = cap <= mn ? mn : cap;
	for (Int k = 0; k < 5; ++k)
	{
		const Real dist = GameLogicRandomValueReal(mn, hi);
		const Real angle = GameLogicRandomValueReal(0.0f, 6.2831855f);
		Coord3D p;
		p.x = DETMATH_cosf(angle) * dist + me.x;
		p.y = DETMATH_sinf(angle) * dist + me.y;
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		if (passes(p))
			return give(p, "random");
	}
	return give(me, "self");
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E132 12-01, R43A-18 / LCM-3a: r43_result_A-cont 7-(d), E1: 8893F0; CSE_RA3_AI_UNPACK_SPOT_OLD) where and turned
	* how a unit unpacks into a building, as the original's computer chooses (its UNPACK record's vt+8):
	*   1 the angle: the unit's facing; the building an FS_FACTORY: towards the nearest within 9999 that the filters take (BEC210 +
	*     relationship mode 1; STAND-IN: its own structures, not walls nor under construction);
	*   2 snapped to 45 + 90 k degrees (544E30);
	*   3 the nearest within 400 (3D) that the filters take (BEE678 + BEC210 + mode 2; STAND-IN: likewise) P: the two places P + (P's
	*     radius (+288; STAND-IN: its geometry's bounding circle) + 15) x (cos, sin)(P's facing -+ pi/2) ([CB2614]: STAND-IN pi/2),
	*     each snapped to the grid (544E40: RA3BuildabilityGrid::snapToGrid, its angle kept) and checked (83FA00; STAND-IN: the power
	*     store's canUseSpecialPower and the ability's canReplaceAt there, turned so);
	*   4 both pass: the nearer to the unit (3D; equal: the second); one: that; none, or no P: the unit's place;
	*   5 sent with that angle (501 + 512).
	* STAND-IN: the unit stands at the place our planner chose (pos in; the managers' half that brings it there: E0). FALSE, nothing
	* changed: CSE_RA3_AI_UNPACK_SPOT_OLD=1 or not rules 4 */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::unpackSpot( Object *user, const RA3SpecialPowerTemplate *power, const ThingTemplate *building, Coord3D &pos,
							  Real &angle )
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_UNPACK_SPOT_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1') || user == nullptr || building == nullptr)
		return FALSE;
	if (m_build)		// (read anew: by an ore mine, not by a building of its own; a factory faces the enemy)
	{
		m_build->whereToUnpack(user, power, building, pos, angle);
		return TRUE;
	}
	look();
	const Coord3D from = pos;
	auto dist3 = [](const Coord3D &a, const Coord3D &b)
	{
		const Real dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
		return dx * dx + dy * dy + dz * dz;
	};
	// (the filters, STAND-IN) its own structures, not walls nor under construction
	auto takes = [user](const Object *o)
	{
		return o != user && o->isKindOf(KINDOF_STRUCTURE) && !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
			   RA3WallPiece::of(o) == nullptr && !o->isEffectivelyDead();
	};
	// 1
	Real a = user->getOrientation();
	static const Int factoryBit = RA3GameObjectTemplate::kindOfBit("FS_FACTORY");
	const Bool factory = RA3GameObjectTemplate::of(building).hasKindOf() ? RA3GameObjectTemplate::of(building).hasKindOfBit(factoryBit) : building->isKindOf(KINDOF_FS_FACTORY);
	if (factory)
	{
		const Object *nearest = nullptr;
		Real nd = 0.0f;
		for (const Seen &s : m_seen)
			if (s.relation == 8 && takes(s.obj))
			{
				const Real d = dist3(*s.obj->getPosition(), from);
				if (d <= 9999.0f * 9999.0f && (nearest == nullptr || d < nd))
				{
					nearest = s.obj;
					nd = d;
				}
			}
		if (nearest != nullptr)
			a = DETMATH_atan2f(nearest->getPosition()->y - from.y, nearest->getPosition()->x - from.x);
	}
	// 2
	const Real quarter = PI / 2.0f;
	a = PI / 4.0f + quarter * floorf((a - PI / 4.0f) / quarter + 0.5f);
	// 3
	const Object *p = nullptr;
	Real pd = 0.0f;
	for (const Seen &s : m_seen)
		if (s.relation == 8 && takes(s.obj))
		{
			const Real d = dist3(*s.obj->getPosition(), from);
			if (d <= 400.0f * 400.0f && (p == nullptr || d < pd))
			{
				p = s.obj;
				pd = d;
			}
		}
	Coord3D chosen = from;
	if (p != nullptr)
	{
		const RA3SpecialAbilityUpdate *ability = RA3SpecialAbilityUpdate::replacingInto(user, building);
		const Real reach = p->getGeometryInfo().getBoundingCircleRadius() + 15.0f;
		Coord3D cand[2];
		Bool ok[2];
		for (Int k = 0; k < 2; ++k)
		{
			const Real side = p->getOrientation() + (k == 0 ? -quarter : quarter);
			cand[k] = *p->getPosition();
			cand[k].x += reach * DETMATH_cosf(side);
			cand[k].y += reach * DETMATH_sinf(side);
			Real snapped = a;
			snapBuilding(building, cand[k], snapped);
			cand[k].z = TheTerrainLogic->getGroundHeight(cand[k].x, cand[k].y);
			ok[k] = (TheRA3SpecialPowerStore && TheRA3SpecialPowerStore->canUseSpecialPower(user, power)) && ability != nullptr && ability->canReplaceAt(cand[k], a);
		}
		// 4
		if (ok[0] && ok[1])
			chosen = dist3(cand[0], from) < dist3(cand[1], from) ? cand[0] : cand[1];
		else if (ok[0] || ok[1])
			chosen = ok[0] ? cand[0] : cand[1];
	}
	if (reportFrames() && getenv("RA3_AI_POWERS") != nullptr)
		say("%s: %s unpacks at %.0f %.0f (planned %.0f %.0f; beside %s), turned %.0f", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
			user->getTemplate()->getName().str(), chosen.x, chosen.y, from.x, from.y,
			p != nullptr ? p->getTemplate()->getName().str() : "nothing", a * 180.0f / PI);
	pos = chosen;
	angle = a;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** (rules 4, e19_exp; the coordinator 11-14) the AI sent an unpacking unit (a Sputnik's outpost, an MCV's yard) to the
	* same place again every period although its unpack failed there each time (a Sputnik 248 times in an ai6v6 game: "no
	* room for SovietOutpost here", legal build code 1). The cause: ordered without an angle, the ability checks the building
	* where the unit stopped (replacePlace takes the ordered place only when an angle was given), and a unit stopping a few
	* cells off the AI's place met a cliff. What fixes the loop: the ability reports its own failure (lastFailedAt: no room
	* there, or it got no nearer) and the AI keeps that place off for 60 s. A place must also pass the ability's check at the
	* place (RA3SpecialAbilityUpdate::canReplaceAt: the same angle, place and options as canReplaceHere) besides the AI's own
	* test: a safeguard only; in ai2 / aiemergency / ai6v6 (e19d) it never kept off a place the AI's test passed. The AI's
	* test stays (the coordinator 11-14, e19c): with the ability's check alone the AI took a place the old test passed over (a
	* step nearer the mine), the game forked and ai2 / aiemergency lost their expansions (bombers, a long way round).
	* STAND-IN: the AI's test is our own; how the original's AI picks the place, whether it keeps failed places off and where
	* it checks an unpack ordered without an angle (the ordered place or where the unit stands) are not known (round 32, with
	* its scheduling and orders again). CSE_RA3_AI_EXPAND_PLACE_OLD=1, or not rules 4: as before */
//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::expandPlaceNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_EXPAND_PLACE_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::has(CustomSageRules::FEATURE_RA3_STATE_MACHINE);
	return !old && rules4;
}

Bool RA3AIPlayer::expandFailedNear( const Coord3D &c ) const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const ExpandFailed &f : m_expandFailed)
		if (now < f.until && distance2(f.pos, c) <= 40.0f * 40.0f)
			return TRUE;
	return FALSE;
}

Bool RA3AIPlayer::findExpansionPlace( const ThingTemplate *building, const Object *egg, const Object *node, Real reach,
                                      Coord3D &pos )
{
	Coord3D center;
	if (!building || !baseCenter(center))
		return FALSE;
	const Coord3D &np = *node->getPosition();
	// (from the side towards home, both ways round; nearer first)
	const Real toBase = DETMATH_atan2f(center.y - np.y, center.x - np.x);
	const Real first = radiusOf(node) + radiusOf(building) + 10.0f;
	const Real last = radiusOf(node) + radiusOf(building) + std::max(reach, 10.0f);
	// (rules 4, e19_exp) the unit's ability (its check at the place, its failures); a unit without that ability: as before
	const RA3SpecialAbilityUpdate *ability = expandPlaceNew() ? RA3SpecialAbilityUpdate::replacingInto(egg, building) : nullptr;
	const Bool expandNew = ability != nullptr;
	for (Real d = first; d <= last + 0.5f; d += 30.0f)
		for (Int i = 0; i < 16; ++i)
		{
			const Int j = (i + 1) / 2;
			const Real a = toBase + (i % 2 ? 1.0f : -1.0f) * (2.0f * PI * j) / 16;
			Coord3D c = np;
			c.x += d * DETMATH_cosf(a);
			c.y += d * DETMATH_sinf(a);
			c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
			// (rules 4: the AI's test, the ability's check at the place (a safeguard) and not a place kept off; see above)
			if (expandNew ? (placeAllowed(building, egg, FALSE, c, 0.0f) && !expandFailedNear(c) && ability->canReplaceAt(c, INVALID_ANGLE))
			              : placeAllowed(building, egg, FALSE, c, 0.0f))
			{
				pos = c;
				return TRUE;
			}
		}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::findRefineryPlace( const ThingTemplate *t, const Object *builder, Bool atYard, Coord3D &pos, Real &angle,
                                     const Coord3D *avoid )
{
	// by the nearest ore mine no one has a refinery at (nor is sending a nanocore to)
	Coord3D center;
	if (!baseCenter(center))
		return FALSE;
	const RA3AI::Personality &p = *m_personality;
	const Real startDelta = p.view.real("RefineryPlacementStartDistanceDelta");
	const Real tick = p.view.real("RefineryPlacementIncreaseTickAmount", 60.0f);
	const Int ticks = p.view.integer("RefineryPlacementNumberOfIncreaseTicksBeforeGivingUp", 3);
	// (those near its bases, as the build manager looks for them: the nearest few)
	std::vector<const Object *> nodes;
	openNodes(nodes, nullptr, atYard ? nullptr : builder);
	if (nodes.size() > 5)
		nodes.resize(5);
	const Real mine = radiusOf(t);
	// CustomSageEngine (rules 4, E82 11-29, BASE1-4 / R41B-10) the original's way (ra3RefinerySpot); CSE_RA3_AI_REFINERY_SPOT_OLD=1 (or not
	// rules 4): the rings below, as before
	// CustomSageEngine (rules 4, E104 11-30, R42A-13) the original's candidates and order (ra3RefineryOrdered); with the refinery-spot
	// way only. CSE_RA3_AI_REFINERY_ORDER_OLD=1: the nearest five above, as the refinery-spot package
	if (ra3RefinerySpotOn() && ra3RefineryOrderOn())
		return ra3RefineryOrdered(t, builder, atYard, pos, angle, avoid);
	if (ra3RefinerySpotOn())
		return ra3RefinerySpot(t, builder, atYard, nodes, pos, angle, avoid);
	for (const Object *node : nodes)
	{
		const Coord3D &np = *node->getPosition();
		const Real toBase = DETMATH_atan2f(center.y - np.y, center.x - np.x);
		angle = toBase;
		for (Int k = 0; k <= ticks; ++k)
		{
			const Real d = radiusOf(node) + mine + startDelta + k * tick;
			for (Int i = 0; i < 16; ++i)
			{
				const Int j = (i + 1) / 2;
				const Real a = toBase + (i % 2 ? 1.0f : -1.0f) * (2.0f * PI * j) / 16;
				Coord3D c = np;
				c.x += d * DETMATH_cosf(a);
				c.y += d * DETMATH_sinf(a);
				// (IDA round 12) put down from a yard: on the original's grid, turned to 45 + 90 n degrees
				Real turned = toBase;
				if (atYard)
					snapBuilding(t, c, turned);
				c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
				if (avoid && distance2(c, *avoid) < mine * mine)
					continue;
				if (placeAllowed(t, builder, atYard, c, turned))
				{
					pos = c;
					angle = turned;
					return TRUE;
				}
			}
		}
	}
	return FALSE;
}
