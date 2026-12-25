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

// RA3BuildAssistant.h -- Red Alert 3's part of building and selling (BuildAssistant).

#pragma once

#include "Common/BuildAssistant.h"

/// SAGE 2.0's is [CDBBCC] (546590, vtable BEE6A8): +38h 552920 build now, +3Ch 8805C0 a line (nothing), +44h 54C760 can make, +48h 546680 possible
/// to make, +4Ch 54E400 sell, +50h 544D10 what a sale pays; 5535F0 may build there, 551B90 units off the place, 54C820 what goes from it.
class RA3BuildAssistant : public BuildAssistant
{
public:
	virtual void update() override;				///< for subsytem

	virtual Object *buildObjectNow( Object *constructorObject, const ThingTemplate *what, const Coord3D *pos, Real angle,
	                                Player *owningPlayer ) override;
	virtual void buildObjectLineNow( Object *constructorObject, const ThingTemplate *what, const Coord3D *start, const Coord3D *end,
	                                 Real angle, Player *owningPlayer ) override;
	virtual LegalBuildCode isLocationLegalToBuild( const Coord3D *worldPos, const ThingTemplate *build, Real angle, UnsignedInt options,
	                                               const Object *builderObject, Player *player ) override;
	virtual TileBuildInfo *buildTiledLocations( const ThingTemplate *thingBeingTiled, Real angle, const Coord3D *start, const Coord3D *end,
	                                            Real tilingSize, Int maxTiles, Object *builderObject ) override;
	virtual Bool isLineBuildTemplate( const ThingTemplate *tTemplate ) override;
	virtual CanMakeType canMakeUnit( Object *builder, const ThingTemplate *whatToBuild ) const override;
	virtual Bool isPossibleToMakeUnit( Object *builder, const ThingTemplate *whatToBuild ) const override;
	virtual void sellObject( Object *obj ) override;
	virtual Bool isSellable( const Object *obj ) const override;
	virtual Bool clearForConstruction( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle, Player *playerToBuild,
	                                   const Object *ignore ) override;
	virtual Bool isRemovableForConstruction( Object *obj ) override;

	/// whether build may stand on this ground (FALSE: it does not say); z: how high it stands there
	static Bool judgesGround( const ThingTemplate *build, const Coord3D &at, Int cellType, Real &z, Bool &allows );

private:
	LegalBuildCode isLocationClearOfObjects( const Coord3D *worldPos, const ThingTemplate *build, Real angle, const Object *builderObject,
	                                         UnsignedInt options, Player *thePlayer );
	void iterateFootprint( const ThingTemplate *build, Real buildOrientation, const Coord3D *worldPos, Real sampleResolution,
	                       IterateFootprintFunc func, void *funcUserData );
	Bool testsGround( const ThingTemplate *build, const Coord3D &pos, Real angle, LegalBuildCode &result ) const;
	Bool isFactoryBusy( const Object *factory ) const;
	Bool paysAsBuilt( const Object *factory, const ThingTemplate *what ) const;

	/// clear the area of removable objects for construction
	void clearRemovableForConstruction( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle );

	/// will move objects that can move out of the way.
	/// will return false if there are objects that cannot be moved out of the way.
	Bool moveObjectsForConstruction( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle, Player *playerToBuild,
	                                 const Object *ignore = nullptr );
};
