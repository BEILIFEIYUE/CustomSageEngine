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
#include "Common/CustomSageRules.h"

#include "Common/Xfer.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "Common/SageGame.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "GameLogic/Module/RA3SpiderHoleUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

//-------------------------------------------------------------------------------------------------
/** (11-02, claude/RA3 paralysis sources check) its own paralysis let go: a knock-down meanwhile (WeaponEffect's shock: the same
	DISABLED_PARALYZED, to the end of its flight, lying and getting up) goes on to its end instead of ending with it (the
	vehicle on top driving off had the tank buster act while it still lay). CSE_RA3_HOLE_KNOCKDOWN_OLD=1: all of it gone,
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
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_HOLE_KNOCKDOWN_OLD") && CSE_LOGIC_ENV("CSE_RA3_HOLE_KNOCKDOWN_OLD")[0] == '1';
	const UnsignedInt knock = RA3ObjectExtension::knockdownUntil(obj);
	// (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE) the knock-down holds no paralysis now (R49-10): nothing to renew
	if (!old && !RA3ObjectExtension::knockNoDisableOn() && knock > TheGameLogic->getFrame())
		obj->setDisabledUntil(DISABLED_PARALYZED, knock);
	else
		obj->clearDisabled(DISABLED_PARALYZED);
}
#include "GameLogic/Object.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/RA3ShapeTest.h"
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
	if (!RA3ObjectExtension::looksWhenMade())		// (7109D0, E2: no frame)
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
/// CSE_RA3_HOLE_WAKE_OLD=1: it finds out by its status, in its own next update: the first scan and the way out a frame late
static Bool wokenByList()
{
	const char *scanOld = CSE_LOGIC_ENV("CSE_RA3_SPIDERSCAN_OLD");
	return !(scanOld != nullptr && scanOld[0] == '1') && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_HOLE_WAKE_OLD"));
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_HOLE_SCAN_HOLDS_OLD=1: it is frozen once, as the vehicle comes: a freeze that thaws meanwhile sets it free under the vehicle
static Bool holdsEachScan()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_HOLE_SCAN_HOLDS_OLD"));
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_HOLE_SCAN_FREES_OLD=1: it takes back only what it did itself
static Bool freesWhoeverDidIt()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_HOLE_SCAN_FREES_OLD"));
}

//-------------------------------------------------------------------------------------------------
/** (7D7400, E1, from 70B170) in the frame of the switch: into the hole: the count from the start and the first scan, the rest from its next update on;
	* out of it: 758A50 */
void RA3SpiderHoleUpdate::ra3ListWake( Object *obj, Bool on )
{
	static const NameKeyType key = NAMEKEY("RA3SpiderHoleUpdate");
	RA3SpiderHoleUpdate *hole = obj != nullptr && wokenByList() ? static_cast<RA3SpiderHoleUpdate *>(obj->findUpdateModule(key)) : nullptr;
	if (hole == nullptr)
		return;
	if (on)
		hole->scan();
	else if (hole->m_inHole)
	{
		hole->m_inHole = FALSE;
		hole->out();
	}
}

//-------------------------------------------------------------------------------------------------
/** (758A50, E1) none of the three any more (and its own paralysis gone) */
void RA3SpiderHoleUpdate::out()
{
	Object *obj = getObject();
	RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_IN_SPIDER_HOLE, FALSE);
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
	if (m_paralyzed)
	{
		m_paralyzed = FALSE;
		releaseHoleParalysis(obj);
		RA3WeaponStatuses::set(obj, "IGNORE_AI_COMMAND", FALSE);
	}
	RA3WeaponStatuses::set(obj, "NO_AUTO_ACQUIRE", FALSE);
}

