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

#include "PreRTS.h"

#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/CC3ConstructionQueue.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3WallHubBehavior.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameClient/InGameUI.h"
#include "Common/LogicSwitch.h"
#include "Common/CC3BuildAssistant.h"
#include "Common/RA3BuildAssistant.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/PlayerList.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/SkirmishAI.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3Scripts.h"

/// (54E400, 7993D0 -> 6F4AB0, E1) what a sold building was making is called off aloud as any other is. CSE_RA3_SELL_EVA_OLD=1: nothing said
static Bool saysCancelled(const Object *obj)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SELL_EVA_OLD");
	const Bool original = !(old != nullptr && old[0] == '1') && TheGlobalData != nullptr && TheGlobalData->m_ra3Only &&
		RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
	return original || !obj->testStatus(OBJECT_STATUS_SOLD);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ConstructionQueue::ra3YardPayOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_YARD_PAY_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3ConstructionQueue::ra3YardUnpackOn()
{
	if (!ra3YardPayOn())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_YARD_UNPACK_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3ConstructionQueue::instantBuildPlaceOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_INSTANT_BUILD_PLACE_OLD");
	return !(old != nullptr && old[0] == '1');
}

namespace
{
std::vector<RA3ConstructionQueue *> s_ra3Queues;

Bool ra3ActivateAfterUnpack(const ThingTemplate *t)
{
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_bit = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_bit = RA3GameObjectTemplate::kindOfBit("ACTIVATE_AFTER_UNPACK");
	}
	return t != nullptr && RA3GameObjectTemplate::of(t).hasKindOfBit(s_bit);
}

Int ra3Due(UnsignedInt cost, Real p)
{
	Real share = INT_TO_REAL((Int)cost) * p;
	share = share * 0.01f;
	Int due = (Int)(Real)ceil((double)share);
	if (due > (Int)cost)
		due = (Int)cost;
	return due;
}
}

//-------------------------------------------------------------------------------------------------
/// The yard's list in the original's own steps (7BA770, 723F50, 7CE3C0, 7993D0, 7ABA60, 757AD0). CSE_RA3_YARD_STEPS_OLD=1, one of the older switches,
/// Command & Conquer 3 and Kane's Wrath: as before (RA3ConstructionQueueOld.inl)
static Bool ownStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_YARD_STEPS_OLD");
	return Sage::isRedAlert3Family() && RA3ConstructionQueue::ra3YardUnpackOn() && !(old != nullptr && old[0] == '1');
}

/// (a BuildTime of 0: put down at once, then paid for as it unpacks)
static Bool goesUpInPlace(const ThingTemplate *what, const Player *player)
{
	return what->calcTimeToBuild(player) <= 0;
}

RA3ConstructionQueue::RA3ConstructionQueue( Object *owner, const std::vector<AsciiString> &queues )
	: m_owner( owner ),
	  m_awake( FALSE )
{
	m_slotCount = 0;
	for (size_t i = 0; i < queues.size() && m_slotCount < MAX_QUEUES; ++i)
	{
		m_slots[m_slotCount].queue = queues[i];
		m_slots[m_slotCount].what = nullptr;
		m_slots[m_slotCount].progress = 0;
		m_slots[m_slotCount].held = FALSE;
		++m_slotCount;
	}
	s_ra3Queues.push_back(this);
}

RA3ConstructionQueue::~RA3ConstructionQueue()
{
	s_ra3Queues.erase(std::remove(s_ra3Queues.begin(), s_ra3Queues.end(), this), s_ra3Queues.end());
}

void RA3ConstructionQueue::stepUpdate()
{
	if (update() == UPDATE_SLEEP_FOREVER)
		m_awake = FALSE;
}

RA3ConstructionQueue *RA3ConstructionQueue::of(const Object *obj)
{
	if (obj == nullptr)
		return nullptr;
	if (RA3ConstructionQueue *cq = RA3ProductionUpdate::constructionQueueOf(obj))
		return cq;
	return CC3ConstructionQueue::queueOf(obj);
}

namespace
{
const char *const QUEUE_BUSY = "its queue is busy";
const char *const QUEUE_BUSY_RESEARCHING = "its queue is busy researching";
}

const char *RA3ConstructionQueue::whyNot(const ThingTemplate *what, Int *slotIndex) const
{
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(what);
	if (!what || !d)
		return "not a building";
	Int found = -1;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].queue.compareNoCase(d->m_queueType) == 0)
			found = i;
	if (found < 0)
		return "no queue for it";
	if (slotIndex)
		*slotIndex = found;
	const Slot *slot = &m_slots[found];
	Object *yard = const_cast<Object *>(getObject());
	if (slot->what || (found == 0 && yard->getProductionUpdateInterface() &&
	                   yard->getProductionUpdateInterface()->getProductionCount() > 0))
	{
		return slot->what ? QUEUE_BUSY : QUEUE_BUSY_RESEARCHING;
	}
	if (yard->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || yard->isDisabled())
		return "the yard is not working";
	if (!TheBuildAssistant->isPossibleToMakeUnit(yard, what))
		return "no command for it or a prerequisite missing";
	Player *player = yard->getControllingPlayer();
	if (!ra3YardPayOn() && (UnsignedInt)what->calcCostToBuild(player) > player->getMoney()->countMoney())
		return "not enough money";
	return nullptr;
}

const char *RA3ConstructionQueue::start(const ThingTemplate *what)
{
	Int found = -1;
	const char *why = whyNot(what, &found);
	if (why)
	{
		if ((why == QUEUE_BUSY || why == QUEUE_BUSY_RESEARCHING) && TheEva)
			RA3Eva::get()->playRA3Of(what, "cannotBuildDueToFullBuildQueue", getObject()->getControllingPlayer());
		return why;
	}
	Slot *slot = &m_slots[found];
	Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	const UnsignedInt cost = ownStepsOn() ? (UnsignedInt)RA3ProductionUpdate::priceFor(yard, what) : what->calcCostToBuild(player);
	if (!ra3YardPayOn())
		RA3Player::pay(player, cost);
	slot->what = what;
	slot->progress = 0;
	slot->held = FALSE;
	slot->ra3P = 0.0f;
	slot->ra3Done = FALSE;
	slot->ra3Cost = cost;
	slot->ra3Paid = 0;
	slot->ra3Placed = INVALID_ID;
	slot->ra3Lost = FALSE;
	slot->ra3Entry = ++slot->ra3NextEntry;
	if (instantBuildPlaceOn() && ra3YardUnpackOn() && what->calcTimeToBuild(player) <= 0)
	{
		slot->ra3P = ownStepsOn() ? 0.0f : 100.0f;		// (ready at once; the next step says so)
		slot->progress = 1.0f;
	}
	wake();
	if (ownStepsOn())		// (723F50: from its first entry)
		yard->setModelConditionState(MODELCONDITION_ACTIVELY_CONSTRUCTING);
	refreshConstructing();
	if (TheEva)
		RA3Eva::get()->playRA3Of(what, "productionStarted", player);
	return nullptr;
}

