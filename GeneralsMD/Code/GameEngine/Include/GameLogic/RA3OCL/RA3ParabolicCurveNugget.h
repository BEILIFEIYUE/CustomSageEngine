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
// RA3ParabolicCurveNugget.h -- Standalone 1:1 ParabolicCurveNugget for
// Red Alert 3 & Uprising ObjectCreationList (AssetTypeObjectCreationList.xsd,
// TypeId=0xAEF4E262, exec=0x0073D8E0).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "GameLogic/RA3OCL/RA3OCNugget.h"

namespace Sage { struct BinaryOCLParabolicNugget; }

//-------------------------------------------------------------------------------------------------
class RA3ParabolicCurveNugget : public RA3OCNugget
{
public:
	RA3ParabolicCurveNugget();
	virtual ~RA3ParabolicCurveNugget() override = default;

	virtual Int orderKind() const override { return RA3_OCNUGGET_PARABOLIC_CURVE; }

	virtual Object *create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0) const override;

	static void parse(INI *ini, void *instance, void *store, const void *userData);
	void bindFromSageBinary(const Sage::BinaryOCLParabolicNugget &pn);

private:
	AsciiString m_objectName;
	UnsignedInt m_initialDelay = 0;
	UnsignedInt m_approachTime = 1;
	Real m_startDistance = 0.0f;
	Real m_endDistance = 0.0f;
	Real m_cruiseHeight = 0.0f;
	Real m_attackHeight = 0.0f;
	Coord3D m_offset;
	Bool m_trackTarget = FALSE;
	Real m_ra3InitialDelay = -1.0f;
	Real m_ra3ApproachTime = 1.0f;
	Real m_ra3ApproachRoll = 0.0f;
	Real m_ra3LeaveRoll = 0.0f;
};
