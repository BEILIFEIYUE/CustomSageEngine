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
#include "Common/RA3BuildAssistant.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
BuildAssistant *BuildAssistant::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3BuildAssistant;
	return NEW BuildAssistant;
}

//-------------------------------------------------------------------------------------------------
Bool RA3BuildAssistant::isPossibleToMakeUnit( Object *builder, const ThingTemplate *whatToBuild ) const
{
	if( !Sage::sage2Game() )	// (Kane's Wrath: Generals' command sets)
		return BuildAssistant::isPossibleToMakeUnit( builder, whatToBuild );
	if( builder == nullptr || whatToBuild == nullptr )
		return FALSE;
	const RA3LogicCommandSet *ra3Set = TheRA3LogicCommandSetStore ? TheRA3LogicCommandSetStore->findForObject( builder ) : nullptr;
	if( ra3Set == nullptr )
		return FALSE;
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
/// OpenCNC (Red Alert 3, R10.14; the user's issue 21): what the game marks NOT_SELLABLE (its tech buildings, civilian buildings, ore
/// nodes, capture points) is sold by no one: not by the player who has it, not by a computer player that has just captured it
/// (Object::onCapture: Zero Hour's skirmish AI sells the faction buildings it captures, and the tech buildings its engineers took
/// were gone). GGC_RA3_SELLALL=1: all, as before (to compare)
Bool RA3BuildAssistant::isSellable( const Object *obj ) const
{
	if( obj == nullptr || obj->isKindOf( KINDOF_STRUCTURE ) == FALSE )
		return FALSE;
	const Bool sellAll = GGC_LOGIC_ENV("GGC_RA3_SELLALL") && GGC_LOGIC_ENV("GGC_RA3_SELLALL")[0] == '1';
	return sellAll || !TheSageAssetManager ||
		!TheSageAssetManager->gameObjectKindOf( obj->getTemplate()->getName().str(), "NOT_SELLABLE" );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, R7.8 (2)): on land, on water (the sea over the ground) or on deep water (where the ground
/// units cannot go), as the building may stand; on water at the sea's height (it floats there)
Bool RA3BuildAssistant::judgesGround( const ThingTemplate *build, const Coord3D &at, Int cellType, Real &z, Bool &allows ) const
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
void RA3BuildAssistant::onBuilt( Object *obj, Player *owner ) const
{
	if( RA3ObjectExtension::purchasePriceOn() )
		RA3ObjectExtension::setPurchasePrice( obj, (Real)obj->getTemplate()->calcCostToBuild( owner ) );
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, 2026-10-30, test5): buildings may stand side by side, touching (the original's placement grid:
/// a nanocore's refinery and the barracks next to it, the naval yard and a power plant, their sides exactly 90 apart).
/// The box half a unit smaller each way, so that touching is not taken for overlapping. GGC_RA3_PLACE_TOUCH_OLD=1: as
/// before
void RA3BuildAssistant::fitFootprint( GeometryInfo &geom ) const
{
	const Bool touchOld = GGC_LOGIC_ENV("GGC_RA3_PLACE_TOUCH_OLD") && GGC_LOGIC_ENV("GGC_RA3_PLACE_TOUCH_OLD")[0] == '1';
	if( !touchOld && geom.getMajorRadius() > 1.0f && geom.getMinorRadius() > 1.0f )
	{
		geom.setMajorRadius( geom.getMajorRadius() - 0.5f );
		geom.setMinorRadius( geom.getMinorRadius() - 0.5f );
	}
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, R7.8 (2)): where the sea is over the ground a building floats on it: what it would overlap is
/// looked for there (a building on the sea is at the sea's height)
void RA3BuildAssistant::placeOnSurface( Coord3D &pos ) const
{
	Real seaZ;
	if( TheTerrainLogic->isUnderwater( pos.x, pos.y, &seaZ ) && seaZ > pos.z )
		pos.z = seaZ;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, terrain package R40C-4; IDA round 40 4E7590 / 4E08F0 / 4DD250 / 4D9550, E1; claude_docs/terrain_1128.md)
/// the ground test, cell by cell of the footprint on the placement grid (by j, then i): its corners inside the map, its slope, the
/// 20-unit cells its corners span (the map's buildability plane, their type against where the building may stand:
/// RA3BuildabilityGrid::terrainCells); no samples every 10 (the original has none). GGC_RA3_BUILD_CELL20_OLD=1: the samples, as before
Bool RA3BuildAssistant::testsGround( const ThingTemplate *build, const Coord3D &pos, Real angle, LegalBuildCode &result ) const
{
	if( !RA3BuildabilityGrid::cell20On() )
		return FALSE;
	const Int ground = RA3BuildabilityGrid::terrainCells( build, pos, angle );
	result = ground == 1 ? LBC_RESTRICTED_TERRAIN : ground == 2 ? LBC_NOT_FLAT_ENOUGH : LBC_OK;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3BuildAssistant::standsOnWater( const ThingTemplate *build ) const
{
	return RA3BuildabilityGrid::buildOnOf( build ) != 0;
}

//-------------------------------------------------------------------------------------------------
/// (OpenCNC, IDA round 12, 12.2.5) each cell of the grid against its 8 neighbours
Bool RA3BuildAssistant::judgesFlatness( const ThingTemplate *build, const Coord3D &pos, Real angle, Bool &flat ) const
{
	if( !RA3BuildabilityGrid::gridGroundRule() )
		return FALSE;
	flat = RA3BuildabilityGrid::groundFlatEnough( build, pos, angle );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (GGC_RA3_UNPACK_PROD_GATE_OLD: 0x00ABB360 / 0x00B30CE0, E1 + E2) a factory or refinery cannot queue units while
/// still under construction, unpacking, or being sold.
Bool RA3BuildAssistant::isFactoryBusy( const Object *factory ) const
{
	const char *gateOld = GGC_LOGIC_ENV("GGC_RA3_UNPACK_PROD_GATE_OLD");
	if( !RA3Pathfinder::ra3Rules4Game() || (gateOld && gateOld[0] == '1') )
		return FALSE;
	const RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of( factory );
	const RA3StructureSellUpdate *sell = RA3StructureSellUpdate::of( factory );
	return factory->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || factory->testStatus( OBJECT_STATUS_SOLD ) ||
		(unpack && unpack->isActive()) || (sell && sell->isSelling());
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, IDA round 15, 15.6.5): a unit a factory makes is paid for as it is made: it may be queued
/// without the money (the original's queueing, 723F50, does not look at it); a building is not (RA3ConstructionQueue)
Bool RA3BuildAssistant::paysAsBuilt( const Object *factory, const ThingTemplate *what ) const
{
	return RA3ProductionUpdate::paysAsBuilt( factory ) && !RA3ProjectedBuildabilityInfo::of( what );
}

//-------------------------------------------------------------------------------------------------
/// a building with its own selling (StructureSellUpdate): its time and look, its money at the end
Bool RA3BuildAssistant::sellsItself( Object *obj, Bool &begun ) const
{
	RA3StructureSellUpdate *sell = RA3StructureSellUpdate::of( obj );
	if( sell )
		begun = sell->begin();
	return sell != nullptr;
}