RA3ConstructionQueue::State RA3ConstructionQueue::stateOf(const ThingTemplate *what, Real *progress) const
{
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
		{
			if (progress)
				*progress = m_slots[i].progress;
			return m_slots[i].progress >= 1.0f ? READY : BUILDING;
		}
	if (progress)
		*progress = 0;
	return NONE;
}

const char *RA3ConstructionQueue::cancel(const ThingTemplate *what)
{
	if (ra3YardPayOn())
	{
		Slot *s = ra3SlotFor(what);
		if (!s)
			return "not building it";
		ra3Cancel(*s, 1);
		return nullptr;
	}
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
		{
			Player *player = getObject()->getControllingPlayer();
			if (player)
				RA3Player::payBack(player, m_slots[i].what->calcCostToBuild(player), FALSE, FALSE);
			if (TheEva && player && !getObject()->testStatus(OBJECT_STATUS_SOLD))
				RA3Eva::get()->playRA3Of(m_slots[i].what, "buildCancelled", player);
			m_slots[i].what = nullptr;
			m_slots[i].progress = 0;
			m_slots[i].held = FALSE;
			refreshConstructing();
			return nullptr;
		}
	return "not building it";
}

const char *RA3ConstructionQueue::hold(const ThingTemplate *what, Bool onHold)
{
	if (ra3YardPayOn())
	{
		Slot *s = ra3SlotFor(what);
		if (!s)
			return "not building it";
		if (onHold)
			return ra3RightClick(*s);
		return ra3Resume757(what) ? nullptr : "not on hold";
	}
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
		{
			if (m_slots[i].progress >= 1.0f)
				return "built already";
			if (m_slots[i].held == onHold)
				return onHold ? "on hold already" : "not on hold";
			m_slots[i].held = onHold;
			if (onHold && TheEva)
				RA3Eva::get()->playRA3Of(m_slots[i].what, "buildOnHold", getObject()->getControllingPlayer());
			if (!onHold)
				wake();
			return nullptr;
		}
	return "not building it";
}

Bool RA3ConstructionQueue::isOnHold(const ThingTemplate *what) const
{
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what) && m_slots[i].ra3Placed != INVALID_ID)
			return ra3PlacedPaused(m_slots[i]);
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
			return m_slots[i].held;
	return FALSE;
}

void RA3ConstructionQueue::cancelAll()
{
	if (ra3YardPayOn())
	{
		for (Int i = 0; i < m_slotCount; ++i)
			if (m_slots[i].what)
				ra3Cancel(m_slots[i], 3);
		return;
	}
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what)
			cancel(m_slots[i].what);
}

void RA3ConstructionQueue::cancelQueue(const AsciiString &type)
{
	for (Int i = 0; i < m_slotCount; ++i)
	{
		if (m_slots[i].what == nullptr || m_slots[i].queue.compareNoCase(type) != 0)
			continue;
		if (ra3YardPayOn())
			ra3Cancel(m_slots[i], 3);
		else
			cancel(m_slots[i].what);
	}
}

/// (the original's: on with an entry, off with the last of its list, 7243D0, whatever is in the yard's other list: start, leave)
void RA3ConstructionQueue::refreshConstructing()
{
	if (ownStepsOn())
		return;
	Bool any = FALSE;
	for (Int i = 0; i < m_slotCount; ++i)
		any = any || (m_slots[i].what != nullptr && m_slots[i].ra3Placed == INVALID_ID);
	Object *yard = getObject();
	const Drawable *draw = yard->getDrawable();
	const Bool now = draw && draw->getModelConditionFlags().test(MODELCONDITION_ACTIVELY_CONSTRUCTING);
	if (any && !now)
		yard->setModelConditionState(MODELCONDITION_ACTIVELY_CONSTRUCTING);
	else if (!any && now)
		yard->clearModelConditionState(MODELCONDITION_ACTIVELY_CONSTRUCTING);
}

