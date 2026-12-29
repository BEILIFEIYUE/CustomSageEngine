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

// RA3OrderFeedback.cpp -- see RA3OrderFeedback.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3OrderFeedback.h"

#include "Common/FramePacer.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageGame.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3Plan.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/NetworkInterface.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace
{

RA3OrderFeedback::DestinationMarkerState s_marker;
std::vector<RA3OrderFeedback::OrderLineSegment> s_pendingNewLines;
std::vector<RA3OrderFeedback::OrderLineSegment> s_activeLines;
std::vector<RA3OrderFeedback::OrderLineSegment> s_fadingLines;
std::vector<RA3OrderFeedback::OrderNodeDecal> s_activeNodeDecals;
std::vector<RA3OrderFeedback::OrderNodeDecal> s_fadingNodeDecals;
UnsignedInt s_totalLinesSpawned = 0;
Int s_lastLineType = -1;
Bool s_wasInGame = FALSE;

UnsignedInt currentClientFrame()
{
	if (TheGameClient)
		return TheGameClient->getFrame();
	if (TheGameLogic)
		return TheGameLogic->getFrame();
	return 0;
}

/// 0x00A847B0 (E1): place upright on ground, or water surface when underwater
Coord3D clampToSurface(const Coord3D &in)
{
	Coord3D out = in;
	if (TheTerrainLogic)
	{
		Real wz = TheTerrainLogic->getGroundHeight(out.x, out.y);
		Real seaZ = 0.0f;
		if (TheTerrainLogic->isUnderwater(out.x, out.y, &seaZ) && seaZ > wz)
			wz = seaZ;
		out.z = wz;
	}
	return out;
}

bool sameDecalKey(const RA3OrderFeedback::OrderNodeDecal &a, const RA3OrderFeedback::OrderNodeDecal &b)
{
	return a.decalType == b.decalType &&
	       fabsf(a.pos.x - b.pos.x) < 1e-3f &&
	       fabsf(a.pos.y - b.pos.y) < 1e-3f &&
	       fabsf(a.pos.z - b.pos.z) < 1e-3f;
}

/// 0x005EA080 / 0x005EA110 / 0x00BB3150 (dword_CDBD34 = 1/30s) & 0x00A846E0 (dword_CAF9D4 = 30) (E1/E2):
/// step client-side order line fade-out and marker lifetime by real client frame dt in decoupled / network play,
/// and by 1 logic frame (1/15s) in headless or uncapped -noFPSLimit simulation fast-forward.
Real clientFadeDeltaSeconds()
{
	const Real maxStep = 1.0f / (Real)LOGICFRAMES_PER_SECOND;
	if (!RA3OrderFeedback::orderLineFadeOn() || TheFramePacer == nullptr)
		return maxStep;
	if ((TheGlobalData && TheGlobalData->m_headless) ||
	    (TheGlobalData && TheGlobalData->m_ra3Scenario.isNotEmpty() &&
	     TheNetwork == nullptr &&
	     TheFramePacer->getActualLogicTimeScaleFps(FramePacer::IgnoreFrozenTime) >= (Int)RenderFpsPreset::UncappedFpsValue))
	{
		return maxStep;
	}
	return std::max(0.0f, std::min(TheFramePacer->getUpdateTime(), maxStep));
}

void clearVisualListsKeepCounters()
{
	s_marker.active = FALSE;
	s_pendingNewLines.clear();
	s_activeLines.clear();
	s_fadingLines.clear();
	s_activeNodeDecals.clear();
	s_fadingNodeDecals.clear();
}

} // namespace

namespace RA3OrderFeedback
{

Bool orderFeedbackOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORDER_FEEDBACK_RENDER_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only &&
	       RA3Pathfinder::ra3Rules4Game() && Sage::isRedAlert3Family() &&
	       !(old != nullptr && old[0] == '1');
}

Bool orderLineFadeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ORDER_LINE_FADE_OLD");
	return !(old != nullptr && old[0] == '1');
}

