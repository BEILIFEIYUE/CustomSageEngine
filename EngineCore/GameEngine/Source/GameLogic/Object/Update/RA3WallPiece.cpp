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

#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameClient/InGameUI.h"
#include "Common/LogicSwitch.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageEnums.h"	// (rules 4, E134: KindOf ACTIVATE_AFTER_UNPACK in the current game's table)
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"	// (the miner package 2, MR-12 / MR-12b: ra3WakeOnUnpack)
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "Common/RA3BuildAssistant.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

// --- RA3WallPiece --------------------------------------------------------------------------------

void RA3WallPieceModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Connects", INI::parseAsciiStringVector, nullptr, offsetof(RA3WallPieceModuleData, m_connects) },
		{ "MaxSegments", INI::parseInt, nullptr, offsetof(RA3WallPieceModuleData, m_maxSegments) },
		{ "SegmentCondition", INI::parseAsciiString, nullptr, offsetof(RA3WallPieceModuleData, m_segmentCondition) },
		{ "SegmentStatus", INI::parseAsciiString, nullptr, offsetof(RA3WallPieceModuleData, m_segmentStatus) },
		{ "StartAsSegment", INI::parseBool, nullptr, offsetof(RA3WallPieceModuleData, m_startAsSegment) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3WallPiece::RA3WallPiece( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_segment = FALSE;
	for (Int i = 0; i < 4; ++i)
		m_neighbors[i] = INVALID_ID;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3WallPiece::~RA3WallPiece()
{
}

Bool RA3WallPiece::wallBuilderConnectOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_WALL_BUILDER_CONNECT_OLD");
	return !(v && v[0] == '1');
}

RA3WallPiece *RA3WallPiece::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3WallPiece");
	return obj ? static_cast<RA3WallPiece *>(obj->findUpdateModule(key)) : nullptr;
}

const RA3WallPieceModuleData *RA3WallPiece::dataOf(const ThingTemplate *t)
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3WallPiece") == 0)
			return static_cast<const RA3WallPieceModuleData *>(mi.getNthData(i));
	return nullptr;
}

Real RA3WallPiece::spacingOf(const ThingTemplate *t)
{
	const Real d = t ? 2.0f * t->getTemplateGeometryInfo().getMajorRadius() : 0.0f;
	return d > 1.0f ? d : 1.0f;
}

void RA3WallPiece::onObjectCreated()
{
	UpdateModule::onObjectCreated();
	if (getRA3WallPieceModuleData()->m_startAsSegment)
		setSegment(TRUE);
}

Bool RA3WallPiece::connectsTo(const Object *other) const
{
	if (!other || other == getObject() || other->isEffectivelyDead() || !of(other))
		return FALSE;
	if (other->getControllingPlayer() != getObject()->getControllingPlayer())
		return FALSE;
	const std::vector<AsciiString> &names = getRA3WallPieceModuleData()->m_connects;
	if (names.empty())
		return other->getTemplate()->isEquivalentTo(getObject()->getTemplate());
	for (const AsciiString &n : names)
		if (n.compareNoCase(other->getTemplate()->getName()) == 0)
			return TRUE;
	return FALSE;
}

void RA3WallPiece::setSegment(Bool segment)
{
	m_segment = segment;
	Object *obj = getObject();
	const RA3WallPieceModuleData *d = getRA3WallPieceModuleData();
	const Int bit = d->m_segmentCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_segmentCondition.str());
	if (bit >= 0)
	{
		if (segment)
			obj->setModelConditionState((ModelConditionFlagType)bit);
		else
			obj->clearModelConditionState((ModelConditionFlagType)bit);
	}
	if (!d->m_segmentStatus.isEmpty())
		RA3WeaponStatuses::set(obj, d->m_segmentStatus.str(), segment);
}