UpdateSleepTime RA3ConstructionQueue::update()
{
	if (ra3YardPayOn())
		return ra3Update();
	Bool building = FALSE;
	Player *player = getObject()->getControllingPlayer();
	for (Int i = 0; i < m_slotCount; ++i)
	{
		Slot &s = m_slots[i];
		if (!s.what || s.progress >= 1.0f || s.held)
			continue;
		const Int frames = s.what->calcTimeToBuild(player);
		s.progress = frames <= 0 ? 1.0f : s.progress + 1.0f / frames;
		if (s.progress >= 1.0f)
		{
			s.progress = 1.0f;
			const char *evaOld = CSE_LOGIC_ENV("CSE_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
			const Bool deferOnSiteComplete = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!(evaOld != nullptr && evaOld[0] == '1') && (frames <= 0 && ra3YardUnpackOn());
			if (TheEva && !deferOnSiteComplete)
				RA3Eva::get()->playRA3Of(s.what, "productionComplete", player);
		}
		else
			building = TRUE;
	}
	return building ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
}

const char *RA3ConstructionQueue::place(const ThingTemplate *what, const Coord3D &pos, Real angle, Object **placed)
{
	if (placed)
		*placed = nullptr;
	Slot *slot = nullptr;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what) && m_slots[i].progress >= 1.0f)
			slot = &m_slots[i];
	if (!slot)
		return "not built yet";
	if (ownStepsOn() && !isCurrent(*slot))		// (7CE3C0 -> 6F4BA0)
		return "on hold, or its tech building is out of work";
	Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	if (RA3Player::of(player)->getRA3RedAlertManager() != nullptr && RA3Player::of(player)->getRA3RedAlertManager()->keepsBuildings())
		return "his red alert";		// (73E190)
	const char *why = whyNotHere(what, pos, angle);
	if (why)
	{
		if (TheEva)
			RA3Eva::get()->playRA3Of(what, "placementFailed", player);
		return why;
	}
	TheBuildAssistant->clearForConstruction(what, &pos, angle, player);
	Object *obj = TheThingFactory->newObject(what, RA3Player::factoryTeam(yard), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	if (RA3ObjectExtension::purchasePriceOn())
		RA3ObjectExtension::setPurchasePrice(obj, (Real)(slot->ra3Cost > 0 ? slot->ra3Cost : what->calcCostToBuild(player)));
	if (ownStepsOn() && what->isKindOf(KINDOF_STRUCTURE))		// (7AB840)
		RA3WeaponStatuses::set(obj, "PLACED_BY_PLAYER", TRUE);
	obj->setProducer(yard);
	obj->setBuilder(yard);
	obj->setPosition(&pos);
	obj->setOrientation(angle);
	TheTerrainLogic->flattenTerrain(obj);
	Coord3D ground = pos;
	ground.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setPosition(&ground);
	TheAI->pathfinder()->addObjectToPathfindMap(obj);
	player->onStructureCreated(yard, obj);
	RA3Scripts::notifyObjectReady(obj);
	if (ra3YardUnpackOn() && what->calcTimeToBuild(player) <= 0)
	{
		slot->ra3Placed = obj->getID();
		slot->ra3Gate = slot->ra3Entry;
		slot->ra3Lost = FALSE;
		slot->ra3P = 0.0f;
		slot->progress = 0;
		wake();
	}
	else
	{
		RA3ProductionUpdate::noteLeftYard(yard, slot->queue);		// (7CE3C0: 789BF0)
		slot->what = nullptr;
		slot->progress = 0;
		if (ownStepsOn())
			yard->clearModelConditionState(MODELCONDITION_ACTIVELY_CONSTRUCTING);
	}
	refreshConstructing();
	if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(obj))
		unpack->begin(yard, 0, what->calcTimeToBuild(player) <= 0 ? RA3StructureUnpackUpdate::RA3_FULLHP_SOVIET : RA3StructureUnpackUpdate::RA3_FULLHP_OTHER);
	else
		RA3StructureUnpackUpdate::complete(obj, yard);
	if (RA3WallPiece::wallBuilderConnectOn() && RA3WallPiece::of(obj))
		RA3WallPiece::autoConnectPlacedHub(obj, yard);
	if (RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(obj))
	{
		const RA3CompositeStructureInfoModuleData *cd = RA3CompositeStructureInfoModule::dataOf(what);
		const ThingTemplate *childTmpl = (cd != nullptr && cd->m_count > 0 && !cd->m_thingTemplate.isEmpty() && TheThingFactory != nullptr)
			? TheThingFactory->findTemplate(cd->m_thingTemplate) : nullptr;
		if (childTmpl != nullptr)
		{
			const Real hubRadius = what->getTemplateGeometryInfo().getMajorRadius();
			const Real childRadius = childTmpl->getTemplateGeometryInfo().getMajorRadius();
			const Real minSep = hubRadius + childRadius + 15.0f;
			const Real maxDist = cd->m_buildableDistance > minSep ? cd->m_buildableDistance : minSep;
			const Real placeDist = std::min(maxDist * 0.65f, maxDist);
			const Real dist = placeDist >= minSep ? placeDist : minSep;
			for (UnsignedInt ci = 0; ci < cd->m_count; ++ci)
			{
				const Real childAngle = angle + (2.0f * PI * (Real)ci) / (Real)cd->m_count;
				Coord3D childPos = ground;
				childPos.x += dist * (Real)DetMath::cos(childAngle);
				childPos.y += dist * (Real)DetMath::sin(childAngle);
				childPos.z = TheTerrainLogic->getGroundHeight(childPos.x, childPos.y);
				TheBuildAssistant->clearForConstruction(childTmpl, &childPos, childAngle, player);
				Object *child = TheThingFactory->newObject(
					childTmpl, RA3Player::factoryTeam(yard), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
				if (child == nullptr)
					continue;
				child->setProducer(yard);
				child->setBuilder(yard);
				child->setPosition(&childPos);
				child->setOrientation(childAngle);
				TheTerrainLogic->flattenTerrain(child);
				childPos.z = TheTerrainLogic->getGroundHeight(childPos.x, childPos.y);
				child->setPosition(&childPos);
				TheAI->pathfinder()->addObjectToPathfindMap(child);
				player->onStructureCreated(yard, child);
				RA3Scripts::notifyObjectReady(child);
				if (RA3StructureUnpackUpdate *cUnpack = RA3StructureUnpackUpdate::of(child))
					cUnpack->begin(yard, 0, what->calcTimeToBuild(player) <= 0 ? RA3StructureUnpackUpdate::RA3_FULLHP_SOVIET : RA3StructureUnpackUpdate::RA3_FULLHP_OTHER);
				else
					RA3StructureUnpackUpdate::complete(child, yard);
				if (RA3SlavedUpdate *slaved = RA3SlavedUpdate::of(child))
					slaved->onEnslave(obj);
				comp->addChild(child->getID());
			}
		}
	}
	if (placed)
		*placed = obj;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const char *RA3ConstructionQueue::whyNotHere(const ThingTemplate *what, const Coord3D &pos, Real angle) const
{
	const Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	if (!what || !player)
		return "no such object";
	if (CC3BuildAssistant::freePlacementOn())
		return CC3BuildAssistant::whyNotHere(yard, what, pos, angle);
	if (!RA3BuildabilityGrid::canPlace(what, pos, player, angle))
		return "not where the player may build";
	if (const Object *keeper = RA3BuildabilityGrid::restrictedBy(what, pos, angle))
	{
		if (!(RA3OriginalReplay::active() && ThePlayerList && player == ThePlayerList->getLocalPlayer()))
			return "the ground is not free: another building keeps it free (its StructurePlacementBehavior area)";
		fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f: in the restricted area of %s %u; the original put it there\n",
		        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, keeper->getTemplate()->getName().str(),
		        (unsigned)keeper->getID());
	}
	const Bool original = RA3OriginalReplay::active() && ThePlayerList && player == ThePlayerList->getLocalPlayer();
	if (const Object *node = RA3BuildabilityGrid::oreBlockedBy(what, pos, angle))
	{
		if (!original)
			return "the ground is not free: an ore node keeps it free for its miners (BLOCKED area)";
		fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f: our rule refuses (the BLOCKED area of %s %u), the original put it there\n",
		        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, node->getTemplate()->getName().str(),
		        (unsigned)node->getID());
	}
	if (const Object *other = RA3BuildabilityGrid::footprintBlockedBy(what, pos, angle))
	{
		if (!original)
			return "the ground is not free: a cell of another building's footprint (the placement grid)";
		fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f: our rule refuses (a footprint cell of %s %u), the original put it there\n",
		        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, other->getTemplate()->getName().str(),
		        (unsigned)other->getID());
	}
	if (RA3BuildAssistant::placesByCells() && !original)
	{
		// 7CE3C0 -> 5535F0 (E1): the cells, the units in them, the way out
		switch (RA3BuildAssistant::placeCode(pos, what, angle, RA3BuildAssistant::PLACE_BY_YARD, yard, player))
		{
			case RA3BuildAssistant::PLACE_OK:
				return nullptr;
			case RA3BuildAssistant::PLACE_OUTSIDE_AREAS:
				return "not where the player may build";
			case RA3BuildAssistant::PLACE_NOT_FLAT:
				return "the ground is not free: not flat enough";
			case RA3BuildAssistant::PLACE_NEAR_SUPPLIES:
				return "the ground is not free: too close to supplies";
			default:
				return "the ground is not free: it may not stand there, or a unit is in the way";
		}
	}
	if (RA3BuildabilityGrid::footprintExitGridOn() && !original)
	{
		std::vector<std::pair<Int, Int> > exitFoot;
		RA3BuildabilityGrid::exitCells(what, pos, angle, exitFoot);
		if (!exitFoot.empty())
		{
			std::vector<UnsignedByte> exitCodes;
			RA3BuildabilityGrid::exitCellVerdicts(what, pos, angle, exitFoot, exitCodes);
			for (UnsignedByte ec : exitCodes)
			{
				if (ec == 2)
					return "the ground is not free: exit space is not flat enough";
				if (ec != 0)
					return "the ground is not free: exit space is blocked";
			}
			const Real tx = RA3BuildabilityGrid::gridTranslation();
			static const GeometryInfo cellGeom(GEOMETRY_BOX, FALSE, 1.0f, 14.0f, 14.0f);
			const Bool yardOld = CSE_LOGIC_ENV("CSE_RA3_FOUNDATIONS_YARD_OLD") && CSE_LOGIC_ENV("CSE_RA3_FOUNDATIONS_YARD_OLD")[0] == '1';
			for (const std::pair<Int, Int> &ec : exitFoot)
			{
				Coord3D cPos;
				RA3BuildabilityGrid::gridToWorld(30.0f * ec.first + 15.0f, 30.0f * ec.second + 15.0f, tx, cPos.x, cPos.y);
				cPos.z = TheTerrainLogic->getGroundHeight(cPos.x, cPos.y);
				SimpleObjectIterator *cIter = ThePartitionManager->iterateObjectsInRange(&cPos, 45.0f, FROM_BOUNDINGSPHERE_2D);
				MemoryPoolObjectHolder cHold(cIter);
				for (Object *them = cIter->first(); them; them = cIter->next())
				{
					const char *riftColOld = CSE_LOGIC_ENV("CSE_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
					if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
					    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(them, "NOT_IN_WORLD"))
						continue;
					if ((yardOld && them == yard) || TheBuildAssistant->isRemovableForConstruction(them) ||
					    them->isKindOf(KINDOF_MINE) || them->isKindOf(KINDOF_INERT) || them->isAirborneTarget())
						continue;
					const Relationship rel = yard ? yard->getRelationship(them) : NEUTRAL;
					if (them->isKindOf(KINDOF_IMMOBILE) || them->isDisabled() || rel == ENEMIES)
					{
						cPos.z = them->getPosition()->z;
						if (ThePartitionManager->geomCollidesWithGeom(&cPos, cellGeom, 0.785398163f, them->getPosition(),
						                                              them->getGeometryInfo(), them->getOrientation()))
							return "the ground is not free: something is in the exit space";
					}
				}
			}
		}
	}
	struct OriginalsPlace
	{
		Bool was;
		explicit OriginalsPlace(Bool on) : was(RA3BuildabilityGrid::s_originalsPlace) { RA3BuildabilityGrid::s_originalsPlace = on; }
		~OriginalsPlace() { RA3BuildabilityGrid::s_originalsPlace = was; }
	} originalsPlace(original);
	switch (TheBuildAssistant->isLocationLegalToBuild(&pos, what, angle,
	                                                  BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
	                                                  yard, player))
	{
		case LBC_OK:
			return nullptr;
		case LBC_RESTRICTED_TERRAIN:
			return "the ground is not free: it may not stand there (land, water, a cliff, the map's edge)";
		case LBC_NOT_FLAT_ENOUGH:
			return "the ground is not free: not flat enough";
		case LBC_OBJECTS_IN_THE_WAY:
		{
			const bool foundations = !CSE_LOGIC_ENV("CSE_RA3_FOUNDATIONS") || CSE_LOGIC_ENV("CSE_RA3_FOUNDATIONS")[0] != '0';
			if (foundations && RA3BuildabilityGrid::clearOfObjects(what, pos, angle, yard) &&
			    TheBuildAssistant->isLocationLegalToBuild(&pos, what, angle, BuildAssistant::TERRAIN_RESTRICTIONS, yard, player) == LBC_OK)
				return nullptr;
			static const bool log = getenv("CSE_RA3_PLACELOG") && getenv("CSE_RA3_PLACELOG")[0] == '1';
			if (log)
			{
				ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions(&pos, what->getTemplateGeometryInfo(), angle);
				MemoryPoolObjectHolder hold(iter);
				for (Object *o = iter->first(); o; o = iter->next())
					fprintf(stderr, "[ra3place] %s at %.0f,%.0f: in its way %s (id %u) at %.0f,%.0f%s%s%s%s rel %d\n", what->getName().str(), pos.x, pos.y,
						o->getTemplate()->getName().str(), (unsigned)o->getID(), o->getPosition()->x, o->getPosition()->y,
						o->isKindOf(KINDOF_IMMOBILE) ? " immobile" : "", o->isDisabled() ? " disabled" : "",
						o->testStatus(OBJECT_STATUS_IS_USING_ABILITY) ? " using an ability" : "",
						o->getAI() && o->getAI()->isBusy() ? " busy" : "", (int)yard->getRelationship(o));
			}
			return "the ground is not free: something is in the way";
		}
		default:
			return "the ground is not free";
	}
}