void reset()
{
	s_marker = DestinationMarkerState();
	s_pendingNewLines.clear();
	s_activeLines.clear();
	s_fadingLines.clear();
	s_activeNodeDecals.clear();
	s_fadingNodeDecals.clear();
	s_totalLinesSpawned = 0;
	s_lastLineType = -1;
	s_wasInGame = FALSE;
}

void spawnDestinationMarker(const Coord3D &pos, Int markerType)
{
	if (!orderFeedbackOn())
		return;
	s_marker.active = TRUE;
	s_marker.type = (markerType == MARKER_AGGRESSIVE) ? MARKER_AGGRESSIVE : MARKER_NORMAL;
	s_marker.pos = clampToSurface(pos);
	s_marker.spawnClientFrame = currentClientFrame();
	++s_marker.spawnCount;
	s_marker.ageSeconds = 0.0f;
}

void onClientOrderMessage(const GameMessage *msg)
{
	if (!orderFeedbackOn() || msg == nullptr)
		return;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (me && msg->getPlayerIndex() != me->getPlayerIndex())
		return;

	GameMessage *m = const_cast<GameMessage *>(msg);
	const Int argc = m->getArgumentCount();
	switch (m->getType())
	{
		// 0xB0F900 / 0xB0FAD0 (E1): AttackMove & ForceAttackMove -> Aggressive (1)
		case GameMessage::MSG_DO_ATTACKMOVETO:
			if (argc > 0 && m->getArgumentDataType(0) == ARGUMENTDATATYPE_LOCATION)
				spawnDestinationMarker(m->getArgument(0)->location, MARKER_AGGRESSIVE);
			break;

		// Dragged orientation move: Aggressive (1) if attack flag set, else Normal (0)
		case GameMessage::MSG_RA3_MOVE_FACING:
			if (argc > 0 && m->getArgumentDataType(0) == ARGUMENTDATATYPE_LOCATION)
			{
				const Bool isAttack = (argc > 4 && m->getArgumentDataType(4) == ARGUMENTDATATYPE_BOOLEAN && m->getArgument(4)->boolean);
				spawnDestinationMarker(m->getArgument(0)->location, isAttack ? MARKER_AGGRESSIVE : MARKER_NORMAL);
			}
			break;

		// 0xB0EC10 / 0xB0EDE0 / 0xB0FF70 (E1): Move, ForceMove, ReverseMove, Waypoint -> Normal (0)
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
		case GameMessage::MSG_ADD_WAYPOINT:
			if (argc > 0 && m->getArgumentDataType(0) == ARGUMENTDATATYPE_LOCATION)
				spawnDestinationMarker(m->getArgument(0)->location, MARKER_NORMAL);
			break;

		// 0xB0EA50 (E1): GetCrate / Salvage -> Normal (0)
		case GameMessage::MSG_DO_SALVAGE:
			if (argc > 0 && m->getArgumentDataType(0) == ARGUMENTDATATYPE_LOCATION)
			{
				spawnDestinationMarker(m->getArgument(0)->location, MARKER_NORMAL);
			}
			else if (argc > 1 && m->getArgumentDataType(1) == ARGUMENTDATATYPE_OBJECTID && TheGameLogic)
			{
				if (const Object *crate = TheGameLogic->findObjectByID(m->getArgument(1)->objectID))
					spawnDestinationMarker(*crate->getPosition(), MARKER_NORMAL);
			}
			break;

		// 0xB0FCE0 (PlaceRallyPoint, all==TRUE) & 0xB11D90 (SetRallyPoint, ground !under) -> Normal (0)
		case GameMessage::MSG_RA3_RALLY:
			if (argc > 1 && m->getArgumentDataType(1) == ARGUMENTDATATYPE_LOCATION)
			{
				const ObjectID underId = (argc > 2 && m->getArgumentDataType(2) == ARGUMENTDATATYPE_OBJECTID)
					? m->getArgument(2)->objectID : INVALID_ID;
				const Bool all = (argc > 3 && m->getArgumentDataType(3) == ARGUMENTDATATYPE_BOOLEAN && m->getArgument(3)->boolean);
				if (all || underId == INVALID_ID)
					spawnDestinationMarker(m->getArgument(1)->location, MARKER_NORMAL);
			}
			break;

		case GameMessage::MSG_SET_RALLY_POINT:
			if (argc > 1 && m->getArgumentDataType(1) == ARGUMENTDATATYPE_LOCATION)
				spawnDestinationMarker(m->getArgument(1)->location, MARKER_NORMAL);
			break;

		default:
			break;
	}
}

