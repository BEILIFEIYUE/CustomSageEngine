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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/RA3AIBuild.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/SageFsm.h"

namespace
{

enum
{
	RA3_EXIT_PRODUCTION = 7,
	RA3_DOCK_REFINERY = 14,
	RA3_DOCK_WITH_NODE = 105,
	RA3_LOCATE_NODE = 2000,
	RA3_LOCATE_REFINERY = 2001,
	RA3_NO_NODES = 2002,
	RA3_NO_REFINERIES = 2003,
};

SageMachine *minerLoopOf( const StateMachine *machine )
{
	const SageMachine *m = dynamic_cast<const SageMachine *>( machine );
	return m != nullptr && m->isNative( RA3_LOCATE_NODE ) ? const_cast<SageMachine *>( m ) : nullptr;
}

Bool loopIsNative( const StateMachine *machine )
{
	return minerLoopOf( machine ) != nullptr;
}

Bool minerExitOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_MINER_EXIT_OLD") && GGC_LOGIC_ENV("GGC_RA3_MINER_EXIT_OLD")[0] == '1';
	return old;
}

Bool minerAtWork( const StateMachine *machine )
{
	if ( machine == nullptr )
		return FALSE;
	switch ( machine->getCurrentStateID() )
	{
		case RA3_LOCATE_NODE:
		case RA3_DOCK_WITH_NODE:
		case RA3_LOCATE_REFINERY:
		case RA3_DOCK_REFINERY:
		case RA3_NO_NODES:
		case RA3_NO_REFINERIES:
			return TRUE;
	}
	return FALSE;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	CreateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "DeliveryCapacity", INI::parseInt, nullptr, offsetof( RA3OreMinerBehaviorModuleData, m_deliveryCapacity ) },
		{ "DeliveryTime", INI::parseDurationUnsignedInt, nullptr, offsetof( RA3OreMinerBehaviorModuleData, m_deliveryTime ) },
		{ "ForbiddenStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof( RA3OreMinerBehaviorModuleData, m_forbiddenStatus ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
RA3OreMinerBehavior::RA3OreMinerBehavior( Thing *thing, const ModuleData *moduleData )
	: CreateModule( thing, moduleData )
{
	RA3ObjectExtension::make( getObject() ).m_oreMiner = this;
	// (80FD40, E1) its machine starts in 2000 and comes back there from 7: nothing sends a new miner to work, and an order it has got before its
	// first update stays. GGC_RA3_MINER_BORN_OLD=1: it is sent at its first update that is not in 7, whatever it does, as before
	m_forcePending = !RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_MINER_BORN_OLD") );
	if ( GGC_LOGIC_ENV("GGC_RA3_MINER_OLD") && GGC_LOGIC_ENV("GGC_RA3_MINER_OLD")[0] == '1' )
	{
		m_forcePending = TRUE;
		m_legacyStateMachine = newInstance( SupplyTruckStateMachine )( getObject() );
		m_legacyStateMachine->initDefaultState();
	}
}

//-------------------------------------------------------------------------------------------------
RA3OreMinerBehavior::~RA3OreMinerBehavior()
{
	if ( RA3ObjectExtension *x = RA3ObjectExtension::get( getObject() ) )
		if ( x->m_oreMiner == this )
			x->m_oreMiner = nullptr;
	if ( m_legacyStateMachine != nullptr )
		deleteInstance( m_legacyStateMachine );
}

//-------------------------------------------------------------------------------------------------
/** (79D530, E1) its object keeps it, +924 */
RA3OreMinerBehavior *RA3OreMinerBehavior::of( Object *obj )
{
	const RA3ObjectExtension *x = RA3ObjectExtension::get( obj );
	return x != nullptr ? x->m_oreMiner : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3OreMinerBehavior *RA3OreMinerBehavior::of( const Object *obj )
{
	const RA3ObjectExtension *x = RA3ObjectExtension::get( obj );
	return x != nullptr ? x->m_oreMiner : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehavior::onCreate()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3OreMinerBehavior::isOld()
{
	return RA3QueueDockBehavior::isOld();
}

//-------------------------------------------------------------------------------------------------
/** (7622B0, E1) */
void RA3OreMinerBehavior::beginLoad( Real worth )
{
	const Load load = { 0, worth };
	m_loads.push_back( load );
}

//-------------------------------------------------------------------------------------------------
Int RA3OreMinerBehavior::getLoad() const
{
	UnsignedInt sum = 0;
	for ( const Load &l : m_loads )
		sum += l.units;
	return (Int)sum;
}

//-------------------------------------------------------------------------------------------------
/** (71C890 / 723E30's end, E1) over its DeliveryCapacity: the last load gives way */
void RA3OreMinerBehavior::trimLastLoad()
{
	const UnsignedInt most = (UnsignedInt)getDeliveryCapacity();
	const UnsignedInt sum = (UnsignedInt)getLoad();
	if ( !m_loads.empty() && sum > most )
		m_loads.back().units += most - sum;
}

//-------------------------------------------------------------------------------------------------
/** (71C890, E1) */
void RA3OreMinerBehavior::addLoad( Int units )
{
	if ( m_loads.empty() )
		beginLoad( 1.0f );
	m_loads.back().units += units;
	trimLastLoad();
}

//-------------------------------------------------------------------------------------------------
/** (7043D0, E1) */
void RA3OreMinerBehavior::setLastLoad( Int units )
{
	if ( m_loads.empty() )
		return;
	m_loads.back().units = units;
	trimLastLoad();
}

//-------------------------------------------------------------------------------------------------
/** (74BEA0, E1) a load that is empty goes */
Real RA3OreMinerBehavior::unload( UnsignedInt units )
{
	Real worth = 0.0f;
	while ( units > 0 && !m_loads.empty() )
	{
		Load &first = m_loads.front();
		const UnsignedInt some = min( units, first.units );
		worth += (Real)some * first.worth;
		units -= some;
		first.units -= some;
		if ( first.units == 0 )
			m_loads.erase( m_loads.begin() );
	}
	return worth;
}

//-------------------------------------------------------------------------------------------------
/** (723E30, E1) only the last one: one it was called away from before stays */
Int RA3OreMinerBehavior::dumpLoad()
{
	const Int before = getLoad();
	if ( !m_loads.empty() )
		m_loads.back().units = 0;
	trimLastLoad();
	showLoad();
	return before - getLoad();
}

//-------------------------------------------------------------------------------------------------
/** (71C8D0 -> 5292B0, E1) the drawable by the load and its DeliveryCapacity (CARRYING and the four quarters: RA3DrawableExtension) */
void RA3OreMinerBehavior::showLoad()
{
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( getDeliveryCapacity(), getLoad() );
}

//-------------------------------------------------------------------------------------------------
/** GGC_RA3_QUEUE_DOCK_OLD=1. Else there are none to lose */
Bool RA3OreMinerBehavior::loseOneBox()
{
	if ( !isOld() || m_numberBoxes == 0 )
		return FALSE;
	--m_numberBoxes;
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( 1, m_numberBoxes );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** GGC_RA3_QUEUE_DOCK_OLD=1. Else whatever a mine gives is taken: how much fits is addLoad's */
Bool RA3OreMinerBehavior::gainOneBox( Int /*remainingStock*/ )
{
	if ( !isOld() )
		return TRUE;
	if ( m_numberBoxes >= 1 )
		return FALSE;
	++m_numberBoxes;
	if ( Drawable *draw = getObject()->getDrawable() )
		draw->updateDrawableSupplyStatus( 1, m_numberBoxes );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3OreMinerBehavior::isCurrentlyFerryingSupplies() const
{
	if ( m_suspended )
		return FALSE;
	const AIUpdateInterface *ai = getObject()->getAI();
	const StateMachine *sm = ai ? ai->getRootStateMachine() : nullptr;
	if ( loopIsNative( sm ) )
		return minerAtWork( sm );
	if ( m_legacyStateMachine != nullptr )
	{
		switch ( m_legacyStateMachine->getCurrentStateID() )
		{
			case ST_WANTING:
			case ST_DOCKING:
				return TRUE;
			default:
				return FALSE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (ResourceGatheringManager's: GGC_RA3_LOCATENODE_OLD and GGC_RA3_LOCATE_REFINERY_OLD only. The original's two: 812D10, 7EDD60)
Real RA3OreMinerBehavior::getWarehouseScanDistance() const
{
	const Real baseDist = 100000.0f;
	if ( getObject()->getControllingPlayer() && getObject()->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER )
		return 2.0f * baseDist;
	return baseDist;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3OreMinerBehavior::getActionDelayForDock( Object *dock )
{
	if ( RA3OreNodeBehavior *oreNode = dock ? RA3OreNodeBehavior::of( dock ) : nullptr )
	{
		if ( oreNode->hasRA3Crane() )
			return 1;
		if ( oreNode->getRA3ActionTime() > 0 )
			return oreNode->getRA3ActionTime();
		return 0;
	}
	if ( dock && RA3QueueDockBehavior::of( dock ) != nullptr )
		return getRA3OreMinerBehaviorModuleData()->m_deliveryTime;
	return 0;
}

//-------------------------------------------------------------------------------------------------
/// (7ED9D0 -> 6EA2A0, E1) any of its ForbiddenStatus. (Its RequiredStatus: no data has one)
Bool RA3OreMinerBehavior::isForbiddenNow() const
{
	for ( const AsciiString &s : getRA3OreMinerBehaviorModuleData()->m_forbiddenStatus )
		if ( RA3WeaponStatuses::isOn( getObject(), s.str() ) )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehavior::preAIUpdate( AIUpdateInterface *ai )
{
	const std::vector<AsciiString> &forbidden = getRA3OreMinerBehaviorModuleData()->m_forbiddenStatus;
	if ( forbidden.empty() )
		return;
	Bool blocked = FALSE;
	for ( const AsciiString &s : forbidden )
		if ( RA3WeaponStatuses::isOn( getObject(), s.str() ) )
			blocked = TRUE;
	const StateMachine *sm = ai->getRootStateMachine();
	const Bool noResume = RA3AIUpdateInterface::ra3OneSlotOn() && loopIsNative( sm );
	if ( blocked && !m_suspended )
	{
		const Bool working = isCurrentlyFerryingSupplies();
		m_resumeAfter = working || m_forcePending;
		m_suspended = TRUE;
		if ( working && !noResume )
			ai->aiIdle( CMD_FROM_AI );
	}
	else if ( !blocked && m_suspended )
	{
		m_suspended = FALSE;
		if ( m_resumeAfter && !noResume )
			m_forcePending = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3OreMinerBehavior::tickLegacyMachine( AIUpdateInterface *ai )
{
	if ( loopIsNative( ai->getRootStateMachine() ) || m_legacyStateMachine == nullptr )
		return UPDATE_SLEEP_NONE;
	const StateReturnType stRet = m_legacyStateMachine->updateStateMachine();
	return IS_STATE_SLEEP( stRet ) ? UPDATE_SLEEP( GET_STATE_SLEEP_FRAMES( stRet ) ) : UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehavior::postAIUpdate( AIUpdateInterface *ai )
{
	if ( SageMachine *loop = minerLoopOf( ai->getRootStateMachine() ) )
	{
		if ( m_forcePending && !m_suspended && !getObject()->isEffectivelyDead()
			&& ( loop->getCurrentStateID() != RA3_EXIT_PRODUCTION || minerExitOld() ) )
		{
			m_forcePending = FALSE;
			if ( !minerAtWork( loop ) )
				loop->enterGameState( RA3_LOCATE_NODE );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehavior::onAIDoCommandBefore( AIUpdateInterface *ai, Bool &wasInExitProduction )
{
	SageMachine *loop = RA3AIUpdateInterface::ra3ExitLeg1On() ? minerLoopOf( ai->getRootStateMachine() ) : nullptr;
	wasInExitProduction = loop != nullptr && loop->getCurrentStateID() == RA3_EXIT_PRODUCTION;
}

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehavior::onAIDoCommandAfter( AIUpdateInterface *ai, Bool wasInExitProduction )
{
	if ( wasInExitProduction && m_forcePending )
	{
		SageMachine *loop = minerLoopOf( ai->getRootStateMachine() );
		if ( loop != nullptr && loop->getCurrentStateID() != RA3_EXIT_PRODUCTION )
			m_forcePending = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehavior::onPrivateIdle( CommandSourceType cmdSource )
{
	if ( cmdSource == CMD_FROM_PLAYER )
		setForceBusyState( TRUE );
}

//-------------------------------------------------------------------------------------------------
Bool RA3OreMinerBehavior::onPrivateDock( AIUpdateInterface *ai, Object *dock, CommandSourceType cmdSource )
{
	SageMachine *loop = minerLoopOf( ai->getRootStateMachine() );
	Bool handled = FALSE;
	if ( loop && dock && getObject()->isMobile() && RA3OreNodeBehavior::of( dock ) != nullptr )
	{
		loop->clear();
		loop->setGoalObject( dock );
		ai->friend_setLastCommandSource( cmdSource );
		loop->enterGameState( RA3_DOCK_WITH_NODE );
		handled = TRUE;
	}
	if ( cmdSource == CMD_FROM_PLAYER && dock )
		m_preferredDock = dock->getID();
	return handled;
}

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehavior::crc( Xfer *xfer )
{
	CreateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** (762300) its loads; its place at a dock is the dock's
	* 1: as Zero Hour's supply truck
	* 2: and its loads */
void RA3OreMinerBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = isOld() ? 1 : RA3AIBuild::on() ? 3 : 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, 3 );
	CreateModule::xfer( xfer );
	Bool hasLegacy = ( m_legacyStateMachine != nullptr );
	xfer->xferBool( &hasLegacy );
	if ( hasLegacy )
	{
		if ( xfer->getXferMode() == XFER_LOAD && m_legacyStateMachine == nullptr )
		{
			m_legacyStateMachine = newInstance( SupplyTruckStateMachine )( getObject() );
			m_legacyStateMachine->initDefaultState();
		}
		if ( m_legacyStateMachine != nullptr )
			xfer->xferSnapshot( m_legacyStateMachine );
	}
	xfer->xferObjectID( &m_preferredDock );
	xfer->xferInt( &m_numberBoxes );
	xfer->xferBool( &m_forcePending );
	xfer->xferBool( &m_forcedBusyPending );
	xfer->xferInt( &m_cargo );
	xfer->xferBool( &m_suspended );
	xfer->xferBool( &m_resumeAfter );

	if ( version >= 2 )
	{
		UnsignedShort count = (UnsignedShort)m_loads.size();
		xfer->xferUnsignedShort( &count );
		m_loads.resize( count );
		for ( Load &l : m_loads )
		{
			xfer->xferUnsignedInt( &l.units );
			xfer->xferReal( &l.worth );
		}
	}
	else if ( xfer->getXferMode() == XFER_LOAD && !isOld() && m_cargo > 0 )
	{
		m_loads.clear();
		addLoad( m_cargo );
		m_cargo = 0;
	}
	if ( version >= 3 )
		xfer->xferObjectID( &m_lastDock );
}

//-------------------------------------------------------------------------------------------------
void RA3OreMinerBehavior::loadPostProcess()
{
	CreateModule::loadPostProcess();
}