/// The pieces of a wall along a line the player draws: CustomSageEngine's own (the user asked for it, E229). The original has no such order: 521 (A94C30, 7CE3C0)
/// carries more than one place only for a CompositeStructureInfoModule's parts, which nothing of the data has; its wall is put down hub by hub, and
/// each hub builds the pieces to the others in line with it (793400 -> 77DAF0: RA3WallPiece::autoConnectPlacedHub)
const char *RA3ConstructionQueue::placeLine(const ThingTemplate *what, const Coord3D &from, const Coord3D &to, Object **first,
                                            Int *count)
{
	if (first)
		*first = nullptr;
	if (count)
		*count = 0;
	Slot *slot = nullptr;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what) && m_slots[i].progress >= 1.0f)
			slot = &m_slots[i];
	if (!slot)
		return "not built yet";
	const RA3WallPieceModuleData *wall = RA3WallPiece::dataOf(what);
	if (!wall)
	{
		if (RA3WallHubBehavior::wallHubOn() && RA3WallHubBehavior::dataOf(what) != nullptr)
		{
			const Real dx = to.x - from.x, dy = to.y - from.y;
			const Real length = sqrtf(dx * dx + dy * dy);
			const Real angle = length > 0.0f ? DETMATH_atan2f(dy, dx) : 0.0f;
			Object *hubObj = nullptr;
			if (const char *why = place(what, from, angle, &hubObj))
				return why;
			if (RA3WallHubBehavior *hub = RA3WallHubBehavior::of(hubObj))
				hub->beginWallBuild(to);
			if (first)
				*first = hubObj;
			if (count)
				*count = 1;
			return nullptr;
		}
		return "not a wall piece";
	}
	Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	if (RA3Player::of(player)->getRA3RedAlertManager() != nullptr && RA3Player::of(player)->getRA3RedAlertManager()->keepsBuildings())
		return "his red alert";		// (73E190)
	const Real spacing = RA3WallPiece::spacingOf(what);
	const Real dx = to.x - from.x, dy = to.y - from.y;
	const Real length = sqrtf(dx * dx + dy * dy);
	const Real angle = length > 0 ? DETMATH_atan2f(dy, dx) : 0.0f;
	Int pieces = (Int)floorf(length / spacing) + 1;
	if (wall->m_maxSegments > 0 && pieces > wall->m_maxSegments)
		pieces = wall->m_maxSegments;
	Int placed = 0;
	for (Int i = 0; i < pieces; ++i)
	{
		Coord3D pos = from;
		if (length > 0)
		{
			pos.x += dx / length * spacing * i;
			pos.y += dy / length * spacing * i;
		}
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		if (CC3BuildAssistant::freePlacementOn())
		{
			if (CC3BuildAssistant::whyNotHere(yard, what, pos, angle) != nullptr)
				continue;
		}
		else
		{
			if (!RA3BuildabilityGrid::canPlace(what, pos, player, angle))
				continue;
			const LegalBuildCode legal = TheBuildAssistant->isLocationLegalToBuild(&pos, what, angle,
				BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, yard, player);
			// (as whyNotHere, or the first piece is refused where its ghost was green)
			if (legal != LBC_OK && (placed > 0 || legal != LBC_OBJECTS_IN_THE_WAY || whyNotHere(what, pos, angle) != nullptr))
				continue;
		}
		if (placed > 0)
		{
			const UnsignedInt cost = what->calcCostToBuild(player);
			if (cost > player->getMoney()->countMoney())
				break;
			RA3Player::pay(player, cost);
		}
		else if (ra3YardPayOn() && slot->ra3Paid < slot->ra3Cost)
		{
			const UnsignedInt rest = slot->ra3Cost - slot->ra3Paid;
			if (rest > player->getMoney()->countMoney())
				return "not enough money";
			RA3Player::pay(player, rest, FALSE);
			slot->ra3Paid += rest;
		}
		TheBuildAssistant->clearForConstruction(what, &pos, angle, player);
		Object *obj = TheThingFactory->newObject(what, RA3Player::factoryTeam(yard), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
		if (RA3ObjectExtension::purchasePriceOn())
			RA3ObjectExtension::setPurchasePrice(obj, (Real)((placed == 0 && slot->ra3Cost > 0) ? slot->ra3Cost : what->calcCostToBuild(player)));
		if (ownStepsOn() && what->isKindOf(KINDOF_STRUCTURE))		// (7AB840)
			RA3WeaponStatuses::set(obj, "PLACED_BY_PLAYER", TRUE);
		obj->setProducer(yard);
		obj->setBuilder(yard);
		obj->setPosition(&pos);
		obj->setOrientation(angle);
		TheTerrainLogic->flattenTerrain(obj);
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		obj->setPosition(&pos);
		TheAI->pathfinder()->addObjectToPathfindMap(obj);
		player->onStructureCreated(yard, obj);
		RA3Scripts::notifyObjectReady(obj);
		if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(obj))
			unpack->begin(yard, 0, RA3StructureUnpackUpdate::RA3_FULLHP_WALL);
		else
			RA3StructureUnpackUpdate::complete(obj, yard);
		if (placed == 0 && first)
			*first = obj;
		if (RA3WallPiece *w = RA3WallPiece::of(obj))
			w->wake();
		++placed;
	}
	if (placed == 0)
		return "nowhere on that line";
	slot->what = nullptr;
	slot->progress = 0;
	if (ownStepsOn())
		yard->clearModelConditionState(MODELCONDITION_ACTIVELY_CONSTRUCTING);
	refreshConstructing();
	if (count)
		*count = placed;
	return nullptr;
}