namespace
{
struct WallQuery
{
	Coord3D pos;
	Real radius;
	std::vector<Object *> found;
};

void findWallPiece(Object *obj, void *userData)
{
	WallQuery *q = static_cast<WallQuery *>(userData);
	if (obj->isEffectivelyDead() || !RA3WallPiece::of(obj))
		return;
	const Real dx = obj->getPosition()->x - q->pos.x, dy = obj->getPosition()->y - q->pos.y;
	if (dx * dx + dy * dy <= q->radius * q->radius)
		q->found.push_back(obj);
}

/// the player's living wall pieces near a place (from the player's own list: a piece put down this frame is not in the
/// partition yet)
std::vector<Object *> wallPiecesNear(Player *player, const Coord3D &pos, Real radius)
{
	WallQuery q;
	q.pos = pos;
	q.radius = radius;
	if (player)
		player->iterateObjects(findWallPiece, &q);
	return q.found;
}

/// (0x004E0720 AptRenderItem_Math_4E0720, E1 + E2): snap template corner onto 30-unit placement grid
void ra3SnapWallCorner(const ThingTemplate *t, Coord3D &pos, Real angle)
{
	if (!t)
		return;
	const GeometryInfo &g = t->getTemplateGeometryInfo();
	const Real scale = t->getAssetScale();
	Real a = g.getMajorRadius() * scale;
	Real b = (g.getGeomType() == GEOMETRY_BOX ? g.getMinorRadius() : g.getMajorRadius()) * scale;
	const char *specSnapOld = CSE_LOGIC_ENV("CSE_RA3_SPECTRUM_SNAP_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(specSnapOld && specSnapOld[0] == '1'))
	{
		if (const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g))
		{
			Real maxA = 0.0f, maxB = 0.0f;
			for (const RA3GeometryShape &sh : *shapes)
			{
				const Real shA = (fabsf(sh.x) + sh.majorRadius) * scale;
				const Real shB = (fabsf(sh.y) + (sh.type == GEOMETRY_BOX ? sh.minorRadius : sh.majorRadius)) * scale;
				if (shA > maxA) maxA = shA;
				if (shB > maxB) maxB = shB;
			}
			if (maxA > 0.0f) a = maxA;
			if (maxB > 0.0f) b = maxB;
		}
	}
	if (RA3BuildabilityGrid::footprintExitGridOn())
	{
		const RA3GeometryInfo::PlacementShape &shape = RA3GeometryInfo::of(t).getPlacementShape();
		if (shape.shape != 0)
		{
			a = shape.major * scale;
			b = (shape.shape == 3 ? shape.minor : shape.major) * scale;
		}
	}
	const Real c = DETMATH_cosf(angle), s = DETMATH_sinf(angle);
	const Real ox = c * a - s * b, oy = s * a + c * b;
	const Real x = pos.x + ox, y = pos.y + oy;
	const Real h = 0.70710677f, tx = RA3BuildabilityGrid::gridTranslation();
	Real qx = (-h * y + h * x) + tx, qy = h * x + h * y;
	qx = (Real)((Int)(qx * (1.0f / 30.0f) + 0.5f) * 30);
	qy = (Real)((Int)(qy * (1.0f / 30.0f) + 0.5f) * 30);
	const Real u = qx - tx;
	pos.x = h * (u + qy) - ox;
	pos.y = h * (qy - u) - oy;
}

Bool wallStepsOn();

Bool wallTemplateConnectsTo(const ThingTemplate *what, const RA3WallPieceModuleData *wd, const Object *other, const Player *player, const Object *ignoreSelf)
{
	if (!what || !wd || !other || other == ignoreSelf || other->isEffectivelyDead() || !RA3WallPiece::of(other))
		return FALSE;
	const Bool anyones = wallStepsOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_WALL_OWNERS_OLD"));
	if (!anyones && (other->testStatus(OBJECT_STATUS_SOLD) || other->getControllingPlayer() != player))
		return FALSE;
	if (wd->m_connects.empty())
		return other->getTemplate()->isEquivalentTo(what);
	for (const AsciiString &n : wd->m_connects)
		if (n.compareNoCase(other->getTemplate()->getName()) == 0)
			return TRUE;
	return FALSE;
}

/// (0x006E6900 AptMath_FloatCalc_6E6900, E1 + E2): check 4-axis 45-degree grid alignment from hubPos to targetPos -> dir in {0..3}
Bool wallCheck4DirAlign(const Coord3D &hubPos, const Coord3D &targetPos, Int &outDir)
{
	const Real dx = targetPos.x - hubPos.x;
	const Real dy = targetPos.y - hubPos.y;
	if (dx * dx + dy * dy < 0.0001f)
		return FALSE;
	Real ang = DETMATH_atan2f(dy, dx) - 0.785398163f;
	while (ang > PI)
		ang -= 2.0f * PI;
	while (ang <= -PI)
		ang += 2.0f * PI;
	const Real eps = 0.0001f;
	const Real halfPi = 0.5f * PI;
	if (ang > -eps && ang < eps)
	{
		outDir = 3;
		return TRUE;
	}
	if (ang > halfPi - eps && ang < halfPi + eps)
	{
		outDir = 0;
		return TRUE;
	}
	if (ang > PI - eps || ang < -PI + eps)
	{
		outDir = 2;
		return TRUE;
	}
	if (ang > -halfPi - eps && ang < -halfPi + eps)
	{
		outDir = 1;
		return TRUE;
	}
	return FALSE;
}

/// A wall's pieces in the original's own steps (764990, 77DAF0 with 552920). CSE_RA3_WALL_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath: as before
Bool wallStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WALL_STEPS_OLD");
	return Sage::isRedAlert3Family() && RA3BuildAssistant::placesByCells() && !(old != nullptr && old[0] == '1');
}

