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
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (rules 4, Phase 1B-1 QUEUEDOCK_BONES: 0x74CA20 setTimedCondition)
#include "GameLogic/GameLogic.h"	// (rules 4, E234 12-12, P1 REFINE_STEP: the frame in the log)
#include <stdio.h>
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
	// (E260 12-14, the 51st round's: R51-57 = R51E-51, the turntable's turn is 734FC0(the refinery, its data +48 model state, D) at the
	// enter 74CA20, timed and not lengthened, the crane's byte flipped at its end (6D5160), E1: our turn of the delay's frames is the same,
	// a disable putting off the payment only; E234-TURN made final)
	const UnsignedInt delay = ( docker && docker->getAI() && docker->getAI()->getSupplyTruckAIInterface() )
		? docker->getAI()->getSupplyTruckAIInterface()->getActionDelayForDock( getObject() ) : 0;
	if( hasRA3TurnTable() && docker && delay > 0 )
		ra3StartTurn( docker, delay );
	const DockUpdateModuleData *md = getSupplyCenterDockUpdateModuleData();
	const char *qdOld = GGC_LOGIC_ENV("GGC_RA3_QUEUEDOCK_BONES_OLD");
	if( md->m_ra3QueueDock && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !( qdOld != nullptr && qdOld[0] == '1' ) )
	{
		if( md->m_ra3DockingCondition != MODELCONDITION_INVALID && delay > 0 )
			RA3WeaponStatuses::setTimedCondition( getObject(), md->m_ra3DockingCondition, TheGameLogic->getFrame() + delay );
	}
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
	// (rules 4, E234 12-12, P1 REFINE_NOFOLD: R50C-1 / R50C-3) none on a Red Alert 3 miner's load (below); GGC_RA3_REFINE_NOFOLD_OLD=1: as here
	if( SupplyCenterDockUpdate::ra3RefineNoFoldOn() )
		return load;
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

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E234 12-12, the third cycle's P1 "the miner's unload": R50-51 = R50C-1..4 (claude_docs/r50_result_C.md 1); 7F3AD0 /
	* 800EC0 / 8493A0, E1 + E2; t24 / t50a, E3: each unload 30 frames of 8 and the last frame's 8 + 10, an empty mine's 60 as 7 x 8 + 4,
	* then nothing) a Red Alert 3 miner's load paid frame by frame at the refinery (RA3DockActionState's refineStep, RA3FsmTable.cpp):
	* GGC_RA3_REFINE_STEP_OLD=1 (and rules 2 / 3): at once in action(), as before. Not folded by the refinery's PRODUCTION modifier (the
	* original's miner is an AIUpdate: its +0x1C4 is 8805C0 `xor eax,eax; ret`, so 755490 pays it nothing and its 6EE260 fold is on no
	* Red Alert 3 object's way; 7F3AD0 calls no fold, E2 + E1; E91's R42B-14 was our mistake): GGC_RA3_REFINE_NOFOLD_OLD=1: folded as
	* before (ra3IncomeScaled). GGC_RA3_REFINE_LOG=1: [ra3refine] lines (prints only) */
// ------------------------------------------------------------------------------------------------
/*static*/ Bool SupplyCenterDockUpdate::ra3RefineStepOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_REFINE_STEP_OLD");
	return Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}
/*static*/ Bool SupplyCenterDockUpdate::ra3RefineNoFoldOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_REFINE_NOFOLD_OLD");
	return Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}
/*static*/ Bool SupplyCenterDockUpdate::ra3RefineLog()
{
	static const Bool log = getenv( "GGC_RA3_REFINE_LOG" ) != nullptr && getenv( "GGC_RA3_REFINE_LOG" )[0] == '1';
	return log;
}
/// OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 REFINE_CARRYING) a game of rules 4 with GGC_RA3_REFINE_CARRYING_OLD unset
static Bool ra3RefineCarryingOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_REFINE_CARRYING_OLD");
	return Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}

// ------------------------------------------------------------------------------------------------
/** (GGC_RA3_REFINE_NOFOLD_OLD=1 with the steps) the load's worth folded by this refinery's PRODUCTION once, as the unload starts (the
	* HEAD folds the whole load at its end; paid out step by step after this, a trip's total is the HEAD's) */
// ------------------------------------------------------------------------------------------------
void SupplyCenterDockUpdate::ra3FoldLoad( Object *docker )
{
	AIUpdateInterface *ai = docker ? docker->getAI() : nullptr;
	SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	if( truck == nullptr )
		return;
	const Int load = truck->ra3Cargo();
	const Int folded = ra3IncomeScaled( getObject(), load );
	if( folded != load )
	{
		truck->ra3TakeCargo();
		truck->ra3AddCargo( folded );
	}
}