//-------------------------------------------------------------------------------------------------
/** (7D7300, E2: machine code; 7D7400, 758A50, 7CEFF0, E1) every frame in the hole: its stance (+896, +56) is AGGRESSIVE: NO_AUTO_ACQUIRE off and no
	* more, so one that dug in on AGGRESSIVE has neither the hole's armor nor NO_COLLISIONS, one that turned AGGRESSIVE in it keeps both. Any other
	* stance: NO_AUTO_ACQUIRE, the armor, NO_COLLISIONS. (Its weapon asked to fire, +96, takes the last two off for the frame: never, the hole's state
	* is NO_ATTACK, 759DF0.) Then the scan, every ScanFrequency. Out of it all three off.
	* CSE_RA3_HOLE_STANCE_OLD=1: the three on as it digs in, whatever its stance.
	* The scan (7CEFF0: 9977E0's measure 4, 9969C0) goes by the vehicle's shapes and heights: what flies over it is not on it.
	* CSE_RA3_HOLE_SCAN_SHAPE_OLD=1: on the ground plane, so an aircraft overhead paralysed it */
//-------------------------------------------------------------------------------------------------
/// CSE_RA3_HOLE_STUN_OLD=1: it goes on whatever its owner is disabled by
static Bool stopsWhenStunned()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_HOLE_STUN_OLD"));
}

/// (Uprising 7235A0, 7EFF20, E2) the cold's freeze is a type of its own there, 12, not 1: it does nothing under that, and does not end it.
/// CSE_RAU_HOLE_FROZEN_OLD=1: as in Red Alert 3, where it is type 1 as well
static Bool frozenByCold(const Object *obj)
{
	return Sage::isUprisingData() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RAU_HOLE_FROZEN_OLD")) && RA3SecondaryDamageTracker::isFrozen(obj);
}