const ThingTemplate *RA3ConstructionQueue::queueWhat(Int i, Real *progress, Bool *held, Bool withPlaced) const
{
	const Slot &s = m_slots[i];
	if (s.ra3Placed != INVALID_ID && !withPlaced)
	{
		if (progress)
			*progress = 0;
		if (held)
			*held = FALSE;
		return nullptr;
	}
	if (progress)
		*progress = s.progress;
	if (held)
		*held = s.ra3Placed != INVALID_ID ? ra3PlacedPaused(s) : s.held;
	return s.what;
}

void RA3ConstructionQueue::onDie( const DamageInfo * /*damageInfo*/ )
{
	if (ra3YardPayOn())
		cancelAll();
}

const char *RA3ConstructionQueue::ra3LeftClick(const ThingTemplate *what)
{
	if (ra3YardPayOn() && ra3Resume757(what))
		return nullptr;
	return start(what);
}

UpdateSleepTime RA3ConstructionQueue::ra3Update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3StepFrame != now)
	{
		Object *me = getObject();
		const Player *player = me->getControllingPlayer();
		std::vector<RA3ConstructionQueue *> first;
		for (RA3ConstructionQueue *q : s_ra3Queues)
		{
			const Object *o = q->getObject();
			if (q != this && q->m_ra3StepFrame != now && o != nullptr && o->getControllingPlayer() == player &&
				o->getID() < me->getID() && !o->isDestroyed() && !o->getDisabledFlags().any() && q->ra3HasWork())
				first.push_back(q);
		}
		std::sort(first.begin(), first.end(), [](const RA3ConstructionQueue *a, const RA3ConstructionQueue *b)
			{ return a->getObject()->getID() < b->getObject()->getID(); });
		for (RA3ConstructionQueue *q : first)
			q->ra3StepQueues();
		ra3StepQueues();
	}
	return ra3HasWork() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
}

Bool RA3ConstructionQueue::ra3HasWork() const
{
	const Bool always = ownStepsOn();		// (7BA770 looks at what is there each frame, one that is done too)
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && always)
			return TRUE;
		else if (m_slots[i].what && (m_slots[i].ra3Placed != INVALID_ID || (!m_slots[i].held && m_slots[i].progress < 1.0f)))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 7BA770 (E1), a building's part of it, for the one entry of each of the yard's lists: whether it may still be made; the next frame's part of it,
/// paid for; done, that is said once, and it stays there till it is put down
void RA3ConstructionQueue::ra3StepQueues()
{
	if (!ownStepsOn())
	{
		ra3StepQueuesOld();
		return;
	}
	m_ra3StepFrame = TheGameLogic->getFrame();
	const Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	if (player == nullptr || yard->testStatus(OBJECT_STATUS_SOLD))
		return;
	for (Int i = 0; i < m_slotCount; ++i)
	{
		Slot &s = m_slots[i];
		if (s.what == nullptr || !isCurrent(s) || !mayGoOn(s, player))
			continue;
		if (s.ra3Placed != INVALID_ID)
		{
			ra3StepPlaced(s, player);
			continue;
		}
		const Int frames = RA3ProductionUpdate::framesFor(yard, s.what);
		const Real step = 100.0f / INT_TO_REAL(frames < 1 ? 1 : frames);
		const Real next = std::min(s.ra3P + step, 100.0f);
		// (70F440: one without a BuildTime is paid for as it goes up where it stands)
		if (!goesUpInPlace(s.what, player) && !payFor(s, next, player))
			continue;
		s.ra3P = s.ra3Cost == 0 ? next + step : next;		// (what costs nothing takes half the time)
		settleDone(s, player);
	}
}

