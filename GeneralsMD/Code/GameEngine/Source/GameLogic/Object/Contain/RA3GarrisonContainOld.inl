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

// RA3GarrisonContainOld.inl -- the end of RA3GarrisonContain.cpp: its functions as they were before GGC_RA3_GARRISON_POINTS_OLD,
// GGC_RA3_GARRISON_OWNER_OLD and GGC_RA3_GARRISON_OUT_OLD. Command & Conquer 3's and Kane's Wrath's garrisons still come here always
// (RA3OpenContainOld.inl).

/// before GGC_RA3_GARRISON_POINTS_OLD: one that does not shoot, or not that far, is at none
void RA3GarrisonContain::removeInvalidObjectsFromGarrisonPointsOld()
{
	if ( m_garrisonPointsInUse == 0 )
		return;

	for ( Int i = 0; i < MAX_GARRISON_POINTS_OLD; ++i )
	{
		Object *obj = m_whoIsAt[i] != INVALID_ID ? TheGameLogic->findObjectByID( m_whoIsAt[i] ) : nullptr;
		if ( obj )
		{
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			Bool targetIsValid = true;
			Object *goalObject = ai ? ai->getGoalObject() : nullptr;
			if ( goalObject )
			{
				Weapon *weapon = obj->getCurrentWeapon();
				if ( !weapon || !weapon->isWithinAttackRange( obj, goalObject ) )
					targetIsValid = false;
			}

			if ( !obj->testStatus( OBJECT_STATUS_IS_ATTACKING ) || !targetIsValid )
				removeObjectFromGarrisonPoint( obj );
		}
	}
}

void RA3GarrisonContain::recalcApparentControllingPlayerOld()
{
	if ( originalTeam() == nullptr )
		setOriginalTeam( getObject()->getTeam() );

	if ( getObject()->getTeam() == nullptr )
		setOriginalTeam( nullptr );

	if ( getContainCount() > 0 )
	{
		Object *rider = *getContainList().begin();
		Bool detected = rider->getStatusBits().test( OBJECT_STATUS_DETECTED );
		m_hideGarrisonedStateFromNonallies = ( !detected && ( getStealthUnitsContained() == getContainCount() ) );

		Player *controller = rider->getControllingPlayer();
		Team *team = controller ? controller->getDefaultTeam() : nullptr;
		const Player *original = originalTeam() ? originalTeam()->getControllingPlayer() : nullptr;
		if ( original && original->isPlayableSide() )
			team = nullptr;
		if ( team )
			getObject()->setTeam( team );
	}
	else
	{
		getObject()->setTeam( originalTeam() );
		m_hideGarrisonedStateFromNonallies = false;
	}

	Drawable *draw = getObject()->getDrawable();
	if ( draw )
	{
		Bool setModelGarrisoned = FALSE;
		if ( getContainCount() > 0 )
		{
			Object *occupant = *getContainList().begin();
			Bool detected = occupant->getStatusBits().test( OBJECT_STATUS_DETECTED );
			if ( detected || ( getApparentControllingPlayer( ThePlayerList->getLocalPlayer() ) == getObject()->getControllingPlayer() ) )
				setModelGarrisoned = TRUE;
		}

		if ( setModelGarrisoned )
			draw->setModelConditionState( MODELCONDITION_GARRISONED );
		else
			draw->clearModelConditionState( MODELCONDITION_GARRISONED );

		const Player *original = originalTeam() ? originalTeam()->getControllingPlayer() : nullptr;
		if ( !( original && original->isPlayableSide() ) )
		{
			ModelConditionFlags sides, side;
			sides.set( MODELCONDITION_USER_1 );
			sides.set( MODELCONDITION_USER_2 );
			sides.set( MODELCONDITION_USER_3 );
			if ( setModelGarrisoned )
			{
				const Player *p = getContainList().front()->getControllingPlayer();
				const AsciiString s = p ? p->getSide() : AsciiString::TheEmptyString;
				if ( s == "Allies" )
					side.set( MODELCONDITION_USER_1 );
				else if ( s == "Soviet" )
					side.set( MODELCONDITION_USER_2 );
				else if ( s == "Japan" )
					side.set( MODELCONDITION_USER_3 );
			}
			draw->clearAndSetModelConditionFlags( sides, side );
		}

		const Player *controller = getApparentControllingPlayer( ThePlayerList->getLocalPlayer() );
		if ( controller )
		{
			if ( TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT )
				draw->setIndicatorColor( controller->getPlayerNightColor() );
			else
				draw->setIndicatorColor( controller->getPlayerColor() );
		}

		if ( getContainCount() > 0 && m_garrisonPointsInitialized == FALSE )
			loadGarrisonPoints();
	}
}

