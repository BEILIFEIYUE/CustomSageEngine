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

// ---------------------------------------------------------------------------
// RA3BridgeBuilderBehavior.cpp -- Red Alert 3's bridges (RA3BridgeBuilderBehavior.h; the bridge design)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameCommon.h"
#include "Common/MapObject.h"
#include "Common/OpenCNCRules.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "EndCap", INI::parseAsciiString, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_endCap) },
		{ "EndCap2", INI::parseAsciiString, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_endCap2) },
		{ "EndCapLen", INI::parseReal, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_endCapLen) },
		{ "CenterPiece", INI::parseAsciiString, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_centerPiece) },
		{ "CenterPieceLen", INI::parseReal, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_centerPieceLen) },
		{ "CenterPieceB", INI::parseAsciiString, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_centerPieceB) },
		{ "CenterPieceBLen", INI::parseReal, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_centerPieceBLen) },
		{ "Width", INI::parseReal, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_width) },
		{ "GateHouse", INI::parseAsciiString, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_gateHouse) },
		{ "GateHouse2", INI::parseAsciiString, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_gateHouse2) },
		{ "DamageNeighborSegementsAtHealthPercent", INI::parseReal, nullptr,
		  offsetof(RA3BridgeBuilderBehaviorModuleData, m_damageNeighborsAt) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3BridgeBuilderBehavior::RA3BridgeBuilderBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData ), m_countA(0), m_countB(0), m_deckZ(0), m_length(0), m_layer(0), m_registered(FALSE)
{
	m_end.zero();
	m_dir.zero();
	for (Int i = 0; i < 4; ++i)
		m_burnt[i] = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
RA3BridgeBuilderBehavior::~RA3BridgeBuilderBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3BridgeBuilderBehavior *RA3BridgeBuilderBehavior::of(const Object *obj)
{
	if (obj == nullptr)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3BridgeBuilderBehavior *b = dynamic_cast<RA3BridgeBuilderBehavior *>(*m))
			return b;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3BridgeBuilderBehaviorModuleData *RA3BridgeBuilderBehavior::dataOf(const ThingTemplate *tmpl)
{
	if (tmpl == nullptr)
		return nullptr;
	const ModuleInfo &info = tmpl->getBehaviorModuleInfo();
	for (Int i = 0; i < info.getCount(); ++i)
		if (const RA3BridgeBuilderBehaviorModuleData *d = dynamic_cast<const RA3BridgeBuilderBehaviorModuleData *>(info.getNthData(i)))
			return d;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
ObjectID RA3BridgeBuilderBehavior::getPartID(Int index) const
{
	return index >= 0 && index < (Int)m_parts.size() ? m_parts[index] : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** the quadrangle units walk on (7923D0 188-257): from the shell's position along the bridge for m_length, half the
	* Width to each side, at the deck's height (RA3BridgeView.h: from-left, from-right, to-right, to-left) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::getQuad(Coord3D corners[4]) const
{
	const Coord3D *from = getObject()->getPosition();
	const Real half = getRA3BridgeBuilderBehaviorModuleData()->m_width * 0.5f;
	const Real lx = -m_dir.y * half, ly = m_dir.x * half;	// to the left
	const Real tx = from->x + m_dir.x * m_length, ty = from->y + m_dir.y * m_length;
	corners[0].set(from->x + lx, from->y + ly, m_deckZ);
	corners[1].set(from->x - lx, from->y - ly, m_deckZ);
	corners[2].set(tx - lx, ty - ly, m_deckZ);
	corners[3].set(tx + lx, ty + ly, m_deckZ);
}

//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::getGap(Int /*index*/, Real *from, Real *to) const
{
	// (none yet: commit 4)
	if (from)
		*from = 0;
	if (to)
		*to = 0;
}

//-------------------------------------------------------------------------------------------------
// (commit 2) building the bridges at the map's start
//-------------------------------------------------------------------------------------------------

namespace
{

/// a test switch "<name>=1" (read once by the caller: LogicPhysics.h's way)
Bool bridgeSwitchOn(const char *name)
{
	const char *v = getenv(name);
	return v != nullptr && v[0] == '1';
}

/// GGC_RA3_BRIDGE_NSEG=orig|nearest|floor|ceil: how the centre pieces are counted. orig, the default (2026-11-04): the
/// original's 6E1520 (IDA round 19 reader B, E1; claude_docs/test13_ids.md, the ObjectIDs of four maps' bridges, E3):
/// R = D - 2 E (D two-dimensional, after buildParts' 1.95 E for an end nearer than 1.9 E, 74B7B0); none if R < 0, else
/// one piece at a time (A, B, A... with CenterPieceB and its length) taking its length off R until R < 0: the first n whose
/// sum passes D - 2 E, floor(R / L) + 1 with LA = LB.
/// nearest / floor / ceil: (D - 2 E) / ((LA + LB) / 2) rounded so, as before (nearest was the default)
enum SegmentRounding { SEG_ROUND_NEAREST, SEG_ROUND_FLOOR, SEG_ROUND_CEIL, SEG_ROUND_ORIG };

SegmentRounding segmentRounding()
{
	static const SegmentRounding rounding = []()
	{
		const char *v = getenv("GGC_RA3_BRIDGE_NSEG");
		if (v != nullptr && strcmp(v, "floor") == 0)
			return SEG_ROUND_FLOOR;
		if (v != nullptr && strcmp(v, "ceil") == 0)
			return SEG_ROUND_CEIL;
		if (v != nullptr && strcmp(v, "nearest") == 0)
			return SEG_ROUND_NEAREST;
		if (v != nullptr && strcmp(v, "orig") != 0)
			fprintf(stderr, "[ra3bridge] GGC_RA3_BRIDGE_NSEG=%s: not orig, nearest, floor or ceil: orig\n", v);
		return SEG_ROUND_ORIG;
	}();
	return rounding;
}

const char *const SEG_ROUNDING_NAMES[] = { "nearest", "floor", "ceil", "orig" };

/// more centre pieces than this: bad data (the longest official bridge has about a dozen)
const Int MAX_CENTRE_PIECES = 200;

}

//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::buildsBridges()
{
	return OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_BRIDGES) &&
		   OpenCNCRules::ruleSetOf(nullptr) == OpenCNCRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::buildsAfterMapObjects()
{
	static const Bool after = bridgeSwitchOn("GGC_RA3_BRIDGE_AFTER");
	return after;
}

//-------------------------------------------------------------------------------------------------
/** 616AF0: the map's objects in its file's order; not a road's points nor a second bridge point (flags 0x26); a first
	* point (0x10) whose template is a BRIDGE, and the very next object a second point (0x20): a bridge. Only the first
	* point's template is used (and its BridgeBuilder); the map's angle is not (the direction is the line's) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::buildAll(Bool afterMapObjects)
{
	static const Bool shellAngleOld = bridgeSwitchOn("GGC_RA3_BRIDGE_SHELLANGLE_OLD");
	static const Bool shellAngleLine = bridgeSwitchOn("GGC_RA3_BRIDGE_SHELLANGLE_LINE");
	static const Bool doubleOff = bridgeSwitchOn("GGC_RA3_BRIDGE_DOUBLE_OFF");
	const UnsignedInt firstID = (UnsignedInt)TheGameLogic->getObjectIDCounter();
	Int bridges = 0;
	for (MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
	{
		if ((m->getFlags() & (FLAG_ROAD_FLAGS | FLAG_BRIDGE_POINT2)) != 0 || !m->getFlag(FLAG_BRIDGE_POINT1))
			continue;
		const MapObject *second = m->getNext();
		const ThingTemplate *tmpl = m->getThingTemplate();
		if (second == nullptr || !second->getFlag(FLAG_BRIDGE_POINT2) || tmpl == nullptr || !tmpl->isKindOf(KINDOF_BRIDGE))
			continue;
		if (dataOf(tmpl) == nullptr)
		{
			fprintf(stderr, "[ra3bridge] %s at %.1f %.1f has no BridgeBuilder: not built\n", tmpl->getName().str(),
					m->getLocation()->x, m->getLocation()->y);
			continue;
		}
		// its team: the point's original owner, as the ordinary map objects' (which key 616AF0 reads is a guess)
		Dict *props = m->getProperties();
		Team *team = props->getType(TheKey_originalOwner) == Dict::DICT_ASCIISTRING ?
					 ThePlayerList->validateTeam(props->getAsciiString(TheKey_originalOwner)) : nullptr;
		if (team == nullptr)
			team = ThePlayerList->getNeutralPlayer()->getDefaultTeam();
		// the two ends: the ground + the map's z (6E1370 941-946); the shell's logical position stays at the first
		Coord3D from = *m->getLocation();
		from.z += TheTerrainLogic->getGroundHeight(from.x, from.y);
		Coord3D to = *second->getLocation();
		to.z += TheTerrainLogic->getGroundHeight(to.x, to.y);
		Object *shell = TheThingFactory->newObject(tmpl, team);
		RA3BridgeBuilderBehavior *builder = of(shell);
		if (builder == nullptr)
			continue;
		// its orientation: 0, as the original's (IDA round 19 reader B, E1; 2026-11-04). GGC_RA3_BRIDGE_SHELLANGLE_LINE=1:
		// the line's (the default before); GGC_RA3_BRIDGE_SHELLANGLE_OLD=1: the map's angle. The parts and the bridge's
		// layer go by the line (m_dir), whatever the shell's angle
		shell->setOrientation(shellAngleOld ? normalizeAngle(m->getAngle()) :
							  shellAngleLine ? DetMath::atan2f(to.y - from.y, to.x - from.x) : 0.0f);
		shell->setPosition(&from);
		builder->buildParts(to, team, afterMapObjects);
		// (commit 3) its layer in the old pathfinder (before the pathfinder's newMap: newMap classifies it; after it:
		// Pathfinder::addRA3Bridge does)
		builder->registerLayer();
		// 78EC20: the map's properties to the shell once its parts are there (its name: 72B800)
		shell->updateObjValuesFromMapProperties(props);
		team->setActive();
		if (afterMapObjects)
			TheAI->pathfinder()->addObjectToPathfindMap(shell);
		++bridges;
		fprintf(stderr, "[ra3bridge] bridge %d: %s shell %u, %d parts (nA %d, nB %d), deck z %.1f\n", (int)bridges,
				tmpl->getName().str(), (unsigned)shell->getID(), (int)builder->m_parts.size(), (int)builder->m_countA,
				(int)builder->m_countB, builder->m_deckZ);
	}
	fprintf(stderr, "[ra3bridge] %d bridges %s the map objects (centre pieces rounded %s, parts 0-3 %s): ObjectIDs %u-%u\n",
			(int)bridges, afterMapObjects ? "after" : "before", SEG_ROUNDING_NAMES[segmentRounding()],
			doubleOff ? "made once (GGC_RA3_BRIDGE_DOUBLE_OFF)" : "after an unused ID each", firstID,
			(UnsignedInt)TheGameLogic->getObjectIDCounter() - 1);
}

//-------------------------------------------------------------------------------------------------
/** 74B7B0, 7923D0, 792110: the end (closer than 1.9 EndCapLen to the shell, two-dimensional: moved to 1.95 EndCapLen
	* along the line), the lay-out, then the parts in their number order: 0-3 each after one ObjectID taken and left
	* unused (the original makes each twice, 7921C1-7921E3, and keeps the second; where the first goes is not known:
	* round 19; GGC_RA3_BRIDGE_DOUBLE_OFF=1: not), then the centre pieces. All at the deck's height, the shell's team */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::buildParts(const Coord3D &end, Team *team, Bool afterMapObjects)
{
	static const Bool doubleOff = bridgeSwitchOn("GGC_RA3_BRIDGE_DOUBLE_OFF");
	static const Bool realCopy = bridgeSwitchOn("GGC_RA3_BRIDGE_REALCOPY") && !doubleOff;
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	const Coord3D from = *getObject()->getPosition();
	m_end = end;
	const Real dx = end.x - from.x, dy = end.y - from.y;
	const Real len = sqrtf(dx * dx + dy * dy);
	if (len < 1.9f * d->m_endCapLen)
	{
		const Real ux = len > 0.0f ? dx / len : 1.0f, uy = len > 0.0f ? dy / len : 0.0f;
		m_end.x = from.x + ux * 1.95f * d->m_endCapLen;
		m_end.y = from.y + uy * 1.95f * d->m_endCapLen;
	}
	layOut();
	const Real angle = DetMath::atan2f(m_dir.y, m_dir.x);
	const Int count = 4 + m_countA + m_countB;
	m_parts.assign(count, INVALID_ID);
	for (Int i = 0; i < count; ++i)
	{
		// 792110 makes each of parts 0-3 twice and keeps the second (IDA round 19 reader B 19.5.2.4, E1): the first is a
		// real object (the shell's team, at the origin, angle 0, in the object list, never deleted; it also draws a logic
		// random number, which ours do not). Ours takes its ID only; GGC_RA3_BRIDGE_REALCOPY=1 makes it (at the origin,
		// never deleted); GGC_RA3_BRIDGE_DOUBLE_OFF=1: neither
		if (i < 4 && !realCopy)
			m_burnt[i] = doubleOff ? INVALID_ID : TheGameLogic->allocateObjectID();
		Bool turned = FALSE;
		const AsciiString &name = partTemplateName(i, &turned);
		const ThingTemplate *t = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name, FALSE);
		if (t == nullptr)
		{
			fprintf(stderr, "[ra3bridge] %s part %d: no template \"%s\": not built\n", getObject()->getTemplate()->getName().str(),
					(int)i, name.str());
			continue;
		}
		if (i < 4 && realCopy)
		{
			Object *copy = TheThingFactory->newObject(t, team);
			m_burnt[i] = copy != nullptr ? copy->getID() : INVALID_ID;
		}
		Object *part = TheThingFactory->newObject(t, team);
		if (part == nullptr)
			continue;
		const Real at = partOffset(i);
		Coord3D pos;
		pos.set(from.x + m_dir.x * at, from.y + m_dir.y * at, m_deckZ);
		part->setOrientation(turned ? normalizeAngle(angle + PI) : angle);
		part->setPosition(&pos);
		m_parts[i] = part->getID();
		if (afterMapObjects)
			TheAI->pathfinder()->addObjectToPathfindMap(part);
	}
}

//-------------------------------------------------------------------------------------------------
/** the lay-out from the shell's position and the end (also after a load: 761A30 recomputes the counts). The counts:
	* 6E1520 is not in the export; n = (L - 2 E) / ((LA + LB) / 2), L two-dimensional, rounded as GGC_RA3_BRIDGE_NSEG says,
	* at least 0 (a guess); nA = ceil(n / 2), nB = floor(n / 2) (the pieces alternate A, B); without CenterPieceB nA = n.
	* The deck: the higher end (6E1370 941-946). The quadrangle's length: 2 E + nA LA + nB LB (7923D0) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::layOut()
{
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	const Coord3D *from = getObject()->getPosition();
	const Real dx = m_end.x - from->x, dy = m_end.y - from->y;
	const Real len = sqrtf(dx * dx + dy * dy);
	if (len > 0.0f)
		m_dir.set(dx / len, dy / len, 0.0f);
	else
		m_dir.set(1.0f, 0.0f, 0.0f);
	const Bool hasB = d->m_centerPieceB.isNotEmpty();
	const Real la = d->m_centerPieceLen;
	const Real lb = hasB && d->m_centerPieceBLen > 0.0f ? d->m_centerPieceBLen : la;
	const Real mean = (la + lb) * 0.5f;
	if (segmentRounding() == SEG_ROUND_ORIG)
	{
		// 6E1520: R = D - 2 E; a piece (A, then B, A... with CenterPieceB) while R stays >= 0 after the one before
		Real r = len - 2.0f * d->m_endCapLen;
		Int count[2] = { 0, 0 };
		Int k = 0;
		if (r >= 0.0f && la > 0.0f && lb > 0.0f)
		{
			do
			{
				++count[k];
				r -= k == 0 ? la : lb;
				if (hasB && d->m_centerPieceBLen > 0.0f)	// (both, as 6E1520's data +0x1C and +0x20)
					k ^= 1;
			} while (r >= 0.0f && count[0] + count[1] < MAX_CENTRE_PIECES);
		}
		m_countA = count[0];
		m_countB = count[1];
	}
	else
	{
		const Real x = mean > 0.0f ? (len - 2.0f * d->m_endCapLen) / mean : 0.0f;
		Int n;
		switch (segmentRounding())
		{
			case SEG_ROUND_FLOOR: n = (Int)floorf(x); break;
			case SEG_ROUND_CEIL: n = (Int)ceilf(x); break;
			default: n = (Int)floorf(x + 0.5f); break;
		}
		if (n < 0)
			n = 0;
		if (n > MAX_CENTRE_PIECES)
			n = MAX_CENTRE_PIECES;
		m_countA = hasB ? (n + 1) / 2 : n;
		m_countB = n - m_countA;
	}
	m_length = 2.0f * d->m_endCapLen + (Real)m_countA * la + (Real)m_countB * lb;
	m_deckZ = from->z > m_end.z ? from->z : m_end.z;
}

//-------------------------------------------------------------------------------------------------
/** centre piece k's length: B's for the odd ones when the bridge has CenterPieceB, else A's */
//-------------------------------------------------------------------------------------------------
Real RA3BridgeBuilderBehavior::pieceLength(Int k) const
{
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	if ((k & 1) != 0 && d->m_centerPieceB.isNotEmpty() && d->m_centerPieceBLen > 0.0f)
		return d->m_centerPieceBLen;
	return d->m_centerPieceLen;
}

//-------------------------------------------------------------------------------------------------
/** 6E1370: where part index goes along the bridge from the shell's position: gatehouse 0 at 0, end cap 2 at E / 2,
	* centre piece k at E + the pieces before it + half its own (k LA + E + LA / 2 when all are A), end cap 3 at
	* nA LA + nB LB + 1.5 E, gatehouse 1 at nA LA + nB LB + 2 E. A length that n pieces do not fill is not stretched: the
	* far gatehouse need not be on the second point */
//-------------------------------------------------------------------------------------------------
Real RA3BridgeBuilderBehavior::partOffset(Int index) const
{
	const Real e = getRA3BridgeBuilderBehaviorModuleData()->m_endCapLen;
	const Real span = m_length - 2.0f * e;
	switch (index)
	{
		case 0: return 0.0f;
		case 1: return span + 2.0f * e;
		case 2: return 0.5f * e;
		case 3: return span + 1.5f * e;
	}
	Real s = e;
	for (Int k = 0; k < index - 4; ++k)
		s += pieceLength(k);
	return s + 0.5f * pieceLength(index - 4);
}

//-------------------------------------------------------------------------------------------------
/** 792110: part index's template, and whether it is turned 180 degrees: 0 GateHouse; 1 GateHouse2, or GateHouse
	* turned; 2 EndCap; 3 EndCap2, or EndCap turned; centre piece k: CenterPieceB when k is odd and the bridge has it, else
	* CenterPiece */
//-------------------------------------------------------------------------------------------------
const AsciiString &RA3BridgeBuilderBehavior::partTemplateName(Int index, Bool *turned) const
{
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	*turned = FALSE;
	switch (index)
	{
		case 0: return d->m_gateHouse;
		case 1: *turned = d->m_gateHouse2.isEmpty(); return *turned ? d->m_gateHouse : d->m_gateHouse2;
		case 2: return d->m_endCap;
		case 3: *turned = d->m_endCap2.isEmpty(); return *turned ? d->m_endCap : d->m_endCap2;
	}
	return ((index - 4) & 1) != 0 && d->m_centerPieceB.isNotEmpty() ? d->m_centerPieceB : d->m_centerPiece;
}

//-------------------------------------------------------------------------------------------------
/** (commit 3) the bridge's layer in the old (grid) pathfinder: TerrainLogic::addRA3BridgeToLogic with the quadrangle
	* (7923D0 188-257: from the shell's position along the bridge for 2 E + nA LA + nB LB, half the Width to each side, at
	* the deck's height: getQuad); the layer: the first free from 2 (Pathfinder::addBridge, as the original's 699C60).
	* Once (m_registered); no Width or no length: none */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::registerLayer()
{
	if (m_registered || TheTerrainLogic == nullptr)
		return;
	m_registered = TRUE;
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	const Object *shell = getObject();
	if (d->m_width <= 0.0f || m_length <= 0.0f)
	{
		fprintf(stderr, "[ra3bridge] %s shell %u: Width %.1f, length %.1f: no pathfinding layer\n",
				shell->getTemplate()->getName().str(), (unsigned)shell->getID(), d->m_width, m_length);
		return;
	}
	RA3BridgeGeom geom;
	const Coord3D *from = shell->getPosition();
	geom.from.set(from->x, from->y, m_deckZ);
	geom.to.set(from->x + m_dir.x * m_length, from->y + m_dir.y * m_length, m_deckZ);
	getQuad(geom.corners);
	geom.width = d->m_width;
	geom.shellID = shell->getID();
	geom.templateName = shell->getTemplate()->getName();
	const PathfindLayerEnum layer = TheTerrainLogic->addRA3BridgeToLogic(geom);
	m_layer = layer > LAYER_GROUND ? (Int)layer : 0;
	fprintf(stderr, "[ra3bridge] %s shell %u: pathfinding layer %d (%.1f %.1f)-(%.1f %.1f), width %.1f, deck z %.1f\n",
			shell->getTemplate()->getName().str(), (unsigned)shell->getID(), (int)m_layer, geom.from.x, geom.from.y,
			geom.to.x, geom.to.y, geom.width, m_deckZ);
}

//-------------------------------------------------------------------------------------------------
/** (commit 3) after a load: every bridge's layer again (the pathfinder's newMap during the load had none of them), in
	* the shells' ObjectID order, the order buildAll gave them theirs: each gets its number back while the map has no
	* other bridges (the objects' own layers are saved). The first shell's loadPostProcess does it for all (the object
	* list runs newest first). Commit 6 (save and load) is to save the layer itself */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::registerAllAfterLoad()
{
	std::vector<RA3BridgeBuilderBehavior *> shells;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		RA3BridgeBuilderBehavior *b = of(obj);
		if (b != nullptr && !b->m_registered && !b->m_parts.empty())
			shells.push_back(b);
	}
	std::sort(shells.begin(), shells.end(), [](const RA3BridgeBuilderBehavior *a, const RA3BridgeBuilderBehavior *b)
			  { return (UnsignedInt)a->getObject()->getID() < (UnsignedInt)b->getObject()->getID(); });
	for (size_t i = 0; i < shells.size(); ++i)
	{
		shells[i]->layOut();
		shells[i]->registerLayer();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
	Int count = (Int)m_parts.size();
	xfer->xferInt( &count );
	for (Int i = 0; i < count; ++i)
		xfer->xferObjectID( &m_parts[i] );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the end and the parts' IDs (as the original's 761A30, version 1) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
	xfer->xferCoord3D( &m_end );
	Int count = (Int)m_parts.size();
	xfer->xferInt( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_parts.assign(count > 0 ? count : 0, INVALID_ID);
	for (Int i = 0; i < count; ++i)
		xfer->xferObjectID( &m_parts[i] );
}

//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
	// (commit 2) the direction, the counts, the deck and the length again (761A30 recomputes the counts)
	if (!m_parts.empty())
		layOut();
	// (commit 3) the bridges' layers in the old pathfinder again: all of them at the first shell's turn
	if (!m_parts.empty() && !m_registered && buildsBridges())
		registerAllAfterLoad();
}
