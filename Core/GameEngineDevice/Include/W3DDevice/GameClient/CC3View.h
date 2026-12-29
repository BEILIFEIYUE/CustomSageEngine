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

// CC3View.h -- Command & Conquer 3 / Kane's Wrath (1.9 IDA) tactical view and camera engine.
// Subclasses RA3View cleanly without polluting RA3View with Tiberium-specific branches.

#pragma once

#include "W3DDevice/GameClient/RA3View.h"

class CC3View : public RA3View
{
public:
	CC3View() = default;
	virtual ~CC3View() override = default;

	virtual void init() override;
	virtual void scrollBy(const Coord2D *delta) override;

	virtual Bool isUsingDecoupled112Camera() const override;
	virtual Real sampleCameraSurfaceHeight(Real x, Real y) const override;
	virtual void getAltCameraOverrides(Real &outPitch, Real &outZoom) const override;
};
