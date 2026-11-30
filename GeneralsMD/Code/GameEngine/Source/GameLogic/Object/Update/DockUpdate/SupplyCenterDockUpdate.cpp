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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: SupplyCenterDockUpdate.h /////////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood Feb 2002
// Desc:   The action of this dock update is taking boxes and turning them into money for my ownerplayer
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/CC3Tiberium.h"
#include "GameLogic/Module/SupplyCenterDockUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/AIPathfind.h"	// (rules 4, E91 11-29: Pathfinder::ra3Rules4Game)
#include "GameLogic/Module/RA3AttributeModifierPool.h"	// (rules 4, E91 11-29, R42B-14: the refinery's PRODUCTION modifier)
#include "GameClient/Color.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/GameText.h"


// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
SupplyCenterDockUpdateModuleData::SupplyCenterDockUpdateModuleData()
{
	m_grantTemporaryStealthFrames = 0;
	m_cc3MinDockTime = 0;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/*static*/ void SupplyCenterDockUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{

	DockUpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "GrantTemporaryStealth",		INI::parseDurationUnsignedInt,  nullptr, offsetof( SupplyCenterDockUpdateModuleData, m_grantTemporaryStealthFrames ) },
		{ "CC3MinDockTime",		INI::parseDurationUnsignedInt,  nullptr, offsetof( SupplyCenterDockUpdateModuleData, m_cc3MinDockTime ) },
		{ nullptr, nullptr, nullptr, 0 }
	};

  p.add(dataFieldParse);

}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
SupplyCenterDockUpdate::SupplyCenterDockUpdate( Thing *thing, const ModuleData* moduleData ) : DockUpdate( thing, moduleData )
{
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
SupplyCenterDockUpdate::~SupplyCenterDockUpdate()
{
}

// TheSuperHackers @bugfix arcticdolphin 12/03/2026 Scale supply bonus proportionally to delivered boxes.
static UnsignedInt getUpgradedSupplyBoostValue( SupplyTruckAIInterface* supplyTruckAI )
{
#if RETAIL_COMPATIBLE_CRC
	return supplyTruckAI->getUpgradedSupplyBoost();
#else
	const Int maxBoxes = supplyTruckAI->getMaxBoxes();
	if (maxBoxes > 0)
	{
		const Int upgradedSupplyBoost = supplyTruckAI->getUpgradedSupplyBoost();
		const Int deliveredBoxes = supplyTruckAI->getNumberBoxes();
		return (upgradedSupplyBoost * deliveredBoxes) / maxBoxes;
	}
	return 0;
#endif
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, the miner module): a refinery's turntable turns the miner on it about while it is unloaded
	* (its delay at the dock: the miner's DeliveryTime; the refinery shows DOCKING_ACTIVE meanwhile, its crane's unload) */
// ------------------------------------------------------------------------------------------------
void SupplyCenterDockUpdate::onDockReached( Object* docker )
{
	DockUpdate::onDockReached( docker );
	if( hasRA3TurnTable() && docker && docker->getAI() && docker->getAI()->getSupplyTruckAIInterface() )
		ra3StartTurn( docker, docker->getAI()->getSupplyTruckAIInterface()->getActionDelayForDock( getObject() ) );
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E91 11-29, R42B-14; 755490 -> 6EE260, E1: the boxes' value v taken, (int)(float)(ValueMultiplier x (double)(v
	* x the refinery's 4DAA10(13) fold))) a refinery with a PRODUCTION attribute modifier (the Cryo beam's 0.8 .. 0.0001) takes that
	* much less for a load. STAND-IN: ValueMultiplier (data +28: the XSD's default 1.0, no object writes it) 1.0; the fold as our
	* pool folds them (4DAA10; E92 11-30, AM-1; GGC_RA3_ATTRMOD_FOLD_OLD=1: the product, the STAND-IN before); the load paid at
	* once as before (755490 pays it out over the unload). TerrainResourceBehavior
	* (74CF10: no Red Alert 3 object has one) and SlaughterHordeContain (7D37F0: we have not made it) have no reader here.
	* GGC_RA3_ATTRMOD_INCOME_OLD=1: as before */
// ------------------------------------------------------------------------------------------------
static Int ra3IncomeScaled( const Object *refinery, Int load )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ATTRMOD_INCOME_OLD");
	if( load <= 0 || !Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) )
		return load;
	const RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of( refinery );
	if( pool == nullptr || !pool->has( RA3AttributeModifierPool::PRODUCTION ) )
		return load;
	const double scaled = (double)load * (double)pool->multiplier( RA3AttributeModifierPool::PRODUCTION );
	const Real valueMultiplier = 1.0f;
	return (Int)(Real)( (double)valueMultiplier * scaled );
}
Bool SupplyCenterDockUpdate::action( Object* docker, Object *drone )
{
	const SupplyCenterDockUpdateModuleData *data = getSupplyCenterDockUpdateModuleData();
	SupplyTruckAIInterface* supplyTruckAI = nullptr;
	if( docker->getAIUpdateInterface() == nullptr )
		return FALSE;

	// OpenCNC (Red Alert 3, the miner module): turned about and unloaded: the refinery's crane back to rest, the miner
	// no longer docked (it drives out)
	if( hasRA3TurnTable() )
	{
		ra3FinishTurn();
		getObject()->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
		docker->clearModelConditionState( MODELCONDITION_DOCKING_ACTIVE );
	}

	supplyTruckAI = docker->getAIUpdateInterface()->getSupplyTruckAIInterface();

	DEBUG_ASSERTCRASH( supplyTruckAI != nullptr, ("Something Docking with a Supply Center must have a Supply-truck like AIUpdate") );
	if( supplyTruckAI == nullptr )
		return FALSE;

	UnsignedInt value = 0;

	value += getUpgradedSupplyBoostValue( supplyTruckAI );

	Player *ownerPlayer = getObject()->getControllingPlayer();
	// OpenCNC (Red Alert 3, R6.1): a miner's load is worth what its ore mine gave
	const Int ra3Cargo = supplyTruckAI->ra3TakeCargo();
	if( ra3Cargo > 0 )
	{
		while( supplyTruckAI->loseOneBox() )
			;
		// (R6.7 (6)) more with the protocols' harvester bonus (Free Trade)
		const Real bonus = ownerPlayer->getRA3ProductionBonus( 2 );
		// (R8.2) and a skirmish AI's resource cheat
		const Real cheat = ownerPlayer->getRA3IncomeMultiplier();
		// (rules 4, E91 11-29, R42B-14) the load's value scaled by the refinery's PRODUCTION modifier first (ra3IncomeScaled;
		// GGC_RA3_ATTRMOD_INCOME_OLD=1: as it is)
		const Int ra3Load = ra3IncomeScaled( getObject(), ra3Cargo );
		value += bonus != 0.0f || cheat != 1.0f ? (UnsignedInt)floorf( ra3Load * (1.0f + bonus) * cheat ) : (UnsignedInt)ra3Load;
	}
	while( supplyTruckAI->loseOneBox() )
		value += ownerPlayer->getSupplyBoxValue();

	// OpenCNC (multi-game 1.4.1): a Command & Conquer 3 refinery: what fits in its player's storage buildings
	// (CC3DistributedMoney), the rest is lost
	if( value > 0 && CC3DistributedMoney::of( getObject() ) )
		value = CC3DistributedMoney::store( getObject(), value );

	if( value > 0)
	{
		Money *ownerPlayerMoney = ownerPlayer->getMoney();
		ownerPlayerMoney->deposit(value);
		ownerPlayer->getScoreKeeper()->addMoneyEarned(value);


		if( data->m_grantTemporaryStealthFrames > 0 )
		{
			StealthUpdate *stealth = docker->getStealth();
			//Only grant temporary stealth to the default stealth update. It's
			//possible that another type of stealth was granted... like the
			//GPS scrambler. We want that to take precedence.
			if( getObject()->testStatus( OBJECT_STATUS_STEALTHED ) )
			{
				if( !stealth )
				{
					DEBUG_CRASH( ("SupplyCenterDockUpdate::action() -- It shouldn't be possible for a unit to be OBJECT_STATUS_STEALTHED without a StealthUpdate module!") );
				}
				else if( stealth->isTemporaryGrant() || !docker->testStatus( OBJECT_STATUS_CAN_STEALTH ) )
				{
					stealth->receiveGrant( TRUE, data->m_grantTemporaryStealthFrames );
				}
			}
		}
	}

	// OpenCNC (Red Alert 3, test4): a Red Alert 3 refinery shows no floating "+250" (the original's f1406-1446)
	if (value > 0 && getObject()->isLogicallyVisible() && !hasRA3TurnTable())
	{
		// OY LOOK!  I AM USING LOCAL PLAYER.  Do not put anything other than TheInGameUI->addFloatingText in the block this controls!!!
		// Setup info for adding a floating text
		Coord3D pos;
		const Coord3D *dockerPos;
		UnicodeString moneys;
		moneys.format( TheGameText->fetch( "GUI:AddCash" ), value );
		dockerPos = docker->getPosition();
		pos.x = dockerPos->x;
		pos.y = dockerPos->y;
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);//dockerPos->z + docker->getGeometryInfo().getHeight();
		Color color = ownerPlayer->getPlayerColor() | GameMakeColor( 0, 0, 0, 230 );

		TheInGameUI->addFloatingText(moneys, &pos, color);
	}


	return FALSE;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
UpdateSleepTime SupplyCenterDockUpdate::update()
{
	//extend
	UpdateSleepTime result = DockUpdate::update();

#ifdef _DEBUG_ECONOMY
	static const NameKeyType key_SupplyCenterCreate = NAMEKEY("SupplyCenterCreate");
	SupplyCenterCreate* create = (SupplyCenterCreate*)getObject()->findCreateModule(key_SupplyCenterCreate);
	DEBUG_ASSERTCRASH( create && ! create->shouldDoOnBuildComplete(), ("A Supply center did not call onBuildComplete.") );
#endif

	return result;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SupplyCenterDockUpdate::crc( Xfer *xfer )
{

	// extend base class
	DockUpdate::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void SupplyCenterDockUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	DockUpdate::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SupplyCenterDockUpdate::loadPostProcess()
{

	// extend base class
	DockUpdate::loadPostProcess();

}
