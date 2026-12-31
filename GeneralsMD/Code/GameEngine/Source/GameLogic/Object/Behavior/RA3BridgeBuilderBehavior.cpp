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
#include "Common/LogicSwitch.h"

#include "Common/GameCommon.h"
#include "Common/MapObject.h"
#include "Common/CustomSageRules.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/RA3Bridge.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "Common/RA3Game.h"
#include "Common/SageGame.h"
#include "GameLogic/Damage.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3FreefallUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/WeaponEffect.h"
#include "GameClient/Drawable.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Scripts.h"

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
		// (commit 4; test14's U3) the gatehouses' and end caps' DamageRangeModifier (as the importer reads it)
		{ "PartDamageRangeMin", INI::parseReal, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_partRangeMin) },
		{ "PartDamageRangeMax", INI::parseReal, nullptr, offsetof(RA3BridgeBuilderBehaviorModuleData, m_partRangeMax) },
		{ "PartDamageRangeModifier", INI::parseAsciiString, nullptr,
		  offsetof(RA3BridgeBuilderBehaviorModuleData, m_partRangeModifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3BridgeBuilderBehavior::RA3BridgeBuilderBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData ), m_countA(0), m_countB(0), m_deckZ(0), m_length(0), m_layer(0), m_registered(FALSE),
	m_impassable(FALSE), m_scored(FALSE), m_rangeOn(0), m_hitFrame(0)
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
void RA3BridgeBuilderBehavior::getGap(Int index, Real *from, Real *to) const
{
	// (commit 4) the broken stretches, in the order they broke (breakPiece; after a load: restoreGaps)
	const Bool there = index >= 0 && 2 * (size_t)index + 1 < m_gaps.size();
	if (from)
		*from = there ? m_gaps[2 * (size_t)index] : 0.0f;
	if (to)
		*to = there ? m_gaps[2 * (size_t)index + 1] : 0.0f;
}

//-------------------------------------------------------------------------------------------------
// (commit 2) building the bridges at the map's start
//-------------------------------------------------------------------------------------------------

namespace
{

/// a test switch "<name>=1": bridgeSwitchOn(CSE_LOGIC_ENV("<name>")) (net0: read in each game, off in a network game:
/// Common/LogicSwitch.h)
Bool bridgeSwitchOn(const char *v)
{
	return v != nullptr && v[0] == '1';
}

/// CSE_RA3_BRIDGE_NSEG=orig|nearest|floor|ceil: how the centre pieces are counted. orig, the default (2026-11-04): the
/// original's 6E1520 (IDA round 19 reader B, E1; claude_docs/test13_ids.md, the ObjectIDs of four maps' bridges, E3):
/// R = D - 2 E (D two-dimensional, after buildParts' 1.95 E for an end nearer than 1.9 E, 74B7B0); none if R < 0, else
/// one piece at a time (A, B, A... with CenterPieceB and its length) taking its length off R until R < 0: the first n whose
/// sum passes D - 2 E, floor(R / L) + 1 with LA = LB.
/// nearest / floor / ceil: (D - 2 E) / ((LA + LB) / 2) rounded so, as before (nearest was the default)
enum SegmentRounding { SEG_ROUND_NEAREST, SEG_ROUND_FLOOR, SEG_ROUND_CEIL, SEG_ROUND_ORIG };

SegmentRounding segmentRounding()
{
	// (net0, P0-7: read in each game, the default in a network game: Common/LogicSwitch.h)
	const SegmentRounding rounding = []()
	{
		const char *v = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NSEG");
		if (v != nullptr && strcmp(v, "floor") == 0)
			return SEG_ROUND_FLOOR;
		if (v != nullptr && strcmp(v, "ceil") == 0)
			return SEG_ROUND_CEIL;
		if (v != nullptr && strcmp(v, "nearest") == 0)
			return SEG_ROUND_NEAREST;
		static const char *s_said = nullptr;	// (said once for a value)
		if (v != nullptr && strcmp(v, "orig") != 0 && v != s_said && (s_said = v) != nullptr)
			fprintf(stderr, "[ra3bridge] CSE_RA3_BRIDGE_NSEG=%s: not orig, nearest, floor or ceil: orig\n", v);
		return SEG_ROUND_ORIG;
	}();
	return rounding;
}

const char *const SEG_ROUNDING_NAMES[] = { "nearest", "floor", "ceil", "orig" };

/// more centre pieces than this: bad data (the longest official bridge has about a dozen)
const Int MAX_CENTRE_PIECES = 200;

/// (commit 4) the falling units' and the frame's lists emptied (with them, below: registerAllAfterLoad uses it first)
void clearFrameLists();
/// (commit 4) after a load: the units marked as falling fall on (below)
void fallAgainAfterLoad();

}

//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::buildsBridges()
{
	return CustomSageRules::has(CustomSageRules::FEATURE_RA3_BRIDGES) &&
		   CustomSageRules::ruleSetOf(nullptr) == CustomSageRules::RULESET_RA3;
}

//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::buildsAfterMapObjects()
{
	const Bool after = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_AFTER"));
	return after;
}

//-------------------------------------------------------------------------------------------------
/** 616AF0: the map's objects in its file's order; not a road's points nor a second bridge point (flags 0x26); a first
	* point (0x10) whose template is a BRIDGE, and the very next object a second point (0x20): a bridge. Only the first
	* point's template is used (and its BridgeBuilder); the map's angle is not (the direction is the line's) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::buildAll(Bool afterMapObjects)
{
	const Bool shellAngleOld = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_SHELLANGLE_OLD"));
	const Bool shellAngleLine = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_SHELLANGLE_LINE"));
	const Bool doubleOff = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DOUBLE_OFF"));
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
		// its team: the point's original owner, as the ordinary map objects' (616AF0, E1 + E2: the key at CB0698; none: the neutral's)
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
		// its orientation: 0, as the original's (IDA round 19 reader B, E1; 2026-11-04). CSE_RA3_BRIDGE_SHELLANGLE_LINE=1:
		// the line's (the default before); CSE_RA3_BRIDGE_SHELLANGLE_OLD=1: the map's angle. The parts and the bridge's
		// layer go by the line (m_dir), whatever the shell's angle
		shell->setOrientation(shellAngleOld ? normalizeAngle(m->getAngle()) :
							  shellAngleLine ? DetMath::atan2f(to.y - from.y, to.x - from.x) : 0.0f);
		shell->setPosition(&from);
		builder->buildParts(to, team, afterMapObjects);
		// (commit 3) its layer in the old pathfinder (before the pathfinder's newMap: newMap classifies it; after it:
		// RA3Pathfinder::addRA3Bridge does)
		builder->registerLayer();
		// 78EC20: the map's properties to the shell once its parts are there (its name: 72B800)
		shell->updateObjValuesFromMapProperties(props);
		builder->nameParts();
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
			doubleOff ? "made once (CSE_RA3_BRIDGE_DOUBLE_OFF)" : "after an unused ID each", firstID,
			(UnsignedInt)TheGameLogic->getObjectIDCounter() - 1);
}

//-------------------------------------------------------------------------------------------------
/** 74B7B0, 7923D0, 792110: the end (closer than 1.9 EndCapLen to the shell, two-dimensional: moved to 1.95 EndCapLen
	* along the line), the lay-out, then the parts in their number order: 0-3 each after one ObjectID taken and left
	* unused (the original makes each twice, 7921C1-7921E3, and keeps the second; where the first goes is not known:
	* round 19; CSE_RA3_BRIDGE_DOUBLE_OFF=1: not), then the centre pieces. All at the deck's height, the shell's team */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::buildParts(const Coord3D &end, Team *team, Bool afterMapObjects)
{
	const Bool doubleOff = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DOUBLE_OFF"));
	const Bool realCopy = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_REALCOPY")) && !doubleOff;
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
		// (74B7B0, E1) and up or down by the slope between the two; on the same spot: level. No bridge of the game's maps is so short.
		// CSE_RA3_BRIDGE_NEAR_END_OLD=1: its height is the second point's, as before
		if (RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NEAR_END_OLD")))
			m_end.z = len > 0.0f ? from.z + (end.z - from.z) / len * 1.95f * d->m_endCapLen : from.z;
	}
	layOut();
	const Real angle = DetMath::atan2f(m_dir.y, m_dir.x);
	const Int count = 4 + m_countA + m_countB;
	m_parts.assign(count, INVALID_ID);
	for (Int i = 0; i < count; ++i)
	{
		// 792110 makes each of parts 0-3 twice and keeps the second (IDA round 19 reader B 19.5.2.4, E1): the first is a
		// real object (the shell's team, at the origin, angle 0, in the object list, never deleted; it also draws a logic
		// random number, which ours do not). Ours takes its ID only; CSE_RA3_BRIDGE_REALCOPY=1 makes it (at the origin,
		// never deleted); CSE_RA3_BRIDGE_DOUBLE_OFF=1: neither
		Bool turned = FALSE;
		const AsciiString &name = partTemplateName(i, &turned);
		if (name.isEmpty() && Sage::sage2PathsOn())
		{
			if (i < 4)
				m_burnt[i] = INVALID_ID;
			continue;
		}
		if (i < 4 && !realCopy)
		{
			m_burnt[i] = doubleOff ? INVALID_ID : TheGameLogic->allocateObjectID();
			// CustomSageEngine (rules 4, E131 12-01, SD-4 / R44A-3; RI-4): the original's first copy is an object, with its draw
			if (!doubleOff)
				RA3GameLogic::rollKeptID();
		}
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
/** the lay-out from the shell's position and the end (also after a load: 761A30 recomputes the counts). The counts (6E1520, E1): what the two
	* end caps leave of the way on the ground, a piece at a time, A and B by turns with a CenterPieceB, as long as the one before left
	* something or nothing: the last may reach over the end, and a way shorter than the caps has none. (CSE_RA3_BRIDGE_NSEG = nearest,
	* floor, ceil: a division, for tests; MAX_CENTRE_PIECES: ours, 1.12 has no limit.) The deck: the higher end (6E1370 941-946). The quadrangle's length: 2 E + nA LA + nB LB (7923D0) */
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
	m_deckZ = from->z > m_end.z ? from->z : m_end.z;	// (IDA round 21 reader C, 21.7.1: 7923D0, flat at max(shell z, end z), E1)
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
	const PathfindLayerEnum layer = RA3Bridge::addToLogic(geom);
	m_layer = layer > LAYER_GROUND ? (Int)layer : 0;
	fprintf(stderr, "[ra3bridge] %s shell %u: pathfinding layer %d (%.1f %.1f)-(%.1f %.1f), width %.1f, deck z %.1f\n",
			shell->getTemplate()->getName().str(), (unsigned)shell->getID(), (int)m_layer, geom.from.x, geom.from.y,
			geom.to.x, geom.to.y, geom.width, m_deckZ);
}

//-------------------------------------------------------------------------------------------------
/** (commit 3) after a load: every bridge's layer again (the pathfinder's newMap during the load had none of them), in
	* the shells' ObjectID order, the order buildAll gave them theirs: each gets its number back while the map has no
	* other bridges (the objects' own layers are saved). The first shell's loadPostProcess does it for all (the object
	* list runs newest first). Saving the layer itself: not planned (user 11-05) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::registerAllAfterLoad()
{
	// (commit 4) the lists are not saved: the units falling at the save fall on from where they are (fallAgainAfterLoad)
	clearFrameLists();
	fallAgainAfterLoad();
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
		shells[i]->restoreGaps();	// (commit 4) the broken stretches again (a save of them: not planned, user 11-05)
	}
}

//-------------------------------------------------------------------------------------------------
// (commit 4) a centre piece's death: the bridge breaks there (7D1030); the units falling from it (7CCCB0)
//-------------------------------------------------------------------------------------------------

namespace
{

/// a unit falling from a broken bridge (7CCCB0): dead since it started; its height is ours until it lands
struct RA3BridgeFall
{
	ObjectID id;
	UnsignedInt wake;		///< the first frame it moves (0..10 frames after the break, + 1: 7D1030 849, 7CCCB0)
	Real x, y, z;			///< where it is now (ours from the break: CSE_RA3_BRIDGE_FALL_OLD=1, z only)
	Real vx, vy;			///< its speed over the ground, a frame (7CCCB0: its estimated speed at the start; FALL_OLD: 0)
	Real vz;				///< its speed up (+) or down, a frame
	Real acceleration;		///< RA3Freefall's Acceleration: the speed lost each frame
	Real terminal;			///< RA3Freefall's TerminalVelocity: the fastest it falls
	Real landZ;				///< the ground under it, or the water's surface over that
};

std::vector<RA3BridgeFall> s_falls;

/// (commit 5) a rebuilt piece's UNPACKING (74B700), until that frame
struct RA3BridgeUnpack
{
	ObjectID id;
	UnsignedInt until;
};

std::vector<RA3BridgeUnpack> s_unpacking;
UnsignedInt s_listFrame = 0;	///< the frame something was last put in the lists (a new game's frames start lower: cleared)

/// the frame lists emptied (a new game, a load)
void clearFrameLists()
{
	s_falls.clear();
	s_unpacking.clear();
	s_listFrame = 0;
}

/// as the original's 79EA50: damage of the object's full health, of the type and death given, from that source, that kills
void killWith(Object *o, DeathType death, ObjectID source)
{
	BodyModuleInterface *body = o != nullptr ? o->getBodyModule() : nullptr;
	if (body == nullptr || o->isEffectivelyDead())
		return;
	DamageInfo di;
	di.in.m_damageType = DAMAGE_UNRESISTABLE;
	di.in.m_deathType = death;
	di.in.m_sourceID = source;
	di.in.m_amount = body->getMaxHealth();
	di.in.m_kill = TRUE;
	o->attemptDamage(&di);
}

/// (4b) set while the bridge kills its own centre pieces (7D1030's cascade: killPieceOwn): such a kill is the piece's own,
/// not handed to the whole bridge (passDamage) nor seen by the shell's filter (firstHitThisFrame)
Bool s_ownKill = FALSE;

/// (4b) a centre piece killed by the bridge itself (7D1030's cascade): killWith, the piece's own (s_ownKill). By default
/// the cascade runs inside passDamage's handing out already (where a piece dies); this keeps it so wherever else one dies
void killPieceOwn(Object *piece, ObjectID killer)
{
	const Bool was = s_ownKill;
	s_ownKill = TRUE;
	killWith(piece, DEATH_NORMAL, killer);
	s_ownKill = was;
}

/// Red Alert 3's bridges do as 1.12's: the switch is not 1
Bool asIn112(const char *old)
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !bridgeSwitchOn(old);
}

/** (7D1030, 79EA50, 78E2F0, E1 and E2) a breaking piece kills whatever is on or under it, at once (only one whose own AI is being updated waits), and
	* that is a building too, the pieces beside it and the gatehouses among them. Such a kill is a hit from nobody: it goes to the whole bridge as any
	* other (7D3170, 7D3270), once a frame (7659B0). So the bridge goes in one frame, and its ends are left with 1 (test13: T1, T10, E3).
	* CSE_RA3_BRIDGE_KILL_ALL_OLD=1: buildings and what cannot move are passed over, and the cascade's kills are the piece's own, as before */
Bool killsAll()
{
	return asIn112(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_KILL_ALL_OLD"));
}
/// (killsAll) the part that is being handed its share of a hit: that one its own body takes; any other hit meanwhile is one of its own
ObjectID s_shareFor = INVALID_ID;

/// a live centre piece (KindOf BRIDGE_SEGMENT, not dead)
Object *livePiece(ObjectID id)
{
	Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
	return o != nullptr && !o->isEffectivelyDead() && o->isKindOf(KINDOF_BRIDGE_SEGMENT) ? o : nullptr;
}

/// CSE_RA3_BRIDGE_DMGSPLIT_OLD=1: a shell's, gatehouse's or end cap's damage is its own (an ImmortalBody's: as before
/// commit 4)
Bool damageSplitOld()
{
	const Bool old = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DMGSPLIT_OLD"));
	return old;
}

/// CSE_RA3_BRIDGE_FALL_OLD=1: the falling as before IDA round 20 (killed at the start, the height first, then the speed, x
/// and y left alone, one already down there only dies)
Bool fallOld()
{
	const Bool old = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_FALL_OLD"));
	return old;
}

/** (commit 4; 4b) 7D1030's spared units: the original's third test (IDA round 20 reader B, item 11, E1): the object named
	* by the unit's first module answering slot +180 (6DDD60, its ID at +44; Object+1233) is a BRIDGE_GATEHOUSE. That
	* module is one the unit is attached to or working on (IDA round 21 reader C: 820CB0, starting a move releases it):
	* the unit's AttachUpdate (IDA round 22 reader C, 22.7.5, E1 + XML: only AttachUpdate and its subclasses answer that
	* slot, its +44 the parent's ID): Tanya, attached to the gatehouse while she plants her C4 on it. (test15-2, E3: Tanya 646, not
	* attached, fell with the piece and died.) CSE_RA3_BRIDGE_DROP_OLD=1: nobody, as before */
Bool dropOld()
{
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DROP_OLD"));
}
Bool linkedToGatehouse(const Object *o)
{
	if (dropOld())
		return FALSE;
	for (BehaviorModule **m = o->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		const RA3AttachUpdate *update = dynamic_cast<const RA3AttachUpdate *>(*m);
		if (update == nullptr || update->getParentID() == INVALID_ID)
			continue;
		const Object *parent = TheGameLogic->findObjectByID(update->getParentID());
		return parent != nullptr && parent->isKindOf(KINDOF_BRIDGE_GATEHOUSE);
	}
	return FALSE;
}

/// CSE_RA3_BRIDGE_SHELLDMG_OFF=1: a shell's damage is its own (its ImmortalBody's, not passed on: as before test14's U2)
Bool shellDamageOff()
{
	const Bool off = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_SHELLDMG_OFF"));
	return off;
}

/// CSE_RA3_BRIDGE_HEALSPLIT_OFF=1: a gatehouse's or end cap's heal is its own, the shell's goes nowhere (as before IDA
/// round 20 reader B, 20.11.1: 765720 / 765A90)
Bool healSplitOff()
{
	const Bool off = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_HEALSPLIT_OFF"));
	return off;
}

}

//-------------------------------------------------------------------------------------------------
/** (commit 4) a Red Alert 3 bridge's part: its shell's BridgeBuilder and its part number (RA3BridgeView.h); the bridges
	* are TerrainLogic's Red Alert 3 Bridges, each naming its shell (registerLayer). nullptr: none (not a part, the rules'
	* "bridge" off, not Red Alert 3's rules) */
//-------------------------------------------------------------------------------------------------
RA3BridgeBuilderBehavior *RA3BridgeBuilderBehavior::ownerOf(const Object *part, Int *index)
{
	if (part == nullptr || TheTerrainLogic == nullptr || TheGameLogic == nullptr || !buildsBridges())
		return nullptr;
	const ObjectID id = part->getID();
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b; b = b->getNext())
	{
		if (!RA3Bridge::of(b))
			continue;
		RA3BridgeBuilderBehavior *builder = of(TheGameLogic->findObjectByID(b->peekBridgeInfo()->bridgeObjectID));
		if (builder == nullptr)
			continue;
		for (size_t i = 0; i < builder->m_parts.size(); ++i)
		{
			if (builder->m_parts[i] == id)
			{
				if (index != nullptr)
					*index = (Int)i;
				return builder;
			}
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) the live centre pieces (KindOf BRIDGE_SEGMENT): 7D1030 918-995 counts them */
//-------------------------------------------------------------------------------------------------
Int RA3BridgeBuilderBehavior::livePieces() const
{
	Int n = 0;
	for (size_t i = 0; i < m_parts.size(); ++i)
		if (livePiece(m_parts[i]) != nullptr)
			++n;
	return n;
}

//-------------------------------------------------------------------------------------------------
/** (commit 4; 4b) ActiveBody::attemptDamage, any object's damage: a Red Alert 3 bridge's shell (KindOf BRIDGE, the
	* original's ManagerBody), gatehouse or end cap (KindOf BRIDGE_GATEHOUSE, BRIDGE_ENDCAP, parts 0-3;
	* ManagedImmortalBody) or (4b) centre piece (KindOf BRIDGE_SEGMENT, parts 4 on). The hit goes to every live centre
	* piece and to each of the four gatehouses and end caps, the one hit counted once (test14's U2, U3, E3: the shell
	* attacked, all five pieces, gatehouse 3 and end cap 7 went down together, the same each step; test13's T1 and
	* test14's f7264: a gatehouse attacked, the whole bridge breaks in one frame). (4b) A centre piece hit directly goes
	* the same way (7D3170: a managed body hands its hit to the shell, the shell to every live part: IDA round 20 reader
	* B, E1; test15's C1: in test14's and test15's 11 drops and 5 breaks no part ever had another ratio, E3; a centre
	* piece hit by itself was never seen); CSE_RA3_BRIDGE_PIECEDMG_OWN=1: a centre piece's hit and heal its own, as before
	* 4b. The gatehouses and end caps are ImmortalBody: they never die (at their floor, 1 of 1000, the data's
	* DamageRangeModifier: updateDeathModifiers). The shell takes none of it itself (its own health is 1; what it reports:
	* shellHealth). Each takes all of it, the same DamageInfo for each, nothing divided: the original (IDA round 20 reader
	* B, 20.11.1, E1: ManagerBody's 7D3270 and the managed bodies' 7D3170 hand the same info to every live part, each its
	* own armor and health, 765190 / 765860; test14's U1). The part hit takes it first (its object's part of attemptDamage
	* is done), then the others in the list's order (the original goes down its list, the part hit in its place: not
	* confirmed). (4b) First the shell's filter (7659B0, IDA round 21 reader C, 21.8.4, E1: firstHitThisFrame): a second
	* hit or heal from the same source in the same logic frame is not passed on and the part hit takes none of it either,
	* whichever part was hit; CSE_RA3_BRIDGE_HITFILTER_OFF=1: every one, as before 4b. (A blast does not reach the parts
	* at all by default: splashSpares; with CSE_RA3_BRIDGE_SPLASH_ON=1 the filter counts one weapon's blast on several
	* parts once.) CSE_RA3_BRIDGE_DMGSPLIT_EVEN=1 (an experiment, not the original): shared out evenly among those it
	* goes to. CSE_RA3_BRIDGE_SHELLDMG_OFF=1: the shell's damage its own (not passed on, as before);
	* CSE_RA3_BRIDGE_PARTDMG_OFF=1: the gatehouses and end caps take none of it (the live centre pieces only, as before);
	* CSE_RA3_BRIDGE_DMGSPLIT_OLD=1: none of this (each its own, as before commit 4). With no centre piece left nothing is
	* passed on and the one hit takes none either (T10). Healing is passed on the same way (20.11.1, E1: the managed
	* bodies' 765720 hands a heal to the shell, ManagerBody's 765A90 the same heal to every live part, after the same
	* filter), also with no centre piece left (the gatehouses and end caps are alive); ActiveBody's attemptDamage and
	* attemptHealing both come here. CSE_RA3_BRIDGE_HEALSPLIT_OFF=1: a gatehouse's, end cap's or centre piece's heal is
	* its own, the shell's goes nowhere (as before; no filter). The bridge's own kills of its centre pieces (7D1030's
	* cascade: killPieceOwn) are the piece's own. TRUE: taken here; FALSE: its body goes on */
//-------------------------------------------------------------------------------------------------
/// (7D3170, 7D3270, E1) CSE_RA3_BRIDGE_SAFE_PASS_OLD=1: what is indestructible hands nothing on, as before
Bool RA3BridgeBuilderBehavior::asksPartsFirst()
{
	return asIn112(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_SAFE_PASS_OLD"));
}

Bool RA3BridgeBuilderBehavior::passDamage(Object *part, DamageInfo *damageInfo)
{
	const Bool even = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DMGSPLIT_EVEN"));
	const Bool partOff = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_PARTDMG_OFF"));
	const Bool pieceOwn = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_PIECEDMG_OWN"));
	static Bool s_passing = FALSE;	// the shares handed out below: each one's own body takes its share
	if (part != nullptr && s_shareFor == part->getID())
	{
		s_shareFor = INVALID_ID;
		return FALSE;
	}
	if ((s_passing && !killsAll()) || s_ownKill || part == nullptr || damageInfo == nullptr)
		return FALSE;
	const Bool gate = part->isKindOf(KINDOF_BRIDGE_GATEHOUSE) || part->isKindOf(KINDOF_BRIDGE_ENDCAP);
	const Bool segment = !gate && part->isKindOf(KINDOF_BRIDGE_SEGMENT);	// (4b) a centre piece's kind
	if ((!gate && !segment && !part->isKindOf(KINDOF_BRIDGE)) || damageSplitOld())
		return FALSE;
	Int index = -1;
	RA3BridgeBuilderBehavior *builder = nullptr;
	if (gate || segment)
		builder = ownerOf(part, &index);
	if (builder != nullptr && index >= 4 && pieceOwn)
		return FALSE;		// (4b) CSE_RA3_BRIDGE_PIECEDMG_OWN=1: a centre piece's hit its own, as before
	if (builder == nullptr && !gate && !shellDamageOff() && buildsBridges())
	{
		builder = of(part);		// a Red Alert 3 bridge's shell (Generals' bridges have no BridgeBuilder)
		index = -1;
	}
	if (builder == nullptr || (gate && (index < 0 || index > 3)))
		return FALSE;
	const Bool own = index >= 4 || (gate && !partOff);	// the part hit takes its share itself (a centre piece: always)
	const Bool heal = damageInfo->in.m_damageType == DAMAGE_HEALING;
	if (heal && healSplitOff())
		return own ? FALSE : TRUE;
	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;
	// (4b) the shell's filter (7659B0): one hit or heal from each source in a logic frame
	if (!builder->firstHitThisFrame(damageInfo->in.m_sourceID))
		return TRUE;
	// (7D3270, E1) it does not ask whether a centre piece is left: the ends go on taking it, down to 1. CSE_RA3_BRIDGE_EMPTY_OLD=1: nothing, as before
	if (!heal && builder->livePieces() <= 0 && !asIn112(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_EMPTY_OLD")))
		return TRUE;
	// those it goes to: the other gatehouses and end caps (CSE_RA3_BRIDGE_PARTDMG_OFF=1: not), then the live centre
	// pieces in the vector's order (a piece's death breaks the bridge there at once, onPieceDied, which may kill the next)
	std::vector<ObjectID> to;
	for (size_t i = 0; i < builder->m_parts.size(); ++i)
	{
		if ((Int)i == index || (i < 4 && partOff))
			continue;
		const Object *o = builder->m_parts[i] != INVALID_ID ? TheGameLogic->findObjectByID(builder->m_parts[i]) : nullptr;
		if (o != nullptr && !o->isEffectivelyDead())
			to.push_back(builder->m_parts[i]);
	}
	const Real share = even ? damageInfo->in.m_amount / (Real)(to.size() + (own ? 1 : 0)) : damageInfo->in.m_amount;
	// (7D3270, E1) the one hit has no place of its own: each in the order they were made (one made again is the last), and what the last of them took
	// is what the hit did. CSE_RA3_BRIDGE_HIT_ORDER_OLD=1: the one hit first, and what it took, as before
	const Bool asMade = asIn112(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_HIT_ORDER_OLD"));
	if (asMade)
	{
		if (own)
			to.push_back(part->getID());
		std::sort(to.begin(), to.end());
	}
	s_passing = TRUE;
	if (own && !asMade)
	{
		// the one hit first, by its body (its object's part of attemptDamage is done); what it took is what the hit did
		DamageInfo mine = *damageInfo;
		mine.in.m_amount = share;
		s_shareFor = killsAll() ? part->getID() : INVALID_ID;
		if (heal)
			part->getBodyModule()->attemptHealing(&mine);
		else
			part->getBodyModule()->attemptDamage(&mine);
		damageInfo->out = mine.out;
	}
	for (size_t k = 0; k < to.size(); ++k)
	{
		Object *o = TheGameLogic->findObjectByID(to[k]);
		if (o == nullptr || o->isEffectivelyDead())
			continue;		// a centre piece the cascade took on the way
		DamageInfo each = *damageInfo;
		each.in.m_amount = share;
		s_shareFor = killsAll() ? to[k] : INVALID_ID;
		if (!heal && o == part)
			o->getBodyModule()->attemptDamage(&each);	// (its object's part of it is done)
		else if (!heal)
			RA3ObjectExtension::hitPart(o, &each);
		else if (o->getBodyModule() != nullptr)
			o->getBodyModule()->attemptHealing(&each);
		if (asMade)
			damageInfo->out = each.out;
	}
	s_shareFor = INVALID_ID;
	s_passing = FALSE;
	builder->updateDeathModifiers();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (4b) 7659B0, the shell's source filter (IDA round 21 reader C, 21.8.4, E1): (source, frame) pairs at module+0x134
	* (the frame: GameLogic+80, the logic frame); those of other frames dropped; the source already there this frame:
	* 0 (not passed on), else noted: 1. Its callers are 7D3270 (damage) and 765A90 (heal): one list for both. INVALID_ID
	* counts as one source. Ours: the frame and that frame's sources (the same pairs). Not saved: it only ever holds one
	* frame's (a save of it: not planned, user 11-05). CSE_RA3_BRIDGE_HITFILTER_OFF=1: always TRUE (as before 4b) */
//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::firstHitThisFrame(ObjectID source)
{
	const Bool off = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_HITFILTER_OFF"));
	if (off)
		return TRUE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_hitFrame != now)
	{
		m_hitSources.clear();
		m_hitFrame = now;
	}
	if (std::find(m_hitSources.begin(), m_hitSources.end(), source) != m_hitSources.end())
		return FALSE;
	m_hitSources.push_back(source);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Whether a weapon's hit passes a part of a bridge by. (7BE800, E1) the one it hits is hurt whatever it is; (7BE8D0, 75B0F0, E1) those the blast
	* finds about it are not when they are of one of the four kinds of a bridge, unless its nugget says RadiusAffectsBridges
	* (RA3DamageNugget::deal asks that). Nothing is said of what it was fired at, of the other parts of the bridge it hits, nor of healing. The end
	* of a shot fired at an object counts that one as hit (24.10 (d)). CSE_RA3_BRIDGE_DIRECT_ONLY_OLD=1, and Command & Conquer 3's games:
	* splashSparesOld */
Bool RA3BridgeBuilderBehavior::splashSpares(const Object *victim, ObjectID target, ObjectID intended, Bool heal)
{
	if (Sage::tiberiumGame() || bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DIRECT_ONLY_OLD")))
		return splashSparesOld(victim, target, intended, heal);
	if (victim == nullptr || !buildsBridges() || bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_SPLASH_ON")))
		return FALSE;
	if (!victim->isKindOf(KINDOF_BRIDGE) && !victim->isKindOf(KINDOF_BRIDGE_SEGMENT) &&
		!victim->isKindOf(KINDOF_BRIDGE_GATEHOUSE) && !victim->isKindOf(KINDOF_BRIDGE_ENDCAP))
		return FALSE;
	const RA3ProjectileEnd *end = RA3ProjectileEnd::current();
	const ObjectID id = victim->getID();
	return id != target && !(end != nullptr && end->m_direct && end->m_storedTarget == id);
}

//-------------------------------------------------------------------------------------------------
/** As before (CSE_RA3_BRIDGE_DIRECT_ONLY_OLD=1). (4b; test15's C2, E3: two MIRV volleys, 20 warheads on the deck and its north end, took nothing off the bridge; C11:
	* a MIRV force-fired at the shell hit the ground round it, nothing either) a weapon's blast (Weapon.cpp's
	* dealStandardDamage; WeaponEffect.cpp's DamageEffect: radius, line and touch damage): TRUE when `victim` is a part of a
	* Red Alert 3 bridge (its shell, a centre piece, a gatehouse or end cap) and not the shot's target (`target`: the one
	* the damage is dealt to; `intended`: the one fired at, centred on the shooter; the projectile's stored target,
	* RA3ProjectileEnd: what it was fired at), so the weapon passes it by: a bridge's part is hurt only as the target of a
	* shot, not by another's blast. Heals are not kept out (heal: FALSE). CSE_RA3_BRIDGE_SPLASH_ON=1: never (as before 4b; the
	* shell's filter, firstHitThisFrame, then counts one weapon's blast on several parts once). Generals: never (no
	* bridges built: buildsBridges).
	* A shot fired at the bridge itself counts on all of it (4b fix, coordinator 11-05; test9.2, E3: an Apocalypse
	* force-firing at a centre piece breaks the bridge at f3100): the blast is direct on a part when the shot's target,
	* the one fired at or the projectile's stored target is any part of the same bridge (shell, gatehouse, end cap or
	* centre piece); so only blasts of shots at something else (test15's MIRVs at units or the ground) pass it by.
	* CSE_RA3_BRIDGE_SPLASH_EXACT=1: only that part itself (as first prepared: test9.2's bridge then never breaks).
	* CSE_RA3_BRIDGE_SPLASH_LOG=1: a line for each blast on a bridge's part */
//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::splashSparesOld(const Object *victim, ObjectID target, ObjectID intended, Bool heal)
{
	const Bool on = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_SPLASH_ON"));
	if (on || heal || victim == nullptr)
		return FALSE;
	if (!victim->isKindOf(KINDOF_BRIDGE) && !victim->isKindOf(KINDOF_BRIDGE_SEGMENT) &&
		!victim->isKindOf(KINDOF_BRIDGE_GATEHOUSE) && !victim->isKindOf(KINDOF_BRIDGE_ENDCAP))
		return FALSE;
	if (!buildsBridges())
		return FALSE;
	RA3BridgeBuilderBehavior *mine = of(victim);
	if (mine == nullptr)
		mine = ownerOf(victim, nullptr);
	if (mine == nullptr)
		return FALSE;
	const Bool exact = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_SPLASH_EXACT"));
	static const Bool log = bridgeSwitchOn(getenv("CSE_RA3_BRIDGE_SPLASH_LOG"));	// (a log: getenv; it read its own name since N1)
	const ObjectID id = victim->getID();
	const RA3ProjectileEnd *end = RA3ProjectileEnd::current();
	// (rules 4, round 24 D 24.10 (d), E1 + E2) the stored target counts only for a shot fired at an object and not
	// scattered (the original's request at an object; a scattered MIRV's children are fired at points): the V4 at the
	// gatehouse (no scatter at a STRUCTURE) keeps its direct hit. CSE_RA3_DIRECT_BIT_OLD=1: whatever the shot
	const Bool directOld = !(CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::has(CustomSageRules::FEATURE_RA3_STATE_MACHINE))
		|| ( CSE_LOGIC_ENV("CSE_RA3_DIRECT_BIT_OLD") && CSE_LOGIC_ENV("CSE_RA3_DIRECT_BIT_OLD")[0] == '1' );
	const ObjectID stored = end != nullptr && ( end->m_direct || directOld ) ? end->m_storedTarget : INVALID_ID;
	// a part of the same bridge (the shell's own BridgeBuilder, or a part in its list)
	auto sameBridge = [mine](ObjectID other) -> Bool
	{
		const Object *o = other != INVALID_ID ? TheGameLogic->findObjectByID(other) : nullptr;
		if (o == nullptr)
			return FALSE;
		const RA3BridgeBuilderBehavior *b = of(o);
		return (b != nullptr ? b : ownerOf(o, nullptr)) == mine;
	};
	const char *why = nullptr;
	if (id == target || id == intended || id == stored)
		why = "direct (the shot's target)";
	else if (!exact && (sameBridge(target) || sameBridge(intended) || sameBridge(stored)))
		why = "direct (fired at the same bridge)";
	if (log)
		fprintf(stderr, "[ra3bridge] frame %u: blast on %s %u: target %u, fired at %u, stored %u%s: %s\n",
			TheGameLogic->getFrame(), victim->getTemplate()->getName().str(), (unsigned)id, (unsigned)target,
			(unsigned)intended, (unsigned)stored, end != nullptr ? "" : " (no projectile end)", why ? why : "spared");
	return why == nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) ActiveBody::estimateDamage: a shell, gatehouse or end cap whose bridge has no live centre piece left cannot
	* be hurt (passDamage), so the weapons find nothing to do against it and its attackers drop the attack (test13's T10).
	* The original's result is the same (IDA round 20 reader B, item 7, E1): its attack state's update (80CBB0) clears its
	* goal and fails (-2) when the target has UNATTACKABLE, and its target picking (7FE650) skips UNATTACKABLE targets;
	* the UNATTACKABLE is AttributeModifier_BridgeImmortalDeath's (updateDeathModifiers), on at the ImmortalBody floor
	* (0.1 %: only once the bridge has broken). test13's "the order was not cancelled" was the Javelins' laser,
	* SpecialPower_RadarLock, not the attack. test15: the original also drops the order (80CBB0, E2: no shot after the
	* break, none after the repair either). Ours by the estimate, not the status: Red Alert 3's UNATTACKABLE is
	* RA3WeaponStatuses' only (the engine's targeting does not read it; the engine's MASKED would also keep the engineers
	* out). CSE_RA3_BRIDGE_SHELLDMG_OFF=1: not for the shell */
//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::takesNoDamage(const Object *part)
{
	if (part == nullptr)
		return FALSE;
	const Bool gate = part->isKindOf(KINDOF_BRIDGE_GATEHOUSE) || part->isKindOf(KINDOF_BRIDGE_ENDCAP);
	if ((!gate && !part->isKindOf(KINDOF_BRIDGE)) || damageSplitOld())
		return FALSE;
	if (!gate && (shellDamageOff() || !buildsBridges()))
		return FALSE;
	Int index = -1;
	const RA3BridgeBuilderBehavior *builder = gate ? ownerOf(part, &index) : of(part);
	return builder != nullptr && (!gate || (index >= 0 && index <= 3)) && builder->livePieces() == 0;
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) ImmortalBody's getHealth / getMaxHealth: a Red Alert 3 bridge's shell reports its parts' health, not its
	* own (IDA round 20 reader B, 20.11.1, E1: ManagerBody's 72F980 getHealth = the sum of the live parts' health / n,
	* 72FBC0 getMaxHealth = the sum of their full health / n, so 72FA80's ratio = the sum of health / the sum of full
	* health; n the size of its part list, a dead part counted until the next damage or heal pass prunes it; an empty
	* list: its own). Ours: n the parts not yet taken out of m_parts (a centre piece's slot is cleared when it dies:
	* breakPiece), the live ones summed. Its own health (1) is still what its body changes and saves. FALSE: not a
	* shell (or CSE_RA3_BRIDGE_SHELLHP_OWN=1, as before: its own) */
//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::shellHealth(const Object *shell, Real *health, Real *maxHealth)
{
	const Bool own = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_SHELLHP_OWN"));
	if (own || shell == nullptr || !shell->isKindOf(KINDOF_BRIDGE) || !buildsBridges())
		return FALSE;
	const RA3BridgeBuilderBehavior *builder = of(shell);
	if (builder == nullptr)
		return FALSE;
	Real h = 0.0f, m = 0.0f;
	Int n = 0;
	for (size_t i = 0; i < builder->m_parts.size(); ++i)
	{
		if (builder->m_parts[i] == INVALID_ID)
			continue;
		++n;
		const Object *o = TheGameLogic->findObjectByID(builder->m_parts[i]);
		const BodyModuleInterface *body = o != nullptr && !o->isEffectivelyDead() ? o->getBodyModule() : nullptr;
		if (body == nullptr)
			continue;
		h += body->getHealth();
		m += body->getMaxHealth();
	}
	if (n == 0)
		return FALSE;
	if (health)
		*health = h / (Real)n;
	if (maxHealth)
		*maxHealth = m / (Real)n;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) is part index (0-3) within the data's DamageRangeModifier (PartDamageRangeMin to Max of its full health);
	* FALSE: not, no such part, or no modifier */
//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::inDeathRange(Int index) const
{
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	const Object *o = index >= 0 && index < (Int)m_parts.size() && m_parts[index] != INVALID_ID ?
		TheGameLogic->findObjectByID(m_parts[index]) : nullptr;
	const BodyModuleInterface *body = o != nullptr ? o->getBodyModule() : nullptr;
	if (body == nullptr || body->getMaxHealth() <= 0)
		return FALSE;
	const Real f = body->getHealth() / body->getMaxHealth();
	if (const RA3ActiveBody *ra3Body = dynamic_cast<const RA3ActiveBody *>(body))
	{
		const auto &mods = ra3Body->getDamageRangeModifiers();
		if (!mods.empty())
		{
			for (const RA3ActiveBodyDamageRangeModifier &r : mods)
				if (r.m_attributeModifier.isNotEmpty() && f >= r.m_min - 1e-6f && f <= r.m_max + 1e-6f)
					return TRUE;
			return FALSE;
		}
	}
	if (d->m_partRangeModifier.isEmpty())
		return FALSE;
	// (IDA round 20 reader B, item 6) 1 of 1000, the ImmortalBody floor, is right on the 0.1 % edge; 71DEB0 takes both
	// ends in (IDA round 21 reader C, 21.8.3, E1)
	return f >= d->m_partRangeMin - 1e-6f && f <= d->m_partRangeMax + 1e-6f;
}

//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::updateDeathModifiers()
{
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	for (Int i = 0; i < 4 && i < (Int)m_parts.size(); ++i)
	{
		Object *o = m_parts[i] != INVALID_ID ? TheGameLogic->findObjectByID(m_parts[i]) : nullptr;
		SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o);
		if (pool == nullptr)
			continue;
		AsciiString modName = d->m_partRangeModifier;
		if (const RA3ActiveBody *ra3Body = dynamic_cast<const RA3ActiveBody *>(o->getBodyModule()))
		{
			const auto &mods = ra3Body->getDamageRangeModifiers();
			if (!mods.empty() && mods[0].m_attributeModifier.isNotEmpty())
				modName = mods[0].m_attributeModifier;
		}
		if (modName.isEmpty())
			continue;
		const Bool want = inDeathRange(i);
		const UnsignedByte bit = (UnsignedByte)(1u << i);
		if (want == ((m_rangeOn & bit) != 0))
			continue;
		if (want)
			pool->add(modName);
		else
			pool->remove(modName);
		m_rangeOn = (UnsignedByte)(want ? (m_rangeOn | bit) : (m_rangeOn & ~bit));
	}
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) Object::onDie, after its die modules: a centre piece (KindOf BRIDGE_SEGMENT) of a Red Alert 3 bridge died:
	* the bridge breaks there (7D1030), the killer the damage's source. CSE_RA3_BRIDGE_BREAK_OFF=1: nothing (as before) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::onPieceDied(Object *piece, const DamageInfo *damageInfo)
{
	const Bool off = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_BREAK_OFF"));
	if (off || piece == nullptr)
		return;
	Int index = -1;
	RA3BridgeBuilderBehavior *builder = ownerOf(piece, &index);
	if (builder == nullptr || index < 4)
		return;
	builder->breakPiece(index, damageInfo != nullptr ? damageInfo->in.m_sourceID : INVALID_ID);
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) 7D1030: centre piece index is gone (IDA round 19 reader B, 19.5.3-19.5.4; test13's T1-T6). In the
	* original's order:
	*   - its slot cleared; the broken stretch [t - r / 2 - 1, t + r / 2 + 1] along the axis (t its place, r = sqrt(W^2 +
	*     L^2), L its length: 765-766) added, and the layer's cells classified again (TerrainLogic::setRA3BridgeGaps: a
	*     cell with a corner in a broken stretch is not on the bridge; the water under it is free again);
	*   - the units on or under it (dropUnits, 805-849);
	*   - the cascade (856-906): an empty slot to the left (slot 0 not looked at): the left neighbour killed; the first
	*     empty slot to the right: the one before it killed; each such death comes back here, so the run between two
	*     gaps goes in this frame. The vector's order [gatehouse 0, gatehouse 1, end cap, end cap 2, centre pieces...]
	*     (only centre pieces can die); (UNRESISTABLE, NORMAL), the killer passed on, the piece's own (4b: killPieceOwn,
	*     not handed to the whole bridge). CSE_RA3_BRIDGE_CASCADE_OFF=1: none;
	*   - B8 (72B080, 909-911): the live neighbours (vector order) above DamageNeighborSegementsAtHealthPercent of their
	*     full health brought down to it (CSE_RA3_BRIDGE_NEIGHBOR_OFF=1: not);
	*   - no live centre piece left and a killer (918-995): 83C750 counts a destroyed bridge for the killer's player;
	*     ours a gap note only (the score has no such count);
	*   - the shell's status BRIDGE_IMPASSABLE (997-1002) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::breakPiece(Int index, ObjectID killer)
{
	const Bool cascadeOff = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_CASCADE_OFF"));
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	Object *shell = getObject();
	const Int count = (Int)m_parts.size();
	if (index < 4 || index >= count)
		return;
	Object *piece = TheGameLogic->findObjectByID(m_parts[index]);
	m_parts[index] = INVALID_ID;
	const Real t = partOffset(index);
	const Real len = pieceLength(index - 4);
	const Real r = sqrtf(d->m_width * d->m_width + len * len);
	m_gaps.push_back(t - 0.5f * r - 1.0f);
	m_gaps.push_back(t + 0.5f * r + 1.0f);
	if (TheTerrainLogic != nullptr)
		RA3Bridge::setGapsOf(shell->getID(), m_gaps);
	fprintf(stderr, "[ra3bridge] frame %u: %s shell %u: part %d broke (killer %u): %.1f-%.1f along it is no bridge\n",
			TheGameLogic->getFrame(), shell->getTemplate()->getName().str(), (unsigned)shell->getID(), (int)index,
			(unsigned)killer, t - 0.5f * r - 1.0f, t + 0.5f * r + 1.0f);
	// (7D1030: 7D1156 to 7D117B, E1) its name is free: the piece made again has it (nameParts)
	if (piece != nullptr && asIn112(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAMES_OLD")))
		piece->setName(AsciiString::TheEmptyString);
	// the units on or under it
	const Coord3D *from = shell->getPosition();
	Coord3D centre;
	centre.set(from->x + m_dir.x * t, from->y + m_dir.y * t, m_deckZ);
	dropUnits(centre, r);
	// the cascade, in the vector's order. (7D1030, E1) nobody is said to have done it. CSE_RA3_BRIDGE_CASCADE_BY_OLD=1: the killer, as before
	const ObjectID by = asIn112(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_CASCADE_BY_OLD")) ? INVALID_ID : killer;
	const auto fell = [by](Object *piece)
	{
		if (killsAll() && piece != nullptr)
			killWith(piece, DEATH_NORMAL, by);
		else
			killPieceOwn(piece, by);
	};
	if (!cascadeOff)
	{
		for (Int j = index - 1; j >= 1; --j)
		{
			if (m_parts[j] == INVALID_ID)
			{
				fell(livePiece(m_parts[index - 1]));
				break;
			}
		}
		for (Int j = index + 1; j < count; ++j)
		{
			if (m_parts[j] == INVALID_ID)
			{
				if (j - 1 > index)
					fell(livePiece(m_parts[j - 1]));
				break;
			}
		}
	}
	// B8
	dropNeighbour(index - 1);
	dropNeighbour(index + 1);
	// no live centre piece left
	if (!m_scored && killer != INVALID_ID && livePieces() == 0)
	{
		m_scored = TRUE;
		const Object *k = TheGameLogic->findObjectByID(killer);
		const Player *p = k != nullptr ? k->getControllingPlayer() : nullptr;
		fprintf(stderr, "[ra3bridge] frame %u: %s shell %u: no centre piece left (killer %u, player %d)\n", TheGameLogic->getFrame(),
				shell->getTemplate()->getName().str(), (unsigned)shell->getID(), (unsigned)killer, p != nullptr ? (int)p->getPlayerIndex() : -1);
		RA3Game::gapNote("rule", "a bridge destroyed: the original's 83C750 counts it for the killer's player (not counted)",
						 shell->getTemplate()->getName().str());
	}
	if (!m_impassable)
	{
		m_impassable = TRUE;
		RA3WeaponStatuses::set(shell, "BRIDGE_IMPASSABLE", TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) B8, 72B080: part j, a live centre piece above DamageNeighborSegementsAtHealthPercent (the data's fraction,
	* 0.6666666 by default) of its full health, brought down to it; not killed. CSE_RA3_BRIDGE_NEIGHBOR_OFF=1: not */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::dropNeighbour(Int j)
{
	const Bool off = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NEIGHBOR_OFF"));
	if (off || j < 0 || j >= (Int)m_parts.size())
		return;
	Object *o = livePiece(m_parts[j]);
	BodyModuleInterface *body = o != nullptr ? o->getBodyModule() : nullptr;
	if (body == nullptr || body->getMaxHealth() <= 0.0f)
		return;
	const Real at = getRA3BridgeBuilderBehaviorModuleData()->m_damageNeighborsAt * body->getMaxHealth();
	if (body->getHealth() > at)
		body->internalChangeHealth(at - body->getHealth());
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) is the point (two-dimensional) on the bridge's quadrangle (getQuad) */
//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::onQuad(const Coord3D *pos) const
{
	const Coord3D *from = getObject()->getPosition();
	const Real dx = pos->x - from->x, dy = pos->y - from->y;
	const Real along = dx * m_dir.x + dy * m_dir.y;
	const Real across = dy * m_dir.x - dx * m_dir.y;
	const Real half = getRA3BridgeBuilderBehaviorModuleData()->m_width * 0.5f;
	return along >= 0.0f && along <= m_length && across >= -half && across <= half;
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) 7D1030 765-849: the objects within r of a broken piece's centre (two-dimensional, r plus the object's own
	* bounding circle: the query's distance method 1, 9946B0, IDA round 20 reader B, item 10, E1; CSE_RA3_BRIDGE_QUERY_
	* CENTRE=1: the centres only, as before) that are on the bridge's layer or over its quadrangle (two-dimensional,
	* 85B450: test13's T4, the hovercraft and the swimming dog right under the high bridge died, those 130 off its axis
	* did not). Not: in the air, dead, inside something (a
	* gatehouse's, a transport's), and not the bridge's parts nor what is no unit (KindOf STRUCTURE, IMMOBILE,
	* NO_COLLIDE, PROJECTILE, UNATTACKABLE, INERT: the original's filter is not known; it cannot take the neighbours,
	* which B8 only brings down). Then:
	*   - KindOf DONT_DESTROY_IF_ON_BRIDGE: an idle order (54B0A0's command 5, Generals' IDLE), not killed;
	*   - Red Alert 3's KindOf COMMANDO and CAN_PLACE_CHARGE, not SNIPER, linked to a BRIDGE_GATEHOUSE: nothing (round 20,
	*     item 11, E1; the link is not known: linkedToGatehouse; CSE_RA3_BRIDGE_COMMANDO_OLD=1: COMMANDO or
	*     CAN_PLACE_CHARGE, not SNIPER, as before: refuted by test15-2 (Tanya 646 fell), an experiment only);
	*   - a template with RA3Freefall (FreefallUpdate): falls (startFall) after 0..10 frames, a logic random number each
	*     in the query's order (Rand_rangeInt(0, 10), 7D1030 849; round 20, item 9, E1 + E2; CSE_RA3_BRIDGE_FALLDELAY_
	*     OFF=1: none, as before);
	*   - the rest: killed where it is, (UNRESISTABLE, KNOCKBACK), the original's (6, 15) (test13's T6: the IFV on the
	*     deck blew up in that frame); CSE_RA3_BRIDGE_DEATHNORMAL=1: (UNRESISTABLE, NORMAL).
	* CSE_RA3_BRIDGE_FALL_OFF=1: those with RA3Freefall are killed as the rest */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::dropUnits(const Coord3D &centre, Real r)
{
	const Bool fallOff = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_FALL_OFF"));
	const Bool deathNormal = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DEATHNORMAL"));
	const Bool queryCentre = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_QUERY_CENTRE"));
	const Bool commandoOld = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_COMMANDO_OLD"));	// refuted by test15-2 (Tanya 646 fell)
	const Bool delayOff = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_FALLDELAY_OFF"));
	// (P-D R32-30; claude_docs/m5b_decode_p2.md 6.1, M2 + M5b E3: the debris born in the break's frame is DYING in it, +15
	// SINKING, +120 gone) under rules 4 the query takes a collapse debris (Red Alert 3's KindOf DEBRIS) too: it is not passed
	// over for NO_COLLIDE / UNATTACKABLE / INERT and is killed (KNOCKBACK) as the rest; one born in this segment's kills is
	// not in this segment's list: a later segment's query takes it, as M2's IDs order them. CSE_RA3_BRIDGE_DEBRIS_OLD=1: passed
	// over, as before.
	// (7D1030's 9977B0, E1) the query has no filter: what the trees hold, that is not INERT nor a simple prop, and nothing after it asks
	// for NO_COLLIDE or UNATTACKABLE, nor for STRUCTURE and IMMOBILE (killsAll).
	// CSE_RA3_BRIDGE_DROP_OLD=1: those passed over but for debris, as before
	const Bool byTrees = !dropOld();
	const Bool debrisOn = RA3Pathfinder::ra3Rules4Game() && !bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DEBRIS_OLD"));
	if (ThePartitionManager == nullptr)
		return;
	std::vector<ObjectID> found;
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&centre, r,
			queryCentre ? FROM_CENTER_2D : FROM_BOUNDINGSPHERE_2D, nullptr, ITER_FASTEST);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
			found.push_back(o->getID());
	}
	// (P-D R32-30 (b)) a debris born in this frame (an earlier part's kills) is in no partition cell yet (made again in
	// PartitionManager::update, once a frame), so the query above cannot find it; the original's (7D1030) takes it in the
	// break's frame (M2: DYING then). Under rules 4 (the switch unset) each DEBRIS object whose partition data is still
	// dirty, within r of the centre (2-d; its bounding sphere's radius added, as FROM_BOUNDINGSPHERE_2D, unless
	// CSE_RA3_BRIDGE_QUERY_CENTRE), not found already, after the query's in the object list's order. The trees have what an
	// ObjectCreationList makes at its place as soon as it is made (RA3PartitionManager::madeAt): this is for when they do not
	// (CSE_RA3_PART_BIRTH_OLD=1) or are not asked (CSE_RA3_PART_QUERY_OLD=1)
	if (debrisOn && !(byTrees && RA3PartitionManager::findsNewborn() && !bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_PART_QUERY_OLD"))))
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (!RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_DEBRIS) || o->friend_getPartitionData() == nullptr ||
				!ThePartitionManager->isInListDirtyModules(o->friend_getPartitionData()))
				continue;
			const Real dx = o->getPosition()->x - centre.x, dy = o->getPosition()->y - centre.y;
			const Real rr = r + (queryCentre ? 0.0f : o->getGeometryInfo().getBoundingSphereRadius());
			if (dx * dx + dy * dy > rr * rr)
				continue;
			Bool have = FALSE;
			for (size_t k = 0; k < found.size() && !have; ++k)
				have = found[k] == o->getID();
			if (!have)
				found.push_back(o->getID());
		}
	const PathfindLayerEnum layer = m_layer > 0 ? (PathfindLayerEnum)m_layer : LAYER_INVALID;
	Int ordered = 0, spared = 0, fell = 0, killed = 0;
	for (size_t k = 0; k < found.size(); ++k)
	{
		Object *o = TheGameLogic->findObjectByID(found[k]);
		if (o == nullptr || o->isEffectivelyDead() || o->isAirborneTarget() || o->getContainedBy() != nullptr)
			continue;
		const Bool debris = debrisOn && RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_DEBRIS);	// (P-D R32-30)
		const Bool passedOver = killsAll() ? o->isKindOf(KINDOF_PROJECTILE) && !o->isKindOf(KINDOF_SMALL_MISSILE)		// (6FC830)
			: o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_IMMOBILE) || o->isKindOf(KINDOF_PROJECTILE);
		if (passedOver ||
			(byTrees ? o->isKindOf(KINDOF_INERT) || RA3GameObjectTemplate::isNamedKindOf(o->getTemplate(), "SIMPLE_OBJECT_PROP")
				: !debris && (o->isKindOf(KINDOF_NO_COLLIDE) || o->isKindOf(KINDOF_UNATTACKABLE) || o->isKindOf(KINDOF_INERT))))
			continue;
		if (!(layer != LAYER_INVALID && o->getLayer() == layer) && !onQuad(o->getPosition()))
			continue;
		if (o->isKindOf(KINDOF_DONT_DESTROY_IF_ON_BRIDGE))
		{
			if (AIUpdateInterface *ai = o->getAI())
				{
					const RA3Orders::AsCommand asCommand;	// (7D1030 -> 787500)
					ai->aiIdle(CMD_FROM_AI);
				}
			++ordered;
			continue;
		}
		const ThingTemplate *tt = o->getTemplate();
		const Bool commando = RA3GameObjectTemplate::of(tt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_COMMANDO);
		const Bool charge = RA3GameObjectTemplate::of(tt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_PLACE_CHARGE);
		if (!RA3GameObjectTemplate::of(tt).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_SNIPER) &&
			(commandoOld ? (commando || charge) : (commando && charge && linkedToGatehouse(o))))
		{
			++spared;
			continue;
		}
		if (RA3FreefallUpdate::dataOf(tt) != nullptr && !fallOff)
		{
			startFall(o, delayOff ? 0u : (UnsignedInt)GameLogicRandomValue(0, 10));
			++fell;
			continue;
		}
		killWith(o, deathNormal ? DEATH_NORMAL : DEATH_KNOCKBACK, INVALID_ID);
		++killed;
	}
	if (ordered + spared + fell + killed > 0)
		fprintf(stderr, "[ra3bridge] frame %u: on or under it: %d fall, %d killed, %d ordered to stop, %d spared\n",
				TheGameLogic->getFrame(), (int)fell, (int)killed, (int)ordered, (int)spared);
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) 7CCCB0: a unit with RA3Freefall starts to fall (IDA round 20 reader B, items 8 and 9, 20.11.2: E2, the
	* machine code of 7AA980; 20.12.1). At the break it gets the dead mark (Object+1137: out of targeting, selection and
	* the rest, as a dead one; ours EFFECTIVELY_DEAD and deselected; it is not killed yet) and its ModelConditionsToSet
	* (STUNNED_FLAILING); its speed is its estimated speed (6FD340: its movement a frame since its last saved place, in
	* x, y and z: IDA round 21 reader C, 21.8.6, E1; RA3ObjectExtension::poseVelocity, as its physics answers; without physics from
	* there itself, CSE_RA3_BRIDGE_DROP_OLD=1: none) with InitialVelocity added upwards (4b: the z part as well, 7CCCB0: v = 6FD340(obj), v.z +=
	* InitialVelocity; CSE_RA3_BRIDGE_ESTVEL_Z_OFF=1: InitialVelocity alone, as before), and it lands on the ground or
	* the water's surface
	* under it. It moves from the frame after its delay (now + delay + 1). Its place is ours from the break: held where
	* it was until then and set each frame after (after the objects' updates: its own, its physics' or locomotor's,
	* would move it; the original's 7AA980 adds to the object's own place, nothing else moving it). Each frame (7AA980): the speed less Acceleration first, at most
	* TerminalVelocity down, then x, y and z by it; once at or below the landing height its ModelConditionsToSet are
	* cleared, it is put there, its mark cleared and it is killed (UNRESISTABLE, NORMAL). With the data's 5, 1, 15 it
	* rises 4, 7, 9, 10, 10, 9, 7, 4, 0 (back at the deck after 9 frames), then falls; one already down there (in the
	* water under the bridge) bobs up 10 and dies when it is back (test13: about 12 frames still, then about 30 down).
	* CSE_RA3_BRIDGE_FALL_OLD=1: as before round 20: killed at once, the height first, then the speed, x and y alone, one
	* already down there only dies */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::startFall(Object *o, UnsignedInt delay)
{
	const Bool estVelZOff = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_ESTVEL_Z_OFF"));
	const RA3FreefallUpdateModuleData *ff = RA3FreefallUpdate::dataOf(o->getTemplate());
	if (ff == nullptr)
		return;
	RA3FreefallUpdate *itself = RA3FreefallUpdate::of(o);
	if (itself != nullptr && !fallOld() && !dropOld() && !estVelZOff && RA3FreefallUpdate::fallsItself())
	{
		itself->startFall(delay);
		return;
	}
	const Coord3D pos = *o->getPosition();
	Real landZ = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	Real waterZ = 0.0f;
	if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) && waterZ > landZ)
		landZ = waterZ;
	const UnsignedInt now = TheGameLogic->getFrame();
	RA3BridgeFall f;
	f.id = o->getID();
	f.x = pos.x;
	f.y = pos.y;
	f.z = pos.z;
	f.vx = 0.0f;
	f.vy = 0.0f;
	f.vz = ff->m_initialVelocity;
	f.acceleration = ff->m_acceleration;
	f.terminal = ff->m_terminalVelocity > 0.0f ? ff->m_terminalVelocity : 15.0f;
	f.landZ = landZ;
	if (fallOld())
	{
		const Bool falls = pos.z - landZ > 1.0f;
		if (falls)
			o->setLayer(LAYER_GROUND);
		killWith(o, DEATH_NORMAL, INVALID_ID);
		for (size_t k = 0; k < ff->m_conditions.size(); ++k)
			o->setModelConditionState((ModelConditionFlagType)ff->m_conditions[k]);
		if (!falls)
			return;
		f.wake = now + delay;
	}
	else
	{
		if (pos.z > landZ)
			o->setLayer(LAYER_GROUND);
		Coord3D goes;
		if (!dropOld() && !estVelZOff && RA3ObjectExtension::speedToNext(o, goes))	// (7CCCB0)
		{
			f.vx = goes.x;
			f.vy = goes.y;
			f.vz += goes.z;
		}
		else if (const PhysicsBehavior *phys = o->getPhysics())
		{
			f.vx = phys->getVelocity()->x;
			f.vy = phys->getVelocity()->y;
			// (4b) 7CCCB0: the estimated speed's z part too (InitialVelocity is already in f.vz)
			if (!estVelZOff && phys->getVelocity()->z != 0.0f)
			{
				f.vz += phys->getVelocity()->z;
				fprintf(stderr, "[ra3bridge] frame %u: %u starts falling at %.2f up a frame (InitialVelocity %.2f)\n", now,
						(unsigned)o->getID(), f.vz, ff->m_initialVelocity);
			}
		}
		else if (!dropOld())
		{
			Coord3D speed;
			RA3ObjectExtension::poseVelocity(o, speed, FALSE);
			f.vx = speed.x;
			f.vy = speed.y;
			if (!estVelZOff)
				f.vz += speed.z;
		}
		o->setEffectivelyDead(TRUE);
		TheGameLogic->deselectObject(o, PLAYERMASK_ALL, TRUE);
		for (size_t k = 0; k < ff->m_conditions.size(); ++k)
			o->setModelConditionState((ModelConditionFlagType)ff->m_conditions[k]);
		f.wake = now + delay + 1;
		fprintf(stderr, "[ra3bridge] frame %u: %s %u falls from z %.1f to %.1f, delay %u\n", now,
				o->getTemplate()->getName().str(), (unsigned)o->getID(), pos.z, landZ, delay);
	}
	s_falls.push_back(f);
	s_listFrame = now;
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) GameLogic::update, each frame after the objects': the falling units (startFall, 7AA980). Nothing to do:
	* at once */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::updateAll()
{
	if (s_falls.empty() && s_unpacking.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < s_listFrame)
	{
		clearFrameLists();
		return;
	}
	const Bool old = fallOld();
	for (size_t i = 0; i < s_falls.size();)
	{
		RA3BridgeFall &f = s_falls[i];
		Object *o = TheGameLogic->findObjectByID(f.id);
		if (o == nullptr)
		{
			s_falls.erase(s_falls.begin() + i);
			continue;
		}
		if (now < f.wake)
		{
			if (!old)
			{
				Coord3D held = *o->getPosition();
				held.x = f.x;
				held.y = f.y;
				held.z = f.z;
				o->setPosition(&held);
			}
			++i;
			continue;
		}
		if (old)
		{
			f.z += f.vz;
			f.vz -= f.acceleration;
			if (f.vz < -f.terminal)
				f.vz = -f.terminal;
			const Bool landed = f.z <= f.landZ;
			Coord3D pos = *o->getPosition();
			pos.z = landed ? f.landZ : f.z;
			o->setPosition(&pos);
			if (landed)
				s_falls.erase(s_falls.begin() + i);
			else
				++i;
			continue;
		}
		f.vz -= f.acceleration;
		if (f.vz < -f.terminal)
			f.vz = -f.terminal;
		f.x += f.vx;
		f.y += f.vy;
		f.z += f.vz;
		Coord3D pos = *o->getPosition();
		pos.x = f.x;
		pos.y = f.y;
		pos.z = f.z;
		if (f.landZ >= pos.z)
		{
			if (const RA3FreefallUpdateModuleData *ff = RA3FreefallUpdate::dataOf(o->getTemplate()))
				for (size_t k = 0; k < ff->m_conditions.size(); ++k)
					o->clearModelConditionState((ModelConditionFlagType)ff->m_conditions[k]);
			pos.z = f.landZ;
			o->setPosition(&pos);
			o->setEffectivelyDead(FALSE);
			fprintf(stderr, "[ra3bridge] frame %u: %u landed at %.1f %.1f %.1f: killed\n", now, (unsigned)o->getID(),
					pos.x, pos.y, pos.z);
			s_falls.erase(s_falls.begin() + i);
			killWith(o, DEATH_NORMAL, INVALID_ID);
			continue;
		}
		o->setPosition(&pos);
		++i;
	}
	// (commit 5) the rebuilt pieces' UNPACKING over (74B700)
	for (size_t i = 0; i < s_unpacking.size();)
	{
		if (now < s_unpacking[i].until)
		{
			++i;
			continue;
		}
		if (Object *o = TheGameLogic->findObjectByID(s_unpacking[i].id))
			RA3WeaponStatuses::set(o, "UNPACKING", FALSE);
		s_unpacking.erase(s_unpacking.begin() + i);
	}
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) after a load (the lists are not saved; a save of them: not planned, user 11-05): a unit with RA3Freefall
	* that has the dead
	* mark and health left (startFall's, not killed yet) falls on from where it is, its speed gone, at once (else it would
	* stay marked for good) */