/// (0x004F6940 with flags 788512 = 0xC0820, E1 + E2): legality test for an intermediate wall segment cell
Bool wallSegmentLegalAt(const ThingTemplate *what, const Coord3D &pt, Real segAngle, Player *player,
                        const Object *ignoreHub, const Object *targetHub)
{
	if (!what || !player || !TheTerrainLogic || !TheBuildAssistant)
		return FALSE;
	if (wallStepsOn())		// (its cells and the units in them, but not whose build area it is in: nothing else)
		return RA3BuildAssistant::gridCode(pt, what, segAngle, RA3BuildAssistant::PLACE_ANYWHERE | RA3BuildAssistant::PLACE_NO_ENEMY |
			RA3BuildAssistant::PLACE_NO_FROZEN | RA3BuildAssistant::PLACE_NO_DISABLED, player) == RA3BuildAssistant::PLACE_OK;
	if (RA3BuildabilityGrid::restrictedBy(what, pt, segAngle))
		return FALSE;
	if (RA3BuildabilityGrid::oreBlockedBy(what, pt, segAngle))
		return FALSE;
	if (const Object *fb = RA3BuildabilityGrid::footprintBlockedBy(what, pt, segAngle))
	{
		if (fb != ignoreHub && fb != targetHub)
			return FALSE;
	}
	LegalBuildCode lbc = TheBuildAssistant->isLocationLegalToBuild(
	    &pt, what, segAngle, BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, ignoreHub, player);
	if (lbc == LBC_OK)
		return TRUE;
	if (lbc == LBC_OBJECTS_IN_THE_WAY)
	{
		const bool foundations = !CSE_LOGIC_ENV("CSE_RA3_FOUNDATIONS") || CSE_LOGIC_ENV("CSE_RA3_FOUNDATIONS")[0] != '0';
		if (foundations && RA3BuildabilityGrid::clearOfObjects(what, pt, segAngle, ignoreHub) &&
		    TheBuildAssistant->isLocationLegalToBuild(&pt, what, segAngle, BuildAssistant::TERRAIN_RESTRICTIONS, ignoreHub, player) == LBC_OK)
			return TRUE;
	}
	return FALSE;
}

