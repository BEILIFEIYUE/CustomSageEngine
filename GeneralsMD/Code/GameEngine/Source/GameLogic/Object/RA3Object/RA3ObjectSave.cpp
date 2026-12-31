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

// FILE: RA3ObjectSave.cpp /////////////////////////////////////////////////////////////////////////
// Desc:   a SAGE 2 object in a saved game: its own part of Object::xfer, in the same format
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Radar.h"
#include "Common/Team.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/WeaponSet.h"

//-------------------------------------------------------------------------------------------------
/** (CustomSageEngine) what Object::xfer has written for it since version 10, byte for byte: a save goes both ways. The version is read already.
	* 1.12's own save of an object has not been looked at */
void RA3ObjectExtension::xferObject(Xfer *xfer, Int version)
{
	Object *obj = m_object;
	const Bool loading = xfer->getXferMode() == XFER_LOAD;

	// who and where ----------------------------------------------------------------------------------
	ObjectID id = obj->m_id;
	xfer->xferObjectID( &id );
	obj->setID( id );
	Matrix3D transform = *obj->getTransformMatrix();
	xfer->xferMatrix3D( &transform );
	obj->setTransformMatrix( &transform );
	TeamID teamID = obj->m_team ? obj->m_team->getID() : TEAM_ID_INVALID;
	xfer->xferUser( &teamID, sizeof(TeamID) );
	xfer->xferObjectID( &obj->m_producerID );
	xfer->xferObjectID( &obj->m_builderID );
	Drawable *draw = obj->getDrawable();
	DrawableID drawID = draw ? draw->getID() : INVALID_DRAWABLE_ID;
	xfer->xferDrawableID( &drawID );
	if (draw && loading)
		draw->setID( drawID );
	xfer->xferAsciiString( &obj->m_name );

	// how it is, what it sees ------------------------------------------------------------------------
	obj->m_status.xfer( xfer );
	xfer->xferUnsignedByte( &obj->m_scriptStatus );
	xfer->xferUnsignedByte( &obj->m_privateStatus );
	xfer->xferSnapshot( &obj->m_geometryInfo );
	xfer->xferSnapshot( obj->m_partitionLastLook );
	xfer->xferSnapshot( obj->m_partitionRevealAllLastLook );
	xfer->xferSnapshot( obj->m_partitionLastShroud );
	xfer->xferPlayerArray( obj->m_visionSpiedBy, sizeof(Int) );
	xfer->xferPlayerMask( &obj->m_visionSpiedMask );
	xfer->xferReal( &obj->m_visionRange );
	xfer->xferReal( &obj->m_shroudClearingRange );
	xfer->xferReal( &obj->m_shroudRange );
	obj->m_disabledMask.xfer( xfer );
	xfer->xferBool( &obj->m_singleUseCommandUsed );
	static_assert(DISABLED_COUNT == 13, "another disabled type: another version of the save");
	for (Int type = 0; type < DISABLED_COUNT; ++type)
		xfer->xferUnsignedInt( &obj->m_disabledTillFrame[type] );

	// its team: only now, as joining it counts its power, which its statuses decide
	if (loading)
	{
		Team *team = TheTeamFactory->findTeamByID( teamID );
		if (team == nullptr)
			throw SC_INVALID_DATA;
		if (team != obj->m_team)
			changeTeam( team, TRUE );
	}
	xfer->xferUnsignedInt( &obj->m_smcUntil );
	if (loading && obj->m_radarData)
		TheRadar->removeObject( obj );		// (the radar's own part puts it back)

	if (Snapshot *experience = getExperienceSnapshot())
		xfer->xferSnapshot( experience );
	else
		xfer->xferSnapshot( obj->m_experienceTracker );
	if (!loading)
		obj->m_xferContainedByID = obj->m_containedBy ? obj->m_containedBy->getID() : INVALID_ID;
	xfer->xferObjectID( &obj->m_xferContainedByID );
	xfer->xferUnsignedInt( &obj->m_containedByFrame );
	xfer->xferReal( &obj->m_constructionPercent );
	xfer->xferUpgradeMask( &obj->m_objectUpgradesCompleted );
	if (version >= 13)
		xferUpgrades( xfer );
	xfer->xferAsciiString( &obj->m_originalTeamName );
	xfer->xferColor( &obj->m_indicatorColor );
	xfer->xferCoord3D( &obj->m_healthBoxOffset );

	xferAreas( xfer );
	xfer->xferUser( &obj->m_layer, sizeof(obj->m_layer) );
	xfer->xferUser( &obj->m_destinationLayer, sizeof(obj->m_destinationLayer) );
	xfer->xferBool( &obj->m_isSelectable );
	xfer->xferUnsignedInt( &obj->m_safeOcclusionFrame );
	xfer->xferUser( &obj->m_formationID, sizeof(obj->m_formationID) );
	if (obj->m_formationID != NO_FORMATION_ID)
		xfer->xferCoord2D( &obj->m_formationOffset );

	xferModules( xfer );
	xfer->xferObjectID( &obj->m_soleHealingBenefactorID );
	xfer->xferUnsignedInt( &obj->m_soleHealingBenefactorExpirationFrame );

	// its weapons: the flags first, as they choose the set -------------------------------------------
	obj->m_curWeaponSetFlags.xfer( xfer );
	xfer->xferUnsignedInt( &obj->m_weaponBonusCondition );
	xfer->xferUser( obj->m_lastWeaponCondition.data(), (Int)obj->m_lastWeaponCondition.size() );
	xfer->xferSnapshot( obj->m_weaponSet );
	obj->m_specialPowerBits.xfer( xfer );
	xfer->xferAsciiString( &obj->m_commandSetStringOverride );
	xfer->xferBool( &obj->m_modulesReady );
	xfer->xferBool( &obj->m_isReceivingDifficultyBonus );
	if (version >= 13)
		xfer->xferSnapshot( this );
}

