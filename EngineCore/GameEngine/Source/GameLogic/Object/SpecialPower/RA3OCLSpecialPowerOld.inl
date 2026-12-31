// RA3OCLSpecialPowerOld.inl: the power that makes things as it went before (CSE_RA3_OCL_POWER_OLD=1; Command & Conquer 3's games).
// Part of RA3OCLSpecialPower.cpp

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;
	if (!ra3ConditionsAllow( nullptr ))
		return;
	if( loc == nullptr )
		return;

	const RA3OCLSpecialPowerModuleData *modData = getRA3OCLSpecialPowerModuleData();
	Coord3D targetCoord = *loc;

	if( modData->m_isOCLAdjustPositionToPassable )
	{
		FindPositionOptions fpOptions;
		fpOptions.flags = FPF_CLEAR_CELLS_ONLY;
		fpOptions.maxRadius = RA3_OCL_MAX_ADJUST_RADIUS;
		if ( !ThePartitionManager->findPositionAround(&targetCoord, &fpOptions, &targetCoord) )
			targetCoord = *loc;
	}

	RA3SpecialPowerModule::doSpecialPowerAtLocation( &targetCoord, angle, commandOptions );

#if RETAIL_COMPATIBLE_CRC
	if (m_availableOnFrame == 0xFFFFFFFF)
		return;
