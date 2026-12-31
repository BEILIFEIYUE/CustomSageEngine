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
// RA3StrafeAreaOCNugget.h -- Standalone 1:1 StrafeAreaNugget (<StrafeAreaSquad>)
// for Red Alert 3 & Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0xECEA0467, exec=0x007AF3C0).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "GameLogic/RA3OCL/RA3OCNugget.h"

namespace Sage { struct BinaryOCLStrafeNugget; }

//-------------------------------------------------------------------------------------------------
class RA3StrafeAreaOCNugget : public RA3OCNugget
{
public:
	RA3StrafeAreaOCNugget();
	virtual ~RA3StrafeAreaOCNugget() override = default;

	virtual Int orderKind() const override { return RA3_OCNUGGET_STRAFE_AREA; }

	virtual Object *create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0) const override;

	static void parse(INI *ini, void *instance, void *store, const void *userData);
	void bindFromSageBinary(const Sage::BinaryOCLStrafeNugget &sn);

private:
	AsciiString m_objectName;
	Int m_count = 1;
	Real m_height = 0.0f;
	Real m_distance = 0.0f;
	Coord3D m_interOffset;
	Coord3D m_intraOffset;
	Bool m_maintainOffset = TRUE;
};
