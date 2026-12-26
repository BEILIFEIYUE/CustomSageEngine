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

// RA3SpiderHoleUpdate.cpp -- the tank buster's hole (RA3SpiderHoleUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"

#include "Common/Xfer.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3SpiderHoleUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

//-------------------------------------------------------------------------------------------------
/** (11-02, claude/RA3 paralysis sources check) its own paralysis let go: a knock-down meanwhile (WeaponEffect's shock: the same
	DISABLED_PARALYZED, to the end of its flight, lying and getting up) goes on to its end instead of ending with it (the
	vehicle on top driving off had the tank buster act while it still lay). GGC_RA3_HOLE_KNOCKDOWN_OLD=1: all of it gone,
	as before */
static void releaseHoleParalysis(Object *obj)
{
	const DisabledType user = RA3ObjectExtension::userParalyzed();	// (7CEFF0, E1: type 1)
	if (user != DISABLED_PARALYZED)
	{
		obj->clearDisabled(user);
		if (obj->getDisabledUntil(DISABLED_PARALYZED) == FOREVER)	// (its own, from a save made before they were apart)
			obj->clearDisabled(DISABLED_PARALYZED);
		return;
	}
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_HOLE_KNOCKDOWN_OLD") && GGC_LOGIC_ENV("GGC_RA3_HOLE_KNOCKDOWN_OLD")[0] == '1';
	const UnsignedInt knock = RA3ObjectExtension::knockdownUntil(obj);
	// (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE) the knock-down holds no paralysis now (R49-10): nothing to renew
	if (!old && !RA3ObjectExtension::knockNoDisableOn() && knock > TheGameLogic->getFrame())
		obj->setDisabledUntil(DISABLED_PARALYZED, knock);
	else
		obj->clearDisabled(DISABLED_PARALYZED);
}
#include "GameLogic/Object.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/PartitionManager.h"

//-------------------------------------------------------------------------------------------------
static void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3SpiderHoleUpdateModuleData, m_radius) },
		{ "ScanFrequency", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SpiderHoleUpdateModuleData, m_scanFrames) },
		{ "Filter", parseFilter, nullptr, offsetof(RA3SpiderHoleUpdateModuleData, m_filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3SpiderHoleUpdate::RA3SpiderHoleUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3SpiderHoleUpdate::~RA3SpiderHoleUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** (test16-1, E3; 7CEFF0 mode 4) a vehicle on top of it: its own shape within r of this centre (2D): a box at its facing
	(the distance from the centre to the box), else its bounding circle */
static Bool ra3ShapeWithin( const Object *o, const Coord3D *at, Real r )
{
	const GeometryInfo &g = o->getGeometryInfo();
	const Coord3D *p = o->getPosition();
	const Real dx = at->x - p->x, dy = at->y - p->y;
	if (g.getGeomType() == GEOMETRY_BOX)
	{
		const Real a = o->getOrientation();
		const Real c = (Real)Cos( a ), s = (Real)Sin( a );
		const Real lx = dx * c + dy * s, ly = -dx * s + dy * c;
		const Real ex = (Real)fabs( lx ) - g.getMajorRadius(), ey = (Real)fabs( ly ) - g.getMinorRadius();
		const Real ox = ex > 0.0f ? ex : 0.0f, oy = ey > 0.0f ? ey : 0.0f;
		return ox * ox + oy * oy <= r * r;
	}
	const Real rr = g.getBoundingCircleRadius() + r;
	return dx * dx + dy * dy <= rr * rr;
}

//-------------------------------------------------------------------------------------------------
/** Its armor set as it goes into the hole and out of it; (IDA round 16) dug in: no collisions, no targets of its own,
	* the scan for vehicles on top of it (the header) */
//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpiderHoleUpdate::update()
{
	const Bool scanOld = GGC_LOGIC_ENV("GGC_RA3_SPIDERSCAN_OLD") && GGC_LOGIC_ENV("GGC_RA3_SPIDERSCAN_OLD")[0] == '1';
	const RA3SpiderHoleUpdateModuleData *d = getRA3SpiderHoleUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool inHole = !obj->isEffectivelyDead() && RA3WeaponStatuses::isOn(obj, "IN_SPIDER_HOLE");
	if (inHole != m_inHole)
	{
		m_inHole = inHole;
		RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_IN_SPIDER_HOLE, inHole);
		if (!scanOld)
		{
			// (7D7300 / 758A50) dug in: intangible, no targets of its own; out: as before (and its own paralysis gone)
			if (inHole)
				obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
			else
			{
				obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
				if (m_paralyzed)
				{
					m_paralyzed = FALSE;
					releaseHoleParalysis(obj);
					RA3WeaponStatuses::set(obj, "IGNORE_AI_COMMAND", FALSE);
				}
			}
			RA3WeaponStatuses::set(obj, "NO_AUTO_ACQUIRE", inHole);
			m_nextScan = now;	// (7D7400: a scan at once)
		}
	}
	if (scanOld || !inHole)
		return UPDATE_SLEEP_NONE;
	if (AIUpdateInterface *ai = obj->getAI())
		RA3AIUpdateInterface::fromAI(ai)->ra3NoAutoAcquireFor(2);
	if (now >= m_nextScan && d->m_radius > 0.0f)
	{
		m_nextScan = now + (d->m_scanFrames > 0 ? d->m_scanFrames : 1);
		Bool found = FALSE;
		// (the data's Radius is 5: a vehicle on top of it, its own size counted: the bounding circles find the candidates;
		// test16-1 (E3): the vehicle's own box within Radius of this centre (ra3ShapeWithin, 7CEFF0 mode 4): stopped 27-38
		// away a Guardian does not paralyse it, on top it does. Rules 4 (its physics or state machine on; rules 2 / 3 as they
		// were). GGC_RA3_SPIDERSCAN_BOX_OLD=1: the bounding circles, as before)
		const Bool boxOld = (GGC_LOGIC_ENV("GGC_RA3_SPIDERSCAN_BOX_OLD") && GGC_LOGIC_ENV("GGC_RA3_SPIDERSCAN_BOX_OLD")[0] == '1')
			|| !(OpenCNCRules::has( OpenCNCRules::FEATURE_NEW_PHYSICS ) || OpenCNCRules::has( OpenCNCRules::FEATURE_RA3_STATE_MACHINE ));
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D, nullptr);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o && !found; o = iter->next())
			if (o != obj && !o->isEffectivelyDead() && (!d->m_filter.isSet() || d->m_filter.matches(o, obj))
				&& (boxOld || ra3ShapeWithin(o, obj->getPosition(), d->m_radius)))
				found = TRUE;
		if (found && !m_paralyzed)
		{
			m_paralyzed = TRUE;
			obj->setDisabledUntil(RA3ObjectExtension::userParalyzed(), FOREVER);
			RA3WeaponStatuses::set(obj, "IGNORE_AI_COMMAND", TRUE);
		}
		else if (!found && m_paralyzed)
		{
			m_paralyzed = FALSE;
			releaseHoleParalysis(obj);
			RA3WeaponStatuses::set(obj, "IGNORE_AI_COMMAND", FALSE);
		}
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_inHole );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: whether it is in the hole
	* 2: (IDA round 16) the next scan, whether its scan paralyzed it */
//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_inHole );
	if (version >= 2)
	{
		xfer->xferUnsignedInt( &m_nextScan );
		xfer->xferBool( &m_paralyzed );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