//-------------------------------------------------------------------------------------------------
namespace
{
void fallAgainAfterLoad()
{
	if (fallOld())
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		const RA3FreefallUpdateModuleData *ff = RA3FreefallUpdate::dataOf(o->getTemplate());
		const BodyModuleInterface *body = o->getBodyModule();
		if (ff == nullptr || !o->isEffectivelyDead() || body == nullptr || body->getHealth() <= 0.0f)
			continue;
		if (RA3FreefallUpdate::of(o) != nullptr && RA3FreefallUpdate::of(o)->isFalling())
			continue;
		const Coord3D pos = *o->getPosition();
		Real landZ = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		Real waterZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) && waterZ > landZ)
			landZ = waterZ;
		RA3BridgeFall f;
		f.id = o->getID();
		f.wake = TheGameLogic->getFrame() + 1;
		f.x = pos.x;
		f.y = pos.y;
		f.z = pos.z;
		f.vx = 0.0f;
		f.vy = 0.0f;
		f.vz = 0.0f;
		f.acceleration = ff->m_acceleration;
		f.terminal = ff->m_terminalVelocity > 0.0f ? ff->m_terminalVelocity : 15.0f;
		f.landZ = landZ;
		s_falls.push_back(f);
		s_listFrame = TheGameLogic->getFrame();
	}
}
}

