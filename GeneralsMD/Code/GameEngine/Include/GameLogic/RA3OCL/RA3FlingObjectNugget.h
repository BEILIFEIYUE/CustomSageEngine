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

// ---------------------------------------------------------------------------
// RA3FlingObjectNugget.h -- Standalone 1:1 FlingObjectNugget for Red Alert 3
// & Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0x8F46C9E2, exec=0x007799B0 -> 0x0075D740).
// Launches via native RA3ProjectileUpdate / RA3PhysicsBehavior without any
// synthetic RA3FlungUpdate module.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "GameLogic/RA3OCL/RA3OCNugget.h"

class Team;
class ThingTemplate;
namespace Sage { struct BinaryOCLFlingNugget; }

//-------------------------------------------------------------------------------------------------
class RA3FlingObjectNugget : public RA3OCNugget
{
public:
	RA3FlingObjectNugget();
	virtual ~RA3FlingObjectNugget() override = default;

	virtual Int orderKind() const override { return RA3_OCNUGGET_FLING_OBJECT; }

	virtual Object *create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0) const override;

	virtual Object *createForShotAt(const Object *shooter, const Coord3D &from, const Coord3D &place, Real angle) const override;

	static void parse(INI *ini, void *instance, void *store, const void *userData);
	void bindFromSageBinary(const Sage::BinaryOCLFlingNugget &fn);

private:
	Object *createRetail(const ThingTemplate *tt, Team *team, const Object *primaryObj, const Coord3D &center) const;
	void launchFlungObject(Object *obj, const Coord3D &to) const;

	AsciiString m_objectName;
	Int m_count = 1;
	Coord3D m_offset;
	Real m_distanceMin = 0.0f;
	Real m_distanceMax = 0.0f;
	Real m_angleMin = 0.0f;
	Real m_angleMax = 0.0f;
	Real m_landMin = 0.0f;
	Real m_landMax = 0.0f;
	Real m_speed = 1.0f;
	Real m_height = 0.0f;
	UnsignedInt m_initialDelay = 0;
	Bool m_usePrimaryForOffsets = FALSE;
	Bool m_hasLandDistance = FALSE;
};