// ------------------------------------------------------------------------------------------------
/** (7F3AD0 -> 74BEA0 -> 84CA30 / 8493A0, E1 + E2) that much of the load's worth (ours one record, the ore mine's worth: the data's
	* CashMultiplier 1, so units = money) taken, fewer when less is left; units < 0: all that is left, and its box with it (6E39B0 /
	* 74BE80 at the end; the HEAD's action() drops the box with the load). Paid now: the amount x the player's harvester rate (the HEAD's
	* (1 + the protocols' bonus) x the skirmish AI's cheat) with the fraction the money kept from before (Money::ra3Whole: 8493A0's +16,
	* floor, the rest kept for the next), a deposit with its sound (8493A0's a9 = 1: one each), the score, and ResourceSettings share-out
	* to allied ShareResources players (841590, category 2 HARVESTER). The rate's parts (E234-RATE; E259 12-14: round 51 made them the original's, R51-57 = R51E-44,
	* 841250-84131E, E2: type 2 = (1 + 83EFD0's sum of the protocols, below 0 taken as 0) x the skirmish AI's table 886010, multiplied, as
	* ours). (E259, REFINE_CARRYING: R51E-48, 71C8D0 E1) the step that empties the load drops its boxes then (CARRYING off) */
// ------------------------------------------------------------------------------------------------
void SupplyCenterDockUpdate::ra3PayStep( Object *docker, Int units )
{
	AIUpdateInterface *ai = docker ? docker->getAI() : nullptr;
	SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr;
	Player *owner = getObject()->getControllingPlayer();
	if( truck == nullptr || owner == nullptr || owner->getMoney() == nullptr )
		return;
	const Bool rest = units < 0;
	const Int taken = truck->ra3TakeCargoUpTo( rest ? truck->ra3Cargo() : units );
	if( rest )
		while( truck->loseOneBox() )
			;
	// OpenCNC (rules 4, E259 12-14, the fourth cycle's no. 9 REFINE_CARRYING: R51-57 = R51E-48, 71C8D0 (mine39 / ref51), E1: each unloading
	// frame sets the miner's CARRYING (+0xB8 bit 0) by its load and clears it the frame the load reaches 0; 74BEA0 takes the record out at
	// 0) a step that leaves no load drops its boxes now (its look: CARRYING off), not at the unload's end (a last load of 60: its eighth
	// step, not the thirtieth). GGC_RA3_REFINE_CARRYING_OLD=1: at the end only (the rest's), as before. STAND-IN: 71C8D0's wake of the AI
	// (6FB510) and the four fullness states (407-410, the look) not made
	if( !rest && truck->ra3Cargo() == 0 && ra3RefineCarryingOn() )
	{
		Int dropped = 0;
		while( truck->loseOneBox() )
			++dropped;
		if( dropped > 0 && ra3RefineLog() )
			fprintf( stderr, "[ra3refine] f%u miner %u refinery %u: load 0, %d boxes dropped (CARRYING off)\n", TheGameLogic->getFrame(),
				(unsigned)docker->getID(), (unsigned)getObject()->getID(), dropped );
	}
	UnsignedInt paid = 0;
	if( taken > 0 )
	{
		const Real bonus = owner->getRA3ProductionBonus( 2 );
		const Real cheat = owner->getRA3IncomeMultiplier();
		paid = owner->getMoney()->ra3Whole( (Real)taken * ( 1.0f + bonus ) * cheat );
		if( paid > 0 )
		{
			const Money::RA3NoCheatScope ra3NoCheat;	// (rules 4, E259 12-14, AI_CHEAT_ALLINCOME) its rate has the AI's cheat already
			owner->getMoney()->depositRA3Category( paid, 2 );
			owner->getScoreKeeper()->addMoneyEarned( paid );
		}
	}
	if( ra3RefineLog() )
		fprintf( stderr, "[ra3refine] f%u miner %u refinery %u: paid %u for %d%s, load left %d, money %u\n", TheGameLogic->getFrame(),
			(unsigned)docker->getID(), (unsigned)getObject()->getID(), paid, taken, rest ? " (the rest)" : "", truck->ra3Cargo(),
			owner->getMoney()->countMoney() );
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
		// (rules 4, E234 12-12, P1 REFINE_NOFOLD: R50C-3) not under rules 4 now: ra3IncomeScaled gives the load back (GGC_RA3_REFINE_NOFOLD_OLD
		// =1: folded as above); with REFINE_STEP new a Red Alert 3 miner's load is paid before this (RA3DockActionState): none left here
		const Int ra3Load = ra3IncomeScaled( getObject(), ra3Cargo );
		value += bonus != 0.0f || cheat != 1.0f ? (UnsignedInt)floorf( ra3Load * (1.0f + bonus) * cheat ) : (UnsignedInt)ra3Load;
		if( ra3RefineLog() )
			fprintf( stderr, "[ra3refine] f%u miner %u refinery %u: the whole load %d (worth %d) paid at once, money before %u\n",
				TheGameLogic->getFrame(), (unsigned)docker->getID(), (unsigned)getObject()->getID(), ra3Cargo, ra3Load,
				ownerPlayer->getMoney()->countMoney() );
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
		const Money::RA3NoCheatScope ra3NoCheat;	// (rules 4, E259 12-14, AI_CHEAT_ALLINCOME) a harvest: its rate has the AI's cheat already
		ownerPlayerMoney->depositRA3Category(value, 2);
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
