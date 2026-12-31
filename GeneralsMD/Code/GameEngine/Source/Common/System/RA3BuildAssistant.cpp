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

// RA3BuildAssistant.cpp -- see RA3BuildAssistant.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ScoreKeeper.h"
#include "Common/CC3BuildAssistant.h"
#include "Common/RA3BuildAssistant.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/ZHBuildAssistant.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/GameAudio.h"
#include "Common/ThingFactory.h"
#include "Common/Team.h"
#include "Common/TerrainTypes.h"
#include "Common/MapObject.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/TerrainVisual.h"
#include "GameLogic/AI.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/RA3Orders.h"
#include "WWMath/DetMath.h"

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own rules below; CSE_RA3_BUILD_RULES_OLD=1: Generals', as before
static Bool ownRulesOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_BUILD_RULES_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// 551B90's query: SELECTABLE and none of these four
static Bool isAskedToMove( const Object *obj )
{
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( obj->getTemplate() );
	if( !t.hasKindOf() )
		return TRUE;
	static const Int selectable = RA3GameObjectTemplate::kindOfBit( "SELECTABLE" );
	static const Int none[] = { RA3GameObjectTemplate::kindOfBit( "INERT" ), RA3GameObjectTemplate::kindOfBit( "MOVE_ONLY" ),
	                            RA3GameObjectTemplate::kindOfBit( "BASE_FOUNDATION" ), RA3GameObjectTemplate::kindOfBit( "WALK_ON_TOP_OF_WALL" ) };
	for( Int bit : none )
		if( bit >= 0 && t.hasKindOfBit( bit ) )
			return FALSE;
	return selectable < 0 || t.hasKindOfBit( selectable );
}

//-------------------------------------------------------------------------------------------------
static Bool isRuleOn( const char *old )
{
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

static Bool hasKind( const Object *obj, const char *kind )
{
	return RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), kind );
}

//-------------------------------------------------------------------------------------------------
Bool RA3BuildAssistant::ownOverlapOn()
{
	return isRuleOn( CSE_LOGIC_ENV("CSE_RA3_BUILD_OVERLAP_OLD") );
}

Bool RA3BuildAssistant::isUnitInTheWay( const Object *unit, Relationship rel )
{
	return rel == ENEMIES || ( rel == ALLIES && ( unit->isDisabled() || RA3WeaponStatuses::isOn( unit, "UNDER_FROZEN" ) ) );
}

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own steps in placing, making and selling (5535F0 with 4F6940, 551B90, 552920, 54C760, 54E400); CSE_RA3_BUILD_STEPS_OLD=1,
/// or one of the rules' own switches, Command & Conquer 3 and Kane's Wrath: RA3BuildAssistantOld.inl
static Bool ownStepsOn()
{
	return ownRulesOn() && isRuleOn( CSE_LOGIC_ENV("CSE_RA3_BUILD_STEPS_OLD") ) && RA3BuildAssistant::ownOverlapOn() &&
		isRuleOn( CSE_LOGIC_ENV("CSE_RA3_CLEAR_TOPPLE_OLD") ) && isRuleOn( CSE_LOGIC_ENV("CSE_RA3_MAKE_BUTTONS_OLD") ) &&
		isRuleOn( CSE_LOGIC_ENV("CSE_RA3_MAKE_DEAD_OLD") );
}

static Bool isKind( const ThingTemplate *what, const char *kind )
{
	return RA3GameObjectTemplate::isNamedKindOf( what, kind );
}

/// 6FDE10: on its place on an airfield, landing or taking off
static Bool isAtAirfield( const Object *obj )
{
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	return RA3WeaponStatuses::isOn( obj, "PARKED_AT_AIRFIELD" ) || RA3WeaponStatuses::isOn( obj, "LANDING_IN_PROGRESS" ) ||
		( jet != nullptr && jet->friend_isTakeoffOrLandingInProgress() );
}

/// 6D95E0: a miner at its ore node (state 105) or in a refinery (14)
static Bool isDocking( const AIUpdateInterface *ai )
{
	const StateID now = ai->getMachineStateID();
	return now == 105 || now == 14 || ai->getCurrentStateID() == (StateID)AI_DOCK;
}

//-------------------------------------------------------------------------------------------------
BuildAssistant *BuildAssistant::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
	{
		if (CC3BuildAssistant::freePlacementOn())
			return NEW CC3BuildAssistant;
		return NEW RA3BuildAssistant;
	}
	return NEW ZHBuildAssistant;
}

//-------------------------------------------------------------------------------------------------
static Bool placeDropPathOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PLACE_DROPPATH_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// 6FE6E0's filter, what is asked about its path
static Bool losesPath( const Object *obj )
{
	static const KindOfType NEVER[] = { KINDOF_INERT, KINDOF_WALK_ON_TOP_OF_WALL, KINDOF_IMMOBILE, KINDOF_ALWAYS_SELECTABLE, KINDOF_SHRUBBERY,
		KINDOF_CLEARED_BY_BUILD, KINDOF_HARVESTER };
	for( KindOfType kind : NEVER )
		if( obj->isKindOf( kind ) )
			return FALSE;
	return !obj->isEffectivelyDead() && !isKind( obj->getTemplate(), "MOVE_ONLY" ) && !isKind( obj->getTemplate(), "BASE_FOUNDATION" );
}

