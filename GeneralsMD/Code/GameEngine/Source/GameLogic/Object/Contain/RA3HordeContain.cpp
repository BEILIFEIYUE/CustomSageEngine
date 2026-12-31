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

// RA3HordeContain.cpp -- SAGE 2.0 infantry squad container and member runtime (RA3HordeContain.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/ActionManager.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/CC3SpawnHordeMemberSpecialPower.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3HordeContainers.h"
#include "GameLogic/Module/RA3TunnelTeleportContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

namespace
{
// how often a squad looks at its members (more often while it moves), a member at its squad
const UnsignedInt SQUAD_FRAMES = 15;
const UnsignedInt MOVING_FRAMES = 5;

// CC3 1.9 0x65DF9F / 0x65DF29 (E1 + E2): squad members forward earned XP via m_experienceSink to the squad
// and mirror the squad's veterancy level.
void bindMemberExperience(Object *member, const Object *squad)
{
	const VeterancyLevel level = squad->getVeterancyLevel();
	if (ExperienceTracker *xp = member->getExperienceTracker())
	{
		xp->setExperienceSink(squad->getID());
		xp->setMinVeterancyLevel(level, FALSE);
	}
	if (Sage::sage2PathsOn())
	{
		if (RA3ExperienceTracker *rxp = RA3ObjectExtension::experienceTracker(member))
		{
			rxp->setExperienceSink(INVALID_ID);
			if (level > LEVEL_REGULAR)
				rxp->setMinVeterancyLevel(level, FALSE);
			rxp->setExperienceSink(squad->getID());
		}
	}
}

void syncMemberVeterancy(Object *member, const Object *squad, VeterancyLevel level)
{
	if (ExperienceTracker *xp = member->getExperienceTracker())
		if (xp->getVeterancyLevel() < level)
			xp->setMinVeterancyLevel(level, TRUE);
	if (Sage::sage2PathsOn())
	{
		if (RA3ExperienceTracker *rxp = RA3ObjectExtension::experienceTracker(member))
		{
			if (rxp->getVeterancyLevel() < level)
			{
				rxp->setExperienceSink(INVALID_ID);
				rxp->setMinVeterancyLevel(level, TRUE);
				rxp->setExperienceSink(squad->getID());
			}
		}
	}
}
const UnsignedInt MEMBER_FRAMES = 15;
// where the ones the ranks have no place for stand: on a ring this far from the middle
const Real SPARE_RADIUS = 15.0f;
// how far from its place a standing member may be, how far from the squad's way it may face, before it goes back
// or turns; how far the squad's goal may move before its members are sent again
const Real PLACE_TOLERANCE = 6.0f;
const Real FACING_TOLERANCE = 0.45f;		// (radians, about 25 degrees)
const Real GOAL_TOLERANCE = 5.0f;
// (63EC5F) at its place within this; its last step at most this part of its speed; it turns first when it is off by more (10 degrees)
const Real STANDS = 0.5f;
const Real STEP_OF_SPEED = 0.2f;
const Real TURNS_FIRST = 0.17453294f;
// (565398, 56539E: MaxNumMembersToForceToImmediatelyEnter, WaitToForceMemberToEnterDelay; Command & Conquer 3's data sets
// neither) so many members a frame are put into the container from where they are, this long after the last one got in
const Int FORCED_IN_AT_ONCE = 1;
const UnsignedInt FORCED_IN_AFTER = 5;
// (62D25D: A34448) out of a container, the squad goes to where it can stand when that is farther than this, but not too far
const Real STANDS_FARTHER = 10.0f;
const Real STANDS_AT_MOST = 150.0f;

/// the squad drives its members itself. GGC_CC3_HORDE_FORM_OLD=1: a move order to each
Bool hordeFormOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_FORM_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool bannerCarrierOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_BANNER_CARRIER_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool cc3HordeContainOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_CONTAIN_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// whether one may be given that target (599A03: PartitionFilterPossibleToAttack's 3 or 2)
Bool canAttack(const Object *attacker, const Object *target, CommandSourceType source)
{
	const CanAttackResult r = TheActionManager->getCanAttackObject(attacker, target, source, ATTACK_NEW_TARGET);
	return r == ATTACKRESULT_POSSIBLE || r == ATTACKRESULT_POSSIBLE_AFTER_MOVING;
}

/// a place (x forward, y to the left) around a middle, turned to a heading
Coord3D placeAt(const Coord3D &middle, const Coord2D &place, Real heading)
{
	const Real c = Cos(heading), s = Sin(heading);
	Coord3D pos = middle;
	pos.x += place.x * c - place.y * s;
	pos.y += place.x * s + place.y * c;
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	return pos;
}

Real distance2D(const Coord3D &a, const Coord3D &b)
{
	const Real dx = a.x - b.x, dy = a.y - b.y;
	return sqrtf(dx * dx + dy * dy);
}

/// the difference of two angles, in -PI..PI
Real angleBetween(Real a, Real b)
{
	Real d = a - b;
	while (d > PI)
		d -= 2 * PI;
	while (d < -PI)
		d += 2 * PI;
	return d;
}

/// whether it is inside a container: in it, or (a subway station) anywhere in the network it is one of
Bool insideOf(const Object *container, const Object *obj)
{
	return RA3TunnelContain::holds(container, obj);
}
} // namespace