/// 7BA770 (E1), the one place where a thing is said to be done: in the frame it gets there (its entry's +77 goes on). One without a BuildTime gets
/// there twice, when it can be put down and again as it stands unpacked: put down, it counts from 0 again (70F440), and +77 goes off
void RA3ConstructionQueue::settleDone(Slot &s, const Player *player)
{
	const Bool wasDone = s.ra3Done;
	s.ra3Done = s.ra3P >= 100.0f;
	s.progress = s.ra3Done ? 1.0f : s.ra3P * 0.01f;
	if (!s.ra3Done || wasDone)
		return;
	tellFinished(s);
	if (TheEva && !ra3ActivateAfterUnpack(s.what))
		RA3Eva::get()->playRA3Of(s.what, "productionComplete", player, getObject()->getPosition());
}

/// 7591B0 -> 799390 (E1), a building without a BuildTime has unpacked: it leaves the yard's list at once. Both are of the update's phase 2, where the
/// yard comes first (it was there first), unless a gap was filled with the building: then its last part is never paid for
void RA3ConstructionQueue::placedIsUp(const Object *b)
{
	const Object *yard = ownStepsOn() ? TheGameLogic->findObjectByID(b->getProducerID()) : nullptr;
	RA3ConstructionQueue *queue = yard != nullptr ? RA3ProductionUpdate::constructionQueueOf(yard) : nullptr;
	if (queue != nullptr)
		for (Int i = 0; i < queue->m_slotCount; ++i)
			if (queue->m_slots[i].ra3Placed == b->getID())
				queue->leave(queue->m_slots[i]);
}

/// 6F4BA0 (E1): the one that is worked on, and that can be put down: not one on hold, nor one whose tech building is there but out of work
/// (code 6)
Bool RA3ConstructionQueue::isCurrent(const Slot &s) const
{
	return !s.held && RA3ProductionUpdate::conditionCodeOf(getObject(), s.what) != RA3GameDependency::DEP_TECH_SOURCE_BROKEN;
}

/// 7BA770 (E1): one whose conditions no longer hold is taken off, its money back (7993D0; one that is going up is halted first, 7ABA60 with 1); one
/// that is not put down yet and that he may not build now waits
Bool RA3ConstructionQueue::mayGoOn(Slot &s, const Player *player)
{
	if (RA3GameObjectTemplate::buildableOf(s.what) == BSTATUS_YES && RA3ProductionUpdate::conditionCodeOf(getObject(), s.what) != 0)
	{
		ra3Cancel(s, 1, FALSE);
		return FALSE;
	}
	return s.ra3Placed != INVALID_ID || s.ra3Lost || RA3ProductionUpdate::mayBuildNow(getObject(), s.what);
}

/// 70F440 (E1): what that much of it costs, rounded up, over what was paid. Without the money: FALSE, and it is said (BuildQueuePausedDueToFunds)
Bool RA3ConstructionQueue::payFor(Slot &s, Real percent, Player *player)
{
	const Int due = ra3Due(s.ra3Cost, percent);
	if ((Int)s.ra3Paid >= due)
		return TRUE;
	const UnsignedInt part = (UnsignedInt)due - s.ra3Paid;
	if (player->getMoney()->countMoney() < part)
	{
		RA3ProductionUpdate::sayNoMoney(player);
		s.ra3Gate = 0;
		return FALSE;
	}
	RA3Player::pay(player, part, FALSE);
	// (70F440 -> 849220 with 15 -> 8878E0, E1) a computer's: out of the account it belongs to. CSE_RA3_AI_YARD_PAID_OLD=1: out of the slush fund
	if (RA3AIPlayer::yardPaysByAccount())
		RA3AIPlayer::notePayment(player, s.what, FALSE, part);
	s.ra3Paid += part;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_YARD_LOST_OLD=1: a building destroyed as it goes up takes its entry with it, as before
Bool RA3ConstructionQueue::keepsLost()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_YARD_LOST_OLD");
	return ownStepsOn() && !(old != nullptr && old[0] == '1');
}

/// 7BA770 with 70F440 (E1), a building without a BuildTime, put down: paid for as far as it has unpacked. Without the money it halts (7ABA60 with 0),
/// and goes on when there is some (757AD0), unless it was halted by an order. Unpacked, it leaves the list by itself (placedIsUp)
void RA3ConstructionQueue::ra3StepPlaced(Slot &s, Player *player)
{
	if (!ownStepsOn())
	{
		ra3StepPlacedOld(s, player);
		return;
	}
	Object *b = TheGameLogic->findObjectByID(s.ra3Placed);
	if (b == nullptr && keepsLost())
	{
		// (70F440, E1: no building at its +272, so the entry's own step counts, 100 for one without a BuildTime, and nothing is paid. Only 799360, its
		// cancel, and 799390, unpacked, ever clear +272: destroyed, it is ready again, 73E190 lets it be put down, and what was paid stays paid)
		s.ra3Placed = INVALID_ID;
		s.ra3Lost = TRUE;
		s.ra3P = 100.0f;
		settleDone(s, player);
		return;
	}
	if (b == nullptr || (!keepsLost() && (b->isEffectivelyDead() || b->testStatus(OBJECT_STATUS_SOLD))))
	{
		leave(s);
		return;
	}
	RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b);
	const Real percent = std::min(std::max((u != nullptr ? u->ra3Fraction() : 1.0f) * 100.0f, 0.0f), 100.0f);
	const Bool halts = u != nullptr && ra3ActivateAfterUnpack(b->getTemplate());
	if (!payFor(s, percent, player))
	{
		if (halts && !u->ra3YardPaused())
			haltPlaced(b, TRUE);
		return;
	}
	if (halts && u->ra3YardPaused() && s.ra3Gate == 0)
	{
		s.ra3Gate = s.ra3Entry;
		if (!b->getDisabledFlags().any())
			haltPlaced(b, FALSE);
	}
	s.ra3P = s.ra3Cost == 0 ? percent + 100.0f : percent;
	settleDone(s, player);
	if (percent < 100.0f || (u != nullptr && u->isActive()))
		return;
	// (ours: one that does not say so itself, without a StructureUnpackUpdate or with CSE_RA3_UNPACK_STEPS_OLD=1)
	if (TheEva && !RA3StructureUnpackUpdate::ownStepsOn() && RA3WallPiece::of(b) == nullptr)
		RA3Eva::get()->playRA3Of(b->getTemplate(), "productionComplete", player);
	leave(s);
}

/// 746730 / 7467A0 (E1): the pieces of its wall too (72F1F0 / 72F2C0)
void RA3ConstructionQueue::haltPlaced(Object *b, Bool halt)
{
	if (RA3WallPiece::wallBuilderConnectOn())
		if (RA3WallPiece *wall = RA3WallPiece::of(b))
		{
			if (halt)
				wall->pauseSpawnedSegments();
			else
				wall->resumeSpawnedSegments();
		}
	if (RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b))
	{
		if (halt)
			u->ra3YardPause();
		else
			u->ra3YardResume();
	}
}

