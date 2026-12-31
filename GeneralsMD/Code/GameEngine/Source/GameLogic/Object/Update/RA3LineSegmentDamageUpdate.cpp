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

#define DEFINE_DAMAGE_NAMES
#define DEFINE_DEATH_NAMES

#include "GameLogic/Module/RA3LineSegmentDamageUpdate.h"
#include "Common/SageAssetManager.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>	// CustomSageEngine (rules 4, E203 12-07, 8c BOMBARD_DRAW) its [drawenter] log
#include <set>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// CustomSageEngine (rules 4, E146 12-04) the curve's switch
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ShapeTest.h"	// CustomSageEngine (rules 4, E212 12-08, 9-5) the chooser's SPHERE
#include "Common/StateMachine.h"	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) the victim's machine reset when it is let go
#include "Common/ThingFactory.h"	// (E224) the arm objects
#include "GameLogic/Locomotor.h"	// (E224) the pull's speed factor
#include <algorithm>	// (E224) the waiting list's sort
#include "Common/Player.h"	// CustomSageEngine (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the player's store
#include "Common/GameState.h"	// CustomSageEngine (rules 4, E257 12-14, STORE_CONSUME) no store taken while a save is loaded
#include "GameLogic/Module/RA3AttachUpdate.h"	// (E257, SUCK_DESTROY) what is attached to a lifted object goes with it

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

} // namespace

// ================================================================================================
// RA3LineSegmentDamageUpdate (7DF360, 7DF530, 7DEC00)
// ================================================================================================