/// (0x00764990 AptRenderItem_Op_764990, E1 + E2): trace intermediate segments from targetHub toward hubPos
Bool wallTraceSegments(const ThingTemplate *what, const RA3WallPieceModuleData *wd, const Coord3D &hubPos,
                       const Object *targetHub, Player *player, const Object *ignoreHub,
                       Real &outAngle, std::vector<Coord3D> &outPts)
{
	outPts.clear();
	if (!what || !wd || !targetHub)
		return FALSE;
	const Coord3D *tp = targetHub->getPosition();
	const Real vx = hubPos.x - tp->x;
	const Real vy = hubPos.y - tp->y;
	const Real d2 = vx * vx + vy * vy;
	if (d2 < 0.0001f)
		return FALSE;
	const Real dist = sqrtf(d2);
	const Real step = 2.0f * what->getTemplateGeometryInfo().getMajorRadius();
	if (!(step > 0.001f))
		return FALSE;
	const Int nSteps = (Int)(dist / step + 0.5f);
	if (wd->m_maxSegments > 0 && nSteps > wd->m_maxSegments)
		return FALSE;
	outAngle = DETMATH_atan2f(vy, vx);
	if (nSteps <= 1)
		return TRUE;
	const Real invDist = 1.0f / dist;
	const Real stepX = (vx * invDist) * step;
	const Real stepY = (vy * invDist) * step;
	outPts.reserve(nSteps - 1);
	// (764990) judged for the owner of the wall it joins, (4E7A10 with 0x800) and the ground and the cells also for the one who puts it down
	Player *owner = wallStepsOn() && targetHub->getControllingPlayer() ? targetHub->getControllingPlayer() : player;
	for (Int k = 1; k < nSteps; ++k)
	{
		Coord3D pt;
		pt.x = tp->x + stepX * (Real)k;
		pt.y = tp->y + stepY * (Real)k;
		pt.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(pt.x, pt.y) : tp->z;
		ra3SnapWallCorner(what, pt, outAngle);
		pt.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(pt.x, pt.y) : tp->z;
		if (!wallSegmentLegalAt(what, pt, outAngle, owner, ignoreHub, targetHub) ||
			(owner != player && RA3BuildAssistant::gridCode(pt, what, outAngle, RA3BuildAssistant::PLACE_ANYWHERE, player) != RA3BuildAssistant::PLACE_OK))
		{
			outPts.clear();
			return FALSE;
		}
		outPts.push_back(pt);
	}
	return TRUE;
}

/// (71DAF0, E1) the walls a post at `pos` may join: whoever's they are (ConnectingObjectFilter names no Relationship: 4E39C0), one being sold too, in
/// the partition's order (9977E0), within MaxNumSegments pieces less the wall's own sphere. CSE_RA3_WALL_OWNERS_OLD=1: the player's own that are
/// not being sold, the oldest first
Bool wallOwnersOn()
{
	return wallStepsOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_WALL_OWNERS_OLD"));
}

std::vector<Object *> wallsToJoin(const ThingTemplate *what, const RA3WallPieceModuleData *wd, const Coord3D &pos, Player *player)
{
	const Real radius = 2.0f * what->getTemplateGeometryInfo().getMajorRadius() * (Real)wd->m_maxSegments;
	std::vector<Object *> found;
	if (!wallOwnersOn())
	{
		found = wallPiecesNear(player, pos, radius + 1.0f);
		std::sort(found.begin(), found.end(), [](const Object *a, const Object *b) { return a->getID() < b->getID(); });
		return found;
	}
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, radius, FROM_BOUNDINGSPHERE_3D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
		if (!o->isEffectivelyDead() && !o->isOffMap() && RA3WallPiece::of(o))
			found.push_back(o);
	return found;
}

/// (6FE190, E1) no ground in the way from the post's foot to the top of the wall it would join (5C63F0).
/// CSE_RA3_WALL_VIEW_OLD=1: not looked at
Bool wallSeen(const Coord3D &pos, const Object *target)
{
	if (!wallStepsOn() || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_WALL_VIEW_OLD")))
		return TRUE;
	Coord3D from = pos, to = *target->getPosition();
	from.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	to.z += target->getGeometryInfo().getMaxHeightAbovePosition();
	return ThePartitionManager->isClearLineOfSightTerrain(nullptr, from, nullptr, to);
}

Int wallOppositeDir(Int dir)
{
	switch (dir)
	{
		case 0: return 1;
		case 1: return 0;
		case 2: return 3;
		case 3: return 2;
		default: return -1;
	}
}
} // namespace