void RA3GarrisonContain::exitObjectViaDoorOld( Object *exitObj )
{
	removeFromContain( exitObj );

	Coord3D startPosition = *getObject()->getPosition();
	Coord3D endPosition;
	Real exitAngle = getObject()->getOrientation();

	AIUpdateInterface *ai = exitObj->getAI();
	if ( ai && ai->hasCurLocomotor() )
	{
		// (7675D0, E1: 68B0B0 for its current locomotor; the building's +288, its bounding circle's radius, behind and in front)
		const Bool byMover = RA3Pathfinder::ra3ExitTerrainOn();
		const LocomotorSurfaceTypeMask legalSurf = ai->getCurLocomotorLegalSurfaces();
		auto mayStand = [&]( const Coord3D &at ) -> Bool
		{
			return byMover ? RA3Pathfinder::get()->ra3MoverMayBeOver( LAYER_GROUND, exitObj, at )
				: TheAI->pathfinder()->validMovementTerrain( LAYER_GROUND, legalSurf, &at );
		};
		if ( !mayStand( startPosition ) )
		{
			Real offset = byMover ? getObject()->getGeometryInfo().getBoundingCircleRadius() : getObject()->getGeometryInfo().getMajorRadius();
			startPosition.x -= offset * Cos( exitAngle );
			startPosition.y -= offset * Sin( exitAngle );
			if ( !mayStand( startPosition ) )
			{
				startPosition.x += 2 * offset * Cos( exitAngle );
				startPosition.y += 2 * offset * Sin( exitAngle );
				if ( !mayStand( startPosition ) )
					startPosition = *getObject()->getPosition();
			}
		}
	}

	if ( m_evacDisposition == EVAC_TO_LEFT || m_evacDisposition == EVAC_TO_RIGHT )
	{
		Real EVAC_SCALAR = ( m_evacDisposition == EVAC_TO_LEFT ? 1.0f : -1.0f );
		Real containerHalfLength = getObject()->getGeometryInfo().getMajorRadius();
		Real containerHalfWidth = getObject()->getGeometryInfo().getMinorRadius();

		Vector3 doorPosition;
		doorPosition.X = GameLogicRandomValueReal( -containerHalfLength / 4, containerHalfLength / 4 );
		doorPosition.Y = GameLogicRandomValueReal( containerHalfWidth / 2, containerHalfWidth * 2 ) * EVAC_SCALAR;
		doorPosition.Z = 0;

		Vector3 walkToPosition;
		walkToPosition.X = GameLogicRandomValueReal( -containerHalfLength, containerHalfLength );
		walkToPosition.Y = containerHalfWidth * 10 * EVAC_SCALAR;
		walkToPosition.Z = 0;

		const Matrix3D *mtx = getObject()->getTransformMatrix();
		mtx->Transform_Vector( *mtx, doorPosition, &doorPosition );
		startPosition.x = doorPosition.X;
		startPosition.y = doorPosition.Y;
		startPosition.z = doorPosition.Z;

		mtx->Transform_Vector( *mtx, walkToPosition, &walkToPosition );
		endPosition.x = walkToPosition.X;
		endPosition.y = walkToPosition.Y;
		endPosition.z = walkToPosition.Z;

		exitObj->setPosition( &startPosition );
		exitObj->setOrientation( exitAngle );
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		if ( ai )
		{
			RA3Pathfinder::get()->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &endPosition );
			std::vector<Coord3D> exitPath;
			exitPath.push_back( endPosition );
			ai->aiFollowPath( &exitPath, getObject(), CMD_FROM_AI );
			TheAI->pathfinder()->updateGoal( exitObj, &endPosition, TheTerrainLogic->getLayerForDestination( &endPosition ) );
		}
	}
	else
	{
		if ( isEnclosingContainerFor( exitObj ) )
		{
			exitObj->setPosition( &startPosition );
			exitObj->setPositionZ( TheTerrainLogic->getGroundHeight( startPosition.x, startPosition.y ) );
		}
		exitObj->setOrientation( exitAngle );
		TheAI->pathfinder()->addObjectToPathfindMap( exitObj );
		endPosition = startPosition;
		if ( ai )
		{
			RA3Pathfinder::get()->adjustExitPoint( exitObj, ai->getPathfindLocoProps(), &endPosition );
			std::vector<Coord3D> exitPath;
			exitPath.push_back( endPosition );
			ai->aiFollowPath( &exitPath, getObject(), CMD_FROM_AI );
			TheAI->pathfinder()->updateGoal( exitObj, &endPosition, TheTerrainLogic->getLayerForDestination( &endPosition ) );
		}
	}

	recalcApparentControllingPlayer();
}

/// the points of a file of version 1: who was where is found again, the points too (loadPostProcess)
void RA3GarrisonContain::loadOldPoints( Xfer *xfer )
{
	UnsignedShort count = 0;
	xfer->xferUnsignedShort( &count );
	for ( UnsignedShort i = 0; i < count; ++i )
	{
		ObjectID who, target;
		UnsignedInt placed, shown;
		DrawableID effect;
		xfer->xferObjectID( &who );
		xfer->xferObjectID( &target );
		xfer->xferUnsignedInt( &placed );
		xfer->xferUnsignedInt( &shown );
		xfer->xferDrawableID( &effect );
		if ( i < MAX_GARRISON_POINTS_OLD )
			m_whoIsAt[i] = who;
	}
	xfer->xferInt( &m_garrisonPointsInUse );
	xfer->xferUser( m_garrisonPoint, sizeof( m_garrisonPoint ) );
	xfer->xferBool( &m_garrisonPointsInitialized );
	m_garrisonPointsInitialized = FALSE;
	xfer->xferBool( &m_rallyValid );
	xfer->xferCoord3D( &m_exitRallyPoint );
}
