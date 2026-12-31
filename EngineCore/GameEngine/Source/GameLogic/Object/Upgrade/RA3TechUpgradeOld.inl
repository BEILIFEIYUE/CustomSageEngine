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

// RA3TechUpgradeOld.inl -- RA3TechUpgrade before its steps were Red Alert 3's own (CSE_RA3_TECH_STEPS_OLD=1), and Command & Conquer 3's and
// Kane's Wrath's. Part of RA3TechUpgrade.cpp; to go with the switch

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

/// the objects of `player`, in its objects' order (the same on every machine)
std::vector<Object *> objectsOf(const Player *player)
{
	std::vector<Object *> v;
	if (player)
		player->iterateObjects(collectObject, &v);
	return v;
}

/// each of its receivers (a factory has one for each clearance)
template <class F> void eachReceiver(const Object *obj, F f)
{
	static const NameKeyType key = NAMEKEY("RA3TechUpgradeReceiver");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			f(static_cast<RA3TechUpgradeReceiver *>(*m));
}

/// (79B450: EMP, status 141 POWERED_DOWN_EMP or 206 UNDER_FROZEN; under CSE_RA3_TECH_ROTATED_RANGE_LINES_OLD also UNDER_CONSTRUCTION / SOLD)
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
std::vector<Object *> RA3TechUpgrade::ra3InReach(const Player *player) const
{
	const RA3TechUpgradeModuleData *d = getRA3TechUpgradeModuleData();
	const Object *obj = getObject();
	std::vector<Object *> v;
	for (Object *o : objectsOf(player))
		if (o != obj && !o->isEffectivelyDead() && named(o, d->m_objects) && within(obj, *o->getPosition(), d->m_radius, d->m_rectangular))
			v.push_back(o);
	return v;
}

//-------------------------------------------------------------------------------------------------
std::vector<const RA3UpgradeTemplate *> RA3TechUpgrade::ra3Gives() const
{
	const RA3TechUpgradeModuleData *d = getRA3TechUpgradeModuleData();
	RA3UpgradeMaskType activation, conflicting;
	d->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	std::vector<const RA3UpgradeTemplate *> give;
	if (TheRA3UpgradeCenter)
	{
		for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades())
			if (u && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && activation.testForAny(u->getUpgradeMask()) && RA3ObjectExtension::hasUpgrade(getObject(), u))
				give.push_back(u);
	}
	return give;
}

//-------------------------------------------------------------------------------------------------
void RA3TechUpgrade::upgradeImplementationOld()
{
	const RA3TechUpgradeModuleData *d = getRA3TechUpgradeModuleData();
	const Object *obj = getObject();
	// (the upgrades that started it, those of its activation mask: what it hands on)
	RA3UpgradeMaskType activation, conflicting;
	d->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	std::vector<const RA3UpgradeTemplate *> give;
	if (TheRA3UpgradeCenter)
	{
		for (const RA3UpgradeTemplate *u : TheRA3UpgradeCenter->getAllUpgrades())
			if (u && activation.testForAny(u->getUpgradeMask()) && RA3ObjectExtension::hasUpgrade(obj, u))
				give.push_back(u);
	}
	// CustomSageEngine (rules 4, E91 11-29, GD-5 / R42C-11; 79B240, E1) handed on as the original's: to its own player's receivers within
	// its reach, each noting this as its source (ra3HandOn). CSE_RA3_DEP_TECH_SOURCE_OLD=1: to its own and its allies' objects
	// named, as before (below)
	if (RA3TechUpgradeReceiver::ra3TechSourceOn())
	{
		if (getenv("CSE_RA3_TECH"))
			fprintf(stderr, "[ra3tech] frame %u %s %u: %d upgrades handed on (sources noted)\n", TheGameLogic->getFrame(),
			        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)give.size());
		ra3HandOn(obj->getControllingPlayer());
		return;
	}
	const std::vector<Object *> targets = techNear(obj, d->m_objects, d->m_radius, d->m_rectangular);
	if (getenv("CSE_RA3_TECH"))
		fprintf(stderr, "[ra3tech] frame %u %s: %d upgrades to %d objects\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		        (int)give.size(), (int)targets.size());
	for (Object *o : targets)
		for (const RA3UpgradeTemplate *u : give)
			if (u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT && !RA3ObjectExtension::hasUpgrade(o, u))
				RA3ObjectExtension::giveUpgrade(o, u);
}

