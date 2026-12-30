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

// CC3BuildAssistant.h -- Command & Conquer 3 / Kane's Wrath free-coordinate building placement
// (CC3 1.9 IDA: vtable 0xA6B82C, ctor 0x56ECFB, isLocationLegalToBuild 0x57472E, isLocationClearOfObjects 0x574068,
// PartitionFilterWouldCollideGeomAndExit 0x65928B, iterateFootprint 0x567057 + checkSampleBuildLocation 0x56F3B9,
// PartitionFilterWithinProjectedBuildabilityRadius 0x5EE91F, clearRemovable 0x571106, moveObjects 0x574D17).

#pragma once

#include "Common/RA3BuildAssistant.h"

class CC3BuildAssistant : public RA3BuildAssistant
{
public:
	enum CC3LegalToBuildOptions : UnsignedInt
	{
		/// CC3 1.9 0x57472E: check circular ProjectedBuildabilityInfo radius when (options & 0x0800) == 0.
		CC3_CHECK_PROJECTED_BUILDABILITY = 0x00100000u,
		/// CC3 1.9 0xA139D1 UI / yard placement options (0x048F): terrain, overlap, ignore-stealthed, projected buildability.
		CC3_YARD_PLACE_OPTIONS = TERRAIN_RESTRICTIONS | NO_OBJECT_OVERLAP | IGNORE_STEALTHED | FAIL_STEALTHED_WITHOUT_FEEDBACK | CC3_CHECK_PROJECTED_BUILDABILITY,
		/// CC3 1.9 0x6E44AB Skirmish AI placement options (0x0405): terrain, overlap, projected buildability.
		CC3_AI_PLACE_OPTIONS = TERRAIN_RESTRICTIONS | NO_OBJECT_OVERLAP | CC3_CHECK_PROJECTED_BUILDABILITY,
		/// CC3 1.9 rebuild placement options without projected buildability when rebuilding from MCV/core.
		CC3_AI_REBUILD_CORE_OPTIONS = TERRAIN_RESTRICTIONS | NO_OBJECT_OVERLAP,
	};

	/// Active iff Sage::tiberiumGame() (CC3 & KW) and GGC_CC3_BUILD_PLACEMENT_OLD != 1.
	static Bool freePlacementOn();

	/// CC3 1.9 0x7DDE79 -> 0x7DDDB1: whether live object `projector` projects a DecalCloud buildability circle
	/// for `localPlayer` (and `placedWhat`, or any structure when `placedWhat == nullptr`), outputting `outRadius`.
	static Bool projectsBuildabilityForFeedback( const Object *projector, const ThingTemplate *placedWhat,
	                                             const Object *builderObject, const Player *localPlayer, Real &outRadius );

	/// CC3 1.9 0x57472E + 0x5EE91F + 0x5E0F46 + 0x66DF4D: whether `worldPos` lies inside a valid circular
	/// ProjectedBuildabilityInfo radius for `build` placed by `builderObject` / `player`.
	static Bool isWithinProjectedBuildability( const Coord3D &worldPos, const ThingTemplate *build,
	                                           const Object *builderObject, const Player *player );

	/// CC3 1.9 0xA139D1 -> 0x57472E: construction yard placement legality check (nullptr = legal, else reason string).
	static const char *whyNotHere( const Object *yard, const ThingTemplate *what, const Coord3D &pos, Real angle );

	virtual LegalBuildCode isLocationLegalToBuild( const Coord3D *worldPos, const ThingTemplate *build, Real angle,
	                                               UnsignedInt options, const Object *builderObject, Player *player ) override;
	virtual Bool clearForConstruction( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle,
	                                   Player *playerToBuild, const Object *ignore = nullptr ) override;
	virtual Bool isRemovableForConstruction( Object *obj ) override;

private:
	LegalBuildCode isLocationClearOfObjectsCC3( const Coord3D *worldPos, const ThingTemplate *build, Real angle,
	                                            const Object *builderObject, UnsignedInt options, Player *thePlayer );
	void iterateFootprintCC3( const ThingTemplate *build, Real buildOrientation, const Coord3D *worldPos,
	                          Real sampleResolution, IterateFootprintFunc func, void *funcUserData ) const;
	void clearRemovableForConstructionCC3( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle );
	Bool moveObjectsForConstructionCC3( const ThingTemplate *whatToBuild, const Coord3D *pos, Real angle,
	                                    Player *playerToBuild, const Object *ignore );
};