/// 757AD0 (E1): the list of its type is told to hold (757C30) or to go on with (757C10) that building. One without a BuildTime is the one that is going
/// up, unless something has put that one out of work. TRUE: there was one in the list that this changed
Bool RA3ConstructionQueue::hold757(const ThingTemplate *what, Bool halt)
{
	const RA3ProjectedBuildabilityInfo *d = what != nullptr ? RA3ProjectedBuildabilityInfo::of(what) : nullptr;
	const Player *player = getObject()->getControllingPlayer();
	if (d == nullptr || player == nullptr)
		return FALSE;
	for (Int i = 0; i < m_slotCount; ++i)
	{
		Slot &s = m_slots[i];
		if (s.queue.compareNoCase(d->m_queueType) != 0)
			continue;
		s.ra3Gate = s.what != nullptr && isCurrent(s) ? s.ra3Entry : 0;
		if (goesUpInPlace(what, player))
		{
			Object *b = TheGameLogic->findObjectByID(s.ra3Placed);
			if (b == nullptr || b->getDisabledFlags().any())
				return FALSE;
			haltPlaced(b, halt);
		}
		if (s.what == nullptr || !s.what->isEquivalentTo(what) || s.held == halt)
			return FALSE;
		s.held = halt;
		wake();
		return TRUE;
	}
	return FALSE;
}

/// 741020 / 7410F0 (E1): a building that is put out of work as it unpacks, or works again, asks the list it came from first; when that has one like it
/// to hold, or to go on with, the building itself is left alone (the original's own oddity: an Allied one's yard halts the next one instead)
Bool RA3ConstructionQueue::takesHalt(const Object *building, Bool halt)
{
	const Object *yard = ownStepsOn() ? TheGameLogic->findObjectByID(building->getProducerID()) : nullptr;
	RA3ConstructionQueue *queue = yard != nullptr ? RA3ProductionUpdate::constructionQueueOf(yard) : nullptr;
	return queue != nullptr && queue->hold757(building->getTemplate(), halt);
}

/// 7CE7A0 / 757CD0 (E1): a yard is put out of work by something its DisabledTypesToProcess does not have, or that is over. The building it is putting
/// up (ACTIVATE_AFTER_UNPACK) is put out of work with it, by the same, and halts; low power is no matter for that one
void RA3ConstructionQueue::noteDisabled(Object *yard, DisabledType type, Bool on)
{
	RA3ConstructionQueue *queue = yard != nullptr && ownStepsOn() ? RA3ProductionUpdate::constructionQueueOf(yard) : nullptr;
	if (queue == nullptr || RA3ProductionUpdate::of(yard)->getDisabledTypesToProcess().test(type) || (on && queue->m_outOfWork))
		return;
	queue->m_outOfWork = on;
	if (type == DISABLED_UNDERPOWERED)
		return;
	for (Int i = 0; i < queue->m_slotCount; ++i)
	{
		Slot &s = queue->m_slots[i];
		Object *b = TheGameLogic->findObjectByID(s.ra3Placed);
		if (b == nullptr || !ra3ActivateAfterUnpack(b->getTemplate()))
			continue;
		if (!on)
		{
			b->clearDisabled(type);
			queue->hold757(b->getTemplate(), FALSE);
			continue;
		}
		const RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b);
		if (s.what == nullptr || !queue->isCurrent(s) || (u != nullptr && u->ra3YardPaused()))
			continue;
		b->setDisabled(type);
		queue->ra3CancelOrPause(s, 2, FALSE);
	}
}

Bool RA3ConstructionQueue::ra3PlacedPaused(const Slot &s) const
{
	const Object *b = s.ra3Placed != INVALID_ID ? TheGameLogic->findObjectByID(s.ra3Placed) : nullptr;
	const RA3StructureUnpackUpdate *u = b ? RA3StructureUnpackUpdate::of(b) : nullptr;
	return u != nullptr && u->ra3YardPaused();
}

RA3ConstructionQueue::Slot *RA3ConstructionQueue::ra3SlotFor(const ThingTemplate *what)
{
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
			return &m_slots[i];
	return nullptr;
}

const char *RA3ConstructionQueue::ra3RightClick(Slot &s)
{
	Player *player = getObject()->getControllingPlayer();
	if (s.ra3Placed != INVALID_ID && player && s.what->calcTimeToBuild(player) <= 0)
	{
		ra3CancelOrPause(s, 1);
		return nullptr;
	}
	if (s.ra3Placed == INVALID_ID && !s.held && s.progress < 1.0f)
	{
		s.held = TRUE;
		if (TheEva)
			RA3Eva::get()->playRA3Of(s.what, "buildOnHold", player);
		return nullptr;
	}
	ra3Cancel(s, 1);
	return nullptr;
}

Bool RA3ConstructionQueue::ra3Resume757(const ThingTemplate *what)
{
	const RA3ProjectedBuildabilityInfo *d = what ? RA3ProjectedBuildabilityInfo::of(what) : nullptr;
	if (!d)
		return FALSE;
	Int found = -1;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].queue.compareNoCase(d->m_queueType) == 0)
			found = i;
	if (found < 0)
		return FALSE;
	Slot &s = m_slots[found];
	s.ra3Gate = s.what && !s.held ? s.ra3Entry : 0;
	Bool changed = FALSE;
	Player *player = getObject()->getControllingPlayer();
	if (s.ra3Placed != INVALID_ID && player && what->calcTimeToBuild(player) <= 0)
		if (Object *b = TheGameLogic->findObjectByID(s.ra3Placed))
			if (RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b))
				if (u->ra3YardPaused() && !(ownStepsOn() && b->getDisabledFlags().any()))
				{
					if (RA3WallPiece::wallBuilderConnectOn())
						if (RA3WallPiece *wp = RA3WallPiece::of(b))
							wp->resumeSpawnedSegments();
					u->ra3YardResume();
					changed = TRUE;
				}
	if (s.what && s.held && s.what->isEquivalentTo(what))
	{
		s.held = FALSE;
		changed = TRUE;
	}
	if (changed)
		wake();
	return changed;
}

/// 7993D0, 7ABA60, 6F4AB0 (E1): whatever is given up is announced to its player, whoever gave it up: he himself, the yard as it goes, or what
/// it needs being gone. CSE_RA3_CANCEL_SAYS_OLD=1: only his own order
static Bool saysCancelled(Int a, Bool ordered)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CANCEL_SAYS_OLD");
	if (ownStepsOn() && !(old != nullptr && old[0] == '1'))
		return TRUE;
	return ordered && !(ownStepsOn() && a == 3);
}