namespace
{
void parseDamageTypeName(INI *ini, void *, void *store, const void *)
{
	const Int bit = DamageTypeFlags::getSingleBitFromName(ini->getNextToken());
	if (bit >= 0)
		*static_cast<DamageType *>(store) = (DamageType)bit;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "NodeLifetime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_nodeLifetime) },
		{ "DamageInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damageInterval) },
		{ "Distance", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_distance) },
		{ "Damage", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damage) },
		{ "DamageType", parseDamageTypeName, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_damageType) },
		{ "DeathType", INI::parseIndexList, TheDeathNames, offsetof(RA3LineSegmentDamageUpdateModuleData, m_deathType) },
		{ "Tolerance", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_tolerance) },
		{ "MaxHeight", INI::parseReal, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_maxHeight) },
		{ "ForbiddenDamageStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_forbiddenDamageStatus) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_requiredStatus) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_filter) },
		{ "NodeFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_nodeFX) },
		{ "Weapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3LineSegmentDamageUpdateModuleData, m_weapon) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3LineSegmentDamageUpdate::RA3LineSegmentDamageUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_nextDamage(0)
{
	// (7DF360, E1: a whole DamageInterval)
	setWakeFrame(getObject(), hasTracks() ? UPDATE_SLEEP(std::max(1u, getRA3LineSegmentDamageUpdateModuleData()->m_damageInterval)) : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3LineSegmentDamageUpdate::~RA3LineSegmentDamageUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3LineSegmentDamageUpdate::hasTracks()
{
	return !Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_TRAIL_DAMAGE_OLD"));
}

//-------------------------------------------------------------------------------------------------
/// (C4E844: 6EAA50, E2) under none; dying slowly is no disabling. CSE_RA3_SHOT_MASKS_OLD=1: under all
//-------------------------------------------------------------------------------------------------
DisabledMaskType RA3LineSegmentDamageUpdate::getDisabledTypesToProcess() const
{
	return !Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SHOT_MASKS_OLD")) ? DISABLEDMASK_NONE : DISABLEDMASK_ALL;
}

//-------------------------------------------------------------------------------------------------
/// 756EE0 (E1): a point there, which lasts NodeLifetime, and its NodeFXList. (Not here: its FXParticleSystemTemplate, which goes on as long as it does)
//-------------------------------------------------------------------------------------------------
RA3LineSegmentDamageUpdate::Node RA3LineSegmentDamageUpdate::nodeAt(const Coord3D &pos) const
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Node node;
	node.pos = pos;
	node.until = TheGameLogic->getFrame() + d->m_nodeLifetime;
	SageFXList::doFXPos(d->m_nodeFX, &pos);
	return node;
}

//-------------------------------------------------------------------------------------------------
/// 7DEB20 (E1): a new track from there: nothing between it and the one before is hurt
//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::startTrack(const Coord3D &pos)
{
	m_tracks.push_back(Track{ Line{ nodeAt(pos) } });
}

//-------------------------------------------------------------------------------------------------
/// 7DEE80 (E1): not over MaxValidHeightOffGround (0: any height) above the ground, the water or its bridge; as it comes down a new track
//-------------------------------------------------------------------------------------------------
Bool RA3LineSegmentDamageUpdate::isLowEnough()
{
	const Real most = getRA3LineSegmentDamageUpdateModuleData()->m_maxHeight;
	if (most == 0.0f)
		return TRUE;
	const Object *obj = getObject();
	const Coord3D &at = *obj->getPosition();
	const Bool high = (obj->getLayer() > LAYER_GROUND ? at.z - TheTerrainLogic->getLayerHeight(at.x, at.y, obj->getLayer()) : obj->getHeightAboveTerrainOrWater()) > most;
	if (high != m_tooHigh && !high)
		startTrack(at);
	m_tooHigh = high;
	return !high;
}

//-------------------------------------------------------------------------------------------------
/// 7238F0 (E1): whether a line goes on straight to there: none of its points further than 5 (2D) from the way from its first one
//-------------------------------------------------------------------------------------------------
static Bool goesStraight(const std::vector<Coord3D> &line, const Coord3D &to)
{
	if (line.size() <= 1)
		return TRUE;
	Coord2D way;
	way.x = to.x - line.front().x;
	way.y = to.y - line.front().y;
	const Real sqr = way.y * way.y + way.x * way.x, inv = sqr == 0.0f ? 0.0f : (Real)(1.0 / sqrt((double)sqr));
	way.x *= inv;
	way.y *= inv;
	for (size_t i = line.size(); i-- > 1; )
	{
		const Real x = line[i].x - line.front().x, y = line[i].y - line.front().y, along = y * way.y + x * way.x;
		const Real offX = x - way.x * along, offY = y - way.y * along;
		if (offY * offY + offX * offX > 25.0f)
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 7DEF20 (E1; the data's +64, E2): while it lives, its ObjectStatusValidation allows it and it is low enough: within MinDistanceTolerance (3D) of the
	* last point that one lasts longer; else a new one, on the line when that stays straight, or on a new line from the last point */
//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::leaveTrail()
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return;
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(obj, st.str()))
			return;
	if (!isLowEnough())
		return;
	const Coord3D at = *obj->getPosition();
	if (m_tracks.empty())
	{
		startTrack(at);
		RA3WeaponStatuses::setByEngine(obj, "LINE_SEGMENT_DAMAGE_ACTIVE", TRUE);
		return;
	}
	Track &track = m_tracks.back();
	Node &last = track.back().back();
	const Real dx = last.pos.x - at.x, dy = last.pos.y - at.y, dz = last.pos.z - at.z;
	if (d->m_tolerance * d->m_tolerance > (dz * dz + dy * dy) + dx * dx)
	{
		last.until = TheGameLogic->getFrame() + d->m_nodeLifetime;
		return;
	}
	std::vector<Coord3D> line;
	for (const Node &node : track.back())
		line.push_back(node.pos);
	const Node from = last, node = nodeAt(at);
	if (goesStraight(line, at))
		track.back().push_back(node);
	else
		track.push_back(Line{ from, node });
	RA3WeaponStatuses::setByEngine(obj, "LINE_SEGMENT_DAMAGE_ACTIVE", TRUE);
}

//-------------------------------------------------------------------------------------------------
/// 7DF270, 7DA5F0, 798BA0 (E1): the first points of each line go when their time is over, then the lines and tracks without any
//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::dropOld()
{
	if (m_tracks.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (Track &track : m_tracks)
	{
		for (Line &line : track)
		{
			size_t gone = 0;
			while (gone < line.size() && now > line[gone].until)
				++gone;
			line.erase(line.begin(), line.begin() + gone);
		}
		std::erase_if(track, [](const Line &line) { return line.empty(); });
	}
	std::erase_if(m_tracks, [](const Track &track) { return track.empty(); });
	if (m_tracks.empty())
		RA3WeaponStatuses::setByEngine(getObject(), "LINE_SEGMENT_DAMAGE_ACTIVE", FALSE);
}

//-------------------------------------------------------------------------------------------------
/** 798C80, 770A50, 756E70 (E1; the data's +16, E2): whoever is on any of the lines, once: his middle within Distance (3D) of the way from the line's last
	* point straight to its first; alive, as much on the map as this one, of the ObjectFilter, without an ObjectStatusForbiddenForDamage. The last lines first */
//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::hurtOnTrail()
{
	const RA3LineSegmentDamageUpdateModuleData *d = getRA3LineSegmentDamageUpdateModuleData();
	Object *obj = getObject();
	std::set<ObjectID> done;
	for (size_t t = m_tracks.size(); t-- > 0; )
		for (size_t l = m_tracks[t].size(); l-- > 0; )
		{
			const Coord3D from = m_tracks[t][l].back().pos, to = m_tracks[t][l].front().pos;
			const Coord3D way = { to.x - from.x, to.y - from.y, to.z - from.z };
			const Real sqr = (way.z * way.z + way.y * way.y) + way.x * way.x;
			const Coord3D mid = { (from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f, (from.z + to.z) * 0.5f };
			PartitionFilterAlive alive;
			PartitionFilterSameMapStatus sameMap(obj);
			PartitionFilter *filters[] = { &alive, &sameMap, nullptr };
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&mid, sqrtf(sqr) * 0.5f + d->m_distance + 1.0f, FROM_CENTER_2D,
				filters, ITER_FASTEST);
			MemoryPoolObjectHolder hold(iter);
			for (Object *o = iter->first(); o != nullptr; o = iter->next())
			{
				const Coord3D &p = *o->getPosition();
				Coord3D nearest = from;		// (994920)
				if (sqr >= 1.0f)
				{
					const Real part = ((way.z * (p.z - from.z) + way.y * (p.y - from.y)) + way.x * (p.x - from.x)) * (1.0f / sqr);
					if (part >= 1.0f)
						nearest = to;
					else if (part > 0.0f)
						nearest.set(from.x + way.x * part, from.y + way.y * part, from.z + way.z * part);
				}
				const Real dx = p.x - nearest.x, dy = p.y - nearest.y, dz = p.z - nearest.z;
				if (dz * dz + (dy * dy + dx * dx) > d->m_distance * d->m_distance || o == obj || o->isEffectivelyDead() || done.count(o->getID()) != 0 ||
						(d->m_filter.isSet() && !d->m_filter.matches(o, obj)))
					continue;
				Bool forbidden = FALSE;
				for (const AsciiString &st : d->m_forbiddenDamageStatus)
					forbidden = forbidden || RA3WeaponStatuses::isOn(o, st.str());
				if (forbidden)
					continue;
				done.insert(o->getID());
				DamageInfo damage;
				damage.in.m_damageType = d->m_damageType;
				damage.in.m_deathType = d->m_deathType;
				damage.in.m_sourceID = obj->getID();
				damage.in.m_amount = d->m_damage;
				o->attemptDamage(&damage);
			}
		}
}

//-------------------------------------------------------------------------------------------------
/// 7DF530 (E1, E2): each DamageInterval, the rest of a frame cut off; dead or not. CSE_RA3_TRAIL_DAMAGE_OLD=1: as RA3LineSegmentDamageUpdateOld.inl has it
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3LineSegmentDamageUpdate::update()
{
	if (!hasTracks())
		return updateOld();
	dropOld();
	leaveTrail();
	hurtOnTrail();
	return UPDATE_SLEEP(std::max(1u, getRA3LineSegmentDamageUpdateModuleData()->m_damageInterval));
}

#include "RA3LineSegmentDamageUpdateOld.inl"

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: its tracks, whether it is too high */
//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_nodes.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_nodes.resize(count);
	for (Node &n : m_nodes)
	{
		xfer->xferCoord3D(&n.pos);
		xfer->xferUnsignedInt(&n.until);
	}
	xfer->xferUnsignedInt(&m_nextDamage);
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	if (version >= 2)
	{
		auto xferCount = [xfer, loading](auto &list)
		{
			UnsignedShort count = (UnsignedShort)list.size();
			xfer->xferUnsignedShort(&count);
			if (loading)
				list.resize(count);
		};
		xferCount(m_tracks);
		for (Track &track : m_tracks)
		{
			xferCount(track);
			for (Line &line : track)
			{
				xferCount(line);
				for (Node &node : line)
				{
					xfer->xferCoord3D(&node.pos);
					xfer->xferUnsignedInt(&node.until);
				}
			}
		}
		xfer->xferBool(&m_tooHigh);
	}
	else if (hasTracks() && !m_nodes.empty())
	{
		// (saved with one line of points: a line from each to the next)
		Track track;
		for (size_t i = 1; i < m_nodes.size(); ++i)
			track.push_back(Line{ m_nodes[i - 1], m_nodes[i] });
		if (track.empty())
			track.push_back(Line{ m_nodes[0] });
		m_tracks.push_back(track);
		m_nodes.clear();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3LineSegmentDamageUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
