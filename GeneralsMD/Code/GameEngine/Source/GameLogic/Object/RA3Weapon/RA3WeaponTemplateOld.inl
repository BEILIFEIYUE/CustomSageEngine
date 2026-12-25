// RA3WeaponTemplateOld.inl -- what RA3WeaponTemplate.cpp did before, for its switches alone.

/// GGC_RA3_CONTACT_POINTS_OLD=1, and Uprising's
static Bool ra3PickContactPointOld( const Object *victim, const Coord3D *from, const RA3WeaponTemplate *weapon, Coord3D &local, Bool &fixed )
{
	const std::vector<Coord3D> &points = RA3GeometryInfo::of(victim->getTemplate()).getContactPoints();
	fixed = victim->isKindOf( KINDOF_STRUCTURE ) || victim->isKindOf( KINDOF_IMMOBILE );
	// OpenCNC (rules 4, E275 12-18, TARGET_BONE: WC16-2, 747810 -> 725D90, E1 + E2) when target is a structure or immobile and the
	// weapon specifies PreferredTargetBone (AlliedBaseDefenseAdvancedPrismLink = FX_WeaponA), look up the public bone first; if found,
	// use it directly and skip the 0..12345678 random draw. GGC_RA3_TARGET_BONE_OLD=1: draw as before
	if ( fixed && weapon != nullptr && weapon->getRA3PreferredTargetBone().isNotEmpty() && RA3WeaponTemplate::ra3TargetBoneOn() )
	{
		Coord3D boneWorld;
		if ( victim->getSingleLogicalBonePosition( weapon->getRA3PreferredTargetBone().str(), &boneWorld, nullptr ) )
		{
			ra3CpToLocal( victim, boneWorld, local );
			return TRUE;
		}
	}
	const char *reacquireGeomOld = GGC_LOGIC_ENV("GGC_RA3_REACQUIRE_GEOM_CP_OLD");
	const Bool allowVehicleGeom = !(reacquireGeomOld != nullptr && reacquireGeomOld[0] == '1') && victim->isKindOf( KINDOF_VEHICLE );
	if ( !fixed && points.empty() && !allowVehicleGeom )
		return FALSE;
	std::vector<RA3CpShape> shapes;
	ra3CpShapes( victim, shapes );
	if ( points.empty() && shapes.empty() )
		return FALSE;
	const Int n = (Int)points.size();
	const Int r = GameLogicRandomValue( 0, 12345678 );
	Coord3D p;
	p.zero();
	if ( n == 1 )
		p = points[0];
	else if ( n >= 2 )
	{
		const Int i = r % ( n - 1 );
		const Real t = (Real)( ( r >> 8 ) & 255 ) / 255.0f;
		p.x = t * points[i].x + ( 1.0f - t ) * points[i + 1].x;
		p.y = t * points[i].y + ( 1.0f - t ) * points[i + 1].y;
		p.z = t * points[i].z + ( 1.0f - t ) * points[i + 1].z;
	}
	else if ( allowVehicleGeom && !shapes.empty() )
	{
		// Retail 0x00747810 -> 0x00717190: ContactPointGeneration="VEHICLE" generates spread points within geometry volume
		const RA3CpShape &sh = shapes[(size_t)(r % (Int)shapes.size())];
		const Real ux = ( (Real)( ( r >> 3 ) & 255 ) / 127.5f ) - 1.0f;
		const Real uy = ( (Real)( ( r >> 11 ) & 255 ) / 127.5f ) - 1.0f;
		const Real uz = 0.25f + 0.60f * ( (Real)( ( r >> 17 ) & 63 ) / 63.0f );
		const Real rx = sh.major > 0.0f ? sh.major * 0.6f : 5.0f;
		const Real ry = ( sh.type == GEOMETRY_BOX && sh.minor > 0.0f ) ? sh.minor * 0.6f : rx;
		p.x = sh.x + ux * rx;
		p.y = sh.y + uy * ry;
		p.z = sh.z + uz * ( sh.height > 0.0f ? sh.height : rx );
	}
	Real top = 0.0f;
	for ( size_t i = 0; i < shapes.size(); ++i )
		if ( ra3CpTop( shapes[i] ) > top )
			top = ra3CpTop( shapes[i] );
	if ( p.z < 0.1f * top )
		p.z = 0.1f * top;
	if ( p.z > top )
		p.z = top;
	Bool inside = FALSE;
	for ( size_t i = 0; i < shapes.size() && !inside; ++i )
		inside = ra3CpInside( shapes[i], p );
	if ( !inside && !shapes.empty() )
		ra3CpCentre( shapes[0], 0.5f, p );
	if ( from != nullptr && !shapes.empty() && !( victim->isKindOf( KINDOF_INFANTRY ) && n == 1 ) )
	{
		Coord3D a;
		ra3CpToLocal( victim, *from, a );
		if ( !ra3CpRay( shapes, a, p ) )
		{
			Coord3D q;
			ra3CpCentre( shapes[GameLogicRandomValue( 0, (Int)shapes.size() - 1 )], 1.0f / 3.0f, q );
			if ( ra3CpRay( shapes, a, q ) )
				p = q;
			else
				p.zero();
		}
	}
	local = p;
	return TRUE;
}