void RA3WallPiece::refresh()
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return;
	// its neighbours a piece's width away (a little more); a segment when two of them lie on opposite sides
	const Real reach = spacingOf(obj->getTemplate()) * 1.25f;
	std::vector<Coord2D> dirs;
	for (Object *o : wallPiecesNear(obj->getControllingPlayer(), *obj->getPosition(), reach))
		if (connectsTo(o))
		{
			Coord2D v;
			v.x = o->getPosition()->x - obj->getPosition()->x;
			v.y = o->getPosition()->y - obj->getPosition()->y;
			const Real len = v.length();
			if (len > 0)
			{
				v.x /= len;
				v.y /= len;
				dirs.push_back(v);
			}
		}
	if (getenv("CSE_RA3_WALL"))
		fprintf(stderr, "[ra3wall] frame %u %s (id %u) at %.0f %.0f: %d neighbours\n", TheGameLogic->getFrame(),
		        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), obj->getPosition()->x, obj->getPosition()->y, (int)dirs.size());
	Bool segment = FALSE;
	for (size_t i = 0; i < dirs.size() && !segment; ++i)
		for (size_t j = i + 1; j < dirs.size() && !segment; ++j)
			if (dirs[i].x * dirs[j].x + dirs[i].y * dirs[j].y < -0.9f)
				segment = TRUE;
	if (segment != m_segment)
		setSegment(segment);
}

void RA3WallPiece::refreshAround(Player *player, const Coord3D &pos, Real radius)
{
	for (Object *o : wallPiecesNear(player, pos, radius))
		if (RA3WallPiece *w = of(o))
			w->refresh();
}

void RA3WallPiece::previewAutoConnectCells(const ThingTemplate *what, const Coord3D &pos, Player *player,
                                          std::vector<std::pair<Int, Int> > &outCells)
{
	outCells.clear();
	if (!wallBuilderConnectOn() || !what || !player || !TheTerrainLogic)
		return;
	const RA3WallPieceModuleData *wd = dataOf(what);
	if (!wd || wd->m_maxSegments <= 0)
		return;
	const Real tx = RA3BuildabilityGrid::gridTranslation();
	const std::vector<Object *> cands = wallsToJoin(what, wd, pos, player);
	std::vector<Coord3D> pts;
	std::vector<std::pair<Int, Int> > segFoot;
	for (Object *cand : cands)
	{
		if (!wallTemplateConnectsTo(what, wd, cand, player, nullptr))
			continue;
		Int dir = -1;
		if (!wallCheck4DirAlign(pos, *cand->getPosition(), dir) || !wallSeen(pos, cand))
			continue;
		Real segAngle = 0.0f;
		if (!wallTraceSegments(what, wd, pos, cand, player, nullptr, segAngle, pts))
			continue;
		for (const Coord3D &pt : pts)
		{
			RA3BuildabilityGrid::footprintCells(what, pt, segAngle, segFoot);
			outCells.insert(outCells.end(), segFoot.begin(), segFoot.end());
		}
	}
	(void)tx;
	std::sort(outCells.begin(), outCells.end());
	outCells.erase(std::unique(outCells.begin(), outCells.end()), outCells.end());
}