//-------------------------------------------------------------------------------------------------
/** (commit 4) after a load: the broken stretches again from the empty centre slots (the parts' IDs are saved, the
	* stretches are not: 761A30; a save of them: not planned, user 11-05), the layer's cells classified with them
	* (registerAllAfterLoad, once the layer is there). The shell's BRIDGE_IMPASSABLE is RA3WeaponStatuses' (saved there).
	* The units falling at the save fall on from where they are (fallAgainAfterLoad). (4b) A rebuilt piece still
	* UNPACKING at the save ends it at the load (when it would end is not saved: s_unpacking; a save of it: not planned,
	* user 11-05), else it would keep it for good */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::restoreGaps()
{
	const RA3BridgeBuilderBehaviorModuleData *d = getRA3BridgeBuilderBehaviorModuleData();
	m_gaps.clear();
	for (Int i = 4; i < (Int)m_parts.size(); ++i)
	{
		if (m_parts[i] != INVALID_ID)
			continue;
		const Real t = partOffset(i);
		const Real len = pieceLength(i - 4);
		const Real r = sqrtf(d->m_width * d->m_width + len * len);
		m_gaps.push_back(t - 0.5f * r - 1.0f);
		m_gaps.push_back(t + 0.5f * r + 1.0f);
	}
	// (4b) a rebuilt piece still UNPACKING at the save: it ends now (s_unpacking is not saved)
	for (Int i = 4; i < (Int)m_parts.size(); ++i)
		if (Object *o = livePiece(m_parts[i]))
			if (RA3WeaponStatuses::isOn(o, "UNPACKING"))
				RA3WeaponStatuses::set(o, "UNPACKING", FALSE);
	m_impassable = !m_gaps.empty();
	m_scored = !m_gaps.empty() && livePieces() == 0;
	// the gatehouses' and end caps' DamageRangeModifier: their pools saved it; which have it (updateDeathModifiers)
	m_rangeOn = 0;
	for (Int i = 0; i < 4 && i < (Int)m_parts.size(); ++i)
		if (inDeathRange(i))
			m_rangeOn = (UnsignedByte)(m_rangeOn | (1u << i));
	if (!m_gaps.empty() && TheTerrainLogic != nullptr)
		RA3Bridge::setGapsOf(getObject()->getID(), m_gaps);
}

