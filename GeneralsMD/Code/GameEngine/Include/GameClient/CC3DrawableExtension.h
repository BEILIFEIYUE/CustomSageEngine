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

// FILE: CC3DrawableExtension.h ////////////////////////////////////////////////////////////////////
// Desc: Command & Conquer 3 / Kane's Wrath drawable extension (7px double-border overhead bars &
//       overlay icons per CC3 1.9 IDA, separated from RA3DrawableExtension).
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameClient/RA3DrawableExtension.h"

class CC3DrawableExtension : public RA3DrawableExtension
{
public:

	/// True when the primary loaded game is CC3 / Kane's Wrath.
	static Bool isActive();

	/// True when isActive() and GGC_CC3_SELECTION_FEEDBACK_OLD != '1'.
	static Bool selectionFeedbackOn();

	/// True when isActive() and GGC_CC3_MODEL_ANIM_OLD != '1'.
	static Bool modelAnimOn();

	explicit CC3DrawableExtension(Drawable *draw) : RA3DrawableExtension(draw) {}

	virtual Bool computeOwnHealthRegion(IRegion2D &region) const override;
	virtual Bool drawOwnIconUI() override;
	virtual Bool turnConditionsEnabled() const override;
};