#endif

	const ObjectID ra3First = TheGameLogic->getObjectIDCounter();
	const RA3ObjectCreationList *ocl = findOCL();

	Coord3D creationCoord;
	switch (modData->m_createLoc)
	{
		case RA3_OCL_CREATE_AT_EDGE_NEAR_SOURCE:
			creationCoord = TheTerrainLogic->findClosestEdgePoint( getObject()->getPosition() );
			snapEdgePlace( &creationCoord );
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_OCL_CREATE_AT_EDGE_NEAR_TARGET:
		case RA3_OCL_CREATE_AT_EDGE_NEAR_TARGET_AND_MOVE:
			// (7C8BB0: 1 and 2) only the second tells what it makes where the target is
			creationCoord = TheTerrainLogic->findClosestEdgePoint(&targetCoord);
			snapEdgePlace( &creationCoord );
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord,
				modData->m_createLoc == RA3_OCL_CREATE_AT_EDGE_NEAR_TARGET ? nullptr : &targetCoord, angle );
			break;
		case RA3_OCL_CREATE_AT_EDGE_FARTHEST_FROM_TARGET:
			creationCoord = TheTerrainLogic->findFarthestEdgePoint(&targetCoord);
			creationCoord.z += (Real)RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT;
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_OCL_CREATE_AT_LOCATION:
			if( ra3OffsetStart( targetCoord, &creationCoord ) )
			{
				RA3StrafeAreaUpdate::s_ra3SecondaryMade = TRUE;
				RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
				RA3StrafeAreaUpdate::s_ra3SecondaryMade = FALSE;
				break;
			}
			creationCoord = targetCoord;
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_OCL_USE_OWNER_OBJECT:
			creationCoord.set( targetCoord );
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle, false );
			break;
		case RA3_OCL_CREATE_ABOVE_LOCATION:
			creationCoord = targetCoord;
			creationCoord.z += (Real)RA3_OCL_CREATE_ABOVE_LOCATION_HEIGHT;
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		case RA3_OCL_CREATE_AT_EDGE_ALONG_PATH_LINE:
		{
			if( ra3PathLineOn() && !s_ra3FromAI )
			{
				if( !s_ra3AtPoints )
					fprintf( stderr, "[ra3power] frame %u: %s: path-line power with one point: nothing made (the original's 7C8BB0 has no case 10)\n",
							 TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u, getPowerName().str() );
				break;
			}
			if( ra3PathLineOn() )
				fprintf( stderr, "[ra3power] frame %u: %s: path-line power with one point from the AI: made as before (STAND-IN till the AI sends two places, SWP12)\n",
						 TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u, getPowerName().str() );
			Real dirX = 1, dirY = 0;
			if (angle != INVALID_ANGLE)
			{
				dirX = DETMATH_cosf(angle);
				dirY = DETMATH_sinf(angle);
			}
			else
			{
				const Real dx = targetCoord.x - getObject()->getPosition()->x, dy = targetCoord.y - getObject()->getPosition()->y;
				const Real len = sqrtf(dx * dx + dy * dy);
				if (len > 1.0f)
				{
					dirX = dx / len;
					dirY = dy / len;
				}
			}
			Region3D ext;
			TheTerrainLogic->getExtent(&ext);
			Real back = 1e9f;
			if (dirX > 0.001f) back = std::min(back, (targetCoord.x - ext.lo.x) / dirX);
			if (dirX < -0.001f) back = std::min(back, (targetCoord.x - ext.hi.x) / dirX);
			if (dirY > 0.001f) back = std::min(back, (targetCoord.y - ext.lo.y) / dirY);
			if (dirY < -0.001f) back = std::min(back, (targetCoord.y - ext.hi.y) / dirY);
			if (back > 1e8f || back < 0)
				back = 0;
			creationCoord.x = targetCoord.x - dirX * back;
			creationCoord.y = targetCoord.y - dirY * back;
			creationCoord.z = TheTerrainLogic->getGroundHeight(creationCoord.x, creationCoord.y);
			RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &targetCoord, angle );
			break;
		}
	}

	std::vector<ObjectID> ra3Made;
	// (784940) its ability of the same power keeps them, if it has one that does; else its monitor
	RA3OCLMonitorSpecialAbilityUpdate *const keeper = RA3OCLMonitorSpecialAbilityUpdate::of( getObject(), modData->m_specialPowerTemplate );
	if( keeper != nullptr || RA3InvalidTargetsDeathUpdate::ra3BeaconDeathOn() || RA3OCLMonitorUpdate::ra3MonitorOn() )
		for( ObjectID id = ra3First; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( Object *made = TheGameLogic->findObjectByID( id ) )
			{
				ra3Made.push_back( id );
				if( keeper != nullptr )
					keeper->take( made );
				else
					RA3OCLMonitorUpdate::ra3MonitorTake( getObject(), made );
			}
	const ObjectID ra3DestFirst = TheGameLogic->getObjectIDCounter();
	if( modData->m_destinationOCL )
		RA3ObjectCreationList::create( modData->m_destinationOCL, getObject(), &targetCoord, &targetCoord, angle );
	if( RA3InvalidTargetsDeathUpdate::ra3BeaconDeathOn() )
		for( ObjectID id = ra3DestFirst; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( Object *made = TheGameLogic->findObjectByID( id ) )
				RA3InvalidTargetsDeathUpdate::ra3BeaconTake( made, ra3Made );
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;
	if( !obj )
		return;
	if (!ra3ConditionsAllow( obj ))
		return;
	RA3ParabolicCurveUpdate::setPowerTarget( obj->getID() );
	doSpecialPowerAtLocationOld( obj->getPosition(), INVALID_ANGLE, commandOptions );
	RA3ParabolicCurveUpdate::setPowerTarget( INVALID_ID );
}

//-------------------------------------------------------------------------------------------------
void RA3OCLSpecialPower::doSpecialPowerOld( UnsignedInt commandOptions )
{
	if (getObject()->isDisabled())
		return;
	if (!ra3ConditionsAllow( nullptr ))
		return;

	Coord3D creationCoord;
	creationCoord.set( *getObject()->getPosition() );

	RA3SpecialPowerModule::doSpecialPowerAtLocation( &creationCoord, INVALID_ANGLE, commandOptions );

	const RA3ObjectCreationList *ocl = findOCL();
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	RA3ObjectCreationList::create( ocl, getObject(), &creationCoord, &creationCoord, false );
	if( RA3OCLMonitorSpecialAbilityUpdate *keeper = RA3OCLMonitorSpecialAbilityUpdate::of( getObject(), getRA3OCLSpecialPowerModuleData()->m_specialPowerTemplate ) )
		for( ObjectID id = first; id < TheGameLogic->getObjectIDCounter(); id = (ObjectID)( (Int)id + 1 ) )
			if( const Object *made = TheGameLogic->findObjectByID( id ) )
				keeper->take( made );
}