void RA3WallPiece::autoConnectPlacedHub(Object *hub, Object *yard)
{
	if (!wallBuilderConnectOn() || !hub)
		return;
	RA3WallPiece *hubWp = of(hub);
	if (!hubWp)
		return;
	const ThingTemplate *what = hub->getTemplate();
	const RA3WallPieceModuleData *wd = hubWp->getRA3WallPieceModuleData();
	Player *player = hub->getControllingPlayer();
	if (!what || !wd || !player || wd->m_maxSegments <= 0)
		return;
	const Coord3D hubPos = *hub->getPosition();
	const std::vector<Object *> cands = wallsToJoin(what, wd, hubPos, player);
	const UnsignedInt costPerPiece = (UnsignedInt)what->calcCostToBuild(player);
	std::vector<Coord3D> pts;
	Object *maker = wallStepsOn() ? hub : yard;		// (77DAF0 -> 552920: the pieces are the hub's)
	for (Object *targetHub : cands)
	{
		if (!wallTemplateConnectsTo(what, wd, targetHub, player, hub))
			continue;
		RA3WallPiece *targetWp = of(targetHub);
		if (!targetWp)
			continue;
		Int dir = -1;
		if (!wallCheck4DirAlign(hubPos, *targetHub->getPosition(), dir) || !wallSeen(hubPos, targetHub))
			continue;
		Real segAngle = 0.0f;
		if (!wallTraceSegments(what, wd, hubPos, targetHub, player, hub, segAngle, pts))
			continue;
		const UnsignedInt totalCost = costPerPiece * (UnsignedInt)pts.size();
		if (totalCost > player->getMoney()->countMoney())
			continue;
		std::vector<Object *> spawned;
		spawned.reserve(pts.size());
		for (Coord3D pt : pts)
		{
			TheBuildAssistant->clearForConstruction(what, &pt, segAngle, player);
			Object *seg = TheThingFactory->newObject(what, RA3Player::givenTeam(player), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
			if (!seg)
				continue;
			if (RA3ObjectExtension::purchasePriceOn())
				RA3ObjectExtension::setPurchasePrice(seg, (Real)costPerPiece);
			if (maker)
			{
				seg->setProducer(maker);
				seg->setBuilder(maker);
			}
			seg->setPosition(&pt);
			seg->setOrientation(segAngle);
			TheTerrainLogic->flattenTerrain(seg);
			pt.z = TheTerrainLogic->getGroundHeight(pt.x, pt.y);
			seg->setPosition(&pt);
			TheAI->pathfinder()->addObjectToPathfindMap(seg);
			player->onStructureCreated(maker, seg);
			if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(seg))
				unpack->begin(maker, 0, RA3StructureUnpackUpdate::RA3_FULLHP_WALL);
			else
				RA3StructureUnpackUpdate::complete(seg, maker);
			if (RA3WallPiece *segWp = of(seg))
				segWp->setSegment(TRUE);
			spawned.push_back(seg);
			hubWp->m_spawnedSegments.push_back(seg->getID());
		}
		if (totalCost > 0)
			RA3Player::pay(player, totalCost, FALSE);
		// (0x006E6750 WallBuilderBehav_dispatchChain, E1 + E2): link 4-dir neighbor chain between targetHub, spawned[0..N-1], and hub
		const Int opp = wallOppositeDir(dir);
		if (spawned.empty())
		{
			if (dir >= 0 && dir < 4)
				targetWp->m_neighbors[dir] = hub->getID();
			if (opp >= 0 && opp < 4)
				hubWp->m_neighbors[opp] = targetHub->getID();
		}
		else
		{
			for (size_t idx = 0; idx < spawned.size(); ++idx)
			{
				RA3WallPiece *segWp = of(spawned[idx]);
				if (!segWp)
					continue;
				if (idx == 0)
				{
					if (dir >= 0 && dir < 4)
					{
						targetWp->m_neighbors[dir] = spawned[0]->getID();
						segWp->m_neighbors[dir] = targetHub->getID();
					}
				}
				else if (dir >= 0 && dir < 4)
				{
					segWp->m_neighbors[dir] = spawned[idx - 1]->getID();
				}
				if (idx + 1 == spawned.size())
				{
					if (opp >= 0 && opp < 4)
					{
						hubWp->m_neighbors[opp] = spawned[idx]->getID();
						segWp->m_neighbors[opp] = hub->getID();
					}
				}
				else if (opp >= 0 && opp < 4)
				{
					segWp->m_neighbors[opp] = spawned[idx + 1]->getID();
				}
			}
		}
		// (0x0077DAF0 lines 1296-1297, E1 + E2): both endpoints are hubs (posts), clearing WALL_SEGMENT on targetHub (e.g. T-junction)
		targetWp->setSegment(FALSE);
		hubWp->setSegment(FALSE);
	}
}

void RA3WallPiece::pauseSpawnedSegments()
{
	for (ObjectID id : m_spawnedSegments)
		if (Object *seg = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr)
			if (!seg->isEffectivelyDead())
				if (RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(seg))
					u->ra3YardPause();
}

void RA3WallPiece::resumeSpawnedSegments()
{
	for (ObjectID id : m_spawnedSegments)
		if (Object *seg = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr)
			if (!seg->isEffectivelyDead())
				if (RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(seg))
					u->ra3YardResume();
}

