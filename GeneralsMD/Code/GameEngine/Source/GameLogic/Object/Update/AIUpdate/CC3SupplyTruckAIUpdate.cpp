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

// CC3SupplyTruckAIUpdate.cpp -- Command & Conquer 3: a harvester

#include "PreRTS.h"

#include "Common/ActionManager.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/ResourceGatheringManager.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3SupplyCenterDockUpdate.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/CC3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/CC3TiberiumFieldBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

static const Real FACES_CRYSTAL = 0.19634955f;	// (588230) pi / 16

namespace
{
/// (46BD8F with 0) whole frames, the rest dropped
UnsignedInt wholeFrames( Real seconds )
{
	return (UnsignedInt)( seconds * LOGICFRAMES_PER_SECOND );
}

Bool switchedOff( const char *value )
{
	return value != nullptr && value[0] == '1';
}

Bool harvestAnimOn()
{
	return !switchedOff( GGC_LOGIC_ENV("GGC_CC3_HARVEST_ANIM_OLD") );
}

Real distance2D( const Coord3D &a, const Coord3D &b )
{
	const Real dx = a.x - b.x, dy = a.y - b.y;
	return sqrtf(dx * dx + dy * dy);
}
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3AIUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MaxBoxes", INI::parseInt, nullptr, offsetof(CC3SupplyTruckAIUpdateModuleData, m_maxBoxes) },
		{ "SupplyCenterActionDelay", INI::parseReal, nullptr, offsetof(CC3SupplyTruckAIUpdateModuleData, m_supplyCenterActionDelay) },
		{ "SupplyWarehouseScanDistance", INI::parseReal, nullptr, offsetof(CC3SupplyTruckAIUpdateModuleData, m_supplyWarehouseScanDistance) },
		{ "HarvestActivationRange", INI::parseReal, nullptr, offsetof(CC3SupplyTruckAIUpdateModuleData, m_harvestActivationRange) },
		{ "HarvestPreparationTime", INI::parseReal, nullptr, offsetof(CC3SupplyTruckAIUpdateModuleData, m_harvestPreparationTime) },
		{ "HarvestActionTime", INI::parseReal, nullptr, offsetof(CC3SupplyTruckAIUpdateModuleData, m_harvestActionTime) },
		{ "HarvestsFromRearEnd", INI::parseBool, nullptr, offsetof(CC3SupplyTruckAIUpdateModuleData, m_harvestsFromRearEnd) },
		{ "CanPathThroughUnitsWhileHarvesting", INI::parseBool, nullptr, offsetof(CC3SupplyTruckAIUpdateModuleData, m_canPathThroughUnitsWhileHarvesting) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3SupplyTruckAIUpdate::CC3SupplyTruckAIUpdate( Thing *thing, const ModuleData *moduleData ) : CC3AIUpdateInterface( thing, moduleData ),
	m_supply(SUPPLY_BUSY), m_forceWanting(FALSE), m_forceBusy(FALSE), m_preferredDock(INVALID_ID), m_preferredField(INVALID_ID),
	m_lastField(INVALID_ID), m_unloadMoney(0), m_unloadPerBox(0), m_harvest(HARVEST_NONE), m_crystal(INVALID_ID), m_inRange(FALSE),
	m_start(0), m_end(0), m_toTake(0), m_taken(0), m_part(0.0f), m_pathedThroughUnits(FALSE), m_ownOrder(FALSE)
{
	m_goal.zero();
}

//-------------------------------------------------------------------------------------------------
CC3SupplyTruckAIUpdate::~CC3SupplyTruckAIUpdate()
{
	// (its crystal is anyone's again)
	if (m_harvest == HARVEST_WORK && TheGameLogic != nullptr)
		if (CC3TiberiumCrystalBehavior *c = CC3TiberiumCrystalBehavior::of(TheGameLogic->findObjectByID(m_crystal)))
			c->letGo();
}

//-------------------------------------------------------------------------------------------------
CC3SupplyTruckAIUpdate *CC3SupplyTruckAIUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("CC3SupplyTruckAIUpdate");
	AIUpdateInterface *ai = obj ? const_cast<Object *>(obj)->getAI() : nullptr;
	return ai != nullptr && ai->getModuleNameKey() == key ? static_cast<CC3SupplyTruckAIUpdate *>(ai) : nullptr;
}

//-------------------------------------------------------------------------------------------------
// its load
//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::showBoxes() const
{
	if (Drawable *draw = getObject()->getDrawable())
		draw->updateDrawableSupplyStatus(getMaxBoxes(), getNumberBoxes());
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::gainBoxes( Int count, UnsignedInt value )
{
	count = std::min(count, getMaxBoxes() - getNumberBoxes());
	if (count <= 0)
		return;
	m_boxes.insert(m_boxes.end(), (size_t)count, value);
	showBoxes();
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3SupplyTruckAIUpdate::takeBox()
{
	if (m_boxes.empty())
		return 0;
	const UnsignedInt value = m_boxes.back();
	m_boxes.pop_back();
	showBoxes();
	return value;
}

//-------------------------------------------------------------------------------------------------
Bool CC3SupplyTruckAIUpdate::loseOneBox()
{
	if (m_boxes.empty())
		return FALSE;
	takeBox();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool CC3SupplyTruckAIUpdate::gainOneBox( Int )
{
	if (getNumberBoxes() >= getMaxBoxes())
		return FALSE;
	gainBoxes(1, 0);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::addCargoValue( Int value )
{
	if (!m_boxes.empty())
		m_boxes.back() += (UnsignedInt)value;
}

//-------------------------------------------------------------------------------------------------
Int CC3SupplyTruckAIUpdate::takeCargoValue()
{
	const Int value = getCargoValue();
	std::fill(m_boxes.begin(), m_boxes.end(), 0u);
	return value;
}

//-------------------------------------------------------------------------------------------------
Int CC3SupplyTruckAIUpdate::getCargoValue() const
{
	Int value = 0;
	for (const UnsignedInt v : m_boxes)
		value += (Int)v;
	return value;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt CC3SupplyTruckAIUpdate::getActionDelayForDock( Object *dock )
{
	return CC3SupplyCenterDockUpdate::of(dock) != nullptr ? wholeFrames(getCC3SupplyTruckAIUpdateModuleData()->m_supplyCenterActionDelay) : 0;
}

//-------------------------------------------------------------------------------------------------
// orders
//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::aiDoCommand( const AICommandParms *parms )
{
	if (!m_ownOrder)
		endHarvest();
	CC3AIUpdateInterface::aiDoCommand(parms);
}

//-------------------------------------------------------------------------------------------------
/** (632BCE) stopped by the player: no work of its own */
//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::privateIdle( CommandSourceType cmdSource )
{
	if (cmdSource == CMD_FROM_PLAYER)
		setForceBusyState(TRUE);
	CC3AIUpdateInterface::privateIdle(cmdSource);
}

//-------------------------------------------------------------------------------------------------
/** (5FF573) to a refinery; (5FF5E5) a crystal: to harvest it */
//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::privateDock( Object *obj, CommandSourceType cmdSource )
{
	if (CC3TiberiumCrystalBehavior::of(obj) != nullptr)
	{
		m_lastField = obj->getProducerID();
		if (cmdSource == CMD_FROM_PLAYER)
			m_preferredField = m_lastField;
		startHarvest(obj);
		return;
	}
	CC3AIUpdateInterface::privateDock(obj, cmdSource);
	if (cmdSource == CMD_FROM_PLAYER && obj != nullptr)
		m_preferredDock = obj->getID();
}

//-------------------------------------------------------------------------------------------------
// its supply states
//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::enterSupply( Supply state )
{
	m_supply = state;
	switch (state)
	{
	case SUPPLY_IDLE:
		if (getLastCommandSource() != CMD_FROM_PLAYER)
			m_supply = SUPPLY_WANTING;
		break;
	case SUPPLY_BUSY:
		m_forceBusy = FALSE;
		break;
	case SUPPLY_DOCKING:
	case SUPPLY_HARVESTING:
		m_forceWanting = FALSE;
		break;
	default:
		break;
	}
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::updateSupply()
{
	const Bool harvests = m_harvest != HARVEST_NONE;
	const Bool docks = !harvests && getAIStateType() == AI_DOCK;
	const Bool idle = !harvests && !docks && isIdle();
	const Bool other = !harvests && !docks && !idle;
	switch (m_supply)
	{
	case SUPPLY_IDLE:
		if (m_forceBusy)
			enterSupply(SUPPLY_BUSY);
		else if (m_forceWanting)
			enterSupply(SUPPLY_WANTING);
		else if (docks)
			enterSupply(SUPPLY_DOCKING);
		else if (harvests)
			enterSupply(SUPPLY_HARVESTING);
		else if (other)
			enterSupply(SUPPLY_BUSY);
		break;
	case SUPPLY_BUSY:
		if (idle)
			enterSupply(SUPPLY_IDLE);
		else if (docks)
			enterSupply(SUPPLY_DOCKING);
		else if (harvests)
			enterSupply(SUPPLY_HARVESTING);
		break;
	case SUPPLY_WANTING:
		if (docks)
			enterSupply(SUPPLY_DOCKING);
		else if (harvests)
			enterSupply(SUPPLY_HARVESTING);
		else if (other || lookForWork())
			enterSupply(SUPPLY_BUSY);
		break;
	case SUPPLY_DOCKING:
	case SUPPLY_HARVESTING:
		if (m_forceBusy)
			enterSupply(SUPPLY_BUSY);
		else if (idle)
			enterSupply(SUPPLY_WANTING);
		else if (other)
			enterSupply(SUPPLY_BUSY);
		break;
	}
}

//-------------------------------------------------------------------------------------------------
Bool CC3SupplyTruckAIUpdate::lookForWork()
{
	Object *to = nullptr;
	const CC3TiberiumFieldBehavior *last = CC3TiberiumFieldBehavior::of(TheGameLogic->findObjectByID(m_lastField));
	if (( getNumberBoxes() > 0 && last != nullptr && !last->hasCrystals() ) || getNumberBoxes() >= getMaxBoxes())
		to = findRefinery();
	if (to == nullptr && getNumberBoxes() < getMaxBoxes())
		to = findCrystal();
	if (to == nullptr)
		return FALSE;
	aiDock(to, CMD_FROM_AI);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (496BF1) as ActionManager::canTransferSuppliesAt, but with nothing on it
static Bool mayDockEmpty( const Object *me, const Object *refinery )
{
	return !refinery->isEffectivelyDead() && !me->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
		!refinery->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) && !refinery->testStatus(OBJECT_STATUS_SOLD) &&
		refinery->getControllingPlayer() == me->getControllingPlayer();
}

//-------------------------------------------------------------------------------------------------
/** (49F69C, 49AEDA) the one the player sent it to, else the
	* one it costs least: twice the time to drive there, and the line at it */
//-------------------------------------------------------------------------------------------------
Object *CC3SupplyTruckAIUpdate::findRefinery( Bool empty ) const
{
	Object *me = const_cast<Object *>(getObject());
	Player *player = me->getControllingPlayer();
	const ResourceGatheringManager *manager = player ? player->getResourceGatheringManager() : nullptr;
	if (manager == nullptr)
		return nullptr;
	auto cost = [&]( Object *refinery ) -> Real
	{
		const CC3SupplyCenterDockUpdate *dock = CC3SupplyCenterDockUpdate::of(refinery);
		if (dock == nullptr || !( empty && getNumberBoxes() == 0 ? mayDockEmpty(me, refinery) :
		    TheActionManager->canTransferSuppliesAt(me, refinery) ) || !dock->isClearToApproach(me))
			return FLT_MAX;
		Real way = 2.0f * sqrtf(ThePartitionManager->getDistanceSquared(me, refinery, FROM_CENTER_3D));
		const Real speed = hasCurLocomotor() ? getCurLocomotorSpeed() : 0.0f;
		if (speed != 0.0f)
			way /= speed;
		return way + dock->getLineCost();
	};
	Object *preferred = TheGameLogic->findObjectByID(m_preferredDock);
	if (preferred != nullptr && cost(preferred) != FLT_MAX)
		return preferred;
	Object *best = nullptr;
	Real least = FLT_MAX;
	for (const ObjectID id : manager->getSupplyCenters())
		if (Object *refinery = TheGameLogic->findObjectByID(id))
		{
			const Real c = cost(refinery);
			if (c < least)
			{
				least = c;
				best = refinery;
			}
		}
	return best;
}

//-------------------------------------------------------------------------------------------------
/** (4A5491) in the field the player sent it to while that has crystals, else in the nearest that has: the crystal nearest to
	* it, or, if it cannot drive there, any of the field's */
//-------------------------------------------------------------------------------------------------
Object *CC3SupplyTruckAIUpdate::findCrystal()
{
	Object *me = getObject();
	const CC3TiberiumFieldBehavior *field = CC3TiberiumFieldBehavior::of(TheGameLogic->findObjectByID(m_preferredField));
	if (field != nullptr && !field->hasCrystals())
		field = nullptr;
	if (field == nullptr)
	{
		Real nearest = 9999.0f;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const CC3TiberiumFieldBehavior *f = o->isEffectivelyDead() ? nullptr : CC3TiberiumFieldBehavior::of(o);
			if (f == nullptr || !f->hasCrystals())
				continue;
			const Real dist = distance2D(*o->getPosition(), *me->getPosition());
			if (dist < nearest)
			{
				nearest = dist;
				field = f;
			}
		}
	}
	if (field == nullptr)
		return nullptr;
	auto reachable = [&]( const Object *crystal )
	{
		return crystal != nullptr && TheAI->pathfinder()->clientSafeQuickDoesPathExist(getPathfindLocoProps(), me->getPosition(), crystal->getPosition());
	};
	Object *crystal = field->findCrystal(*me->getPosition());
	if (crystal == nullptr)
		return nullptr;
	if (reachable(crystal))
		return crystal;
	crystal = field->anyCrystal();
	return reachable(crystal) ? crystal : nullptr;
}

//-------------------------------------------------------------------------------------------------
// harvesting
//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::startHarvest( Object *crystal )
{
	endHarvest();
	m_pathedThroughUnits = canPathThroughUnits();
	if (getCC3SupplyTruckAIUpdateModuleData()->m_canPathThroughUnitsWhileHarvesting)
		setCanPathThroughUnits(TRUE);
	m_harvest = HARVEST_APPROACH;
	m_crystal = crystal->getID();
	m_goal = *crystal->getPosition();
	m_inRange = FALSE;
	m_ownOrder = TRUE;
	RA3Orders::aiMoveToPosition(this, RA3Orders::ORIGIN_TRANSPORT, &m_goal, CMD_FROM_AI);
	m_ownOrder = FALSE;
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::endHarvest()
{
	if (m_harvest == HARVEST_NONE)
		return;
	if (harvestAnimOn())
		getObject()->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_HARVEST_PREPARATION, MODELCONDITION_HARVEST_ACTION));
	if (m_harvest == HARVEST_WORK)
	{
		RA3WeaponStatuses::set(getObject(), "HARVESTING", FALSE);
		if (CC3TiberiumCrystalBehavior *c = CC3TiberiumCrystalBehavior::of(TheGameLogic->findObjectByID(m_crystal)))
			c->letGo();
	}
	m_harvest = HARVEST_NONE;
	m_crystal = INVALID_ID;
	setCanPathThroughUnits(m_pathedThroughUnits);
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::enterPrepare()
{
	m_ownOrder = TRUE;
	RA3Orders::aiIdle(this, RA3Orders::ORIGIN_TRANSPORT, CMD_FROM_AI);
	m_ownOrder = FALSE;
	m_harvest = HARVEST_PREPARE;
	m_end = TheGameLogic->getFrame() + wholeFrames(getCC3SupplyTruckAIUpdateModuleData()->m_harvestPreparationTime);
}

//-------------------------------------------------------------------------------------------------
/** FALSE: another holds the crystal */
//-------------------------------------------------------------------------------------------------
Bool CC3SupplyTruckAIUpdate::enterWork()
{
	CC3TiberiumCrystalBehavior *crystal = CC3TiberiumCrystalBehavior::of(TheGameLogic->findObjectByID(m_crystal));
	if (crystal == nullptr || crystal->isHeld())
		return FALSE;
	crystal->hold(getObject()->getID());
	m_harvest = HARVEST_WORK;
	m_start = TheGameLogic->getFrame();
	m_end = m_start + wholeFrames(getCC3SupplyTruckAIUpdateModuleData()->m_harvestActionTime);
	m_toTake = std::min((Int)crystal->getBoxes(), getMaxBoxes() - getNumberBoxes());
	m_taken = 0;
	m_part = 0.0f;
	RA3WeaponStatuses::set(getObject(), "HARVESTING", TRUE);
	// (588495 out of the one, 5884C5 into the other)
	if (harvestAnimOn())
		getObject()->clearAndSetModelConditionState(MODELCONDITION_HARVEST_PREPARATION, MODELCONDITION_HARVEST_ACTION);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::updateHarvest()
{
	const CC3SupplyTruckAIUpdateModuleData *d = getCC3SupplyTruckAIUpdateModuleData();
	Object *me = getObject();
	const Coord3D pos = *me->getPosition();
	const UnsignedInt now = TheGameLogic->getFrame();
	Object *obj = TheGameLogic->findObjectByID(m_crystal);
	CC3TiberiumCrystalBehavior *crystal = obj != nullptr && !obj->isEffectivelyDead() ? CC3TiberiumCrystalBehavior::of(obj) : nullptr;
	if (crystal == nullptr)
	{
		if (m_harvest == HARVEST_PREPARE)
			m_forceWanting = TRUE;
		endHarvest();
		return;
	}
	switch (m_harvest)
	{
	case HARVEST_APPROACH:
		if (crystal->isHeld())
		{
			endHarvest();
			return;
		}
		if (!m_inRange && distance2D(m_goal, pos) <= d->m_harvestActivationRange)
		{
			m_inRange = TRUE;
			if (!d->m_harvestsFromRearEnd)
			{
				enterPrepare();
				return;
			}
			// on past it, as far as the range, to have it behind
			const Real dist = distance2D(m_goal, pos);
			Coord3D past = m_goal;
			if (dist > 0.0f)
			{
				past.x += ( m_goal.x - pos.x ) / dist * d->m_harvestActivationRange;
				past.y += ( m_goal.y - pos.y ) / dist * d->m_harvestActivationRange;
			}
			FindPositionOptions options;
			options.maxRadius = d->m_harvestActivationRange * 1.5f;
			// (58DC5B: what is harvested and its field are no obstacles)
			if (switchedOff( GGC_LOGIC_ENV("GGC_CC3_HARVEST_REAR_OLD") ))
				options.ignoreObject = me;
			else
			{
				options.flags = FPF_IGNORE_TIBERIUM;
				options.relationshipObject = me;
			}
			ThePartitionManager->findPositionAround(&past, &options, &past);
			m_goal = past;
			m_ownOrder = TRUE;
			RA3Orders::aiMoveToPosition(this, RA3Orders::ORIGIN_TRANSPORT, &m_goal, CMD_FROM_AI);
			m_ownOrder = FALSE;
			return;
		}
		if (isIdle())
		{
			if (m_inRange)
				enterPrepare();
			else
				endHarvest();
		}
		return;
	case HARVEST_PREPARE:
	{
		if (harvestAnimOn())
			me->setModelConditionState(MODELCONDITION_HARVEST_PREPARATION);
		Bool turns = FALSE;
		Real dx = obj->getPosition()->x - pos.x, dy = obj->getPosition()->y - pos.y;
		if (dx * dx + dy * dy >= 4.0f)
		{
			if (d->m_harvestsFromRearEnd)
			{
				dx = -dx;
				dy = -dy;
			}
			const Real angle = DETMATH_atan2f(dy, dx);
			if (fabs(stdAngleDiff(angle, me->getOrientation())) > FACES_CRYSTAL)
			{
				setLocomotorGoalOrientation(angle);
				turns = TRUE;
			}
		}
		if (now >= m_end && !turns && !enterWork())
			endHarvest();
		return;
	}
	case HARVEST_WORK:
		if (m_end < now)
		{
			const Int rest = m_toTake - m_taken;
			if (rest > 0)
			{
				gainBoxes(rest, crystal->getValuePerBox());
				crystal->takeBoxes((UnsignedInt)rest);
			}
			endHarvest();
			return;
		}
		m_part += (Real)m_toTake / (Real)( m_end - m_start );
		if (m_part >= 1.0f)
		{
			const Int some = (Int)m_part;
			gainBoxes(some, crystal->getValuePerBox());
			m_taken += some;
			m_part -= (Real)some;
			crystal->takeBoxes((UnsignedInt)some);
		}
		return;
	default:
		return;
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3SupplyTruckAIUpdate::update()
{
	if (!getObject()->isEffectivelyDead())
	{
		if (m_harvest != HARVEST_NONE)
			updateHarvest();
		updateSupply();
	}
	CC3AIUpdateInterface::update();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::crc( Xfer *xfer )
{
	CC3AIUpdateInterface::crc( xfer );
	Int boxes = getNumberBoxes();
	xfer->xferInt( &boxes );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CC3AIUpdateInterface::xfer( xfer );
	UnsignedInt count = (UnsignedInt)m_boxes.size();
	xfer->xferUnsignedInt( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_boxes.resize(count);
	for (UnsignedInt &v : m_boxes)
		xfer->xferUnsignedInt( &v );
	xfer->xferUser( &m_supply, sizeof(m_supply) );
	xfer->xferBool( &m_forceWanting );
	xfer->xferBool( &m_forceBusy );
	xfer->xferObjectID( &m_preferredDock );
	xfer->xferObjectID( &m_preferredField );
	xfer->xferObjectID( &m_lastField );
	xfer->xferUnsignedInt( &m_unloadMoney );
	xfer->xferUnsignedInt( &m_unloadPerBox );
	xfer->xferUser( &m_harvest, sizeof(m_harvest) );
	xfer->xferObjectID( &m_crystal );
	xfer->xferCoord3D( &m_goal );
	xfer->xferBool( &m_inRange );
	xfer->xferUnsignedInt( &m_start );
	xfer->xferUnsignedInt( &m_end );
	xfer->xferInt( &m_toTake );
	xfer->xferInt( &m_taken );
	xfer->xferReal( &m_part );
	xfer->xferBool( &m_pathedThroughUnits );
}

//-------------------------------------------------------------------------------------------------
void CC3SupplyTruckAIUpdate::loadPostProcess()
{
	CC3AIUpdateInterface::loadPostProcess();
}