// ================================================================================================
// RA3HordeContain
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3HordeContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Member",                        RA3HordeContainModuleData::parseMember,               nullptr, offsetof(RA3HordeContainModuleData, m_members) },
		{ "Rank",                          RA3HordeContainModuleData::parseRank,                 nullptr, offsetof(RA3HordeContainModuleData, m_ranks) },
		{ "ReleaseRanks",                  RA3HordeContainModuleData::parseInts,                 nullptr, offsetof(RA3HordeContainModuleData, m_releaseRanks) },
		{ "MeleeAttackLeashDistance",      INI::parseReal,                                       nullptr, offsetof(RA3HordeContainModuleData, m_leashDistance) },
		{ "SlowHordeMovement",             INI::parseBool,                                       nullptr, offsetof(RA3HordeContainModuleData, m_slowHordeMovement) },
		{ "UseSlowHordeMovement",          INI::parseBool,                                       nullptr, offsetof(RA3HordeContainModuleData, m_slowHordeMovement) },
		{ "FrontAngle",                    INI::parseReal,                                       nullptr, offsetof(RA3HordeContainModuleData, m_frontAngle) },
		{ "FlankedDelaySeconds",           INI::parseReal,                                       nullptr, offsetof(RA3HordeContainModuleData, m_flankedDelaySeconds) },
		{ "FlankedDurationSeconds",        INI::parseReal,                                       nullptr, offsetof(RA3HordeContainModuleData, m_flankedDurationSeconds) },
		{ "MinimumHordeSize",              INI::parseUnsignedInt,                                nullptr, offsetof(RA3HordeContainModuleData, m_minimumHordeSize) },
		{ "Formation",                     INI::parseAsciiString,                                nullptr, offsetof(RA3HordeContainModuleData, m_formation) },
		{ "BannerCarriersAllowed",         INI::parseAsciiStringVector,                          nullptr, offsetof(RA3HordeContainModuleData, m_bannerCarriersAllowed) },
		{ "BannerCarrierPosition",         RA3HordeContainModuleData::parseBannerCarrierPos,     nullptr, offsetof(RA3HordeContainModuleData, m_bannerCarrierPositions) },
		{ "MemberTemplateStatus",          RA3HordeContainModuleData::parseMemberTemplateStatus, nullptr, offsetof(RA3HordeContainModuleData, m_memberTemplateStatuses) },
		{ "SpawnBannerCarrierImmediately", INI::parseBool,                                       nullptr, offsetof(RA3HordeContainModuleData, m_spawnBannerCarrierImmediately) },
		{ "BannerCarrierByUpgradeOnly",    INI::parseBool,                                       nullptr, offsetof(RA3HordeContainModuleData, m_bannerCarrierByUpgradeOnly) },
		{ "Slots",                         INI::parseInt,                                        nullptr, offsetof(RA3HordeContainModuleData, m_maxSlots) },
		{ "DestroyHordeOnBannerDeath",     INI::parseBool,                                       nullptr, offsetof(RA3HordeContainModuleData, m_destroyHordeOnBannerDeath) },
		{ "ExitBannerCarrierWithHorde",    INI::parseBool,                                       nullptr, offsetof(RA3HordeContainModuleData, m_exitBannerCarrierWithHorde) },
		{ "FollowTheLeader",               INI::parseBool,                                       nullptr, offsetof(RA3HordeContainModuleData, m_followTheLeader) },
		{ "OnDeathBehavior",               CC3KWContainExtensions::parseHordeOnDeathBehavior,    nullptr, offsetof(RA3HordeContainModuleData, m_onDeathBehaviors) },
		{ "WiggleBehavior",                CC3KWContainExtensions::parseHordeWiggleBehavior,     nullptr, offsetof(RA3HordeContainModuleData, m_wiggleSpec) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/** "<unitType> <x> <y>" */
void RA3HordeContainModuleData::parseBannerCarrierPos(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	BannerCarrierPos bp;
	bp.unitType = ini->getNextToken();
	bp.pos.x = INI::scanReal(ini->getNextToken());
	bp.pos.y = INI::scanReal(ini->getNextToken());
	static_cast<std::vector<BannerCarrierPos> *>(store)->push_back(bp);
}

//-------------------------------------------------------------------------------------------------
/** "<thing> <status>" */
void RA3HordeContainModuleData::parseMemberTemplateStatus(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	MemberTemplateStatus mts;
	mts.thing = ini->getNextToken();
	mts.status = ini->getNextToken();
	static_cast<std::vector<MemberTemplateStatus> *>(store)->push_back(mts);
}

//-------------------------------------------------------------------------------------------------
/** "<object> <count>" */
void RA3HordeContainModuleData::parseMember(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Member m;
	m.thing = ini->getNextToken();
	const char *cnt = ini->getNextTokenOrNull();
	m.count = cnt ? INI::scanInt(cnt) : 1;
	static_cast<std::vector<Member> *>(store)->push_back(m);
}

//-------------------------------------------------------------------------------------------------
/** "<rank id> <object> <x> <y> <x> <y> ..." */
void RA3HordeContainModuleData::parseRank(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Rank r;
	r.id = INI::scanInt(ini->getNextToken());
	r.thing = ini->getNextToken();
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		Coord2D place;
		place.x = INI::scanReal(token);
		place.y = INI::scanReal(ini->getNextToken());
		r.places.push_back(place);
	}
	static_cast<std::vector<Rank> *>(store)->push_back(r);
}

//-------------------------------------------------------------------------------------------------
/** "<n> <n> ..." */
void RA3HordeContainModuleData::parseInts(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		static_cast<std::vector<Int> *>(store)->push_back(INI::scanInt(token));
}