void RA3WallPiece::cancelSpawnedSegments()
{
	Object *hub = getObject();
	Player *player = hub ? hub->getControllingPlayer() : nullptr;
	const UnsignedInt cost = (hub && player) ? (UnsignedInt)hub->getTemplate()->calcCostToBuild(player) : 0;
	for (ObjectID id : m_spawnedSegments)
	{
		if (id == INVALID_ID)
			continue;
		Object *seg = TheGameLogic->findObjectByID(id);
		if (seg && !seg->isEffectivelyDead())
		{
			seg->kill(DAMAGE_UNRESISTABLE, DEATH_PRODUCTION_CANCELLED);
			if (player && cost > 0)
				RA3Player::gain(player, cost, FALSE, FALSE);		// (7A3130: the kind 16)
		}
	}
	m_spawnedSegments.clear();
}

void RA3WallPiece::wake()
{
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

UpdateSleepTime RA3WallPiece::update()
{
	// (segments between posts: this piece and those it joins)
	refreshAround(getObject()->getControllingPlayer(), *getObject()->getPosition(), spacingOf(getObject()->getTemplate()) * 1.5f);
	return UPDATE_SLEEP_FOREVER;
}

void RA3WallPiece::onDie( const DamageInfo * /*damageInfo*/ )
{
	// (WallBuilderBehavior's tables, 72F193, E1: nothing of its own at a death, and nobody reads the links 6E6750 writes) those next to it stay what
	// they are. CSE_RA3_WALL_DEATH_OLD=1: the pieces it was linked to become posts
	if (wallStepsOn() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_WALL_DEATH_OLD")))
		return;
	if (wallBuilderConnectOn())
	{
		const ObjectID myId = getObject()->getID();
		Bool hadLinkedNeighbor = FALSE;
		for (Int d = 0; d < 4; ++d)
		{
			const ObjectID nid = m_neighbors[d];
			m_neighbors[d] = INVALID_ID;
			if (nid == INVALID_ID)
				continue;
			hadLinkedNeighbor = TRUE;
			Object *nb = TheGameLogic->findObjectByID(nid);
			RA3WallPiece *nbWp = nb && !nb->isEffectivelyDead() ? of(nb) : nullptr;
			if (!nbWp)
				continue;
			for (Int k = 0; k < 4; ++k)
				if (nbWp->m_neighbors[k] == myId)
					nbWp->m_neighbors[k] = INVALID_ID;
			// A remaining neighbor with <= 1 surviving link becomes a post (hub)
			Int aliveLinks = 0;
			for (Int k = 0; k < 4; ++k)
			{
				if (nbWp->m_neighbors[k] != INVALID_ID)
				{
					Object *other = TheGameLogic->findObjectByID(nbWp->m_neighbors[k]);
					if (other && !other->isEffectivelyDead())
						++aliveLinks;
					else
						nbWp->m_neighbors[k] = INVALID_ID;
				}
			}
			const Bool straightTwo = (aliveLinks == 2) &&
			    ((nbWp->m_neighbors[0] != INVALID_ID && nbWp->m_neighbors[1] != INVALID_ID) ||
			     (nbWp->m_neighbors[2] != INVALID_ID && nbWp->m_neighbors[3] != INVALID_ID));
			if (!straightTwo && nbWp->m_segment)
				nbWp->setSegment(FALSE);
		}
		if (hadLinkedNeighbor || wallStepsOn())		// (793400: settled when they are built, nobody looks again)
			return;
	}
	// (it is dead now: its neighbours look again without it)
	refreshAround(getObject()->getControllingPlayer(), *getObject()->getPosition(), spacingOf(getObject()->getTemplate()) * 1.5f);
}

void RA3WallPiece::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_segment );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: a segment or a post
	* 2: 4-dir neighbors and spawned intermediate wall segments */
void RA3WallPiece::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_segment );
	if (version >= 2)
	{
		for (Int i = 0; i < 4; ++i)
			xfer->xferObjectID( &m_neighbors[i] );
		UnsignedShort n = (UnsignedShort)m_spawnedSegments.size();
		xfer->xferUnsignedShort( &n );
		if (xfer->getXferMode() == XFER_LOAD)
			m_spawnedSegments.assign(n, INVALID_ID);
		for (UnsignedShort i = 0; i < n; ++i)
			xfer->xferObjectID( &m_spawnedSegments[i] );
	}
}

void RA3WallPiece::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
