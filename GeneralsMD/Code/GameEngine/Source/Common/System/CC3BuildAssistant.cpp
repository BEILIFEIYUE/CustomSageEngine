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

// CC3BuildAssistant.cpp -- see CC3BuildAssistant.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/CC3BuildAssistant.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/TerrainTypes.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/TerrainVisual.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/DetMath.h"

#include <algorithm>
#include <cmath>

namespace
{

Bool hasNamedKind( const ThingTemplate *tt, const char *kind )
{
	if( tt == nullptr || kind == nullptr )
		return FALSE;
	const Int gbit = RA3GameObjectTemplate::gameKindOfBit( kind );
	if( gbit >= 0 && RA3GameObjectTemplate::of( tt ).hasGameKindOfBit( gbit ) )
		return TRUE;
	return RA3GameObjectTemplate::isNamedKindOf( tt, kind );
}

Bool hasNamedKind( const Object *obj, const char *kind )
{
	return obj != nullptr && hasNamedKind( obj->getTemplate(), kind );
}

/// CC3 1.9 0x4962F9: check whether any status in `statusToReject` is active on `obj`.
Bool hasRejectedStatus( const Object *obj, const std::vector<AsciiString> &statusToReject )
{
	if( obj == nullptr || statusToReject.empty() )
		return FALSE;
	for( const AsciiString &st : statusToReject )
	{
		if( st.isEmpty() )
			continue;
		if( RA3WeaponStatuses::isOn( obj, st.str() ) )
			return TRUE;
		const Int bit = ObjectStatusMaskType::getSingleBitFromName( st.str() );
		if( bit >= 0 && obj->testStatus( (ObjectStatusTypes)bit ) )
			return TRUE;
	}
	return FALSE;
}

/// CC3 1.9 0x47007A: check whether any model condition in `modelConditionsToReject` is active on `obj`.
Bool hasRejectedModelCondition( const Object *obj, const std::vector<AsciiString> &modelConditionsToReject )
{
	if( obj == nullptr || modelConditionsToReject.empty() )
		return FALSE;
	const Drawable *draw = obj->getDrawable();
	for( const AsciiString &mc : modelConditionsToReject )
	{
		if( mc.isEmpty() )
			continue;
		const Int bit = ModelConditionFlags::getSingleBitFromName( mc.str() );
		if( bit >= 0 )
		{
			if( draw != nullptr && draw->getModelConditionFlags().test( (ModelConditionFlagType)bit ) )
				return TRUE;
			if( draw == nullptr && bit == MODELCONDITION_STRUCTURE_UNPACKING )
			{
				const RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of( obj );
				if( unpack != nullptr && unpack->isActive() )
					return TRUE;
			}
		}
	}
	return FALSE;
}

/// CC3 1.9 0x4B0318: campaign mode (disables allied PROJECT_BUILDABILITY_FOR_ALLIES projection).
Bool isCampaignGame()
{
	return TheGameLogic != nullptr && TheGameLogic->getGameMode() == GAME_SINGLE_PLAYER;
}

/// CC3 1.9 0x80D0B0: compute 2D world AABB (minX, minY, maxX, maxY) of `geom` placed at `(pos, angle)`.
void computeWorldAABB2D( const GeometryInfo &geom, const Coord3D &pos, Real angle, Real outBox[4] )
{
	outBox[0] = outBox[2] = pos.x;
	outBox[1] = outBox[3] = pos.y;

	auto expandWithShape = [&]( GeometryType type, Real major, Real minor, Real ox, Real oy )
	{
		const Real c = DETMATH_cosf( angle );
		const Real s = DETMATH_sinf( angle );
		const Real cx = pos.x + ox * c - oy * s;
		const Real cy = pos.y + ox * s + oy * c;
		if( type == GEOMETRY_BOX )
		{
			const Real ux = major * c, uy = major * s;
			const Real vx = -minor * s, vy = minor * c;
			const Real corners[4][2] = {
				{ cx - ux - vx, cy - uy - vy },
				{ cx + ux - vx, cy + uy - vy },
				{ cx + ux + vx, cy + uy + vy },
				{ cx - ux + vx, cy - uy + vy },
			};
			for( int k = 0; k < 4; ++k )
			{
				if( corners[k][0] < outBox[0] ) outBox[0] = corners[k][0];
				if( corners[k][1] < outBox[1] ) outBox[1] = corners[k][1];
				if( corners[k][0] > outBox[2] ) outBox[2] = corners[k][0];
				if( corners[k][1] > outBox[3] ) outBox[3] = corners[k][1];
			}
		}
		else
		{
			if( cx - major < outBox[0] ) outBox[0] = cx - major;
			if( cy - major < outBox[1] ) outBox[1] = cy - major;
			if( cx + major > outBox[2] ) outBox[2] = cx + major;
			if( cy + major > outBox[3] ) outBox[3] = cy + major;
		}
	};

	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf( geom );
	if( shapes != nullptr && !shapes->empty() )
	{
		for( const RA3GeometryShape &sh : *shapes )
			expandWithShape( sh.type, sh.majorRadius, sh.minorRadius, sh.x, sh.y );
		return;
	}
	expandWithShape( geom.getGeomType(), geom.getMajorRadius(), geom.getMinorRadius(), 0.0f, 0.0f );
}

/// CC3 1.9 0x5CDA63: 2D segment [p0, p0 + delta] vs 2D AABB [box[0..1], box[2..3]] slab intersection test.
Bool segmentIntersectsAABB2D( const Real box[4], Real p0x, Real p0y, Real dx, Real dy )
{
	Real tMin = 0.0f;
	Real tMax = 1.0f;

	if( dx >= 0.0001f || dx <= -0.0001f )
	{
		const Real inv = 1.0f / dx;
		Real t1 = ( box[0] - p0x ) * inv;
		Real t2 = ( box[2] - p0x ) * inv;
		if( t1 > t2 ) std::swap( t1, t2 );
		if( t1 > 1.0f || t2 < 0.0f )
			return FALSE;
		tMin = std::max( tMin, t1 );
		tMax = std::min( tMax, t2 );
	}
	else if( p0x < box[0] || p0x > box[2] )
	{
		return FALSE;
	}

	if( dy >= 0.0001f || dy <= -0.0001f )
	{
		const Real inv = 1.0f / dy;
		Real t1 = ( box[1] - p0y ) * inv;
		Real t2 = ( box[3] - p0y ) * inv;
		if( t1 > t2 ) std::swap( t1, t2 );
		if( t1 > 1.0f || t2 < 0.0f )
			return FALSE;
		tMin = std::max( tMin, t1 );
		tMax = std::min( tMax, t2 );
	}
	else if( p0y < box[1] || p0y > box[3] )
	{
		return FALSE;
	}

	return tMin <= tMax;
}

/// CC3 1.9 0x574068 lines 25631-25658: extract factory exit vector (NaturalRallyPoint + normalize * 20.0f).
Bool getTemplateExitLocalVector( const ThingTemplate *build, Coord3D &outExitLocal )
{
	if( build == nullptr )
		return FALSE;
	const ModuleInfo &mi = build->getBehaviorModuleInfo();
	Coord3D nat;
	Bool found = FALSE;
	for( Int i = 0; i < mi.getCount(); ++i )
	{
		if( const RA3QueueProductionExitUpdateModuleData *rq = dynamic_cast<const RA3QueueProductionExitUpdateModuleData *>( mi.getNthData( i ) ) )
		{
			nat = rq->m_naturalRallyPoint;
			found = TRUE;
			break;
		}
		if( const QueueProductionExitUpdateModuleData *q = dynamic_cast<const QueueProductionExitUpdateModuleData *>( mi.getNthData( i ) ) )
		{
			nat = q->m_naturalRallyPoint;
			found = TRUE;
			break;
		}
	}
	if( !found )
		return FALSE;
	const Real lenSq = nat.x * nat.x + nat.y * nat.y + nat.z * nat.z;
	if( lenSq <= 0.0001f )
		return FALSE;
	const Real invLen = 1.0f / sqrtf( lenSq );
	outExitLocal.x = nat.x + nat.x * invLen * 20.0f;
	outExitLocal.y = nat.y + nat.y * invLen * 20.0f;
	outExitLocal.z = nat.z + nat.z * invLen * 20.0f;
	return TRUE;
}

/// CC3 1.9 0x6FC3D8: whether a point's 20-unit pathfind cell is impassable for a factory exit point.
Bool isPointImpassableForExitCC3( const Coord3D &pt )
{
	Region3D mapExt;
	TheTerrainLogic->getExtent( &mapExt );
	if( pt.x <= mapExt.lo.x || pt.x >= mapExt.hi.x || pt.y <= mapExt.lo.y || pt.y >= mapExt.hi.y )
		return TRUE;
	if( const RA3Pathfinder *pf = RA3Pathfinder::get() )
	{
		const Int cx = (Int)floorf( pt.x * 0.05f );
		const Int cy = (Int)floorf( pt.y * 0.05f );
		const RA3PathGrid::RA3Cell *cell = pf->ra3Cell( cx, cy );
		if( cell == nullptr )
			return TRUE;
		if( cell->type == RA3PathGrid::RA3_TYPE_CLIFF ||
		    cell->type == RA3PathGrid::RA3_TYPE_IMPASSABLE ||
		    cell->type == RA3PathGrid::RA3_TYPE_SHALLOW ||
		    cell->type == RA3PathGrid::RA3_TYPE_DEEP )
			return TRUE;
	}
	return FALSE;
}

/// CC3 1.9 0x574D17: SELECTABLE and none of INERT (91), MOVE_ONLY (137), BASE_FOUNDATION (106), WALK_ON_TOP_OF_WALL (62).
Bool isAskedToMoveCC3( const Object *obj )
{
	static const char *const kNone[] = { "INERT", "MOVE_ONLY", "BASE_FOUNDATION", "WALK_ON_TOP_OF_WALL" };
	for( const char *name : kNone )
		if( hasNamedKind( obj, name ) )
			return FALSE;
	return obj->isKindOf( KINDOF_SELECTABLE ) || hasNamedKind( obj, "SELECTABLE" );
}

Bool isAtAirfieldCC3( const Object *obj )
{
	const RA3JetAIUpdate *jet = RA3JetAIUpdate::of( obj );
	return RA3WeaponStatuses::isOn( obj, "PARKED_AT_AIRFIELD" ) || RA3WeaponStatuses::isOn( obj, "LANDING_IN_PROGRESS" ) ||
		( jet != nullptr && jet->friend_isTakeoffOrLandingInProgress() );
}

Bool isDockingCC3( const AIUpdateInterface *ai )
{
	const StateID now = ai->getMachineStateID();
	return now == 105 || now == 14 || ai->getCurrentStateID() == (StateID)AI_DOCK;
}

struct CC3SampleBuildData
{
	const ThingTemplate *build = nullptr;
	const Object *ignoreObj = nullptr;
	Region3D mapRegion;
	Bool terrainRestricted = FALSE;
	Real hiZ = 0.0f;
	Real loZ = 0.0f;
};

/// CC3 1.9 0x56F3B9: footprint terrain sample check (20-unit RA3Cell passability, isNoBuildCell, height range, MinDistFromEdgeOfMapForBuild).
void checkSampleBuildLocationCC3( const Coord3D *samplePoint, void *userData )
{
	CC3SampleBuildData *data = static_cast<CC3SampleBuildData *>( userData );
	const Bool isPort = hasNamedKind( data->build, "PORT" );
	if( data->terrainRestricted && !isPort )
		return;

	const Bool isWallSeg = hasNamedKind( data->build, "WALL_SEGMENT" );
	const RA3ProjectedBuildabilityInfo *buildInfo = RA3ProjectedBuildabilityInfo::of( data->build );
	const UnsignedInt buildOn = RA3BuildabilityGrid::buildOnOf( data->build );
	const Bool allowsWater = isPort || ( buildOn & ( RA3ProjectedBuildabilityInfo::BUILD_ON_WATER | RA3ProjectedBuildabilityInfo::BUILD_ON_DEEP_WATER ) ) != 0;

	if( TerrainType *terrain = TheTerrainVisual ? TheTerrainVisual->getTerrainTile( samplePoint->x, samplePoint->y ) : nullptr )
	{
		if( terrain->getRestrictConstruction() )
			data->terrainRestricted = TRUE;
	}

	if( const RA3Pathfinder *pf = RA3Pathfinder::get() )
	{
		const Int cx = (Int)floorf( samplePoint->x * 0.05f );
		const Int cy = (Int)floorf( samplePoint->y * 0.05f );
		Int layer = 1;
		if( isWallSeg )
			layer = (Int)TheTerrainLogic->getLayerForDestination( samplePoint );
		const RA3PathGrid::RA3Cell *cell = pf->ra3CellL( layer, cx, cy );
		if( cell == nullptr || ( cell->flags & RA3PathGrid::RA3_CELL_HUMAN_CLOSED ) != 0 )
		{
			data->terrainRestricted = TRUE;
		}
		else
		{
			switch( cell->type )
			{
				case RA3PathGrid::RA3_TYPE_CLEAR:
				case RA3PathGrid::RA3_TYPE_NO_BRIDGE:
				case RA3PathGrid::RA3_TYPE_CRUSHABLE:
					break;
				case RA3PathGrid::RA3_TYPE_SHALLOW:
				case RA3PathGrid::RA3_TYPE_DEEP:
					if( !allowsWater )
						data->terrainRestricted = TRUE;
					break;
				case RA3PathGrid::RA3_TYPE_OBSTACLE:
				{
					Bool ok = FALSE;
					if( cell->owner != INVALID_ID && TheGameLogic != nullptr )
					{
						if( const Object *ownerObj = TheGameLogic->findObjectByID( cell->owner ) )
						{
							if( ownerObj == data->ignoreObj || ownerObj->isKindOf( KINDOF_INERT ) )
								ok = TRUE;
							else if( buildInfo != nullptr && !buildInfo->m_buildOnRequiredObjectKindOf.empty() )
							{
								for( const AsciiString &req : buildInfo->m_buildOnRequiredObjectKindOf )
									if( hasNamedKind( ownerObj, req.str() ) )
									{
										ok = TRUE;
										break;
									}
							}
						}
					}
					if( !ok )
						data->terrainRestricted = TRUE;
					break;
				}
				default:
					data->terrainRestricted = TRUE;
					break;
			}
		}
	}

	if( TheTerrainLogic->isNoBuildCell( samplePoint->x, samplePoint->y ) )
		data->terrainRestricted = TRUE;

	Real waterZ = 0.0f;
	const Bool underwater = TheTerrainLogic->isUnderwater( samplePoint->x, samplePoint->y, &waterZ ) && waterZ > samplePoint->z;
	if( underwater && !allowsWater )
		data->terrainRestricted = TRUE;

	if( !( isPort && underwater ) )
	{
		const Real z = ( allowsWater && underwater ) ? waterZ : samplePoint->z;
		if( z < data->loZ )
			data->loZ = z;
		if( z > data->hiZ )
			data->hiZ = z;
	}

	// CC3 1.9 0x56F5B7: GlobalData +2760 (0xAC8) MinDistFromEdgeOfMapForBuild (30.0 in CC3 & KW gamedata.ini).
	const Real edge = TheGlobalData->m_MinDistFromEdgeOfMapForBuild;
	if( edge > 0.0f )
	{
		if( samplePoint->x < data->mapRegion.lo.x + edge ||
		    samplePoint->x > data->mapRegion.hi.x - edge ||
		    samplePoint->y < data->mapRegion.lo.y + edge ||
		    samplePoint->y > data->mapRegion.hi.y - edge )
		{
			data->terrainRestricted = TRUE;
		}
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool CC3BuildAssistant::freePlacementOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_CC3_BUILD_PLACEMENT_OLD" );
	return Sage::tiberiumGame() && TheGlobalData != nullptr && TheGlobalData->m_ra3Only &&
		!( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
Bool CC3BuildAssistant::projectsBuildabilityForFeedback( const Object *projector, const ThingTemplate *placedWhat,
                                                         const Object *builderObject, const Player *localPlayer,
                                                         Real &outRadius )
{
	outRadius = 0.0f;
	if( projector == nullptr || localPlayer == nullptr || projector->isEffectivelyDead() )
		return FALSE;

	// CC3 1.9 0x7DDDB1 + 0x5DF0B3: owned by localPlayer (and not disguised as enemy), OR non-campaign allied PROJECT_BUILDABILITY_FOR_ALLIES.
	const Bool own = projector->getControllingPlayer() == localPlayer && !projector->testStatus( OBJECT_STATUS_DISGUISED );
	if( !own )
	{
		if( builderObject == nullptr || isCampaignGame() ||
		    !hasNamedKind( projector, "PROJECT_BUILDABILITY_FOR_ALLIES" ) ||
		    builderObject->getRelationship( projector ) != ALLIES )
			return FALSE;
	}

	const RA3ProjectedBuildabilityInfo *projInfo = RA3ProjectedBuildabilityInfo::of( projector->getTemplate() );
	if( projInfo == nullptr || projInfo->m_areas.empty() )
		return FALSE;

	AsciiString placementType;
	if( placedWhat != nullptr )
	{
		const RA3ProjectedBuildabilityInfo *placedInfo = RA3ProjectedBuildabilityInfo::of( placedWhat );
		if( placedInfo == nullptr || placedInfo->m_placementType.isEmpty() )
			return FALSE;
		placementType = placedInfo->m_placementType;
	}

	for( const RA3ProjectedBuildabilityInfo::Area &area : projInfo->m_areas )
	{
		if( area.radiusX <= 0.0f )
			continue;
		if( placedWhat != nullptr && !RA3BuildabilityGrid::areaTakes( area, placedWhat, placementType ) )
			continue;
		if( hasRejectedStatus( projector, area.statusToReject ) )
			continue;
		if( hasRejectedModelCondition( projector, area.modelConditionsToReject ) )
			continue;
		outRadius = area.radiusX;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool CC3BuildAssistant::isWithinProjectedBuildability( const Coord3D &worldPos, const ThingTemplate *build,
                                                       const Object *builderObject, const Player *player )
{
	if( build == nullptr || TheGameLogic == nullptr )
		return FALSE;
	const Player *owner = builderObject != nullptr ? builderObject->getControllingPlayer() : player;
	if( owner == nullptr )
		return FALSE;

	const RA3ProjectedBuildabilityInfo *buildInfo = RA3ProjectedBuildabilityInfo::of( build );
	if( buildInfo == nullptr || buildInfo->m_placementType.isEmpty() )
		return FALSE;

	const Bool mustMatchPlayerOrAlly = buildInfo->m_buildInProximityToSamePlayerStructure;
	const Bool campaign = isCampaignGame();
	const Int playerIndex = owner->getPlayerIndex();

	for( Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject() )
	{
		if( o->isEffectivelyDead() )
			continue;
		// CC3 1.9 0x57472E: PartitionFilterFreeOfFog(playerIndex) -- accepts only OBJECTSHROUD_CLEAR
		if( playerIndex >= 0 && o->getShroudedStatus( playerIndex ) != OBJECTSHROUD_CLEAR )
			continue;
		// CC3 1.9 0x66DF4D (+593) + 0x5E0F46 (PartitionFilterRelationshipAndSingleKindof, kind 269 PROJECT_BUILDABILITY_FOR_ALLIES)
		if( mustMatchPlayerOrAlly )
		{
			if( o->getControllingPlayer() != owner )
			{
				if( campaign || !hasNamedKind( o, "PROJECT_BUILDABILITY_FOR_ALLIES" ) )
					continue;
				const Relationship rel = builderObject != nullptr ? builderObject->getRelationship( o )
				                                                  : owner->getRelationship( o->getTeam() );
				if( rel != ALLIES )
					continue;
			}
		}

		const RA3ProjectedBuildabilityInfo *projInfo = RA3ProjectedBuildabilityInfo::of( o->getTemplate() );
		if( projInfo == nullptr || projInfo->m_areas.empty() )
			continue;

		for( const RA3ProjectedBuildabilityInfo::Area &area : projInfo->m_areas )
		{
			if( area.radiusX <= 0.0f )
				continue;
			if( !RA3BuildabilityGrid::areaTakes( area, build, buildInfo->m_placementType ) )
				continue;
			if( hasRejectedStatus( o, area.statusToReject ) )
				continue;
			if( hasRejectedModelCondition( o, area.modelConditionsToReject ) )
				continue;
			const Real dx = o->getPosition()->x - worldPos.x;
			const Real dy = o->getPosition()->y - worldPos.y;
			// CC3 1.9 0x5EE91F: strict `<` 2D center-to-center radius check (`r*r > dx*dx + dy*dy`).
			if( dx * dx + dy * dy < area.radiusX * area.radiusX )
				return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
const char *CC3BuildAssistant::whyNotHere( const Object *yard, const ThingTemplate *what, const Coord3D &pos, Real angle )
{
	if( yard == nullptr || what == nullptr || !TheBuildAssistant )
		return "no such object";
	Player *player = yard->getControllingPlayer();
	if( player == nullptr )
		return "no such object";

	const LegalBuildCode code = TheBuildAssistant->isLocationLegalToBuild(
		&pos, what, angle, CC3_YARD_PLACE_OPTIONS, yard, player );
	switch( code )
	{
		case LBC_OK:
			return nullptr;
		case LBC_SHROUD:
			return "not where the player may build";
		case LBC_RESTRICTED_TERRAIN:
			return "the ground is not free: it may not stand there (land, water, a cliff, the map's edge)";
		case LBC_NOT_FLAT_ENOUGH:
			return "the ground is not free: not flat enough";
		case LBC_TOO_CLOSE_TO_SUPPLIES:
			return "the ground is not free: too close to supplies";
		case LBC_NO_CLEAR_PATH:
			return "the ground is not free: no clear path";
		case LBC_OBJECTS_IN_THE_WAY:
		default:
			return "the ground is not free: something is in the way";
	}
}

//-------------------------------------------------------------------------------------------------
void CC3BuildAssistant::iterateFootprintCC3( const ThingTemplate *build, Real buildOrientation, const Coord3D *worldPos,
                                             Real sampleResolution, IterateFootprintFunc func, void *funcUserData ) const
{
	if( build == nullptr || worldPos == nullptr || func == nullptr )
		return;

	// CC3 1.9 0x567057: iterate each active geometry shape (or primary template geometry) in local space at `sampleResolution`.
	const GeometryInfo &geom = build->getTemplateGeometryInfo();
	const Real c = DETMATH_cosf( buildOrientation );
	const Real s = DETMATH_sinf( buildOrientation );

	auto sampleShape = [&]( GeometryType type, Real major, Real minor, Real ox, Real oy )
	{
		const Real halfW = major;
		const Real halfH = ( type == GEOMETRY_BOX ) ? minor : major;
		for( Real y = -halfH; y < halfH + sampleResolution; y += sampleResolution )
		{
			const Real sy = ( y > halfH ) ? halfH : y;
			for( Real x = -halfW; x < halfW + sampleResolution; x += sampleResolution )
			{
				const Real sx = ( x > halfW ) ? halfW : x;
				if( type != GEOMETRY_BOX && ( sx * sx + sy * sy > halfW * halfW ) )
					continue;
				const Real lx = ox + sx;
				const Real ly = oy + sy;
				Coord3D pt;
				pt.x = worldPos->x + lx * c - ly * s;
				pt.y = worldPos->y + lx * s + ly * c;
				pt.z = TheTerrainLogic->getGroundHeight( pt.x, pt.y );
				func( &pt, funcUserData );
			}
		}
	};

	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf( geom );
	if( shapes != nullptr && !shapes->empty() )
	{
		for( const RA3GeometryShape &sh : *shapes )
			sampleShape( sh.type, sh.majorRadius, sh.minorRadius, sh.x, sh.y );
		return;
	}
	sampleShape( geom.getGeomType(), geom.getMajorRadius(), geom.getMinorRadius(), 0.0f, 0.0f );
}

//-------------------------------------------------------------------------------------------------
LegalBuildCode CC3BuildAssistant::isLocationClearOfObjectsCC3( const Coord3D *worldPos, const ThingTemplate *build,
                                                               Real angle, const Object *builderObject,
                                                               UnsignedInt options, Player *thePlayer )
{
	if( worldPos == nullptr || build == nullptr || ThePartitionManager == nullptr )
		return LBC_GENERIC_FAILURE;

	const Player *owner = builderObject != nullptr ? builderObject->getControllingPlayer() : thePlayer;
	const Int playerIndex = owner != nullptr ? owner->getPlayerIndex() : -1;
	const Bool onlyCheckEnemies = BitIsSet( options, NO_ENEMY_OBJECT_OVERLAP ) && !BitIsSet( options, NO_OBJECT_OVERLAP );
	const Bool ignoreStealthed = BitIsSet( options, IGNORE_STEALTHED );
	const Bool ignoreBuilder = BitIsSet( options, IGNORE_BUILDER );
	const RA3ProjectedBuildabilityInfo *buildInfo = RA3ProjectedBuildabilityInfo::of( build );
	const GeometryInfo &buildGeom = build->getTemplateGeometryInfo();

	Real buildBox2D[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	computeWorldAABB2D( buildGeom, *worldPos, angle, buildBox2D );

	// CC3 1.9 0x574068 + 0x65928B: 3D geometry overlap + existing factories' NaturalRallyPoint exit ray intersection.
	const Real scanRange = buildGeom.getBoundingSphereRadius() + 80.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( worldPos, scanRange, FROM_BOUNDINGSPHERE_2D );
	MemoryPoolObjectHolder hold( iter );

	for( Object *them = iter->first(); them != nullptr; them = iter->next() )
	{
		// 1. Test 0x65928B collision (3D geometry OR existing structure's exit segment).
		Bool collides = ThePartitionManager->geomCollidesWithGeom(
			worldPos, buildGeom, angle, them->getPosition(), them->getGeometryInfo(), them->getOrientation() );
		if( !collides && them->isKindOf( KINDOF_STRUCTURE ) )
		{
			for( BehaviorModule **m = them->getBehaviorModules(); m != nullptr && *m != nullptr; ++m )
			{
				const ExitInterface *exitIf = (*m)->getUpdateExitInterface();
				if( exitIf == nullptr )
					continue;
				Coord3D exitPos;
				if( exitIf->getNaturalRallyPoint( exitPos, TRUE ) )
				{
					const Coord3D *tp = them->getPosition();
					if( segmentIntersectsAABB2D( buildBox2D, tp->x, tp->y, exitPos.x - tp->x, exitPos.y - tp->y ) )
					{
						collides = TRUE;
						break;
					}
				}
			}
		}
		if( !collides )
			continue;

		// 2. CC3 1.9 0x574068 line 25573: BuildOnRequiredObjectKindOf exemption (e.g. AlienSporePod on TIBERIUM_FIELD / HARVESTABLE).
		if( buildInfo != nullptr && !buildInfo->m_buildOnRequiredObjectKindOf.empty() )
		{
			Bool matchesRequired = FALSE;
			for( const AsciiString &req : buildInfo->m_buildOnRequiredObjectKindOf )
			{
				if( hasNamedKind( them, req.str() ) )
				{
					matchesRequired = TRUE;
					break;
				}
			}
			if( matchesRequired )
				continue;
		}

		if( ignoreBuilder && them == builderObject )
			continue;

		if( RA3WeaponStatuses::isOn( them, "NOT_IN_WORLD" ) )
			continue;

		const Relationship rel = builderObject != nullptr ? builderObject->getRelationship( them )
		                                                  : ( owner != nullptr ? owner->getRelationship( them->getTeam() ) : NEUTRAL );

		// CC3 1.9 0x574068 line 25578: shrouded/fogged or undetected stealthed objects do not reveal themselves via UI ghost feedback.
		if( ignoreStealthed && playerIndex >= 0 )
		{
			const ObjectShroudStatus sh = them->getShroudedStatus( playerIndex );
			if( sh == OBJECTSHROUD_SHROUDED || sh == OBJECTSHROUD_FOGGED )
				continue;
			if( rel != ALLIES && them->testStatus( OBJECT_STATUS_STEALTHED ) &&
			    !them->testStatus( OBJECT_STATUS_DETECTED ) && !them->testStatus( OBJECT_STATUS_DISGUISED ) )
				continue;
		}

		if( isRemovableForConstruction( them ) )
			continue;

		// CC3 1.9 0x574068 lines 25583-25596: AIRCRAFT (14), INERT (91), MINE, airborne, TAINT (155), BEACON, CRUSHABLE_OBSTACLE (242), CAN_TOPPLE (199).
		if( them->isKindOf( KINDOF_AIRCRAFT ) || them->isKindOf( KINDOF_INERT ) || them->isKindOf( KINDOF_MINE ) ||
		    them->isAirborneTarget() || hasNamedKind( them, "BEACON" ) || hasNamedKind( them, "TAINT" ) ||
		    hasNamedKind( them, "CRUSHABLE_OBSTACLE" ) || hasNamedKind( them, "CAN_TOPPLE" ) )
			continue;

		// CC3 1.9 0x574068 lines 25598-25609: IMMOBILE always blocks (unless NO_ENEMY_OBJECT_OVERLAP and non-enemy);
		// mobile units block ONLY when ENEMIES (friendly/allied/neutral mobile units are nudged out on placement by 0x574D17).
		if( them->isKindOf( KINDOF_IMMOBILE ) )
		{
			if( !onlyCheckEnemies || rel == ENEMIES )
				return LBC_OBJECTS_IN_THE_WAY;
		}
		else if( rel == ENEMIES )
		{
			return LBC_OBJECTS_IN_THE_WAY;
		}
	}

	// 3. CC3 1.9 0x574068 lines 25629-25705: new structure's own factory exit corridor check.
	if( !onlyCheckEnemies && !ignoreStealthed && !ignoreBuilder )
	{
		// Note: UI preview passes IGNORE_STEALTHED (0x40), whereas CC3 1.9 UI passes 0x048F (no 0x40) so factory exit IS checked in UI preview!
		// Therefore we run the factory exit check whenever !onlyCheckEnemies && !ignoreBuilder.
	}
	if( !onlyCheckEnemies && !ignoreBuilder )
	{
		Coord3D exitLocal;
		if( getTemplateExitLocalVector( build, exitLocal ) )
		{
			const Real c = DETMATH_cosf( angle );
			const Real s = DETMATH_sinf( angle );
			Coord3D exitEnd;
			exitEnd.x = worldPos->x + exitLocal.x * c - exitLocal.y * s;
			exitEnd.y = worldPos->y + exitLocal.x * s + exitLocal.y * c;
			exitEnd.z = worldPos->z;

			const Real dx = exitEnd.x - worldPos->x;
			const Real dy = exitEnd.y - worldPos->y;
			const Real halfLen = 0.5f * sqrtf( dx * dx + dy * dy );
			if( halfLen > 0.01f )
			{
				Coord3D mid;
				mid.x = 0.5f * ( worldPos->x + exitEnd.x );
				mid.y = 0.5f * ( worldPos->y + exitEnd.y );
				mid.z = worldPos->z;
				const Real exitAngle = DETMATH_atan2f( dy, dx );

				if( isPointImpassableForExitCC3( exitEnd ) || isPointImpassableForExitCC3( mid ) )
					return LBC_OBJECTS_IN_THE_WAY;

				const GeometryInfo exitBox( GEOMETRY_BOX, FALSE, 1.0f, halfLen, 15.0f );
				PartitionFilterAcceptByKindOf structFilter( MAKE_KINDOF_MASK( KINDOF_STRUCTURE ), KINDOFMASK_NONE );
				PartitionFilterFreeOfFog fogFilter( playerIndex >= 0 ? playerIndex : 0 );
				PartitionFilter *filters[3] = { &structFilter, playerIndex >= 0 ? &fogFilter : nullptr, nullptr };
				SimpleObjectIterator *sIter = ThePartitionManager->iterateObjectsInRange(
					worldPos, buildGeom.getBoundingCircleRadius() * 2.0f + halfLen * 2.0f, FROM_CENTER_2D, filters );
				MemoryPoolObjectHolder sHold( sIter );
				for( Object *st = sIter->first(); st != nullptr; st = sIter->next() )
				{
					if( isRemovableForConstruction( st ) || hasNamedKind( st, "CRUSHABLE_OBSTACLE" ) || hasNamedKind( st, "CAN_TOPPLE" ) )
						continue;
					if( ThePartitionManager->geomCollidesWithGeom(
							st->getPosition(), st->getGeometryInfo(), st->getOrientation(), &mid, exitBox, exitAngle ) )
						return LBC_OBJECTS_IN_THE_WAY;
				}
			}
		}
	}

	return LBC_OK;
}

//-------------------------------------------------------------------------------------------------
LegalBuildCode CC3BuildAssistant::isLocationLegalToBuild( const Coord3D *worldPos, const ThingTemplate *build,
                                                          Real angle, UnsignedInt options,
                                                          const Object *builderObject, Player *player )
{
	if( !freePlacementOn() )
		return RA3BuildAssistant::isLocationLegalToBuild( worldPos, build, angle, options, builderObject, player );
	if( worldPos == nullptr || build == nullptr || TheTerrainLogic == nullptr )
		return LBC_GENERIC_FAILURE;

	// 1. CC3 1.9 0x57472E lines 25303-25325: circular ProjectedBuildabilityInfo & fog check when requested and not IGNORE_BUILDER.
	if( BitIsSet( options, CC3_CHECK_PROJECTED_BUILDABILITY ) && !BitIsSet( options, IGNORE_BUILDER ) )
	{
		if( !isWithinProjectedBuildability( *worldPos, build, builderObject, player ) )
			return LBC_SHROUD;
	}

	if( BitIsSet( options, SHROUD_REVEALED ) && ThePartitionManager != nullptr )
	{
		const Player *owner = builderObject != nullptr ? builderObject->getControllingPlayer() : player;
		if( owner != nullptr && ThePartitionManager->getShroudStatusForPlayer( owner->getPlayerIndex(), worldPos ) != CELLSHROUD_CLEAR )
			return LBC_SHROUD;
	}

	// 2. CC3 1.9 0x57472E lines 25326-25334: strict playable map extent check.
	Region3D mapExtent;
	TheTerrainLogic->getExtent( &mapExtent );
	if( worldPos->x <= mapExtent.lo.x || worldPos->x >= mapExtent.hi.x ||
	    worldPos->y <= mapExtent.lo.y || worldPos->y >= mapExtent.hi.y )
		return LBC_RESTRICTED_TERRAIN;

	Coord3D standsAt = *worldPos;
	Real seaZ = 0.0f;
	if( TheTerrainLogic->isUnderwater( standsAt.x, standsAt.y, &seaZ ) && seaZ > standsAt.z )
		standsAt.z = seaZ;

	// 3. CC3 1.9 0x57472E lines 25342-25380: 3D geometry & factory exit overlap check (0x574068).
	if( BitIsSet( options, NO_OBJECT_OVERLAP ) || BitIsSet( options, NO_ENEMY_OBJECT_OVERLAP ) )
	{
		const LegalBuildCode clearCode = isLocationClearOfObjectsCC3( &standsAt, build, angle, builderObject, options, player );
		if( clearCode != LBC_OK )
			return clearCode;
	}

	// 4. CC3 1.9 0x57472E lines 25381-25402: SupplyBuildBorder (+2764 = 20.0 in gamedata.ini) against KINDOF_SUPPLY_SOURCE (0x58).
	const Real supplyBorder = TheGlobalData->m_SupplyBuildBorder;
	if( ( build->isKindOf( KINDOF_CANNOT_BUILD_NEAR_SUPPLIES ) || hasNamedKind( build, "CANNOT_BUILD_NEAR_SUPPLIES" ) ) &&
	    supplyBorder > 0.0f && ThePartitionManager != nullptr )
	{
		PartitionFilterAcceptByKindOf f1( MAKE_KINDOF_MASK( KINDOF_SUPPLY_SOURCE ), KINDOFMASK_NONE );
		PartitionFilter *filters[] = { &f1, nullptr };
		const Real range = build->getTemplateGeometryInfo().getBoundingCircleRadius() + supplyBorder * 2.0f;
		if( Object *tooClose = ThePartitionManager->getClosestObject( &standsAt, range, FROM_CENTER_2D, filters ) )
		{
			GeometryInfo wide = tooClose->getGeometryInfo();
			wide.expandFootprint( supplyBorder );
			if( ThePartitionManager->geomCollidesWithGeom(
					&standsAt, build->getTemplateGeometryInfo(), angle,
					tooClose->getPosition(), wide, tooClose->getOrientation() ) )
				return LBC_TOO_CLOSE_TO_SUPPLIES;
		}
	}

	// 5. CC3 1.9 0x57472E lines 25403-25410: CLEAR_PATH for KINDOF_DOZER only.
	if( BitIsSet( options, CLEAR_PATH ) && builderObject != nullptr && builderObject->isKindOf( KINDOF_DOZER ) )
	{
		const AIUpdateInterface *ai = builderObject->getAIUpdateInterface();
		if( ai == nullptr || !ai->isQuickPathAvailable( &standsAt ) )
			return LBC_NO_CLEAR_PATH;
	}

	// 6. CC3 1.9 0x57472E lines 25411-25468: layer check + two-pass footprint sampling at 30.0f then 10.0f (0x567057 + 0x56F3B9).
	if( BitIsSet( options, TERRAIN_RESTRICTIONS ) )
	{
		const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination( &standsAt );
		if( layer != LAYER_GROUND && !( layer == LAYER_WALL && hasNamedKind( build, "WALL_SEGMENT" ) ) )
			return LBC_RESTRICTED_TERRAIN;

		CC3SampleBuildData sampleData;
		sampleData.build = build;
		sampleData.ignoreObj = BitIsSet( options, IGNORE_BUILDER ) ? builderObject : nullptr;
		sampleData.mapRegion = mapExtent;
		sampleData.terrainRestricted = FALSE;
		sampleData.hiZ = -1.0e9f;
		sampleData.loZ = 1.0e9f;

		iterateFootprintCC3( build, angle, &standsAt, 30.0f, checkSampleBuildLocationCC3, &sampleData );
		if( sampleData.terrainRestricted )
			return LBC_RESTRICTED_TERRAIN;
		if( sampleData.hiZ >= sampleData.loZ &&
		    sampleData.hiZ - sampleData.loZ > TheGlobalData->m_allowedHeightVariationForBuilding )
			return LBC_NOT_FLAT_ENOUGH;

		iterateFootprintCC3( build, angle, &standsAt, 10.0f, checkSampleBuildLocationCC3, &sampleData );
		if( sampleData.terrainRestricted )
			return LBC_RESTRICTED_TERRAIN;
		if( sampleData.hiZ >= sampleData.loZ &&
		    sampleData.hiZ - sampleData.loZ > TheGlobalData->m_allowedHeightVariationForBuilding )
			return LBC_NOT_FLAT_ENOUGH;
	}

	return LBC_OK;
}

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 0x568F7F: removable for construction (not INERT, not TAINT/BEACON, not DONT_CLEAR_FOR_BUILD; SHRUBBERY, CLEARED_BY_BUILD, or dead).
Bool CC3BuildAssistant::isRemovableForConstruction( Object *obj )
{
	if( !freePlacementOn() )
		return RA3BuildAssistant::isRemovableForConstruction( obj );
	if( obj == nullptr || obj->isKindOf( KINDOF_INERT ) || hasNamedKind( obj, "TAINT" ) ||
	    RA3WeaponStatuses::isOn( obj, "DONT_CLEAR_FOR_BUILD" ) )
		return FALSE;
	return obj->isKindOf( KINDOF_SHRUBBERY ) || obj->isKindOf( KINDOF_CLEARED_BY_BUILD ) || obj->isEffectivelyDead();
}

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 0x571106: topple CAN_TOPPLE / CRUSHABLE_OBSTACLE props away from building center, destroy removable objects & visual trees/props.
void CC3BuildAssistant::clearRemovableForConstructionCC3( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle )
{
	if( whatToBuild == nullptr || pos == nullptr || ThePartitionManager == nullptr )
		return;
	const GeometryInfo &shape = whatToBuild->getTemplateGeometryInfo();
	PartitionFilterRA3Props allProps;
	PartitionFilterWouldCollide meets( *pos, shape, angle, true );
	PartitionFilter *filters[] = { &allProps, &meets, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
		pos, shape.getBoundingSphereRadius() * 1.1f, FROM_BOUNDINGSPHERE_3D, filters );
	MemoryPoolObjectHolder hold( iter );
	for( Object *them = iter->first(); them != nullptr; them = iter->next() )
	{
		if( them->isKindOf( KINDOF_ALWAYS_SELECTABLE ) || RA3WeaponStatuses::isOn( them, "DONT_CLEAR_FOR_BUILD" ) )
			continue;
		if( hasNamedKind( them, "CAN_TOPPLE" ) || hasNamedKind( them, "CRUSHABLE_OBSTACLE" ) )
		{
			Coord3D away;
			away.set( them->getPosition()->x - pos->x, them->getPosition()->y - pos->y, 0.0f );
			RA3ToppleUpdate *topple = RA3ToppleUpdate::of( them );
			if( topple != nullptr && topple->isAbleToBeToppled() )
			{
				topple->applyTopplingForce( &away, 1.0f, 0 );
				continue;
			}
			TheGameLogic->destroyObject( them );
			continue;
		}
		if( isRemovableForConstruction( them ) )
			TheGameLogic->destroyObject( them );
	}
	if( TheTerrainVisual != nullptr )
		TheTerrainVisual->removeTreesAndPropsForConstruction( pos, shape, angle );
}

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 0x574D17: drop paths through construction site and send idle friendly/neutral mobile units aside.
Bool CC3BuildAssistant::moveObjectsForConstructionCC3( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle,
                                                       Player *playerToBuild, const Object *ignore )
{
	if( whatToBuild == nullptr || pos == nullptr || playerToBuild == nullptr || ThePartitionManager == nullptr )
		return FALSE;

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
		if( ai == nullptr || them->isEffectivelyDead() || !isAskedToMoveCC3( them ) || them == ignore ||
		    them->isKindOf( KINDOF_IMMOBILE ) || isAtAirfieldCC3( them ) || them->isKindOf( KINDOF_ALWAYS_SELECTABLE ) ||
		    isRemovableForConstruction( them ) )
			continue;
		const Relationship rel = playerToBuild->getRelationship( them->getTeam() );
		if( rel == ENEMIES )
		{
			allAside = FALSE;
			continue;
		}
		const Real distance = GameLogicRandomValueReal( 0.5f, 1.5f ) * clear;
		const Real heading = GameLogicRandomValueReal( -PI, PI );
		Vector3 off( distance, 0.0f, 0.0f );
		off.Rotate_Z( heading );
		if( RA3Push::stillMoving( them ) || isDockingCC3( ai ) )
			continue;
		Coord3D to;
		to.set( pos->x + off.X, pos->y + off.Y, pos->z + off.Z );
		onToldAside( them );
		{
			const RA3Orders::AsCommand asCommand;
			ai->aiMoveToPositionEvenIfSleeping( &to, CMD_FROM_AI );
		}
	}
	return allAside;
}

//-------------------------------------------------------------------------------------------------
Bool CC3BuildAssistant::clearForConstruction( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle,
                                              Player *playerToBuild, const Object *ignore )
{
	if( !freePlacementOn() )
		return RA3BuildAssistant::clearForConstruction( whatToBuild, pos, angle, playerToBuild, ignore );
	if( whatToBuild == nullptr || pos == nullptr || playerToBuild == nullptr )
		return FALSE;
	clearRemovableForConstructionCC3( whatToBuild, pos, angle );
	return moveObjectsForConstructionCC3( whatToBuild, pos, angle, playerToBuild, ignore );
}