//-------------------------------------------------------------------------------------------------
void RA3TechUpgrade::ra3HandOnOld(const Player *player)
{
	if (ra3TechRotatedRangeLinesOn() && cannotSource(getObject()))
		return;
	const ObjectID self = getObject()->getID();
	const std::vector<const RA3UpgradeTemplate *> give = ra3Gives();
	if (give.empty())
		return;
	for (Object *o : ra3InReach(player))
		for (const RA3UpgradeTemplate *u : give)
		{
			RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
			if (!r || (RA3ObjectExtension::hasUpgrade(o, u) && (r->ra3SourceID() == self || !r->ra3SourceBroken())))
				continue;
			if (!RA3ObjectExtension::hasUpgrade(o, u))
				RA3ObjectExtension::giveUpgrade(o, u);
			r->ra3SetSource(self);
		}
}

//-------------------------------------------------------------------------------------------------
void RA3TechUpgrade::ra3TakeBackOld(const Player *player)
{
	const ObjectID self = getObject()->getID();
	const std::vector<const RA3UpgradeTemplate *> give = ra3Gives();
	if (give.empty())
		return;
	if (ra3TechRotatedRangeLinesOn())
	{
		for (Object *o : objectsOf(player))
		{
			if (!o || o == getObject() || o->isEffectivelyDead())
				continue;
			for (const RA3UpgradeTemplate *u : give)
			{
				RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
				if (!r || r->ra3SourceID() != self)
					continue;
				r->ra3SetSource(INVALID_ID);
				if (r->ra3FindSource())
					continue;
				if (RA3ObjectExtension::hasUpgrade(o, u))
					RA3ObjectExtension::removeUpgrade(o, u);
				if (getenv("CSE_RA3_TECH"))
					fprintf(stderr, "[ra3tech] frame %u %s %u: %s taken back (its source %u gone)\n", TheGameLogic->getFrame(),
					        o->getTemplate()->getName().str(), (unsigned)o->getID(), u->getUpgradeName().str(), (unsigned)self);
			}
		}
		return;
	}
	for (Object *o : ra3InReach(player))
		for (const RA3UpgradeTemplate *u : give)
		{
			RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u);
			if (!r)
				continue;
			if (RA3ObjectExtension::hasUpgrade(o, u))
				RA3ObjectExtension::removeUpgrade(o, u);
			if (r->ra3SourceID() == self)
				r->ra3SetSource(INVALID_ID);
			if (getenv("CSE_RA3_TECH"))
				fprintf(stderr, "[ra3tech] frame %u %s %u: %s taken back (its source %u gone)\n", TheGameLogic->getFrame(),
				        o->getTemplate()->getName().str(), (unsigned)o->getID(), u->getUpgradeName().str(), (unsigned)self);
		}
}

//-------------------------------------------------------------------------------------------------
void RA3TechUpgrade::ra3SourceWellOld()
{
	for (Object *o : ra3InReach(getObject()->getControllingPlayer()))
		eachReceiver(o, [&](RA3TechUpgradeReceiver *r)
		{
			const RA3UpgradeTemplate *u = r->ra3Upgrade();
			if (u && (!RA3ObjectExtension::hasUpgrade(o, u) || r->ra3SourceBroken()))
				r->ra3FindSource();
		});
}

//-------------------------------------------------------------------------------------------------
void RA3TechUpgrade::ra3NoteDisabledOld( Object *obj, DisabledType type, Bool on )
{
	// CustomSageEngine (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) the freeze (type 1) too
	if ((type != DISABLED_EMP && type != DISABLED_PARALYZED && !(type == DISABLED_SUBDUED && RA3ObjectExtension::freezeTypeOn())) || !obj ||
		!RA3TechUpgradeReceiver::ra3TechSourceOn())
		return;
	static const NameKeyType key = NAMEKEY("RA3TechUpgrade");
	Bool source = FALSE;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			source = TRUE;
			if (!on)
				static_cast<RA3TechUpgrade *>(*m)->ra3SourceWell();
		}
	if (!source || !on)
		return;
	const ObjectID id = obj->getID();
	for (Object *o : objectsOf(obj->getControllingPlayer()))
		eachReceiver(o, [&](RA3TechUpgradeReceiver *r)
		{
			if (r->ra3SourceID() == id)
				r->ra3FindSource();
		});
	if (getenv("CSE_RA3_TECH"))
		fprintf(stderr, "[ra3tech] frame %u %s %u: a source %s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
		        (unsigned)obj->getID(), on ? "broken" : "well");
}