//-------------------------------------------------------------------------------------------------
const Object *RA3BridgeBuilderBehavior::shellOf(const Object *part)
{
	Int index = -1;
	const RA3BridgeBuilderBehavior *builder = ownerOf(part, &index);
	return builder ? builder->getObject() : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (commit 5) RA3EngineerContain: a Red Alert 3 bridge's gatehouse (KindOf BRIDGE_GATEHOUSE, part 0 or 1): its bridge
	* (750290: the building has a shell); nullptr: not one. CSE_RA3_BRIDGE_REPAIR_OFF=1: none (a gatehouse is an
	* ordinary building to the engineers, as before) */
//-------------------------------------------------------------------------------------------------
RA3BridgeBuilderBehavior *RA3BridgeBuilderBehavior::gateOf(const Object *gatehouse)
{
	const Bool off = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_REPAIR_OFF"));
	if (off || gatehouse == nullptr || !gatehouse->isKindOf(KINDOF_BRIDGE_GATEHOUSE))
		return nullptr;
	Int index = -1;
	RA3BridgeBuilderBehavior *builder = ownerOf(gatehouse, &index);
	return builder != nullptr && (index == 0 || index == 1) ? builder : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (commit 5; 4b) 72B150: a part is missing (one that can be made: its template is there) or alive below its full
	* health, each part's own, the gatehouses and end caps too: the original (IDA round 20 reader B, item 5, E1: any empty
	* slot, or any part with health < its full health; test15, E3: a whole bridge at 0.37 was repaired).
	* CSE_RA3_BRIDGE_REPAIR_GAPONLY=1: only a missing one: refuted by test15 (E3), experiment only. A small difference
	* (IDA round 21 reader C, 21.8.1, E1): 72B150 answers yes at a zero ID and passes over a non-zero ID whose object is
	* gone; ours counts any part missing or dead (the same: 7D1030 zeroes the dead part's ID in the list 72B150 reads,
	* BridgeBuilder +60..+64; IDA round 22 reader C, 22.7.6, E1). How near the engineer must come: nothing compares a
	* distance, he goes in when he touches the gatehouse (the contain's collide interface 7C5990; the AI's 2000
	* UnitAICanEnterState only waits for it; the contain's test 7673A0 / 750290 none either: 21.8.1, 22.7.4, E1), as ours
	* does (onCollide); test15 (E2): the engineers went in
	* at the booth's east side, about 25-40 from its centre; ours: the gatehouse object's own entry */
//-------------------------------------------------------------------------------------------------
Bool RA3BridgeBuilderBehavior::needsRepair() const
{
	const Bool gapOnly = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_REPAIR_GAPONLY"));
	for (Int i = 0; i < (Int)m_parts.size(); ++i)
	{
		const Object *o = m_parts[i] != INVALID_ID ? TheGameLogic->findObjectByID(m_parts[i]) : nullptr;
		if (o == nullptr || o->isEffectivelyDead())
		{
			Bool turned = FALSE;
			const AsciiString &name = partTemplateName(i, &turned);
			if (name.isNotEmpty() && TheThingFactory->findTemplate(name, FALSE) != nullptr)
				return TRUE;
			continue;
		}
		const BodyModuleInterface *body = o->getBodyModule();
		if (!gapOnly && body != nullptr && body->getHealth() < body->getMaxHealth())
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (72B800, E1; from 616AF0 once the shell has the map's properties, and from 7A04C0 once the deck is whole) a bridge with a name: its gatehouses are
	* <name>_GateHouse1 and _GateHouse2, its centre pieces <name>_SpanSegment1 and on; its end caps have none. The scripts of the campaign ask for the
	* gatehouses' health and kill them by these names (camp_j07_yokohama, camp_j08_kremlin; Uprising's camp_ep01_a02, y02).
	* CSE_RA3_BRIDGE_NAMES_OLD=1: none, as before */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::nameParts()
{
	const AsciiString own = getObject()->getName();
	if (own.isEmpty() || m_parts.size() < 4 || !asIn112(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAMES_OLD")))
		return;
	for (Int i = 0; i < (Int)m_parts.size(); ++i)
	{
		Object *part = i != 2 && i != 3 && m_parts[i] != INVALID_ID ? TheGameLogic->findObjectByID(m_parts[i]) : nullptr;
		if (part == nullptr)
			continue;
		AsciiString name;
		if (i < 2)
			name.format("%s_GateHouse%d", own.str(), (int)i + 1);
		else
			name.format("%s_SpanSegment%d", own.str(), (int)i - 3);
		RA3Scripts::transferObjectName(name, part);
	}
}

//-------------------------------------------------------------------------------------------------
/** (commit 5) 792110 again for a missing part (7A04C0): its template, the shell's team, its place and angle as
	* buildParts gives them. Parts 0-3 after one ObjectID taken and left unused, as at the start (IDA round 19 reader B,
	* the corrections, 5; CSE_RA3_BRIDGE_DOUBLE_OFF=1: not; they never go missing: immortal); the centre pieces once, as
	* 792110 makes them (CSE_RA3_BRIDGE_REPAIR_BURNALL=1: one taken before each of them too) */
//-------------------------------------------------------------------------------------------------
Object *RA3BridgeBuilderBehavior::makePart(Int index)
{
	const Bool doubleOff = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_DOUBLE_OFF"));
	const Bool burnAll = bridgeSwitchOn(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_REPAIR_BURNALL"));
	Bool turned = FALSE;
	const AsciiString &name = partTemplateName(index, &turned);
	const ThingTemplate *t = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name, FALSE);
	if (t == nullptr)
		return nullptr;
	if (!doubleOff && (index < 4 || burnAll))
	{
		const ObjectID burnt = TheGameLogic->allocateObjectID();
		if (index < 4)
			m_burnt[index] = burnt;
	}
	Object *shell = getObject();
	Object *part = TheThingFactory->newObject(t, shell->getTeam());
	if (part == nullptr)
		return nullptr;
	const Coord3D *from = shell->getPosition();
	const Real at = partOffset(index);
	const Real angle = DetMath::atan2f(m_dir.y, m_dir.x);
	Coord3D pos;
	pos.set(from->x + m_dir.x * at, from->y + m_dir.y * at, m_deckZ);
	part->setOrientation(turned ? normalizeAngle(angle + PI) : angle);
	part->setPosition(&pos);
	// (792110, E2: +272 of the bodies, the map's objectIndestructible) a centre piece made again is as indestructible as the shell is by now. (At the
	// start the map has not said it yet.) Not here: whether it can be selected, too; no map of the game's says that of a bridge.
	// CSE_RA3_BRIDGE_REMADE_OLD=1: it never is, as before
	if (index >= 4 && asIn112(CSE_LOGIC_ENV("CSE_RA3_BRIDGE_REMADE_OLD")) && shell->getBodyModule() != nullptr && part->getBodyModule() != nullptr)
		part->getBodyModule()->setIndestructible(shell->getBodyModule()->isIndestructible());
	m_parts[index] = part->getID();
	TheAI->pathfinder()->addObjectToPathfindMap(part);
	return part;
}

//-------------------------------------------------------------------------------------------------
/** (commit 5) 7A04C0: the whole bridge repaired at once (an engineer in its gatehouse: RA3EngineerContain; test13's T9:
	* all five pieces in the frame he went in, no money). In the parts' number order the live ones healed to full
	* (6FBB50; the gatehouses and end caps too, their DamageRangeModifier off again: test14's U10), the missing ones made
	* again (makePart; test14's U11: no ObjectID burnt for them); the shell's BRIDGE_IMPASSABLE off; the broken stretches
	* gone and the layer's cells classified again (the water under a low deck closed again). The rebuilt pieces: UNPACKING for
	* 3 x LOGICFRAMES_PER_SECOND frames (74B700; its model condition timer is not done) and faded in from 0.45 of their
	* opacity to all of it in 20 frames (test13, measured; 74B700's Fade is 3 seconds: IDA round 20, 4; the client only) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::repair()
{
	Object *shell = getObject();
	std::vector<Object *> rebuilt;
	for (Int i = 0; i < (Int)m_parts.size(); ++i)
	{
		Object *o = m_parts[i] != INVALID_ID ? TheGameLogic->findObjectByID(m_parts[i]) : nullptr;
		if (o != nullptr && !o->isEffectivelyDead())
		{
			o->healCompletely();
			continue;
		}
		if (Object *part = makePart(i))
			rebuilt.push_back(part);
	}
	updateDeathModifiers();	// the gatehouses and end caps at full health again: their AttributeModifier off (commit 4)
	RA3WeaponStatuses::set(shell, "BRIDGE_IMPASSABLE", FALSE);
	m_impassable = FALSE;
	m_scored = FALSE;
	m_gaps.clear();
	if (TheTerrainLogic != nullptr)
		RA3Bridge::setGapsOf(shell->getID(), m_gaps);
	nameParts();
	const UnsignedInt until = TheGameLogic->getFrame() + (UnsignedInt)(3 * LOGICFRAMES_PER_SECOND);
	for (size_t k = 0; k < rebuilt.size(); ++k)
	{
		RA3WeaponStatuses::set(rebuilt[k], "UNPACKING", TRUE);
		RA3BridgeUnpack u;
		u.id = rebuilt[k]->getID();
		u.until = until;
		s_unpacking.push_back(u);
		if (Drawable *draw = rebuilt[k]->getDrawable())
			draw->fadeInFrom(0.45f, 20);
	}
	if (!rebuilt.empty())
		s_listFrame = TheGameLogic->getFrame();
	fprintf(stderr, "[ra3bridge] frame %u: %s shell %u repaired: %d parts made again\n", TheGameLogic->getFrame(),
			shell->getTemplate()->getName().str(), (unsigned)shell->getID(), (int)rebuilt.size());
}

//-------------------------------------------------------------------------------------------------
/// the parts of a bridge by their IDs, as many as there are
static void xferParts( Xfer *xfer, std::vector<ObjectID> &parts )
{
	Int count = (Int)parts.size();
	xfer->xferInt( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		parts.resize( (size_t)std::max( count, 0 ), INVALID_ID );
	for (ObjectID &part : parts)
		xfer->xferObjectID( &part );
}

//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
	xferParts( xfer, m_parts );
}

//-------------------------------------------------------------------------------------------------
/** 761A30 (E1), version 1: its other end (+40), its parts (+60). (What it finds again after a load, the pieces' counts and its Bridge: loadPostProcess) */
//-------------------------------------------------------------------------------------------------
void RA3BridgeBuilderBehavior::xfer( Xfer *xfer )
{
	const XferVersion newest = 1;
	XferVersion version = newest;
	xfer->xferVersion( &version, newest );
	BehaviorModule::xfer( xfer );
	xfer->xferCoord3D( &m_end );
	xferParts( xfer, m_parts );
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
