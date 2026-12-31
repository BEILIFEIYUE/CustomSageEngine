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

// RA3TechUpgradeReceiverOld.inl -- RA3TechUpgradeReceiver before its steps were Red Alert 3's own (CSE_RA3_TECH_STEPS_OLD=1), and Command & Conquer 3's and
// Kane's Wrath's. Part of RA3TechUpgradeReceiver.cpp; to go with the switch

//-------------------------------------------------------------------------------------------------
namespace
{
Bool named(const Object *obj, const std::vector<AsciiString> &names)
{
	const Bool equivOn = ra3TechRotatedRangeLinesOn();
	for (const AsciiString &n : names)
	{
		if (n.compareNoCase(obj->getTemplate()->getName()) == 0)
			return TRUE;
		if (equivOn && TheThingFactory)
			if (const ThingTemplate *nt = TheThingFactory->findTemplate(n, FALSE))
				if (obj->getTemplate()->isEquivalentTo(nt))
					return TRUE;
	}
	return FALSE;
}

struct TechQuery
{
	const Object *from;
	const std::vector<AsciiString> *names;
	Real radius;
	Bool rectangular;
	std::vector<Object *> found;
};

void findTech(Object *obj, void *userData)
{
	TechQuery *q = static_cast<TechQuery *>(userData);
	if (obj == q->from || obj->isEffectivelyDead() || !named(obj, *q->names))
		return;
	if (RA3TechUpgrade::within(q->from, *obj->getPosition(), q->radius, q->rectangular))
		q->found.push_back(obj);
}

/// those named, its own and its allies' (in the players' order: the same on every machine), within reach of it
std::vector<Object *> techNear(const Object *from, const std::vector<AsciiString> &names, Real radius, Bool rectangular)
{
	TechQuery q = {from, &names, radius, rectangular, {}};
	const Player *mine = from->getControllingPlayer();
	if (!mine || !ThePlayerList)
		return q.found;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && (p == mine || mine->getRelationship(p->getDefaultTeam()) == ALLIES))
			p->iterateObjects(findTech, &q);
	}
	return q.found;
}
} // namespace

//-------------------------------------------------------------------------------------------------
namespace
{
void collectObject(Object *obj, void *userData)
{
	static_cast<std::vector<Object *> *>(userData)->push_back(obj);
}

std::vector<Object *> objectsOf(const Player *player)
{
	std::vector<Object *> v;
	if (player)
		player->iterateObjects(collectObject, &v);
	return v;
}

Bool cannotSource(const Object *src)
{
	if (ra3TechRotatedRangeLinesOn() &&
	    (src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || src->testStatus(OBJECT_STATUS_SOLD)))
		return TRUE;
	return src->isDisabledByType(DISABLED_EMP) || RA3WeaponStatuses::isOn(src, "POWERED_DOWN_EMP") ||
	       RA3WeaponStatuses::isOn(src, "UNDER_FROZEN");
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3TechUpgradeReceiver::onBuildCompleteOld()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	// CustomSageEngine (rules 4, E91 11-29, GD-5 / R42C-11; 7A01E0 -> 79B840 -> 79B450, E1) a source looked for as the original's
	// (ra3FindSource: its own player's, not EMP'd or frozen, that has it) and noted. CSE_RA3_DEP_TECH_SOURCE_OLD=1: its own or
	// its allies', finished, as before (below)
	if (ra3TechSourceOn())
	{
		ra3FindSource();
		return;
	}
	const RA3TechUpgradeReceiverModuleData *d = getRA3TechUpgradeReceiverModuleData();
	Object *obj = getObject();
	const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(d->m_upgrade) : nullptr;
	if (!u || u->getUpgradeType() != RA3_UPGRADE_TYPE_OBJECT || RA3ObjectExtension::hasUpgrade(obj, u))
		return;
	// (a source that has it, near enough: within its reach of the source)
	for (const Object *src : techNear(obj, d->m_sources, d->m_radius, d->m_rectangular))
		if (RA3ObjectExtension::hasUpgrade(src, u) && !src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		{
			RA3ObjectExtension::giveUpgrade(obj, u);
			return;
		}
}

//-------------------------------------------------------------------------------------------------
Bool RA3TechUpgradeReceiver::ra3SourceBrokenOld() const
{
	if (m_ra3SourceID == INVALID_ID)
		return TRUE;
	const Object *src = TheGameLogic->findObjectByID(m_ra3SourceID);
	if (!src || src->isEffectivelyDead())
		return TRUE;
	if (ra3TechRotatedRangeLinesOn() &&
	    (src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || src->testStatus(OBJECT_STATUS_SOLD)))
		return TRUE;
	// CustomSageEngine (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) frozen (type 1) too
	return src->isDisabledByType(DISABLED_EMP) || src->isDisabledByType(DISABLED_PARALYZED) ||
		(src->isDisabledByType(DISABLED_SUBDUED) && RA3ObjectExtension::freezeTypeOn());
}

//-------------------------------------------------------------------------------------------------
Bool RA3TechUpgradeReceiver::ra3FindSourceOld()
{
	const RA3TechUpgradeReceiverModuleData *d = getRA3TechUpgradeReceiverModuleData();
	Object *obj = getObject();
	const RA3UpgradeTemplate *u = ra3Upgrade();
	if (!u)
		return FALSE;
	const Bool rotatedOn = ra3TechRotatedRangeLinesOn();
	if (rotatedOn)
	{
		Object *bestSrc = nullptr;
		Real bestDistSq = 1e30f;
		for (Object *src : objectsOf(obj->getControllingPlayer()))
		{
			if (src == obj || src->isEffectivelyDead() || !named(src, d->m_sources) || cannotSource(src) || !RA3ObjectExtension::hasUpgrade(src, u) ||
			    !RA3TechUpgrade::within(src, *obj->getPosition(), d->m_radius, d->m_rectangular))
				continue;
			const Real dx = src->getPosition()->x - obj->getPosition()->x;
			const Real dy = src->getPosition()->y - obj->getPosition()->y;
			const Real dsq = dx * dx + dy * dy;
			if (!bestSrc || dsq < bestDistSq)
			{
				bestSrc = src;
				bestDistSq = dsq;
			}
		}
		if (!bestSrc)
			return FALSE;
		if (!RA3ObjectExtension::hasUpgrade(obj, u))
			RA3ObjectExtension::giveUpgrade(obj, u);
		m_ra3SourceID = bestSrc->getID();
		if (getenv("CSE_RA3_TECH"))
			fprintf(stderr, "[ra3tech] frame %u %s %u: %s, source %s %u\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			        (unsigned)obj->getID(), u->getUpgradeName().str(), bestSrc->getTemplate()->getName().str(), (unsigned)bestSrc->getID());
		return TRUE;
	}
	for (Object *src : objectsOf(obj->getControllingPlayer()))
	{
		if (src == obj || src->isEffectivelyDead() || !named(src, d->m_sources) || cannotSource(src) || !RA3ObjectExtension::hasUpgrade(src, u) ||
		    !RA3TechUpgrade::within(obj, *src->getPosition(), d->m_radius, d->m_rectangular))
			continue;
		if (!RA3ObjectExtension::hasUpgrade(obj, u))
			RA3ObjectExtension::giveUpgrade(obj, u);
		m_ra3SourceID = src->getID();
		if (getenv("CSE_RA3_TECH"))
			fprintf(stderr, "[ra3tech] frame %u %s %u: %s, source %s %u\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			        (unsigned)obj->getID(), u->getUpgradeName().str(), src->getTemplate()->getName().str(), (unsigned)src->getID());
		return TRUE;
	}
	return FALSE;
}
