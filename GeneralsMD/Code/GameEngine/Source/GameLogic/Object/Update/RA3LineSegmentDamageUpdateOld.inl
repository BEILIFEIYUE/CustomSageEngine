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

// RA3LineSegmentDamageUpdate as it was before 1.12's 7DF530, 7DEF20 and 770A50 were read: CSE_RA3_TRAIL_DAMAGE_OLD=1, Uprising and Command & Conquer 3.
// Included by RA3LineSegmentDamageUpdate.cpp

namespace
{
Real groundUnder(const Coord3D &p)
{
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

/// the distance (2D) from p to the segment a-b
Real distanceToSegment(const Coord3D &p, const Coord3D &a, const Coord3D &b)
{
	const Real abx = b.x - a.x, aby = b.y - a.y;
	const Real len2 = abx * abx + aby * aby;
	Real t = len2 > 0 ? ((p.x - a.x) * abx + (p.y - a.y) * aby) / len2 : 0.0f;
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	const Real dx = a.x + abx * t - p.x, dy = a.y + aby * t - p.y;
	return sqrtf(dx * dx + dy * dy);
}
} // namespace

UpdateSleepTime RA3LineSegmentDamageUpdate::updateOld()
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// a new node: while it may leave them (its statuses, on the ground), every Distance
	Bool may = !obj->isEffectivelyDead();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			may = FALSE;
	const Coord3D *pos = obj->getPosition();
	if (may && pos->z - groundUnder(*pos) <= d->m_maxHeight + 0.01f)
	{
		const Coord3D *last = m_nodes.empty() ? nullptr : &m_nodes.back().pos;
		const Real dx = last ? pos->x - last->x : 0.0f, dy = last ? pos->y - last->y : 0.0f;
		if (!last || dx * dx + dy * dy >= d->m_distance * d->m_distance)
		{
			Node n;
			n.pos = *pos;
			n.until = now + d->m_nodeLifetime;
			m_nodes.push_back(n);
			SageFXList::doFXPos(d->m_nodeFX, pos);
		}
	}
	// the old ones go
	size_t gone = 0;
	while (gone < m_nodes.size() && m_nodes[gone].until <= now)
		++gone;
	if (gone > 0)
		m_nodes.erase(m_nodes.begin(), m_nodes.begin() + gone);
	if (!m_nodes.empty() && now >= m_nextDamage)
	{
		hurtOld();
		m_nextDamage = now + (d->m_damageInterval > 0 ? d->m_damageInterval : 1);
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::hurtOld()
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Object *obj = getObject();
	const Bool weaponOld = CSE_LOGIC_ENV("CSE_RAU_LINESEG_WEAPON_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RAU_LINESEG_WEAPON_OLD")[0] == '1';
	const WeaponTemplate *wt = !weaponOld ? d->m_weapon : nullptr;
	if (wt == nullptr && d->m_damage <= 0)
		return;
	// who is on the line (each once), in the order the partition gives them, segment by segment
	std::set<ObjectID> done;
	std::vector<Object *> victims;
	const size_t segments = m_nodes.size() > 1 ? m_nodes.size() - 1 : 1;
	for (size_t i = 0; i < segments; ++i)
	{
		const Coord3D &a = m_nodes[i].pos;
		const Coord3D &b = m_nodes.size() > 1 ? m_nodes[i + 1].pos : m_nodes[i].pos;
		Coord3D mid;
		mid.x = (a.x + b.x) * 0.5f;
		mid.y = (a.y + b.y) * 0.5f;
		mid.z = (a.z + b.z) * 0.5f;
		const Real half = sqrtf((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y)) * 0.5f;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, half + d->m_tolerance + 50.0f, FROM_CENTER_2D,
		                                                                          nullptr, ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == obj || o->isEffectivelyDead() || done.count(o->getID()))
				continue;
			if (distanceToSegment(*o->getPosition(), a, b) > d->m_tolerance + o->getGeometryInfo().getBoundingCircleRadius())
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
			Bool forbidden = FALSE;
			for (const AsciiString &st : d->m_forbiddenDamageStatus)
				if (RA3WeaponStatuses::isOn(o, st.str()))
					forbidden = TRUE;
			if (forbidden)
				continue;
			done.insert(o->getID());
			victims.push_back(o);
		}
	}
	for (Object *o : victims)
	{
		if (wt != nullptr)
		{
			TheWeaponStore->createAndFireTempWeapon(wt, obj, o);
			continue;
		}
		DamageInfo di;
		di.in.m_damageType = d->m_damageType;
		di.in.m_deathType = d->m_deathType;
		di.in.m_sourceID = obj->getID();
		di.in.m_amount = d->m_damage;
		o->attemptDamage(&di);
	}
}
