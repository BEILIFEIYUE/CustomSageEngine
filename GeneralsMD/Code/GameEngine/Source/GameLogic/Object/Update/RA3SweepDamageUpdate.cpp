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


// RA3SweepDamageUpdate.cpp -- the Dolphin's sonar, the Stingray's Tesla nova (RA3SweepDamageUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3SweepDamageUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

//-------------------------------------------------------------------------------------------------
static void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

//-------------------------------------------------------------------------------------------------
static void parseShape(INI *ini, void *, void *store, const void *)
{
	*static_cast<Bool *>(store) = stricmp(ini->getNextToken(), "CIRCLE") == 0;
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Shape", parseShape, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_circle) },
		{ "StartOffset", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_startOffset) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_radius) },
		{ "Length", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_length) },
		{ "Speed", INI::parseVelocityReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_speed) },
		{ "MaxRadius", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_maxRadius) },
		{ "ArcDistance", INI::parseReal, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_arcDistance) },
		{ "FXTimeout", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_fxTimeout) },
		{ "OnlyOnWater", INI::parseBool, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_onlyOnWater) },
		{ "FollowTerrain", INI::parseBool, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_followTerrain) },
		{ "SweepWeapon", INI::parseWeaponTemplate, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sweepWeapon) },
		{ "SweepFX", INI::parseFXList, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_sweepFX) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_filter) },
		{ "RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_requiredStatus) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3SweepDamageUpdateModuleData, m_forbiddenStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SweepDamageUpdate::RA3SweepDamageUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_active(FALSE), m_startFrame(0), m_endFrame(0), m_done(0.0f)
{
	m_origin.zero();
	m_dir.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3SweepDamageUpdate::~RA3SweepDamageUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3SweepDamageUpdate::statusesFit() const
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	for (const AsciiString &st : d->m_requiredStatus)
		if (!RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	for (const AsciiString &st : d->m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(getObject(), st.str()))
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::activate(Object *shooter, Bool circle, const Coord3D *at, UnsignedInt lifetime)
{
	if (!shooter || shooter->isEffectivelyDead())
		return;
	static const NameKeyType key = NAMEKEY("RA3SweepDamageUpdate");
	for (BehaviorModule **m = shooter->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3SweepDamageUpdate *sweep = static_cast<RA3SweepDamageUpdate *>(*m);
		if (sweep->getRA3SweepDamageUpdateModuleData()->m_circle == circle && sweep->statusesFit())
		{
			sweep->start(at, lifetime);
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::start(const Coord3D *at, UnsignedInt lifetime)
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	Object *obj = getObject();
	const Coord3D *pos = obj->getPosition();
	if (d->m_onlyOnWater && !TheTerrainLogic->isUnderwater(pos->x, pos->y))
		return;
	// (a line: towards where it fired, else ahead)
	Real dx = at ? at->x - pos->x : 0.0f, dy = at ? at->y - pos->y : 0.0f;
	Real len = sqrtf(dx * dx + dy * dy);
	if (len < 0.1f)
	{
		dx = DETMATH_cosf(obj->getOrientation());
		dy = DETMATH_sinf(obj->getOrientation());
		len = 1.0f;
	}
	m_dir.set(dx / len, dy / len, 0.0f);
	m_origin = *pos;
	if (!d->m_circle)
	{
		m_origin.x += m_dir.x * d->m_startOffset;
		m_origin.y += m_dir.y * d->m_startOffset;
	}
	m_active = TRUE;
	m_startFrame = TheGameLogic->getFrame();
	m_endFrame = m_startFrame + std::max<UnsignedInt>(lifetime, 1);
	m_done = 0.0f;
	m_hit.clear();
	// (2026-10-29, test4) a line's SweepFX turned its way (the Dolphin's sonar wave); GGC_RA3_SWEEP_FX_OLD=1: unturned
	if (d->m_sweepFX)
	{
		if (!sweepFXOld() && !d->m_circle)
		{
			Matrix3D mtx(1);
			mtx.Rotate_Z(DETMATH_atan2f(m_dir.y, m_dir.x));
			mtx.Set_Translation(Vector3(m_origin.x, m_origin.y, m_origin.z));
			FXList::doFXPos(d->m_sweepFX, &m_origin, &mtx);
		}
		else
			FXList::doFXPos(d->m_sweepFX, &m_origin);
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** (2026-10-29, test4) a circle's SweepFX round its ring now, every ArcDistance, each turned outwards (the Stingray's
	Tesla nova: FX_TeslaNovaDeath, its systems OrientToObject; every FXTimeout, 0.25 s, while the ring grows to its
	MaxRadius 175: some 22 of them a ring at the end). Draw only */
//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::playRing(Real radius) const
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	const Real arc = std::max(d->m_arcDistance, 1.0f);
	// (as many round each ring as round the last one: the original's first rings, small, are a dense bright knot round
	// the ship, test4 f8093)
	const Int count = std::min(64, std::max(1, (Int)(2.0f * PI * std::max(radius, d->m_maxRadius) / arc)));
	for (Int k = 0; k < count; ++k)
	{
		const Real angle = 2.0f * PI * (Real)k / (Real)count;
		Coord3D at = m_origin;
		at.x += radius * DETMATH_cosf(angle);
		at.y += radius * DETMATH_sinf(angle);
		Matrix3D mtx(1);
		mtx.Rotate_Z(angle);
		mtx.Set_Translation(Vector3(at.x, at.y, at.z));
		FXList::doFXPos(d->m_sweepFX, &at, &mtx);
	}
}

//-------------------------------------------------------------------------------------------------
/** (2026-10-29, the user's issue) a line's SweepFX where its front is now, turned its way, each frame it goes on: the
	Dolphin's sonar wave (FX_DolphinSonarWave: a ring of FXNukeRing01 and a ripple each time) goes out from it to the end of
	its Length, the stretch it hurts shown. Before, only once at its start: a ring at the Dolphin's nose, the rest unseen.
	FollowTerrain: on the ground (the sea's surface over it); else at the start's height. Draw only.
	GGC_RA3_LINE_FX_OLD=1: only at the start, as before */
//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::playFront(Real reach) const
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_LINE_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_LINE_FX_OLD")[0] == '1';
	if (!d->m_sweepFX || old || sweepFXOld())
		return;
	Coord3D at = m_origin;
	at.x += m_dir.x * reach;
	at.y += m_dir.y * reach;
	if (d->m_followTerrain && TheTerrainLogic)
	{
		Real sea;
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		if (TheTerrainLogic->isUnderwater(at.x, at.y, &sea) && sea > at.z)
			at.z = sea;
	}
	Matrix3D mtx(1);
	mtx.Rotate_Z(DETMATH_atan2f(m_dir.y, m_dir.x));
	mtx.Set_Translation(Vector3(at.x, at.y, at.z));
	FXList::doFXPos(d->m_sweepFX, &at, &mtx);
}

//-------------------------------------------------------------------------------------------------
Bool RA3SweepDamageUpdate::sweepFXOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_SWEEP_FX_OLD") && GGC_LOGIC_ENV("GGC_RA3_SWEEP_FX_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::hit(Object *victim)
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	m_hit.push_back(victim->getID());
	if (d->m_sweepWeapon && WeaponSet::antiMaskTakes(d->m_sweepWeapon->getAntiMask(), victim, d->m_sweepWeapon->getForbiddenAntiMask()))
		TheWeaponStore->createAndForceFireTempWeapon(d->m_sweepWeapon, getObject(), victim);
}

//-------------------------------------------------------------------------------------------------
/** The front (the ring) moves on; what it has passed since last frame is hit */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SweepDamageUpdate::update()
{
	const RA3SweepDamageUpdateModuleData *d = getRA3SweepDamageUpdateModuleData();
	Object *obj = getObject();
	if (!m_active || obj->isEffectivelyDead())
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real elapsed = (Real)(now - m_startFrame + 1);
	Real reach, scan;
	Coord3D center;
	if (d->m_circle)
	{
		reach = std::min(d->m_maxRadius, d->m_maxRadius * elapsed / (Real)(m_endFrame - m_startFrame));
		center = *obj->getPosition();
		m_origin = center;
		scan = reach;
		if (d->m_sweepFX && d->m_fxTimeout > 0 && !sweepFXOld() && (now - m_startFrame) % d->m_fxTimeout == 0)
			playRing(reach);
	}
	else
	{
		reach = std::min(d->m_length, d->m_speed * elapsed);
		// (once a Red Alert 3 frame: as many rings as the original whatever the logic's rate; Red Alert 3 mode runs at its
		// 15 a second, every frame)
		const UnsignedInt perOriginal = LOGICFRAMES_PER_SECOND / 15 > 1 ? (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15) : 1u;
		if (reach > m_done && (now - m_startFrame) % perOriginal == 0)
			playFront(reach);
		const Real mid = (m_done + reach) * 0.5f;
		center.set(m_origin.x + m_dir.x * mid, m_origin.y + m_dir.y * mid, m_origin.z);
		scan = (reach - m_done) * 0.5f + d->m_radius;
	}
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&center, scan + 50.0f, FROM_CENTER_2D, nullptr);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (o == obj || o->isEffectivelyDead() || std::find(m_hit.begin(), m_hit.end(), o->getID()) != m_hit.end())
			continue;
		const Real r = o->getGeometryInfo().getBoundingCircleRadius();
		const Real ox = o->getPosition()->x - m_origin.x, oy = o->getPosition()->y - m_origin.y;
		if (d->m_circle)
		{
			if (sqrtf(ox * ox + oy * oy) - r > reach)
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
		}
		else
		{
			// within Radius of the part of the line the front went over
			const Real along = ox * m_dir.x + oy * m_dir.y;
			const Real across = fabsf(ox * m_dir.y - oy * m_dir.x);
			if (along < m_done - r || along > reach + r || across > d->m_radius + r)
				continue;
			if (obj->getRelationship(o) == ALLIES)
				continue;
			if (d->m_filter.isSet() && !d->m_filter.matches(o, obj))
				continue;
		}
		hit(o);
		if (obj->isEffectivelyDead())
			break;
	}
	m_done = reach;
	if ((d->m_circle ? reach >= d->m_maxRadius : reach >= d->m_length) || now + 1 >= m_endFrame)
	{
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the sweep going on */
//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferCoord3D( &m_origin );
	xfer->xferCoord3D( &m_dir );
	xfer->xferUnsignedInt( &m_startFrame );
	xfer->xferUnsignedInt( &m_endFrame );
	xfer->xferReal( &m_done );
	UnsignedShort count = (UnsignedShort)m_hit.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_hit.resize(count);
	for (ObjectID &id : m_hit)
		xfer->xferObjectID( &id );
}

//-------------------------------------------------------------------------------------------------
void RA3SweepDamageUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