/// (703C50, E2: type 1 alone) it goes on while it is frozen by its own scan; under an EMP (a Rocket Angel's whip) or any other kind it does nothing
DisabledMaskType RA3SpiderHoleUpdate::getDisabledTypesToProcess() const
{
	if (stopsWhenStunned() && frozenByCold(getObject()))
		return DISABLEDMASK_NONE;
	return stopsWhenStunned() ? MAKE_DISABLED_MASK(RA3ObjectExtension::userParalyzed()) : DISABLEDMASK_ALL;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3SpiderHoleUpdate::update()
{
	const Bool scanOld = CSE_LOGIC_ENV("CSE_RA3_SPIDERSCAN_OLD") && CSE_LOGIC_ENV("CSE_RA3_SPIDERSCAN_OLD")[0] == '1';
	Object *obj = getObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (7D73D2, E2) it counts its own updates up to the next scan: the time it was stunned does not count
	if (stopsWhenStunned() && m_lastRun != 0 && now > m_lastRun + 1)
		m_nextScan += now - m_lastRun - 1;
	m_lastRun = now;
	const Bool inHole = !obj->isEffectivelyDead() && RA3WeaponStatuses::isOn(obj, "IN_SPIDER_HOLE");
	const Bool byStance = !scanOld && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_HOLE_STANCE_OLD"));
	if (inHole != m_inHole)
	{
		m_inHole = inHole;
		if (scanOld)
			RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_IN_SPIDER_HOLE, inHole);
		else if (!inHole)
			out();
		else if (!byStance)
		{
			RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_IN_SPIDER_HOLE, TRUE);
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
			RA3WeaponStatuses::set(obj, "NO_AUTO_ACQUIRE", TRUE);
		}
		if (!scanOld && !wokenByList())
			m_nextScan = now;	// (7D7400: a scan at once)
	}
	if (scanOld || !inHole)
		return UPDATE_SLEEP_NONE;
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const Bool aggressive = byStance && ai != nullptr && ai->ra3StancesApply() && ai->getRA3Stance() == RA3AIUpdateInterface::RA3_STANCE_AGGRESSIVE;
	if (byStance)
	{
		static const Int s_noAcquire = RA3WeaponStatuses::statusIndex("NO_AUTO_ACQUIRE");
		if (RA3WeaponStatuses::isOn(obj, s_noAcquire) == aggressive)
			RA3WeaponStatuses::set(obj, "NO_AUTO_ACQUIRE", !aggressive);
		if (!aggressive && !obj->testStatus(OBJECT_STATUS_NO_COLLISIONS))
		{
			RA3ArmorTemplateSet::setObjectFlag(obj, RA3_ARMORSET_IN_SPIDER_HOLE, TRUE);
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
		}
	}
	if (ai != nullptr && !aggressive)
		ai->ra3NoAutoAcquireFor(2);
	if (now >= m_nextScan)
		scan();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (7CEFF0, E1; 703C50, its DisabledTypesToProcess: type 1 alone, E2) a vehicle on top of it: it is frozen and heeds no order, set anew at each scan; none: not any more, whoever did
	* that to it (745A50(1) and 77 off at every scan that finds nothing: one a cryo weapon froze in its hole can go again; an error of the original's, kept).
	* The next one ScanFrequency later */
void RA3SpiderHoleUpdate::scan()
{
	const RA3SpiderHoleUpdateModuleData *d = getRA3SpiderHoleUpdateModuleData();
	Object *obj = getObject();
	if (d->m_radius > 0.0f)
	{
		m_nextScan = TheGameLogic->getFrame() + (d->m_scanFrames > 0 ? d->m_scanFrames : 1);
		Bool found = FALSE;
		// (the data's Radius is 5: a vehicle on top of it, its own size counted: the bounding circles find the candidates;
		// test16-1 (E3): the vehicle's own box within Radius of this centre (ra3ShapeWithin, 7CEFF0 mode 4): stopped 27-38
		// away a Guardian does not paralyse it, on top it does. Rules 4 (its physics or state machine on; rules 2 / 3 as they
		// were). CSE_RA3_SPIDERSCAN_BOX_OLD=1: the bounding circles, as before)
		const Bool boxOld = (CSE_LOGIC_ENV("CSE_RA3_SPIDERSCAN_BOX_OLD") && CSE_LOGIC_ENV("CSE_RA3_SPIDERSCAN_BOX_OLD")[0] == '1')
			|| !(CustomSageRules::has( CustomSageRules::FEATURE_NEW_PHYSICS ) || CustomSageRules::has( CustomSageRules::FEATURE_RA3_STATE_MACHINE ));
		const Bool byShapes = !boxOld && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_HOLE_SCAN_SHAPE_OLD"));
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, d->m_radius, FROM_BOUNDINGSPHERE_2D, nullptr);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o && !found; o = iter->next())
			if (o != obj && !o->isEffectivelyDead() && (!d->m_filter.isSet() || d->m_filter.matches(o, obj))
				&& (boxOld || (byShapes ? RA3ShapeTest::extentsTest(o, *obj->getPosition(), d->m_radius)
					: ra3ShapeWithin(o, obj->getPosition(), d->m_radius))))
				found = TRUE;
		if (found && (!m_paralyzed || holdsEachScan()))
		{
			const Bool first = !m_paralyzed;
			m_paralyzed = TRUE;
			if (first || obj->getDisabledUntil(RA3ObjectExtension::userParalyzed()) != FOREVER)
				obj->setDisabledUntil(RA3ObjectExtension::userParalyzed(), FOREVER);
			if (first || !RA3WeaponStatuses::isOn(obj, "IGNORE_AI_COMMAND"))
				RA3WeaponStatuses::set(obj, "IGNORE_AI_COMMAND", TRUE);
		}
		else if (!found && (m_paralyzed || freesWhoeverDidIt()))
		{
			if (m_paralyzed || obj->isDisabledByType(RA3ObjectExtension::userParalyzed()))
				releaseHoleParalysis(obj);
			m_paralyzed = FALSE;
			if (RA3WeaponStatuses::isOn(obj, "IGNORE_AI_COMMAND"))
				RA3WeaponStatuses::set(obj, "IGNORE_AI_COMMAND", FALSE);
		}
	}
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
	* 2: (IDA round 16) the next scan, whether its scan paralyzed it
	* 3: (7D73D2) the frame it last ran */
//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_inHole );
	if (version >= 2)
	{
		xfer->xferUnsignedInt( &m_nextScan );
		xfer->xferBool( &m_paralyzed );
	}
	if (version >= 3)
		xfer->xferUnsignedInt( &m_lastRun );
}

//-------------------------------------------------------------------------------------------------
void RA3SpiderHoleUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