//-------------------------------------------------------------------------------------------------
/// the areas of the map it is in, by their names
void RA3ObjectExtension::xferAreas(Xfer *xfer)
{
	Object *obj = m_object;
	xfer->xferByte( &obj->m_numTriggerAreasActive );
	xfer->xferUnsignedInt( &obj->m_enteredOrExitedFrame );
	xfer->xferICoord3D( &obj->m_iPos );
	if (obj->m_numTriggerAreasActive < 0 || obj->m_numTriggerAreasActive > Object::MAX_TRIGGER_AREA_INFOS)
		throw SC_INVALID_DATA;
	for (Int i = 0; i < obj->m_numTriggerAreasActive; ++i)
	{
		TTriggerInfo &area = obj->m_triggerInfo[i];
		AsciiString name;
		if (area.pTrigger)
			name = area.pTrigger->getTriggerName();
		xfer->xferAsciiString( &name );
		if (xfer->getXferMode() == XFER_LOAD)
			area.pTrigger = TheTerrainLogic->getTriggerAreaByName( name );
		xfer->xferByte( &area.entered );
		xfer->xferByte( &area.exited );
		xfer->xferByte( &area.isInside );
	}
}

//-------------------------------------------------------------------------------------------------
/** each module by the name of its tag, in a block of its own. Several may have one tag: the first of them in the file is the first of them
	* here. One the object has no more is passed over */
void RA3ObjectExtension::xferModules(Xfer *xfer)
{
	BehaviorModule **modules = m_object->m_behaviors;
	UnsignedShort count = 0;
	while (modules[count])
		++count;
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_SAVE)
	{
		for (BehaviorModule **m = modules; *m; ++m)
		{
			AsciiString tag = TheNameKeyGenerator->keyToName( (*m)->getModuleTagNameKey() );
			xfer->xferAsciiString( &tag );
			xfer->beginBlock();
			xfer->xferSnapshot( *m );
			xfer->endBlock();
		}
		return;
	}

	std::map<NameKeyType, Int> seen;		// how many of a tag have been read
	for (UnsignedShort n = 0; n < count; ++n)
	{
		AsciiString tag;
		xfer->xferAsciiString( &tag );
		const NameKeyType key = TheNameKeyGenerator->nameToKey( tag );
		Int before = seen[key]++;
		BehaviorModule *module = nullptr;
		for (BehaviorModule **m = modules; *m && module == nullptr; ++m)
			if ((*m)->getModuleTagNameKey() == key && before-- == 0)
				module = *m;
		const Int size = xfer->beginBlock();
		if (module)
			xfer->xferSnapshot( module );
		else
			xfer->skip( size );
		xfer->endBlock();
	}
}