/// (ordered: the player's own order)
void RA3ConstructionQueue::ra3Cancel(Slot &s, Int a, Bool ordered)
{
	if (s.ra3Placed != INVALID_ID && ra3ActivateAfterUnpack(s.what))
	{
		ra3CancelOrPause(s, a, ordered);
		return;
	}
	if (s.ra3Lost)
	{
		// (7993D0 -> 7ABA60, E1, the original's own oddity: done, and with a building at +272, though it is no more: no order takes it off, nor its
		// conditions; the yard's end does, and pays nothing back)
		if (a == 3)
			leave(s);
		return;
	}
	ordered = saysCancelled(a, ordered);
	Player *player = getObject()->getControllingPlayer();
	if (player && s.ra3Paid > 0)
		RA3Player::payBack(player, s.ra3Paid, FALSE, FALSE);
	if (TheEva && player && ordered && saysCancelled(getObject()))
		RA3Eva::get()->playRA3Of(s.what, "buildCancelled", player);
	if (SkirmishAI *brain = player != nullptr && RA3ProductionUpdate::leavesLate() ? player->getSkirmishAI() : nullptr)
		brain->onProductionCancelled(getObject(), s.what, (ProductionID)s.ra3Entry);
	leave(s);
	refreshConstructing();
}

void RA3ConstructionQueue::ra3CancelOrPause(Slot &s, Int a, Bool ordered)
{
	ordered = saysCancelled(a, ordered);
	Object *b = TheGameLogic->findObjectByID(s.ra3Placed);
	// (7ABA60: 7ABC34, E1) gone, the entry is left as it is, but as the yard goes; dead and still there, it is halted or given up as any other
	if (!b && a != 3 && keepsLost())
		return;
	if (!b || (!keepsLost() && b->isEffectivelyDead()))
	{
		leave(s);
		refreshConstructing();
		return;
	}
	RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b);
	if (a != 3 && !(a == 1 && u && u->ra3YardPaused()))		// (7ABA60)
	{
		if (RA3WallPiece::wallBuilderConnectOn())
			if (RA3WallPiece *wp = RA3WallPiece::of(b))
				wp->pauseSpawnedSegments();
		if (u)
			u->ra3YardPause();
		return;
	}
	Real ratio = 0.0f;
	if (BodyModuleInterface *body = b->getBodyModule())
	{
		const Real full = u ? u->ra3UndamagedHealth() : body->getMaxHealth();
		ratio = full > 0.0f ? std::min(1.0f, body->getHealth() / full) : 0.0f;
	}
	const UnsignedInt back = (UnsignedInt)(Int)((double)s.ra3Paid * (double)ratio);
	Player *player = getObject()->getControllingPlayer();
	if (player && back > 0)
		RA3Player::gain(player, back, FALSE, FALSE);		// (7ABA60 gives it as the kind 15, not 9: an income in the tally)
	if (TheEva && player && ordered && saysCancelled(getObject()))
		RA3Eva::get()->playRA3Of(s.what, "buildCancelled", player);
	leave(s);
	refreshConstructing();
	if (RA3WallPiece::wallBuilderConnectOn())
		if (RA3WallPiece *wp = RA3WallPiece::of(b))
			wp->cancelSpawnedSegments();
	if (!b->isEffectivelyDead())
		b->kill(DAMAGE_UNRESISTABLE, DEATH_PRODUCTION_CANCELLED);
}

/// 789BF0 (E1): the entry leaves its list; its computer player hears of it after the updates (RA3ProductionUpdate::settleQueues)
void RA3ConstructionQueue::leave(Slot &s)
{
	RA3ProductionUpdate::noteLeftYard(getObject(), s.queue);
	ra3ClearSlot(s);
	if (ownStepsOn())
		getObject()->clearModelConditionState(MODELCONDITION_ACTIVELY_CONSTRUCTING);
}

/// 7BA770 (E1): a building is ready to be put down, or, one without a BuildTime, stands unpacked
void RA3ConstructionQueue::tellFinished(const Slot &s) const
{
	const Player *owner = getObject()->getControllingPlayer();
	SkirmishAI *brain = owner != nullptr && RA3ProductionUpdate::leavesLate() ? owner->getSkirmishAI() : nullptr;
	if (brain != nullptr)
		brain->onProductionFinished(getObject(), s.what, nullptr, (ProductionID)s.ra3Entry);
}

void RA3ConstructionQueue::ra3ClearSlot(Slot &s)
{
	s.what = nullptr;
	s.progress = 0;
	s.held = FALSE;
	s.ra3P = 0.0f;
	s.ra3Done = FALSE;
	s.ra3Cost = 0;
	s.ra3Paid = 0;
	s.ra3Placed = INVALID_ID;
	s.ra3Lost = FALSE;
}

void RA3ConstructionQueue::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 7;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version >= 4)
		xfer->xferBool( &m_awake );
	xfer->xferInt( &m_slotCount );
	for (Int i = 0; i < m_slotCount && i < MAX_QUEUES; ++i)
	{
		AsciiString name = m_slots[i].what ? m_slots[i].what->getName() : AsciiString::TheEmptyString;
		xfer->xferAsciiString( &m_slots[i].queue );
		xfer->xferAsciiString( &name );
		xfer->xferReal( &m_slots[i].progress );
		if (version >= 2)
			xfer->xferBool( &m_slots[i].held );
		else
			m_slots[i].held = FALSE;
		if (version >= 3)
		{
			xfer->xferReal( &m_slots[i].ra3P );
			xfer->xferUnsignedInt( &m_slots[i].ra3Cost );
			xfer->xferUnsignedInt( &m_slots[i].ra3Paid );
			xfer->xferObjectID( &m_slots[i].ra3Placed );
			xfer->xferUnsignedInt( &m_slots[i].ra3Entry );
			xfer->xferUnsignedInt( &m_slots[i].ra3Gate );
			xfer->xferUnsignedInt( &m_slots[i].ra3NextEntry );
		}
		else if (xfer->getXferMode() == XFER_LOAD)
		{
			m_slots[i].ra3P = m_slots[i].progress * 100.0f;
			m_slots[i].ra3Cost = m_slots[i].ra3Paid = 0;
			m_slots[i].ra3Placed = INVALID_ID;
			m_slots[i].ra3Entry = m_slots[i].ra3Gate = m_slots[i].ra3NextEntry = 0;
		}
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_slots[i].what = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name);
			if (version < 4 && m_slots[i].what != nullptr)
				m_awake = TRUE;
		}
	}
	if (version >= 3)
		xfer->xferUnsignedInt( &m_ra3StepFrame );
	if (version >= 5)
		xfer->xferBool( &m_outOfWork );
	else
		m_awake = TRUE;
	for (Int i = 0; i < m_slotCount && i < MAX_QUEUES; ++i)
		if (version >= 6)
			xfer->xferBool( &m_slots[i].ra3Done );
		else
			m_slots[i].ra3Done = m_slots[i].ra3P >= 100.0f;
	for (Int i = 0; i < m_slotCount && i < MAX_QUEUES; ++i)		// (7)
		if (version >= 7)
			xfer->xferBool( &m_slots[i].ra3Lost );
		else
			m_slots[i].ra3Lost = FALSE;
}

//-------------------------------------------------------------------------------------------------
// CSE_RA3_YARD_STEPS_OLD=1, the older switches, Command & Conquer 3 and Kane's Wrath
#include "RA3ConstructionQueueOld.inl"