/// (moveObjectsForConstructionOld: by the template's own bounding radius)
void RA3BuildAssistant::beforeMovingObjects( const ThingTemplate *build, const Coord3D &pos ) const
{
	if( build != nullptr )
		dropPathsThrough( pos, build->getTemplateGeometryInfo().getBoundingCircleRadius() * 1.4f );
}

//-------------------------------------------------------------------------------------------------
void RA3BuildAssistant::onToldAside( Object *obj ) const
{
	if( RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ) )
		ai->ra3SetSentAside( TRUE );
}

//-------------------------------------------------------------------------------------------------
Bool RA3BuildAssistant::isPossibleToMakeUnit( Object *builder, const ThingTemplate *whatToBuild ) const
{
	if( builder == nullptr || whatToBuild == nullptr )
		return FALSE;
	const RA3LogicCommandSet *ra3Set = TheRA3LogicCommandSetStore ? TheRA3LogicCommandSetStore->findForObject( builder ) : nullptr;
	if( ra3Set == nullptr )
		return FALSE;
	if( isRuleOn( CSE_LOGIC_ENV("CSE_RA3_MAKE_BUTTONS_OLD") ) )
	{
		// (546680, E1: the first of its buttons whose template's conditions hold, the object's and the player's both, 4E2C10; then what the
		// player may build, 845250)
		Player *owner = builder->getControllingPlayer();
		for( const RA3LogicCommand *cmd : ra3Set->getCommands() )
		{
			const ThingTemplate *made = cmd && cmd->isUnitOrStructureBuild() ? cmd->getThingTemplate() : nullptr;
			if( made == nullptr || !made->isEquivalentTo( whatToBuild ) )
				continue;
			const RA3GameDependency *needs = RA3GameDependency::findForTemplate( made );
			if( owner != nullptr && ( RA3GameObjectTemplate::buildableOf( whatToBuild ) != BSTATUS_YES || needs == nullptr || needs->evaluate( builder, owner ) == RA3GameDependency::DEP_OK ) )
				return owner->canBuild( made );
		}
		return FALSE;
	}
	const RA3LogicCommand *foundCmd = ra3Set->findBuildCommandFor( whatToBuild );
	if( foundCmd == nullptr )
		return FALSE;
	const ThingTemplate *buildTmpl = foundCmd->getThingTemplate();
	Player *player = builder->getControllingPlayer();
	if( !player || !buildTmpl || player->canBuild( buildTmpl ) == FALSE )
		return FALSE;
	if( const RA3GameDependency *dep = RA3GameDependency::findForTemplate( buildTmpl ) )
	{
		if( !dep->evaluateForProducer( builder ) )
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, R10.14; the user's issue 21): what the game marks NOT_SELLABLE (its tech buildings, civilian buildings, ore
/// nodes, capture points) is sold by no one: not by the player who has it, not by a computer player that has just captured it
/// (Object::onCapture: Zero Hour's skirmish AI sells the faction buildings it captures, and the tech buildings its engineers took
/// were gone). CSE_RA3_SELLALL=1: all, as before (to compare)
Bool RA3BuildAssistant::isSellable( const Object *obj ) const
{
	if( obj == nullptr || obj->isKindOf( KINDOF_STRUCTURE ) == FALSE )
		return FALSE;
	// (83AFE0: the button's rule, with what a script has made unsellable, +1136 bit 4)
	if( ownRulesOn() && ( obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || obj->testStatus( OBJECT_STATUS_SOLD ) ||
			( isRuleOn( CSE_LOGIC_ENV("CSE_RA3_SCRIPT_UNSELLABLE_OLD") ) && obj->testScriptStatusBit( OBJECT_STATUS_SCRIPT_UNSELLABLE ) ) ||
			RA3WeaponStatuses::isOn( obj, "CANNOT_BE_SOLD" ) || RA3WeaponStatuses::isOn( obj, "UNPACKING" ) || RA3WeaponStatuses::isOn( obj, "NOT_IN_WORLD" ) ) )
		return FALSE;
	const Bool sellAll = CSE_LOGIC_ENV("CSE_RA3_SELLALL") && CSE_LOGIC_ENV("CSE_RA3_SELLALL")[0] == '1';
	return sellAll || !TheSageAssetManager ||
		!TheSageAssetManager->gameObjectKindOf( obj->getTemplate()->getName().str(), "NOT_SELLABLE" );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, R7.8 (2)): on land, on water (the sea over the ground) or on deep water (where the ground
/// units cannot go), as the building may stand; on water at the sea's height (it floats there)
Bool RA3BuildAssistant::judgesGround( const ThingTemplate *build, const Coord3D &at, Int cellType, Real &z, Bool &allows )
{
	const UnsignedInt buildOn = build ? RA3BuildabilityGrid::buildOnOf( build ) : 0;
	if( buildOn == 0 )
		return FALSE;
	Real waterZ;
	if( TheTerrainLogic->isUnderwater( at.x, at.y, &waterZ ) && waterZ > at.z )
	{
		allows = ( buildOn & ( cellType == PathfindCell::CELL_WATER ? RA3ProjectedBuildabilityInfo::BUILD_ON_DEEP_WATER
			: RA3ProjectedBuildabilityInfo::BUILD_ON_WATER ) ) != 0;
		z = waterZ;
	}
	else
		allows = ( buildOn & RA3ProjectedBuildabilityInfo::BUILD_ON_LAND ) != 0 && cellType != PathfindCell::CELL_WATER &&
			cellType != PathfindCell::CELL_CLIFF && cellType != PathfindCell::CELL_IMPASSABLE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, 2026-10-30, test5): buildings may stand side by side, touching (the original's placement grid:
/// a nanocore's refinery and the barracks next to it, the naval yard and a power plant, their sides exactly 90 apart).
/// The box half a unit smaller each way, so that touching is not taken for overlapping. CSE_RA3_PLACE_TOUCH_OLD=1: as
/// before
static void fitFootprint( GeometryInfo &geom )
{
	const Bool touchOld = CSE_LOGIC_ENV("CSE_RA3_PLACE_TOUCH_OLD") && CSE_LOGIC_ENV("CSE_RA3_PLACE_TOUCH_OLD")[0] == '1';
	if( !touchOld && geom.getMajorRadius() > 1.0f && geom.getMinorRadius() > 1.0f )
	{
		geom.setMajorRadius( geom.getMajorRadius() - 0.5f );
		geom.setMinorRadius( geom.getMinorRadius() - 0.5f );
	}
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, terrain package R40C-4; IDA round 40 4E7590 / 4E08F0 / 4DD250 / 4D9550, E1; claude_docs/terrain_1128.md)
/// the ground test, cell by cell of the footprint on the placement grid (by j, then i): its corners inside the map, its slope, the
/// 20-unit cells its corners span (the map's buildability plane, their type against where the building may stand:
/// RA3BuildabilityGrid::terrainCells); no samples every 10 (the original has none). CSE_RA3_BUILD_CELL20_OLD=1: the samples, as before
Bool RA3BuildAssistant::testsGround( const ThingTemplate *build, const Coord3D &pos, Real angle, LegalBuildCode &result ) const
{
	if( !RA3BuildabilityGrid::cell20On() )
		return FALSE;
	const Int ground = RA3BuildabilityGrid::terrainCells( build, pos, angle );
	result = ground == 1 ? LBC_RESTRICTED_TERRAIN : ground == 2 ? LBC_NOT_FLAT_ENOUGH : LBC_OK;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (CSE_RA3_UNPACK_PROD_GATE_OLD: 0x00ABB360 / 0x00B30CE0, E1 + E2) a factory or refinery cannot queue units while
/// still under construction, unpacking, or being sold.
Bool RA3BuildAssistant::isFactoryBusy( const Object *factory ) const
{
	const char *gateOld = CSE_LOGIC_ENV("CSE_RA3_UNPACK_PROD_GATE_OLD");
	if( !RA3Pathfinder::ra3Rules4Game() || (gateOld && gateOld[0] == '1') )
		return FALSE;
	const RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of( factory );
	const RA3StructureSellUpdate *sell = RA3StructureSellUpdate::of( factory );
	return factory->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || factory->testStatus( OBJECT_STATUS_SOLD ) ||
		(unpack && unpack->isActive()) || (sell && sell->isSelling());
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, IDA round 15, 15.6.5): a unit a factory makes is paid for as it is made: it may be queued
/// without the money (the original's queueing, 723F50, does not look at it); a building is not (RA3ConstructionQueue)
Bool RA3BuildAssistant::paysAsBuilt( const Object *factory, const ThingTemplate *what ) const
{
	return RA3ProductionUpdate::paysAsBuilt( factory ) && !RA3ProjectedBuildabilityInfo::of( what );
}

//-------------------------------------------------------------------------------------------------
/// nothing in the original: a sale is the building's StructureSellUpdate's (7BC6E0). The list has something in it only with the old
/// steps (sellObjectOld)
void RA3BuildAssistant::update()
{
	if( !m_sellList.empty() )
		updateOld();
}

//-------------------------------------------------------------------------------------------------
/// 552920 (E1): something put there out of nothing, or by one that is already there (no DOZER, and the thing takes room): then the place is
/// cleared and the units on it are told aside; whether they can does not matter. No object is a DOZER. It stands on the ground or the water,
/// whichever is higher (85B9D0). CSE_RA3_BUILD_ON_SURFACE_OLD=1: on the ground, till RA3BuildabilityGrid::settleOnWater
Object *RA3BuildAssistant::buildObjectNow( Object *constructorObject, const ThingTemplate *what,
																			  const Coord3D *pos, Real angle, Player *owningPlayer )
{
	if( !ownStepsOn() )
		return buildObjectNowOld( constructorObject, what, pos, angle, owningPlayer );
	if( what == nullptr || pos == nullptr || owningPlayer == nullptr )
		return nullptr;

	if( constructorObject != nullptr && !isKind( constructorObject->getTemplate(), "DOZER" ) && !isKind( what, "NO_COLLIDE" ) &&
			!isKind( what, "DO_NOT_CLASSIFY" ) )
	{
		clearRemovableForConstruction( what, pos, angle );
		moveObjectsForConstruction( what, pos, angle, owningPlayer );
	}

	const Bool structure = what->isKindOf( KINDOF_STRUCTURE );
	ObjectStatusMaskType begins;
	if( structure )
		begins.set( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_UNDER_CONSTRUCTION ) );
	Object *obj = TheThingFactory->newObject( what, RA3Player::givenTeam( owningPlayer ), begins );		// (552A1B)
	if( obj == nullptr )
		return nullptr;
	if( RA3ObjectExtension::purchasePriceOn() )
		RA3ObjectExtension::setPurchasePrice( obj, (Real)what->calcCostToBuild( owningPlayer ) );
	Coord3D at = *pos;
	const auto surface = [&at]() -> Real
	{
		const Real ground = TheTerrainLogic->getGroundHeight( at.x, at.y );
		Real water = 0.0f;
		return isRuleOn( CSE_LOGIC_ENV("CSE_RA3_BUILD_ON_SURFACE_OLD") ) && TheTerrainLogic->isUnderwater( at.x, at.y, &water ) ? std::max( ground, water ) : ground;
	};
	at.z = surface();
	obj->setPosition( &at );
	obj->setOrientation( angle );
	obj->setProducer( constructorObject );

	if( structure )
	{
		if( !isKind( what, "WALL_PIECE" ) )
			RA3WeaponStatuses::set( obj, "PLACED_BY_PLAYER", TRUE );
		TheTerrainLogic->flattenTerrain( obj );		// (85C020)
		at.z = surface();
		obj->setPosition( &at );
	}
	if( !obj->isKindOf( KINDOF_IMMOBILE ) )
		obj->setLayer( TheTerrainLogic->getLayerForDestination( pos ) );
	if( !isKind( what, "WALL_SEGMENT" ) )
		TheAI->pathfinder()->addObjectToPathfindMap( obj );

	if( structure )
	{
		owningPlayer->onStructureCreated( constructorObject, obj );
		// (a wall's hub leaves it to the hub's own unpacking. With no builder the original does not call this either: its
		// UNDER_CONSTRUCTION going does the same there, 7191D0, and does nothing here)
		if( constructorObject == nullptr || !isKind( constructorObject->getTemplate(), "WALL_HUB" ) )
			owningPlayer->onStructureConstructionComplete( constructorObject, obj, FALSE );
	}
	else
	{
		owningPlayer->onUnitCreated( constructorObject, obj );
		AudioEventRTS voice = *what->getPerUnitSound( "VoiceCreate" );
		voice.setObjectID( obj->getID() );
		TheAudio->addAudioEvent( &voice );
	}
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )		// (727270)
		if( CreateModuleInterface *create = (*m)->getCreate() )
			create->onBuildComplete();
	obj->handlePartitionCellMaintenance();
	return obj;
}

//-------------------------------------------------------------------------------------------------
/// 8805C0: nothing (no object is built in a line: RA3WallPiece)
void RA3BuildAssistant::buildObjectLineNow( Object *constructorObject, const ThingTemplate *what, const Coord3D *start, const Coord3D *end,
                                            Real angle, Player *owningPlayer )
{
}

//-------------------------------------------------------------------------------------------------
BuildAssistant::TileBuildInfo *RA3BuildAssistant::buildTiledLocations( const ThingTemplate *thingBeingTiled, Real angle, const Coord3D *start,
                                                                       const Coord3D *end, Real tilingSize, Int maxTiles, Object *builderObject )
{
	return nullptr;		// (never asked for: isLineBuildTemplate)
}

//-------------------------------------------------------------------------------------------------
Bool RA3BuildAssistant::isLineBuildTemplate( const ThingTemplate *tTemplate )
{
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// the placement grid and the units' claims on the cells are there, and what stands in a cell is asked by them (CSE_RA3_BUILDGRID_OLD,
/// CSE_RA3_BUILD_CELL20_OLD, CSE_RA3_FOOTPRINT_BLOCK_OLD, CSE_RA3_PATHGRID_OLD: not)
Bool RA3BuildAssistant::placesByCells()
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	return ownStepsOn() && RA3BuildabilityGrid::cell20On() && RA3BuildabilityGrid::footprintBlockOn() && grid != nullptr && grid->claimsOn();
}

/// 4D9550's last part (E1): one of the units standing in the 20-unit cells under a cell of the placement grid keeps the building out: an
/// enemy's (PLACE_NO_ENEMY), a friend's that is frozen (PLACE_NO_FROZEN) or disabled (PLACE_NO_DISABLED). One that flies stands in no cell
Bool RA3BuildAssistant::isKeptOutByUnits( const std::pair<Int, Int> &cell, const Player *player, UnsignedInt options )
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	std::vector<std::pair<Int, Int> > under;
	RA3BuildabilityGrid::pathCellsUnder( cell, under );
	for( const std::pair<Int, Int> &c : under )
		for( const RA3PathGrid::Claim *claim = grid->firstClaim( LAYER_GROUND, c.first, c.second, RA3PathGrid::CLAIM_POS ); claim != nullptr; claim = claim->next )
		{
			const Object *unit = claim->obj;
			const Relationship r = player != nullptr ? player->getRelationship( unit->getTeam() ) : NEUTRAL;
			if( r == ENEMIES && ( options & RA3BuildAssistant::PLACE_NO_ENEMY ) != 0 )
				return TRUE;
			if( r != ALLIES )
				continue;
			if( ( options & RA3BuildAssistant::PLACE_NO_FROZEN ) != 0 && RA3WeaponStatuses::isOn( unit, "UNDER_FROZEN" ) )
				return TRUE;
			if( ( options & RA3BuildAssistant::PLACE_NO_DISABLED ) != 0 && unit->isDisabled() )
				return TRUE;
		}
	return FALSE;
}

/// 4F6940 with 4EFEC0 (E1): the cells the building takes on the placement grid, one by one, then those its units come out by, where the
/// player's build areas and what the others' keep free are not asked. The worst answer
Int RA3BuildAssistant::gridCode( const Coord3D &pos, const ThingTemplate *build, Real angle, UnsignedInt options, const Player *player )
{
	std::vector<std::pair<Int, Int> > cells;
	std::vector<UnsignedByte> verdicts;
	Int worst = PLACE_OK;
	auto look = [&]() {
		for( size_t i = 0; i < cells.size(); ++i )
		{
			Int code = verdicts[i] == 3 ? PLACE_OUTSIDE_AREAS : verdicts[i] == 2 ? PLACE_NOT_FLAT : verdicts[i] == 1 ? PLACE_NOT_THERE : PLACE_OK;
			if( code == PLACE_OK && isKeptOutByUnits( cells[i], player, options ) )
				code = PLACE_NOT_THERE;
			worst = std::max( worst, code );
		}
	};
	if( RA3ProjectedBuildabilityInfo::of( build ) != nullptr )
	{
		RA3BuildabilityGrid::footprintCells( build, pos, angle, cells );
		RA3BuildabilityGrid::cellVerdicts( build, player, pos, angle, cells, verdicts, ( options & PLACE_ANYWHERE ) != 0, ( options & PLACE_NOT_BY_HUMANS ) != 0 );
		look();
	}
	else		// (nothing the player puts down: the ground and the units)
	{
		RA3BuildabilityGrid::footprintCells( build, pos, angle, cells );
		verdicts.assign( cells.size(), (UnsignedByte)RA3BuildabilityGrid::terrainCells( build, pos, angle ) );
		look();
	}
	if( ( worst < PLACE_NOT_THERE || RA3BuildabilityGrid::ownAreaSteps() ) && RA3BuildabilityGrid::footprintExitGridOn() )
	{
		// (0x18800 is not given where the building itself may not stand, 6: the areas are asked for these cells too, and they may say 9)
		RA3BuildabilityGrid::exitCells( build, pos, angle, cells );
		if( worst == PLACE_NOT_THERE && RA3ProjectedBuildabilityInfo::of( build ) != nullptr )
			RA3BuildabilityGrid::cellVerdicts( build, player, pos, angle, cells, verdicts, ( options & PLACE_ANYWHERE ) != 0, ( options & PLACE_NOT_BY_HUMANS ) != 0 );
		else
			RA3BuildabilityGrid::exitCellVerdicts( build, pos, angle, cells, verdicts );
		look();
	}
	return worst;
}

/// 5535F0 (E1): on the map; not next to a supply source, for what may not be; on the ground's own layer (a wall's segment also on a wall)
/// and free on the placement grid (PLACE_ON_GROUND: without it nothing more is asked). Its bit 2 (a DOZER can go there) and its bit 4
/// (552C00, whole outlines) no order of the game has
Int RA3BuildAssistant::placeCode( const Coord3D &pos, const ThingTemplate *build, Real angle, UnsignedInt options, const Object *builder, const Player *player )
{
	Region3D map;
	TheTerrainLogic->getMaximumPathfindExtent( &map );
	if( pos.x <= map.lo.x || map.hi.x <= pos.x || pos.y <= map.lo.y || map.hi.y <= pos.y )
		return PLACE_NOT_THERE;
	if( builder != nullptr )
		player = builder->getControllingPlayer();

	const Real border = TheGlobalData->m_SupplyBuildBorder;
	if( isKind( build, "CANNOT_BUILD_NEAR_SUPPLIES" ) && border > 0.0f )
	{
		PartitionFilterAcceptByKindOf sources( MAKE_KINDOF_MASK( KINDOF_SUPPLY_SOURCE ), KINDOFMASK_NONE );
		PartitionFilter *filters[] = { &sources, nullptr };
		const Real reach = border + border + build->getTemplateGeometryInfo().getBoundingCircleRadius();
		if( const Object *source = ThePartitionManager->getClosestObject( &pos, reach, FROM_CENTER_3D, filters ) )
		{
			GeometryInfo wide = source->getGeometryInfo();
			wide.expandFootprint( border );
			if( ThePartitionManager->geomCollidesWithGeom( &pos, build->getTemplateGeometryInfo(), angle, source->getPosition(), wide, source->getOrientation() ) )
				return PLACE_NEAR_SUPPLIES;
		}
	}

	if( ( options & PLACE_ON_GROUND ) == 0 )
		return PLACE_OK;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination( &pos );
	if( layer != LAYER_GROUND && !( layer == LAYER_WALL && isKind( build, "WALL_SEGMENT" ) ) )
		return PLACE_NOT_THERE;
	return gridCode( pos, build, angle, options, player );
}

/// the shared interface's question. NO_OBJECT_OVERLAP: the units and the others' cells too; the player's build areas are not in it (canPlace)
LegalBuildCode RA3BuildAssistant::isLocationLegalToBuild( const Coord3D *worldPos,
																											 const ThingTemplate *build,
																											 Real angle,
																											 UnsignedInt options,
																											 const Object *builderObject,
																											 Player *player)
{
	if( !placesByCells() )
		return isLocationLegalToBuildOld( worldPos, build, angle, options, builderObject, player );
	const Bool ground = BitIsSet( options, TERRAIN_RESTRICTIONS );
	const Bool units = BitIsSet( options, NO_OBJECT_OVERLAP ) || BitIsSet( options, NO_ENEMY_OBJECT_OVERLAP );
	const Int code = placeCode( *worldPos, build, angle, PLACE_ANYWHERE | ( ground && units ? PLACE_ON_GROUND | PLACE_NO_ENEMY | PLACE_NO_FROZEN | PLACE_NO_DISABLED : 0 ),
		builderObject, player );
	if( code == PLACE_NEAR_SUPPLIES )
		return LBC_TOO_CLOSE_TO_SUPPLIES;
	if( code == PLACE_NOT_FLAT )
		return LBC_NOT_FLAT_ENOUGH;
	if( code == PLACE_OK && !( ground && !units ) )
		return LBC_OK;
	// (the ground alone, or what it is that is not free)
	if( TheTerrainLogic->getLayerForDestination( worldPos ) != LAYER_GROUND )
		return LBC_RESTRICTED_TERRAIN;
	switch( RA3BuildabilityGrid::terrainCells( build, *worldPos, angle ) )
	{
		case 0:
			return code == PLACE_OK ? LBC_OK : LBC_OBJECTS_IN_THE_WAY;
		case 2:
			return LBC_NOT_FLAT_ENOUGH;
		default:
			return LBC_RESTRICTED_TERRAIN;
	}
}

//-------------------------------------------------------------------------------------------------
/// 54C760 (E1): a factory that is dead or that a script has put out of work; what its buttons and the player's buildings allow (546680);
/// then its queue. Without one: as many as the player may have
CanMakeType RA3BuildAssistant::canMakeUnit( Object *builder, const ThingTemplate *whatToBuild ) const
{
	if( !ownStepsOn() )
		return canMakeUnitOld( builder, whatToBuild );
	if( builder == nullptr || whatToBuild == nullptr )
		return CANMAKE_NO_PREREQ;
	if( builder->isEffectivelyDead() || builder->testScriptStatusBit( OBJECT_STATUS_SCRIPT_DISABLED ) || builder->testScriptStatusBit( OBJECT_STATUS_SCRIPT_UNPOWERED ) )
		return CANMAKE_FACTORY_IS_DISABLED;
	if( isFactoryBusy( builder ) )		// (the interface's own test, ABB360: ours is asked here for it)
		return CANMAKE_FACTORY_IS_DISABLED;
	const Player *player = builder->getControllingPlayer();
	if( player == nullptr )
		return CANMAKE_NO_PREREQ;
	// (ours: isPossibleToMakeUnit answers no for one too many as well)
	if( !player->canBuildMoreOfType( whatToBuild ) )
		return CANMAKE_MAXED_OUT_FOR_PLAYER;
	if( !isPossibleToMakeUnit( builder, whatToBuild ) )
		return CANMAKE_NO_PREREQ;

	ProductionUpdateInterface *queue = RA3ProductionUpdate::queueFor( builder, whatToBuild );
	if( queue == nullptr )
		queue = builder->getProductionUpdateInterface();
	const CanMakeType can = queue != nullptr ? queue->canQueueCreateUnit( whatToBuild ) : CANMAKE_OK;
	if( can != CANMAKE_OK )
		return can;
	// (money is not asked about: a unit is paid for as it is made. A building is not, here: RA3ConstructionQueue)
	const Bool paidLater = queue != nullptr && paysAsBuilt( builder, whatToBuild );
	return paidLater || whatToBuild->calcCostToBuild( player ) <= (Int)player->getMoney()->countMoney() ? CANMAKE_OK : CANMAKE_NO_MONEY;
}

//-------------------------------------------------------------------------------------------------
/// 5467A0 (E1): what 54C820 takes away: plants, what is marked for it, the dead; nothing INERT, nothing that has DONT_CLEAR_FOR_BUILD
Bool RA3BuildAssistant::isRemovableForConstruction( Object *obj )
{
	if( obj == nullptr || obj->isKindOf( KINDOF_INERT ) || ( ownStepsOn() && RA3WeaponStatuses::isOn( obj, "DONT_CLEAR_FOR_BUILD" ) ) )
		return FALSE;
	return obj->isKindOf( KINDOF_SHRUBBERY ) || obj->isKindOf( KINDOF_CLEARED_BY_BUILD ) || obj->isEffectivelyDead();
}

//-------------------------------------------------------------------------------------------------
/// (54C820's query, E1: kind 3, 1.1 times its bounding sphere) all whose shape meets the building's, the props too
static SimpleObjectIterator *touchedByBuilding( const Coord3D &pos, const GeometryInfo &shape, Real angle )
{
	PartitionFilterRA3Props all;
	PartitionFilterWouldCollide meets( pos, shape, angle, true );
	PartitionFilter *filters[] = { &all, &meets, nullptr };
	return ThePartitionManager->iterateObjectsInRange( &pos, shape.getBoundingSphereRadius() * 1.1f, FROM_BOUNDINGSPHERE_3D, filters );
}

//-------------------------------------------------------------------------------------------------
/// 54C820 (E1), then 85A650 (the drawn trees). Of the CAN_TOPPLE, CRUSHABLE_OBSTACLE and CLEARED_BY_BUILD things whose shape meets the
/// building's: a CAN_TOPPLE one falls away from its middle (7AE580, force 1), or goes when it cannot; another that is removable (5467A0) and not
/// ALWAYS_SELECTABLE dies (79EA50: UNRESISTABLE, TOPPLED)
void RA3BuildAssistant::clearRemovableForConstruction( const ThingTemplate *whatToBuild,
																										const Coord3D *pos,
																										Real angle )
{
	if( !ownStepsOn() )
	{
		clearRemovableForConstructionOld( whatToBuild, pos, angle );
		return;
	}
	ObjectIterator *iter = touchedByBuilding( *pos, whatToBuild->getTemplateGeometryInfo(), angle );
	MemoryPoolObjectHolder hold( iter );
	for( Object *them = iter->first(); them != nullptr; them = iter->next() )
	{
		const ThingTemplate *what = them->getTemplate();
		if( isKind( what, "CAN_TOPPLE" ) )
		{
			Coord3D away;
			away.set( them->getPosition()->x - pos->x, them->getPosition()->y - pos->y, 0.0f );
			RA3ToppleUpdate *topple = RA3ToppleUpdate::of( them );
			if( topple != nullptr && topple->isAbleToBeToppled() )
				topple->applyTopplingForce( &away, 1.0f, 0 );
			else
				TheGameLogic->destroyObject( them );
		}
		else if( ( isKind( what, "CLEARED_BY_BUILD" ) || isKind( what, "CRUSHABLE_OBSTACLE" ) ) && !isKind( what, "ALWAYS_SELECTABLE" ) &&
				isRemovableForConstruction( them ) && !them->isEffectivelyDead() )
			them->kill( DAMAGE_UNRESISTABLE, DEATH_TOPPLED );
	}
	TheTerrainVisual->removeTreesAndPropsForConstruction( pos, whatToBuild->getTemplateGeometryInfo(), angle );
}

//-------------------------------------------------------------------------------------------------
/// 551B90 (E1). The outline: the building's when it is one box, else a box of its bounding radius each way. The paths through its place go
/// first (9970D0 with 6FE6E0). Then every living unit with an AI, SELECTABLE and none of INERT, MOVE_ONLY, BASE_FOUNDATION, WALK_ON_TOP_OF_WALL, whose shape
/// meets it: not ignore, not IMMOBILE, not at an airfield, not ALWAYS_SELECTABLE, not what 54C820 takes. An enemy's: the answer is no.
/// A friend's or a neutral's: two draws, how far (0.5 to 1.5 times 1.4 bounding radii) and which way, and unless it is on its way
/// somewhere or docking it is sent there
Bool RA3BuildAssistant::moveObjectsForConstruction( const ThingTemplate *whatToBuild,
																								 const Coord3D *pos,
																								 Real angle,
																								 Player *playerToBuild,
																								 const Object *ignore )
{
	if( !ownStepsOn() )
		return moveObjectsForConstructionOld( whatToBuild, pos, angle, playerToBuild, ignore );

	const GeometryInfo &shape = whatToBuild->getTemplateGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf( shape );
	const Real round = shape.getBoundingCircleRadius();
	GeometryInfo outline( GEOMETRY_BOX, FALSE, 10.0f, round, round );
	if( shape.getGeomType() == GEOMETRY_BOX && ( shapes == nullptr || shapes->size() <= 1 ) )
		outline = shape;
	const Real clear = outline.getBoundingCircleRadius() * 1.4f;
	dropPathsThrough( *pos, clear );

	Bool allAside = TRUE;
	ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions( pos, outline, angle );
	MemoryPoolObjectHolder hold( iter );
	for( Object *them = iter->first(); them != nullptr; them = iter->next() )
	{
		AIUpdateInterface *ai = them->getAIUpdateInterface();
		if( ai == nullptr || them->isEffectivelyDead() || !isAskedToMove( them ) || them == ignore || them->isKindOf( KINDOF_IMMOBILE ) ||
				isAtAirfield( them ) || them->isKindOf( KINDOF_ALWAYS_SELECTABLE ) || isRemovableForConstruction( them ) )
			continue;
		if( playerToBuild->getRelationship( them->getTeam() ) == ENEMIES )
		{
			allAside = FALSE;
			continue;
		}
		const Real distance = GameLogicRandomValueReal( 0.5f, 1.5f ) * clear;
		const Real heading = GameLogicRandomValueReal( -PI, PI );
		Vector3 off( distance, 0.0f, 0.0f );
		off.Rotate_Z( heading );
		if( RA3Push::stillMoving( them ) || isDocking( ai ) )
			continue;
		Coord3D to;
		to.set( pos->x + off.X, pos->y + off.Y, pos->z + off.Z );
		onToldAside( them );
		{
			const RA3Orders::AsCommand asCommand;	// (551B90 -> 787500)
			ai->aiMoveToPositionEvenIfSleeping( &to, CMD_FROM_AI );
		}
	}
	return allAside;
}

/// 9970D0 with 6FE6E0 and 691DA0 (E1 + E2): a unit whose way still to go comes within radius of pos loses its path, and its move asks for a new
/// one; not one that 551B90 has sent aside itself (AI+496). CSE_RA3_PLACE_DROPPATH_OLD=1: the paths stay
void RA3BuildAssistant::dropPathsThrough( const Coord3D &pos, Real radius ) const
{
	if( !placeDropPathOn() )
		return;
	for( Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject() )
	{
		RA3AIUpdateInterface *ai = losesPath( obj ) ? RA3AIUpdateInterface::of( obj ) : nullptr;
		if( ai == nullptr || ai->ra3SentAside() || ai->getPath() == nullptr || !RA3Path::of( ai->getPath() )->ra3PassesWithin( pos, radius ) )
			continue;
		ai->destroyPath();
		ai->getRA3PushState().blockedMark = false;
	}
}

//-------------------------------------------------------------------------------------------------
/// a construction yard's building put down, or a unit becoming a building: 54C820, then 551B90 (552920)
Bool RA3BuildAssistant::clearForConstruction( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle,
																					 Player *playerToBuild, const Object *ignore )
{
	if( whatToBuild == nullptr || pos == nullptr || playerToBuild == nullptr )
		return FALSE;
	clearRemovableForConstruction( whatToBuild, pos, angle );
	return moveObjectsForConstruction( whatToBuild, pos, angle, playerToBuild, ignore );
}

//-------------------------------------------------------------------------------------------------
/// 54E400 (E1): a STRUCTURE, not NOT_SELLABLE, finished, not sold yet, alive. It is SOLD from now on, what it was at stops, each of its
/// modules hears of it (its queue's money comes back, what is in it comes out, what is parked on it dies, the sale's own time begins:
/// 7BC6E0), its price is paid (RA3StructureSellUpdate::begin). A badly damaged one is the kill of whom it was hit by just now (without a sale's
/// module: in the last 4 seconds)
void RA3BuildAssistant::sellObject( Object *obj )
{
	if( !ownStepsOn() )
	{
		sellObjectOld( obj );
		return;
	}
	const char *all = CSE_LOGIC_ENV("CSE_RA3_SELLALL");
	if( obj == nullptr || !obj->isKindOf( KINDOF_STRUCTURE ) || ( isKind( obj->getTemplate(), "NOT_SELLABLE" ) && !( all != nullptr && all[0] == '1' ) ) )
		return;
	if( obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || obj->testStatus( OBJECT_STATUS_SOLD ) || obj->isEffectivelyDead() )
		return;

	obj->setConstructionPercent( 99.9f );
	// (off the selections before it is UNSELECTABLE: ours would not take it off after)
	TheGameLogic->deselectObject( obj, PLAYERMASK_ALL, TRUE );
	obj->setStatus( MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_SOLD, OBJECT_STATUS_UNSELECTABLE ) );
	if( ScoreKeeper::ra3PostGameStatsOn() && obj->getControllingPlayer() != nullptr )
		obj->getControllingPlayer()->getScoreKeeper()->addStructureSold( obj );	// (0x54E400 -> 0x84E1B0, E1)
	if( AIUpdateInterface *ai = obj->getAI() )
		{
			const RA3Orders::AsCommand asCommand;	// (54E400 -> 787500)
			ai->aiIdle( CMD_FROM_AI );
		}

	if( ProductionUpdateInterface *queue = obj->getProductionUpdateInterface() )
		queue->cancelAndRefundAllProduction();
	if( ContainModuleInterface *contain = obj->getContain() )
		contain->onSelling();
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if( ParkingPlaceBehaviorInterface *places = (*m)->getParkingPlaceBehaviorInterface() )
			places->killAllParkedUnits();
	if( RA3StructureSellUpdate *sale = RA3StructureSellUpdate::of( obj ) )
		sale->begin();

	const BodyModuleInterface *body = obj->getBodyModule();
	const UnsignedInt *hitAt = body != nullptr && body->getDamageState() >= BODY_REALLYDAMAGED ? body->getLastDamageTimestamp() : nullptr;
	// (72F570: a sale that is a death by itself is noted as the last thing that befell it, by nobody, unless it was hit in this frame or the
	// one before)
	const UnsignedInt within = RA3StructureSellUpdate::of( obj ) != nullptr && RA3StructureSellUpdate::diesAtOrder() ? 1 : 4 * LOGICFRAMES_PER_SECOND;
	const DamageInfo *hit = hitAt != nullptr && *hitAt != 0xFFFFFFFFu && *hitAt + within >= TheGameLogic->getFrame() ? body->getLastDamageInfo() : nullptr;	// (7188A0)
	Object *hitter = hit != nullptr ? TheGameLogic->findObjectByID( hit->in.m_sourceID ) : nullptr;
	if( hitter != nullptr )
		hitter->scoreTheKill( obj );
	else if( obj->getControllingPlayer() != nullptr && isRuleOn( CSE_LOGIC_ENV("CSE_RA3_SOLD_IS_LOST_OLD") ) )		// (84DF90) else its player has lost it all the same
		obj->getControllingPlayer()->getScoreKeeper()->addObjectLost( obj );
}

//-------------------------------------------------------------------------------------------------
// CSE_RA3_BUILD_STEPS_OLD=1, the older switches, Command & Conquer 3 and Kane's Wrath
#include "RA3BuildAssistantOld.inl"