void emitOrderLines(const std::vector<OrderLineSegment> &segments)
{
	if (!orderFeedbackOn() || segments.empty())
		return;
	for (const OrderLineSegment &seg : segments)
	{
		OrderLineSegment s = seg;
		s.alpha = 1.0f;
		s_pendingNewLines.push_back(s);
		++s_totalLinesSpawned;
		s_lastLineType = s.lineType;
	}
}

void update()
{
	if (!orderFeedbackOn())
	{
		if (s_marker.active || !s_pendingNewLines.empty() || !s_activeLines.empty() || !s_fadingLines.empty())
			clearVisualListsKeepCounters();
		return;
	}
	if (!TheGameLogic || !TheGameLogic->isInGame())
	{
		if (s_wasInGame)
		{
			reset();
		}
		return;
	}
	s_wasInGame = TRUE;

	const Real dt = clientFadeDeltaSeconds();

	// 1. 0x00A846E0 & 0x00CAF9D4 = 30 (E1/E2): UIDecalDestinationMarker expires at >= 1.5s
	if (s_marker.active)
	{
		if (orderLineFadeOn())
			s_marker.ageSeconds += dt;
		if (destinationMarkerAgeSeconds() >= 1.5f)
			s_marker.active = FALSE;
	}

	// 2. 0x005EA080 & 0x005EA110 & 0x00BB3150 (E1/E2): fade existing fading lines and node decals by dt / LineFadeTime
	const Real fadeTime = std::max(0.001f, RA3GlobalSettings1C::ordersManagerData().lineFadeTime);
	const Real fadeStep = dt / fadeTime;
	for (size_t i = 0; i < s_fadingLines.size(); )
	{
		s_fadingLines[i].alpha -= fadeStep;
		if (s_fadingLines[i].alpha > 0.0f)
			++i;
		else
			s_fadingLines.erase(s_fadingLines.begin() + i);
	}
	for (size_t i = 0; i < s_fadingNodeDecals.size(); )
	{
		s_fadingNodeDecals[i].alpha -= fadeStep;
		if (s_fadingNodeDecals[i].alpha > 0.0f)
			++i;
		else
			s_fadingNodeDecals.erase(s_fadingNodeDecals.begin() + i);
	}

	// 3. 0x005FD6D0 & 0x005FC660 (E1): active chain lines & node decals in Queue (1) / Planning (2) mode
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	Int mode = me ? RA3OrderChain::orderMode(me->getPlayerIndex()) : 0;
	if (mode == 0)
	{
		if (RA3Plan::planning())
			mode = 2;
		else if (RA3Plan::queueing())
			mode = 1;
	}

	if (mode == 1 || mode == 2)
	{
		s_activeLines.clear();
		std::vector<OrderNodeDecal> wantedDecals;
		std::set<ObjectID> visited;
		auto visitObj = [&](const Object *obj)
		{
			if (!obj || obj->isEffectivelyDead() || !me || obj->getControllingPlayer() != me)
				return;
			if (!visited.insert(obj->getID()).second)
				return;
			std::vector<OrderNodeDecal> unitDecals;
			RA3OrderChain::buildVisualChainForObject(obj, s_activeLines, unitDecals);
			for (const OrderNodeDecal &d : unitDecals)
			{
				bool dup = false;
				for (const OrderNodeDecal &w : wantedDecals)
				{
					if (sameDecalKey(w, d))
					{
						dup = true;
						break;
					}
				}
				if (!dup)
					wantedDecals.push_back(d);
			}
		};

		// (a) Hovered local non-structure unit (0x005FD713..0x005FD75B)
		if (TheInGameUI && TheGameClient)
		{
			const DrawableID hoverId = TheInGameUI->getMousedOverDrawableID();
			if (hoverId != INVALID_DRAWABLE_ID)
			{
				if (const Drawable *hd = TheGameClient->findDrawableByID(hoverId))
				{
					const Object *ho = hd->getObject();
					if (ho && !ho->isKindOf(KINDOF_STRUCTURE))
						visitObj(ho);
				}
			}
		}

		// (b) All selected objects (0x005FD766..0x005FD783)
		if (TheInGameUI && TheInGameUI->getAllSelectedDrawables())
		{
			for (const Drawable *d : *TheInGameUI->getAllSelectedDrawables())
			{
				if (d && d->getObject())
					visitObj(d->getObject());
			}
		}

		// (c) Planning mode (2): all local objects with order chains (0x005FD7A6 TwoKey_visit15)
		if (mode == 2 && me)
		{
			std::vector<ObjectID> chainedIds;
			RA3OrderChain::collectChainedObjectIDs(me->getPlayerIndex(), chainedIds);
			for (ObjectID cid : chainedIds)
				visitObj(TheGameLogic->findObjectByID(cid));
		}

		// 0x005F0B80 & 0x005F0970: active decals removed this frame enter fading decals
		for (const OrderNodeDecal &oldDecal : s_activeNodeDecals)
		{
			bool kept = false;
			for (const OrderNodeDecal &w : wantedDecals)
			{
				if (sameDecalKey(oldDecal, w))
				{
					kept = true;
					break;
				}
			}
			if (!kept)
			{
				OrderNodeDecal fading = oldDecal;
				fading.alpha = 1.0f;
				s_fadingNodeDecals.push_back(fading);
			}
		}
		s_activeNodeDecals.swap(wantedDecals);
	}
	else
	{
		// 0x005FC660 (!mode): transfer active chain lines & active node decals into fading lists
		if (!s_activeLines.empty())
		{
			for (OrderLineSegment seg : s_activeLines)
			{
				seg.alpha = 1.0f;
				s_fadingLines.push_back(seg);
			}
			s_activeLines.clear();
		}
		if (!s_activeNodeDecals.empty())
		{
			for (OrderNodeDecal dec : s_activeNodeDecals)
			{
				dec.alpha = 1.0f;
				s_fadingNodeDecals.push_back(dec);
			}
			s_activeNodeDecals.clear();
		}
	}

	// 4. 0x005FD7E4 (Rec_splice32): splice newly emitted AiOrder lines into fading lines at alpha = 1.0
	if (!s_pendingNewLines.empty())
	{
		s_fadingLines.insert(s_fadingLines.end(), s_pendingNewLines.begin(), s_pendingNewLines.end());
		s_pendingNewLines.clear();
	}
}

const DestinationMarkerState &destinationMarker()
{
	return s_marker;
}

Real destinationMarkerAgeSeconds()
{
	if (!s_marker.active)
		return 0.0f;
	if (orderLineFadeOn())
		return s_marker.ageSeconds;
	const UnsignedInt now = currentClientFrame();
	if (now <= s_marker.spawnClientFrame)
		return 0.0f;
	return (Real)(now - s_marker.spawnClientFrame) / (Real)LOGICFRAMES_PER_SECOND;
}

const std::vector<OrderLineSegment> &activeLines()
{
	return s_activeLines;
}

const std::vector<OrderLineSegment> &fadingLines()
{
	return s_fadingLines;
}

const std::vector<OrderLineSegment> &pendingNewLines()
{
	return s_pendingNewLines;
}

const std::vector<OrderNodeDecal> &activeNodeDecals()
{
	return s_activeNodeDecals;
}

const std::vector<OrderNodeDecal> &fadingNodeDecals()
{
	return s_fadingNodeDecals;
}

UnsignedInt totalLinesSpawned()
{
	return s_totalLinesSpawned;
}

Int lastLineType()
{
	return s_lastLineType;
}

} // namespace RA3OrderFeedback