//-------------------------------------------------------------------------------------------------
RA3HordeContain::RA3HordeContain( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_made(FALSE), m_goalSent(FALSE), m_lastIn(0), m_outUntil(0)
{
	m_goal.zero();
	// nobody sees it and it cannot be hurt: the AI takes its members for targets, not it
	getObject()->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_ATTACK_FROM_AI));
	// its first update: once the factory has let it out, or a script has put it down, where it stands is known
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
RA3HordeContain::~RA3HordeContain()
{
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::onBuildComplete()
{
	CC3KWContainExtensions::onHordeBuildCompleteExitBanner(this, getRA3HordeContainModuleData()->m_exitBannerCarrierWithHorde);
}

//-------------------------------------------------------------------------------------------------
Int RA3HordeContain::getUpdatePhaseSlot() const
{
	return (Sage::tiberiumGame() && !cc3HordeContainOn()) ? 0 : 1;
}

//-------------------------------------------------------------------------------------------------
RA3HordeContain *RA3HordeContain::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3HordeContain");
	return obj ? static_cast<RA3HordeContain *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
std::vector<ObjectID> RA3HordeContain::getMemberIDs() const
{
	std::vector<ObjectID> ids;
	for (const Slot &slot : m_members)
		ids.push_back(slot.id);
	return ids;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::makeMembers()
{
	const RA3HordeContainModuleData *d = getRA3HordeContainModuleData();
	Object *squad = getObject();
	m_made = TRUE;
	// the places of the ranks not yet taken
	std::vector<std::vector<Bool> > taken(d->m_ranks.size());
	for (size_t r = 0; r < d->m_ranks.size(); ++r)
		taken[r].assign(d->m_ranks[r].places.size(), FALSE);
	// a place for one of `thing`: in a rank of its own kind, else in any rank (the first not taken), else none
	auto takePlace = [&](const AsciiString &thing, Int &rank, Coord2D &place) -> Bool
	{
		for (int pass = 0; pass < 2; ++pass)
			for (size_t r = 0; r < d->m_ranks.size(); ++r)
			{
				if (pass == 0 && d->m_ranks[r].thing.compareNoCase(thing) != 0)
					continue;
				for (size_t i = 0; i < taken[r].size(); ++i)
					if (!taken[r][i])
					{
						taken[r][i] = TRUE;
						rank = d->m_ranks[r].id;
						place = d->m_ranks[r].places[i];
						return TRUE;
					}
			}
		return FALSE;
	};
	Int total = 0;
	for (const RA3HordeContainModuleData::Member &m : d->m_members)
		total += m.count;
	const Real angle = squad->getOrientation();
	Int spare = 0;
	std::string made;	// (the report below)
	for (const RA3HordeContainModuleData::Member &m : d->m_members)
	{
		const ThingTemplate *tt = TheThingFactory->findTemplate(m.thing);
		if (tt == nullptr)
		{
			made += std::string(" ") + m.thing.str() + " (no such object)";
			continue;
		}
		const size_t before = m_members.size();
		for (Int k = 0; k < m.count; ++k)
		{
			Slot slot;
			if (!takePlace(m.thing, slot.rank, slot.place))
			{
				// (around the middle, evenly)
				const Real a = 2 * PI * (Real)spare++ / (Real)std::max(1, total);
				slot.rank = 0;
				slot.place.x = SPARE_RADIUS * Cos(a);
				slot.place.y = SPARE_RADIUS * Sin(a);
			}
			Object *member = TheThingFactory->newObject(tt, squad->getTeam());
			if (member == nullptr)
				continue;
			const Coord3D pos = placeAt(*squad->getPosition(), slot.place, angle);
			member->setOrientation(angle);
			member->setPosition(&pos);
			member->setProducer(squad);
			if (RA3HordeMemberUpdate *mu = RA3HordeMemberUpdate::of(member))
				mu->onEnslave(squad);
			// what it earns is its squad's (as a stinger soldier's is its site's); it is at least as seasoned as its squad
			bindMemberExperience(member, squad);
			// (as a factory's unit: its create modules' build-complete work)
			for (BehaviorModule **bm = member->getBehaviorModules(); *bm; ++bm)
				if (CreateModuleInterface *create = (*bm)->getCreate())
					create->onBuildComplete();
			slot.id = member->getID();
			m_members.push_back(slot);
		}
		made += std::string(" ") + m.thing.str() + " x" + std::to_string((int)(m_members.size() - before));
	}
	if (bannerCarrierOn())
	{
		const Bool spawnInitialBanner = d->m_exitBannerCarrierWithHorde
			? CC3KWContainExtensions::kwHordeExtOn()
			: (d->m_spawnBannerCarrierImmediately && !d->m_bannerCarrierByUpgradeOnly);
		if (m_bannerCarrierGranted || spawnInitialBanner)
		{
			m_bannerCarrierGranted = TRUE;
			if (const ObjectID bcId = addBannerCarrier(); bcId != INVALID_ID)
			{
				if (const Object *bc = TheGameLogic->findObjectByID(bcId))
					made += std::string(" ") + bc->getTemplate()->getName().str() + " x1(banner)";
			}
		}
		syncMemberTemplateStatuses();
	}
	// (GGC_RA3_DRAWREPORT=1: tools/sage/drawcheck.py counts a squad drawn when its members are)
	static const bool report = getenv("GGC_RA3_DRAWREPORT") && getenv("GGC_RA3_DRAWREPORT")[0] == '1';
	static std::set<const ThingTemplate *> told;
	if (report && told.insert(squad->getTemplate()).second)
		fprintf(stderr, "[ra3horde] %s: %d members:%s\n", squad->getTemplate()->getName().str(), (int)m_members.size(), made.c_str());
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x65DF9F: spawn squad banner carrier from BannerCarriersAllowed at BannerCarrierPosition.
ObjectID RA3HordeContain::addBannerCarrier()
{
	if (!bannerCarrierOn())
		return INVALID_ID;
	const RA3HordeContainModuleData *d = getRA3HordeContainModuleData();
	Object *squad = getObject();
	if (squad == nullptr || squad->isEffectivelyDead() ||
	    (d->m_bannerCarriersAllowed.empty() && d->m_bannerCarrierPositions.empty()))
		return INVALID_ID;
	if (m_bannerCarrierID != INVALID_ID)
	{
		if (Object *existing = TheGameLogic->findObjectByID(m_bannerCarrierID))
		{
			if (!existing->isEffectivelyDead() && !existing->isDestroyed())
				return m_bannerCarrierID;
		}
		m_bannerCarrierID = INVALID_ID;
	}

	const AsciiString &bcName = !d->m_bannerCarriersAllowed.empty()
		? d->m_bannerCarriersAllowed.front()
		: d->m_bannerCarrierPositions.front().unitType;
	const ThingTemplate *tt = TheThingFactory ? TheThingFactory->findTemplate(bcName) : nullptr;
	if (tt == nullptr)
		return INVALID_ID;

	Slot slot;
	slot.rank = 0;
	slot.place.x = 0.0f;
	slot.place.y = 0.0f;
	for (const RA3HordeContainModuleData::BannerCarrierPos &bp : d->m_bannerCarrierPositions)
	{
		if (bp.unitType.compareNoCase(bcName) == 0 || tt->isEquivalentTo(TheThingFactory->findTemplate(bp.unitType)))
		{
			slot.place = bp.pos;
			break;
		}
	}

	Object *member = TheThingFactory->newObject(tt, squad->getTeam());
	if (member == nullptr)
		return INVALID_ID;

	const Real angle = squad->getOrientation();
	const Coord3D pos = placeAt(*squad->getPosition(), slot.place, angle);
	member->setOrientation(angle);
	member->setPosition(&pos);
	member->setProducer(squad);
	if (RA3HordeMemberUpdate *mu = RA3HordeMemberUpdate::of(member))
		mu->onEnslave(squad);
	bindMemberExperience(member, squad);
	for (BehaviorModule **bm = member->getBehaviorModules(); *bm; ++bm)
		if (CreateModuleInterface *create = (*bm)->getCreate())
			create->onBuildComplete();

	slot.id = member->getID();
	m_bannerCarrierID = slot.id;
	if (d->m_followTheLeader)
		m_members.insert(m_members.begin(), slot);
	else
		m_members.push_back(slot);

	if (Object *container = squad->getContainedBy())
		membersIn(container);
	else
		m_goalSent = FALSE;

	syncMemberTemplateStatuses();
	return m_bannerCarrierID;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::grantBannerCarrier()
{
	if (!bannerCarrierOn())
		return;
	m_bannerCarrierGranted = TRUE;
	if (m_made)
		addBannerCarrier();
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::syncMemberTemplateStatuses()
{
	if (!bannerCarrierOn())
		return;
	const RA3HordeContainModuleData *d = getRA3HordeContainModuleData();
	Object *squad = getObject();
	if (squad == nullptr || d->m_memberTemplateStatuses.empty())
		return;

	for (const RA3HordeContainModuleData::MemberTemplateStatus &mts : d->m_memberTemplateStatuses)
	{
		if (mts.thing.isEmpty() || mts.status.isEmpty())
			continue;
		const ThingTemplate *wantTmpl = TheThingFactory ? TheThingFactory->findTemplate(mts.thing) : nullptr;
		Bool present = FALSE;
		for (const Slot &slot : m_members)
		{
			const Object *mem = TheGameLogic->findObjectByID(slot.id);
			if (mem == nullptr || mem->isEffectivelyDead() || mem->isDestroyed())
				continue;
			if (mem->getTemplate()->getName().compareNoCase(mts.thing) == 0 ||
			    (wantTmpl != nullptr && mem->getTemplate()->isEquivalentTo(wantTmpl)))
			{
				present = TRUE;
				break;
			}
		}
		RA3WeaponStatuses::set(squad, mts.status.str(), present);
		const Int bit = ObjectStatusMaskType::getSingleBitFromName(mts.status.str());
		if (bit >= 0)
		{
			if (present)
				squad->setStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit));
			else
				squad->clearStatus(MAKE_OBJECT_STATUS_MASK((ObjectStatusTypes)bit));
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Places are taken from the front: the first gap, by the nearest of the first rank behind it that has one */
//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::fillGap()
{
	auto indexOf = [this]( const Slot &slot ) -> Int
	{
		Int n = 0;
		for (const RA3HordeContainModuleData::Rank &r : getRA3HordeContainModuleData()->m_ranks)
			for (const Coord2D &p : r.places)
			{
				if (r.id == slot.rank && p.x == slot.place.x && p.y == slot.place.y)
					return n;
				++n;
			}
		return n;
	};
	size_t first = m_gaps.size();
	for (size_t i = 0; i < m_gaps.size(); ++i)
		if (first == m_gaps.size() || indexOf(m_gaps[i]) < indexOf(m_gaps[first]))
			first = i;
	if (first == m_gaps.size())
		return FALSE;
	const Slot gap = m_gaps[first];
	const Int at = indexOf(gap);
	Slot *best = nullptr;
	Int rank = 99;
	Real nearest = 99999.0f;
	for (Slot &slot : m_members)
	{
		if (indexOf(slot) <= at || slot.rank > rank || slot.rank <= gap.rank)
			continue;
		const Real dx = gap.place.x - slot.place.x, dy = gap.place.y - slot.place.y;
		if (dx * dx + dy * dy < nearest)
		{
			nearest = dx * dx + dy * dy;
			rank = slot.rank;
			best = &slot;
		}
	}
	if (best == nullptr)
		return FALSE;
	m_gaps[first].rank = best->rank;
	m_gaps[first].place = best->place;
	best->rank = gap.rank;
	best->place = gap.place;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::driveMember( Object *member, const Coord3D &place, Real angle )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(member->getAI());
	AIUpdateInterface *squadAI = getObject()->getAI();
	if (ai == nullptr || squadAI == nullptr || !ai->hasCurLocomotor())
		return;
	const Bool cc3MoveAnim = Sage::cc3HordeMoveAnimOn() ? TRUE : FALSE;
	const Bool squadMoves = squadAI->isMoving();
	const Coord3D pos = *member->getPosition();
	const Real dist = distance2D(place, pos);
	const BodyDamageType condition = member->getBodyModule()->getDamageState();
	const Real off = angleBetween(angle, member->getOrientation());
	if (dist <= STANDS)
	{
		// there: round to its angle, as fast as it turns (KW 1.02 0x00665E9F clears bit 61 MODELCONDITION_MOVING)
		const Real turn = ai->getRA3CurLocomotor()->getMaxTurnRate(condition);
		if (cc3MoveAnim)
			member->clearModelConditionState(MODELCONDITION_MOVING);
		ai->setLocomotorGoalNone();
		if (off != 0.0f)
			member->setOrientation(normalizeAngle(member->getOrientation() + std::max(-turn, std::min(turn, off))));
		return;
	}
	const Real step = std::min(ai->getRA3CurLocomotor()->getMaxAcceleration(condition), ai->getRA3CurLocomotor()->getMaxSpeedForCondition(condition) * STEP_OF_SPEED);
	if (step > dist)
	{
		if (cc3MoveAnim)
			member->clearModelConditionState(MODELCONDITION_MOVING);
		if (fabs(off) > TURNS_FIRST)
		{
			ai->setLocomotorGoalOrientation(angle);
			ai->wakeAIUpNow();
		}
		else
		{
			ai->setLocomotorGoalNone();
			if (!squadMoves)
			{
				Coord3D to = place;
				to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
				member->setPosition(&to);
			}
		}
		return;
	}
	ai->setExplicitGoalDistance(dist + ( squadMoves ? squadAI->getLocomotorDistanceToGoal() : 0.0f ));
	ai->setLocomotorGoalPositionExplicit(place);
	// KW 1.02 0x00680E4A -> 0x00665E9F: explicit formation goal drives gait only in RA3Mover::showGait, so set bit 61 MODELCONDITION_MOVING here
	if (cc3MoveAnim)
		member->setModelConditionState(MODELCONDITION_MOVING);
	// (its AI sleeps while it is idle: not an order, so nothing else wakes it)
	ai->wakeAIUpNow();
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::placeMembers()
{
	const RA3HordeContainModuleData *d = getRA3HordeContainModuleData();
	if (CC3KWContainExtensions::placeFollowTheLeaderWithWiggle(this, d->m_wiggleSpec, m_wigglePhase))
		return;
	if (CC3SpawnHordeMemberSpecialPower::placeFollowTheLeader(this))
		return;
	Object *squad = getObject();
	AIUpdateInterface *ai = squad->getAI();
	if (ai == nullptr)
		return;
	const Bool cc3MoveAnim = Sage::cc3HordeMoveAnimOn() ? TRUE : FALSE;
	const Bool squadMoves = ai->isMoving();
	const Real heading = squad->getOrientation();
	const Real c = Cos(heading), s = Sin(heading);
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		AIUpdateInterface *mai = member ? member->getAI() : nullptr;
		if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType(DISABLED_HELD))
			continue;
		const Coord3D place = placeAt(*squad->getPosition(), slot.place, heading);
		const Coord3D pos = *member->getPosition();
		// on the move no one stays behind to fight: too far from the squad and from its place, it gives up what it does
		const Bool busy = attackOn();
		if (squadMoves && ( busy ? !mai->isBusy() : !mai->isIdle() ))
		{
			const Real apart = std::max(0.0f, distance2D(pos, *squad->getPosition()) - member->getGeometryInfo().getBoundingCircleRadius() -
				squad->getGeometryInfo().getBoundingCircleRadius());
			if (std::min(apart, distance2D(pos, place)) > d->m_leashDistance)
			{
				if (busy)
					RA3Orders::aiBusy(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
				else
					RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
			}
		}
		if (mai->isAttacking())
		{
			if (cc3MoveAnim && !mai->isMoving())
				member->clearModelConditionState(MODELCONDITION_MOVING);
			continue;
		}
		// (63EC5F) in formation it is the squad that looks for targets
		if (busy && !mai->isBusy() && ( squadMoves || mai->isIdle() ))
			RA3Orders::aiBusy(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
		// one ahead of its place waits for the squad (KW 1.02 0x00681159 clears bit 61 MODELCONDITION_MOVING)
		if (squadMoves && d->m_slowHordeMovement && ( place.x - pos.x ) * c + ( place.y - pos.y ) * s < 0.0f)
		{
			if (cc3MoveAnim)
				member->clearModelConditionState(MODELCONDITION_MOVING);
			mai->setLocomotorGoalNone();
			continue;
		}
		driveMember(member, place, heading);
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::attackOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_ATTACK_OLD");
	return hordeFormOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::onOrder( AICommandType command, const Object *target )
{
	// (10, 48; not one in a container: 61BD26)
	if (!attackOn() || command == AICMD_FOLLOW_EXITPRODUCTION_PATH || command == AICMD_MOVE_AWAY_FROM_UNIT ||
	    getObject()->getContainedBy() != nullptr)
		return;
	if (command != AICMD_ATTACK_OBJECT && command != AICMD_FORCE_ATTACK_OBJECT)
		target = nullptr;
	const Object *targetSquad = RA3HordeMemberUpdate::squadOf(target);
	for (const Slot &slot : m_members)
	{
		Object *member = slot.away ? nullptr : TheGameLogic->findObjectByID(slot.id);
		AIUpdateInterface *mai = member && !member->isEffectivelyDead() && !member->isDisabledByType(DISABLED_HELD) ? member->getAI() : nullptr;
		if (mai == nullptr || mai->isBusy())
			continue;
		// (608E49) at it already, or at one of the same squad
		const Object *mine = mai->isAttacking() ? mai->getCurrentVictim() : nullptr;
		const Object *mineSquad = RA3HordeMemberUpdate::squadOf(mine);
		if (target != nullptr && mine != nullptr && ( mine == target || mineSquad == target || ( mineSquad != nullptr && mineSquad == targetSquad ) ))
			continue;
		RA3Orders::aiBusy(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
	}
}

//-------------------------------------------------------------------------------------------------
Object *RA3HordeContain::pickFor( const Object *attacker, CommandSourceType source ) const
{
	std::vector<Object *> left;
	for (const Slot &slot : m_members)
		if (Object *member = TheGameLogic->findObjectByID(slot.id))
			if (!member->isEffectivelyDead())
				left.push_back(member);
	while (!left.empty())
	{
		const Int i = GameLogicRandomValue(0, (Int)left.size() - 1);
		if (canAttack(attacker, left[i], source))
			return left[i];
		left[i] = left.back();
		left.pop_back();
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Object *RA3HordeContain::getSpeaker() const
{
	Object *first = nullptr;
	for (const Slot &slot : m_members)
		if (Object *member = TheGameLogic->findObjectByID(slot.id))
			if (!member->isEffectivelyDead() && (first == nullptr || member->getID() < first->getID()))
				first = member;
	return first;
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::aimsAt( const Object *victim ) const
{
	const Object *squad = getObject();
	const Weapon *weapon = squad->getCurrentWeapon();
	if (weapon == nullptr || !weapon->isWithinAttackRange(squad, victim))
		return FALSE;
	const Real aim = std::max(0.035f, weapon->getAimDelta());
	const Coord3D *from = squad->getPosition(), *to = victim->getPosition();
	return fabs(angleBetween(DETMATH_atan2f(to->y - from->y, to->x - from->x), squad->getOrientation())) <= aim;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::attackWith( Object *victim )
{
	const CommandSourceType source = getObject()->getAI()->getLastCommandSource();
	const RA3HordeContain *enemySquad = RA3HordeContain::of(victim);
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		AIUpdateInterface *mai = member ? member->getAI() : nullptr;
		if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType(DISABLED_HELD))
			continue;
		Object *mine = mai->getCurrentVictim();
		if (mine != nullptr && mine->isEffectivelyDead())
			mine = nullptr;
		Object *target = nullptr;
		if (enemySquad == nullptr)
			target = canAttack(member, victim, source) ? victim : nullptr;
		else if (mine != nullptr && RA3HordeMemberUpdate::squadOf(mine) == victim && canAttack(member, mine, source))
			target = mine;	// (599BA3, 59E3B8) the one it has, while it can
		else
			target = enemySquad->pickFor(member, source);
		if (target == nullptr)
		{
			// (6158EA) free to find one of its own
			if (mai->isBusy())
				RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
			continue;
		}
		if (target != mine || !mai->isAttacking())
			RA3Orders::aiAttackObject(mai, RA3Orders::ORIGIN_SQUAD, target, NO_MAX_SHOTS_LIMIT, source);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::setSlowest()
{
	Real slowest = FAST_AS_POSSIBLE;
	for (const Slot &slot : m_members)
		if (const Object *member = TheGameLogic->findObjectByID(slot.id))
			if (const AIUpdateInterface *mai = member->getAI())
				if (mai->hasCurLocomotor())
					slowest = std::min(slowest, mai->getCurLocomotorSpeed());
	if (slowest < FAST_AS_POSSIBLE)
		getObject()->getAI()->setDesiredSpeed(slowest);
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::formUp()
{
	const RA3HordeContainModuleData *d = getRA3HordeContainModuleData();
	Object *squad = getObject();
	AIUpdateInterface *ai = squad->getAI();
	if (ai == nullptr)
		return FALSE;
	if (Object *victim = ai->getCurrentVictim())
		if (!victim->isEffectivelyDead())
		{
			const Object *aimedAt = victim;
			if (Object *victimSquad = RA3HordeMemberUpdate::squadOf(victim))
				if (victimSquad != squad && !victimSquad->isEffectivelyDead() && RA3HordeContain::of(victimSquad))
				{
					if (ai->getLastCommandSource() != CMD_FROM_AI)
						RA3Orders::aiAttackObject(ai, RA3Orders::ORIGIN_SQUAD, victimSquad, NO_MAX_SHOTS_LIMIT, ai->getLastCommandSource());
					victim = victimSquad;
				}
			m_goalSent = FALSE;
			if (attackOn())
			{
				// (6158EA) let go once it stands within its reach, turned to it; till then they come along
				if (aimsAt(aimedAt))
				{
					attackWith(victim);
					return TRUE;
				}
				if (ai->isMoving() && d->m_slowHordeMovement)
					setSlowest();
				placeMembers();
				return TRUE;
			}
			const RA3HordeContain *enemySquad = RA3HordeContain::of(victim);
			for (const Slot &slot : m_members)
			{
				Object *member = TheGameLogic->findObjectByID(slot.id);
				AIUpdateInterface *mai = member ? member->getAI() : nullptr;
				if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType(DISABLED_HELD))
					continue;
				const Object *mine = mai->getCurrentVictim();
				const Bool fighting = mine != nullptr && !mine->isEffectivelyDead();
				const RA3HordeMemberUpdate *mineAsMember = fighting ? RA3HordeMemberUpdate::of(mine) : nullptr;
				const Bool onSquadsTarget = fighting &&
					(mine == victim || (enemySquad && mineAsMember && mineAsMember->getSlaverID() == victim->getID()));
				const Bool released = std::find(d->m_releaseRanks.begin(), d->m_releaseRanks.end(), slot.rank) != d->m_releaseRanks.end();
				if (onSquadsTarget || (fighting && released))
					continue;
				Object *target = enemySquad ? enemySquad->getNearestMember(member) : victim;
				if (target != nullptr)
					RA3Orders::aiAttackObject(mai, RA3Orders::ORIGIN_SQUAD, target, NO_MAX_SHOTS_LIMIT, ai->getLastCommandSource());
			}
			return TRUE;
		}
	const Bool moving = ai->isMoving();
	if (moving && d->m_slowHordeMovement)
		setSlowest();
	if (hordeFormOn())
	{
		placeMembers();
		return moving;
	}
	if (moving)
	{
		const Coord3D *goal = ai->getGoalPosition();
		if (goal == nullptr || (m_goalSent && distance2D(*goal, m_goal) < GOAL_TOLERANCE))
			return TRUE;
		m_goal = *goal;
		m_goalSent = TRUE;
		const Coord3D *pos = squad->getPosition();
		const Real dx = goal->x - pos->x, dy = goal->y - pos->y;
		const Real heading = dx * dx + dy * dy > 1.0f ? DETMATH_atan2f(dy, dx) : squad->getOrientation();
		for (const Slot &slot : m_members)
		{
			Object *member = TheGameLogic->findObjectByID(slot.id);
			AIUpdateInterface *mai = member ? member->getAI() : nullptr;
			if (mai == nullptr || member->isEffectivelyDead() || member->isDisabledByType(DISABLED_HELD))
				continue;
			const Coord3D place = placeAt(*goal, slot.place, heading);
			RA3Orders::aiMoveToPosition(mai, RA3Orders::ORIGIN_SQUAD, &place, CMD_FROM_AI);
		}
		return TRUE;
	}
	m_goalSent = FALSE;
	const Real heading = squad->getOrientation();
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		AIUpdateInterface *mai = member ? member->getAI() : nullptr;
		if (mai == nullptr || member->isEffectivelyDead() || !mai->isIdle() || member->isDisabledByType(DISABLED_HELD))
			continue;
		const Coord3D place = placeAt(*squad->getPosition(), slot.place, heading);
		if (distance2D(*member->getPosition(), place) > PLACE_TOLERANCE)
			RA3Orders::aiMoveToPosition(mai, RA3Orders::ORIGIN_SQUAD, &place, CMD_FROM_AI);
		else if (fabs(angleBetween(member->getOrientation(), heading)) > FACING_TOLERANCE)
		{
			Coord3D ahead = *member->getPosition();
			ahead.x += 50.0f * Cos(heading);
			ahead.y += 50.0f * Sin(heading);
			RA3Orders::aiFacePosition(mai, RA3Orders::ORIGIN_SQUAD, &ahead, CMD_FROM_AI);
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Real RA3HordeContain::getFarthestFromPlace() const
{
	const Object *squad = getObject();
	Real farthest = 0;
	for (const Slot &slot : m_members)
		if (const Object *member = TheGameLogic->findObjectByID(slot.id))
			farthest = std::max(farthest, distance2D(*member->getPosition(), placeAt(*squad->getPosition(), slot.place, squad->getOrientation())));
	return farthest;
}

//-------------------------------------------------------------------------------------------------
Object *RA3HordeContain::getNearestMember(const Object *from) const
{
	Object *best = nullptr;
	Real bestDist = 0;
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->getContainedBy() != nullptr)
			continue;
		const Real dist = from ? distance2D(*member->getPosition(), *from->getPosition()) : 0;
		if (best == nullptr || dist < bestDist)
		{
			best = member;
			bestDist = dist;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
Object *RA3HordeContain::getNearestMemberTo(const Coord3D &pos) const
{
	Object *best = nullptr;
	Real bestDist = 0;
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->getContainedBy() != nullptr)
			continue;
		const Real dist = distance2D(*member->getPosition(), pos);
		if (best == nullptr || dist < bestDist)
		{
			best = member;
			bestDist = dist;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::takesSquads(const Object *container)
{
	if (RA3TunnelTeleportContain::of(container) != nullptr)
		return FALSE;
	return RA3HordeTransportContain::of(container) != nullptr || RA3HordeGarrisonContain::of(container) != nullptr ||
	       RA3TunnelContain::of(container) != nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 0x5FBE70 (CC3 E2): check whether this squad needs medical bay healing or member/banner replenishment.
Bool RA3HordeContain::needsHealContain() const
{
	const RA3HordeContainModuleData *d = getRA3HordeContainModuleData();
	Int expectedRegular = 0;
	for (const RA3HordeContainModuleData::Member &m : d->m_members)
		expectedRegular += m.count;

	Int livingRegular = 0;
	Bool bannerAlive = FALSE;
	for (const Slot &slot : m_members)
	{
		const Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->isDestroyed())
			continue;
		if (slot.id == m_bannerCarrierID)
			bannerAlive = TRUE;
		else
			++livingRegular;
		if (const BodyModuleInterface *body = member->getBodyModule())
		{
			if (body->getHealth() < body->getMaxHealth())
				return TRUE;
		}
	}

	if (livingRegular < expectedRegular)
		return TRUE;
	if (m_bannerCarrierGranted && !d->m_bannerCarriersAllowed.empty() && !bannerAlive)
		return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 0x62E720 (CC3 E2): respawn missing granted banner carrier and missing regular members at 50%
/// initial health and place them inside container before exitObjectViaDoor walks everyone out.
void RA3HordeContain::replenishFromHealContain(Object *container)
{
	Object *squad = getObject();
	if (squad == nullptr || squad->isEffectivelyDead() || TheThingFactory == nullptr)
		return;
	const RA3HordeContainModuleData *d = getRA3HordeContainModuleData();
	ContainModuleInterface *contain = container ? container->getContain() : nullptr;

	// 1. Replenish granted banner carrier if missing/dead (0x62E720: setInitialHealth(50)).
	if (m_bannerCarrierGranted && !d->m_bannerCarriersAllowed.empty())
	{
		Bool bannerAlive = FALSE;
		if (m_bannerCarrierID != INVALID_ID)
		{
			if (const Object *bc = TheGameLogic->findObjectByID(m_bannerCarrierID))
				bannerAlive = !bc->isEffectivelyDead() && !bc->isDestroyed();
		}
		if (!bannerAlive)
		{
			m_bannerCarrierID = INVALID_ID;
			const ObjectID newBcID = addBannerCarrier();
			if (Object *newBc = TheGameLogic->findObjectByID(newBcID))
			{
				if (BodyModuleInterface *bcBody = newBc->getBodyModule())
					bcBody->setInitialHealth(50);
				if (contain != nullptr && newBc->getContainedBy() != container)
				{
					contain->enableLoadSounds(FALSE);
					contain->addToContain(newBc);
					contain->enableLoadSounds(TRUE);
				}
			}
		}
	}

	// 2. Replenish missing regular members per Member spec at 50% initial health (0x62E720).
	const Real angle = squad->getOrientation();
	Int totalExpected = 0;
	for (const RA3HordeContainModuleData::Member &m : d->m_members)
		totalExpected += m.count;
	Int spare = (Int)m_members.size();

	for (const RA3HordeContainModuleData::Member &m : d->m_members)
	{
		const ThingTemplate *tt = TheThingFactory->findTemplate(m.thing);
		if (tt == nullptr || m.count <= 0)
			continue;

		Int have = 0;
		for (const Slot &slot : m_members)
		{
			if (slot.id == m_bannerCarrierID)
				continue;
			const Object *mem = TheGameLogic->findObjectByID(slot.id);
			if (mem == nullptr || mem->isEffectivelyDead() || mem->isDestroyed())
				continue;
			if (mem->getTemplate()->getName().compareNoCase(m.thing) == 0 || mem->getTemplate()->isEquivalentTo(tt))
				++have;
		}

		for (Int k = have; k < m.count; ++k)
		{
			Slot slot;
			if (!m_gaps.empty())
			{
				slot = m_gaps.back();
				m_gaps.pop_back();
			}
			else
			{
				const Real a = 2 * PI * (Real)(spare++) / (Real)std::max(1, totalExpected);
				slot.rank = 0;
				slot.place.x = SPARE_RADIUS * Cos(a);
				slot.place.y = SPARE_RADIUS * Sin(a);
			}
			slot.away = FALSE;

			Object *member = TheThingFactory->newObject(tt, squad->getTeam());
			if (member == nullptr)
				continue;
			const Coord3D pos = container ? *container->getPosition() : placeAt(*squad->getPosition(), slot.place, angle);
			member->setOrientation(angle);
			member->setPosition(&pos);
			member->setProducer(squad);
			if (RA3HordeMemberUpdate *mu = RA3HordeMemberUpdate::of(member))
				mu->onEnslave(squad);
			bindMemberExperience(member, squad);
			for (BehaviorModule **bm = member->getBehaviorModules(); *bm; ++bm)
				if (CreateModuleInterface *create = (*bm)->getCreate())
					create->onBuildComplete();
			if (BodyModuleInterface *mBody = member->getBodyModule())
				mBody->setInitialHealth(50);

			slot.id = member->getID();
			m_members.push_back(slot);

			if (contain != nullptr && member->getContainedBy() != container)
			{
				contain->enableLoadSounds(FALSE);
				contain->addToContain(member);
				contain->enableLoadSounds(TRUE);
			}
		}
	}

	syncMemberTemplateStatuses();
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::membersTeleport(const Coord3D &to, Real heading)
{
	// (62DCBF, from 6271B2) places taken anew, then each member at its place as it is
	const char *old = GGC_LOGIC_ENV("GGC_CC3_TELEPORT_OLD");
	const Bool exact = hordeFormOn() && !(old != nullptr && old[0] == '1');
	if (exact)
		rerank();
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->getContainedBy() != nullptr)
			continue;
		Coord3D place = placeAt(to, slot.place, heading);
		AIUpdateInterface *mai = member->getAI();
		if (exact)
			place.z = TheTerrainLogic->getGroundHeight(place.x, place.y);
		else if (mai != nullptr)
			TheAI->pathfinder()->adjustToPossibleDestination(member, mai->getPathfindLocoProps(), &place);
		member->setPosition(&place);
		member->setOrientation(heading);
		if (mai != nullptr)
			RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
	}
	m_goalSent = FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::enterOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_HORDE_ENTER_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::isMemberOfOneInside(const Object *obj, const Object *container)
{
	const Object *squad = RA3HordeMemberUpdate::squadOf(obj);
	return squad != nullptr && container != nullptr && insideOf(container, squad);
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::anyAway() const
{
	for (const Slot &slot : m_members)
		if (slot.away)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::mayEnter(const Object *container) const
{
	const Object *squad = getObject();
	const ContainModuleInterface *contain = container ? container->getContainFor(squad, TRUE) : nullptr;
	return contain != nullptr && squad->getContainedBy() == nullptr && contain->isValidContainerFor(squad, TRUE);
}

//-------------------------------------------------------------------------------------------------
Bool RA3HordeContain::isMemberWithin(const Coord3D &place, Real radius) const
{
	for (const Slot &slot : m_members)
	{
		const Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead())
			continue;
		const Coord3D &pos = *member->getPosition();
		const Real dx = pos.x - place.x, dy = pos.y - place.y, dz = pos.z - place.z;
		if (radius * radius >= dx * dx + dy * dy + dz * dz)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::enter(Object *container, CommandSourceType cmdSource)
{
	Object *squad = getObject();
	ContainModuleInterface *contain = container->getContainFor(squad, TRUE);
	for (Slot &slot : m_members)
		slot.away = TRUE;
	m_lastIn = 0;
	m_goalSent = FALSE;
	contain->addToContain(squad);
	if (squad->getContainedBy() == nullptr)
	{
		for (Slot &slot : m_members)
			slot.away = FALSE;
		return;
	}
	for (const Slot &slot : m_members)
		if (Object *member = TheGameLogic->findObjectByID(slot.id))
			if (AIUpdateInterface *mai = member->getAI())
				if (!member->isEffectivelyDead())
					RA3Orders::aiEnter(mai, RA3Orders::ORIGIN_SQUAD, container, cmdSource);
	setWakeFrame(squad, UPDATE_SLEEP(1));
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::onMemberIn(ObjectID member)
{
	for (Slot &slot : m_members)
		if (slot.id == member && slot.away)
		{
			slot.away = FALSE;
			m_lastIn = anyAway() ? TheGameLogic->getFrame() : 0;
			return;
		}
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::sendIn(Object *container)
{
	ContainModuleInterface *contain = container->getContain();
	if (contain == nullptr || container->isEffectivelyDead())
		return;
	Int forced = 0;
	for (size_t i = 0; i < m_members.size(); ++i)
	{
		Object *member = m_members[i].away ? TheGameLogic->findObjectByID(m_members[i].id) : nullptr;
		if (member == nullptr || member->isEffectivelyDead())
			continue;
		if (member->getContainedBy() != nullptr)
		{
			if (insideOf(container, member))
				onMemberIn(member->getID());
			continue;
		}
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(member->getAI());
		if (ai == nullptr)
			continue;
		// (5C1CCD) as near its middle as its locomotor stops
		const Real dx = member->getPosition()->x - container->getPosition()->x, dy = member->getPosition()->y - container->getPosition()->y;
		const RA3Locomotor *loco = ai->getRA3CurLocomotor();
		if (loco != nullptr && dx * dx + dy * dy < loco->getCloseEnoughDist() * loco->getCloseEnoughDist())
			contain->addToContain(member);
		else if (m_lastIn != 0 && forced < FORCED_IN_AT_ONCE && TheGameLogic->getFrame() - m_lastIn > FORCED_IN_AFTER)
		{
			++forced;
			contain->addToContain(member);
		}
		else if (ai->isIdle())
			RA3Orders::aiEnter(ai, RA3Orders::ORIGIN_SQUAD, container, CMD_FROM_AI);
	}
}

//-------------------------------------------------------------------------------------------------
Object *RA3HordeContain::nextInside(const Object *container) const
{
	for (const Slot &slot : m_members)
		if (!slot.away)
			if (Object *member = TheGameLogic->findObjectByID(slot.id))
				if (!member->isEffectivelyDead() && insideOf(container, member))
					return member;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::letOut(ObjectID member)
{
	for (Slot &slot : m_members)
		if (slot.id == member)
			slot.away = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::rerank()
{
	const RA3HordeContainModuleData *d = getRA3HordeContainModuleData();
	const Object *squad = getObject();
	auto takes = [d](Int rank, const Object *member) -> Bool
	{
		for (const RA3HordeContainModuleData::Rank &r : d->m_ranks)
			if (r.id == rank)
				return r.thing.compareNoCase(member->getTemplate()->getName()) == 0;
		return TRUE;
	};
	std::vector<Slot> places = m_gaps;
	std::vector<size_t> who;
	for (size_t i = 0; i < m_members.size(); ++i)
		if (TheGameLogic->findObjectByID(m_members[i].id) != nullptr && m_members[i].id != m_bannerCarrierID)
		{
			Slot place = m_members[i];
			place.id = INVALID_ID;
			place.away = FALSE;
			places.push_back(place);
			who.push_back(i);
		}
	while (!who.empty())
	{
		size_t pick = 0, to = 0;
		Real farthest = -1.0f;
		for (size_t w = 0; w < who.size(); ++w)
		{
			const Object *member = TheGameLogic->findObjectByID(m_members[who[w]].id);
			size_t best = places.size();
			Real nearest = 1.0e10f;
			for (size_t p = 0; p < places.size(); ++p)
			{
				if (!takes(places[p].rank, member))
					continue;
				const Coord3D at = placeAt(*squad->getPosition(), places[p].place, squad->getOrientation());
				const Real dx = member->getPosition()->x - at.x, dy = member->getPosition()->y - at.y;
				if (dx * dx + dy * dy < nearest)
				{
					nearest = dx * dx + dy * dy;
					best = p;
				}
			}
			if (best == places.size())
			{
				best = 0;
				nearest = 0;
			}
			if (nearest > farthest)
			{
				farthest = nearest;
				pick = w;
				to = best;
			}
		}
		Slot &slot = m_members[who[pick]];
		slot.rank = places[to].rank;
		slot.place = places[to].place;
		places.erase(places.begin() + to);
		who[pick] = who.back();
		who.pop_back();
	}
	m_gaps = places;
	while (fillGap())
		;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::membersIn(Object *container)
{
	ContainModuleInterface *contain = container ? container->getContain() : nullptr;
	if (contain == nullptr || container->isEffectivelyDead())
		return;
	contain->enableLoadSounds(FALSE);
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->isDestroyed() || member->getContainedBy() != nullptr || slot.away)
			continue;
		if (AIUpdateInterface *mai = member->getAI())
			RA3Orders::aiIdle(mai, RA3Orders::ORIGIN_SQUAD, CMD_FROM_AI);
		contain->addToContain(member);
	}
	contain->enableLoadSounds(TRUE);
	m_goalSent = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::membersOut(Object *container)
{
	ContainModuleInterface *contain = container ? container->getContain() : nullptr;
	if (contain == nullptr)
		return;
	if (container->isDestroyed())
		return;
	if (enterOn())
	{
		// (62D25D) the squad is out: whoever is still inside comes with it, all are its own again, their places given out anew
		for (const Slot &slot : m_members)
		{
			Object *member = slot.away ? nullptr : TheGameLogic->findObjectByID(slot.id);
			if (member != nullptr && insideOf(container, member))
				contain->removeFromContain(member);
		}
		for (Slot &slot : m_members)
			slot.away = FALSE;
		m_lastIn = 0;
		rerank();
		Object *squad = getObject();
		AIUpdateInterface *ai = squad->getAI();
		Bool onGround = squad->getLayer() == LAYER_GROUND;
		for (const Slot &slot : m_members)
			if (const Object *member = TheGameLogic->findObjectByID(slot.id))
				onGround = onGround && member->getLayer() == LAYER_GROUND;
		if (ai != nullptr && onGround)
		{
			const Coord3D from = *squad->getPosition();
			Coord3D to = from;
			TheAI->pathfinder()->adjustDestination(squad, ai->getPathfindLocoProps(), &to);
			const Real dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
			const Real dist = sqrtf(dx * dx + dy * dy + dz * dz);
			if (dist > STANDS_FARTHER && dist < STANDS_AT_MOST)
				squad->setPosition(&to);
		}
		m_goalSent = FALSE;
		m_outUntil = 0;
		setWakeFrame(squad, UPDATE_SLEEP(1));
		return;
	}
	ExitInterface *exit = contain->getContainExitInterface();
	Bool sent = FALSE;
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || !insideOf(container, member))
			continue;
		if (exit != nullptr && member->getAI() != nullptr && !member->isEffectivelyDead() && !container->isEffectivelyDead())
		{
			exit->exitObjectViaDoor(member, DOOR_1);
			sent = TRUE;
			continue;
		}
		contain->removeFromContain(member);
	}
	m_goalSent = FALSE;
	m_outUntil = sent ? TheGameLogic->getFrame() + LOGICFRAMES_PER_SECOND : 0;
	setWakeFrame(getObject(), UPDATE_SLEEP(sent ? LOGICFRAMES_PER_SECOND : 1));
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::membersUsePower(const SpecialPowerTemplate *power, Object *target, const Coord3D *place, Real angle,
                                      UnsignedInt commandOptions)
{
	const Object *squad = getObject();
	Real heading = squad->getOrientation();
	if (place != nullptr)
	{
		const Real dx = place->x - squad->getPosition()->x, dy = place->y - squad->getPosition()->y;
		if (dx * dx + dy * dy > 1.0f)
			heading = DETMATH_atan2f(dy, dx);
	}
	for (const Slot &slot : m_members)
	{
		Object *member = TheGameLogic->findObjectByID(slot.id);
		if (member == nullptr || member->isEffectivelyDead() || member->getContainedBy() != nullptr)
			continue;
		SpecialPowerModuleInterface *spm = member->getSpecialPowerModule(power);
		if (spm == nullptr)
			continue;
		if (target != nullptr)
			spm->doSpecialPowerAtObject(target, commandOptions);
		else if (place != nullptr)
		{
			const Coord3D at = placeAt(*place, slot.place, heading);
			spm->doSpecialPowerAtLocation(&at, angle, commandOptions);
		}
		else
			spm->doSpecialPower(commandOptions);
	}
	m_goalSent = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::onMemberDeath( ObjectID member, const DamageInfo *damageInfo )
{
	const Object *deadObj = TheGameLogic ? TheGameLogic->findObjectByID(member) : nullptr;
	CC3SpawnHordeMemberSpecialPower::onBannerOrMemberDeath(this, member);
	if (member == m_bannerCarrierID)
		m_bannerCarrierID = INVALID_ID;
	for (size_t i = 0; i < m_members.size(); ++i)
		if (m_members[i].id == member)
		{
			if (hordeFormOn() && m_members[i].rank > 0)
				m_gaps.push_back(m_members[i]);
			m_members.erase(m_members.begin() + i);
			break;
		}
	while (hordeFormOn() && fillGap())
		;
	syncMemberTemplateStatuses();
	Object *squad = getObject();
	if (!m_made || !m_members.empty() || squad->isDestroyed())
		return;
	Object *killer = damageInfo ? TheGameLogic->findObjectByID(damageInfo->in.m_sourceID) : nullptr;
	if (killer != nullptr)
		killer->scoreTheKill(squad);
	CC3KWContainExtensions::triggerHordeOnDeathBehaviors(squad, deadObj, getRA3HordeContainModuleData()->m_onDeathBehaviors);
	TheGameLogic->destroyObject(squad);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3HordeContain::update()
{
	Object *squad = getObject();
	if (squad->isEffectivelyDead() || squad->isDestroyed())
		return UPDATE_SLEEP_FOREVER;
	if (!m_made)
		makeMembers();
	Bool removedAny = FALSE;
	for (size_t i = 0; i < m_members.size();)
	{
		const Object *member = TheGameLogic->findObjectByID(m_members[i].id);
		if (member == nullptr || member->isDestroyed())
		{
			if (m_members[i].id == m_bannerCarrierID)
				m_bannerCarrierID = INVALID_ID;
			m_members.erase(m_members.begin() + i);
			removedAny = TRUE;
		}
		else
			++i;
	}
	if (removedAny)
		syncMemberTemplateStatuses();
	if (m_members.empty())
	{
		if (getRA3HordeContainModuleData()->m_exitBannerCarrierWithHorde && !CC3KWContainExtensions::kwHordeExtOn())
			return UPDATE_SLEEP(SQUAD_FRAMES);
		TheGameLogic->destroyObject(squad);
		return UPDATE_SLEEP_FOREVER;
	}
	const VeterancyLevel level = squad->getVeterancyLevel();
	if (level > LEVEL_REGULAR)
		for (const Slot &slot : m_members)
			if (Object *member = TheGameLogic->findObjectByID(slot.id))
				syncMemberVeterancy(member, squad, level);
	if (Object *container = squad->getContainedBy())
	{
		if (enterOn() && anyAway())
		{
			if (squad->getAI() == nullptr || squad->getAI()->getCurrentStateID() != AI_EXIT)
				sendIn(container);
			return UPDATE_SLEEP_NONE;
		}
		membersIn(container);
		return UPDATE_SLEEP(SQUAD_FRAMES);
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_outUntil)
		return UPDATE_SLEEP(m_outUntil - now);
	CC3KWContainExtensions::advanceHordeWigglePhase(getRA3HordeContainModuleData()->m_wiggleSpec, m_wigglePhase);
	const Bool moves = formUp();
	return hordeFormOn() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP(moves ? MOVING_FRAMES : SQUAD_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_made );
	xfer->xferBool( &m_goalSent );
	Int count = (Int)m_members.size();
	xfer->xferInt( &count );
	for (Slot &slot : m_members)
		xfer->xferObjectID( &slot.id );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 5;
	if (xfer->getXferMode() == XFER_LOAD || m_wigglePhase != 0.0f)
		currentVersion = 7;
	else if (m_bannerCarrierID != INVALID_ID || m_bannerCarrierGranted || !m_allowBackwardsReform)
		currentVersion = 6;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_made );
	UnsignedShort count = (UnsignedShort)m_members.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_members.assign(count, Slot());
	for (Slot &slot : m_members)
	{
		xfer->xferObjectID( &slot.id );
		xfer->xferInt( &slot.rank );
		xfer->xferReal( &slot.place.x );
		xfer->xferReal( &slot.place.y );
	}
	if (version >= 2)
	{
		xfer->xferBool( &m_goalSent );
		xfer->xferCoord3D( &m_goal );
	}
	if (version >= 3)
		xfer->xferUnsignedInt( &m_outUntil );
	if (version >= 4)
	{
		UnsignedShort gaps = (UnsignedShort)m_gaps.size();
		xfer->xferUnsignedShort( &gaps );
		if (xfer->getXferMode() == XFER_LOAD)
			m_gaps.assign(gaps, Slot());
		for (Slot &slot : m_gaps)
		{
			xfer->xferInt( &slot.rank );
			xfer->xferReal( &slot.place.x );
			xfer->xferReal( &slot.place.y );
		}
	}
	if (version >= 5)
	{
		for (Slot &slot : m_members)
			xfer->xferBool( &slot.away );
		xfer->xferUnsignedInt( &m_lastIn );
	}
	if (version >= 6)
	{
		xfer->xferObjectID( &m_bannerCarrierID );
		xfer->xferBool( &m_bannerCarrierGranted );
		xfer->xferBool( &m_allowBackwardsReform );
	}
	if (version >= 7)
	{
		xfer->xferReal( &m_wigglePhase );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3HordeContain::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// ================================================================================================
// RA3HordeMemberUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3HordeMemberUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3HordeMemberUpdate::RA3HordeMemberUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_squad(INVALID_ID)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3HordeMemberUpdate::~RA3HordeMemberUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3HordeMemberUpdate *RA3HordeMemberUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3HordeMemberUpdate");
	return obj ? static_cast<RA3HordeMemberUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Object *RA3HordeMemberUpdate::squadOf(const Object *obj)
{
	if (obj == nullptr || !obj->isKindOf(KINDOF_IGNORED_IN_GUI) || TheGameLogic == nullptr)
		return nullptr;
	const RA3HordeMemberUpdate *m = of(obj);
	Object *squad = m && m->m_squad != INVALID_ID ? TheGameLogic->findObjectByID(m->m_squad) : nullptr;
	return squad && !squad->isDestroyed() ? squad : nullptr;
}

//-------------------------------------------------------------------------------------------------
Drawable *RA3HordeMemberUpdate::standIn(Drawable *draw)
{
	const Object *squad = draw ? squadOf(draw->getObject()) : nullptr;
	return squad && squad->getDrawable() ? squad->getDrawable() : draw;
}

//-------------------------------------------------------------------------------------------------
const Drawable *RA3HordeMemberUpdate::standIn(const Drawable *draw)
{
	return standIn(const_cast<Drawable *>(draw));
}

//-------------------------------------------------------------------------------------------------
void RA3HordeMemberUpdate::onEnslave( const Object *slaver )
{
	m_squad = slaver ? slaver->getID() : INVALID_ID;
	setWakeFrame(getObject(), m_squad != INVALID_ID ? UPDATE_SLEEP(MEMBER_FRAMES) : UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
void RA3HordeMemberUpdate::onDie( const DamageInfo *damageInfo )
{
	if (m_squad == INVALID_ID)
		return;
	if (Object *squad = TheGameLogic->findObjectByID(m_squad))
		if (RA3HordeContain *horde = RA3HordeContain::of(squad))
			horde->onMemberDeath(getObject()->getID(), damageInfo);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3HordeMemberUpdate::update()
{
	Object *me = getObject();
	if (me->isEffectivelyDead() || m_squad == INVALID_ID)
		return UPDATE_SLEEP_FOREVER;
	const Object *squad = TheGameLogic->findObjectByID(m_squad);
	if (squad == nullptr || squad->isDestroyed() || squad->isEffectivelyDead())
	{
		me->kill();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP(MEMBER_FRAMES);
}

//-------------------------------------------------------------------------------------------------
void RA3HordeMemberUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferObjectID( &m_squad );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeMemberUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_squad );
}

//-------------------------------------------------------------------------------------------------
void RA3HordeMemberUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
