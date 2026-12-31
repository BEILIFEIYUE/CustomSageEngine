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

// RA3ViewControls.h -- how the player moves the view in Red Alert 3 and Uprising: the scroll's speeds, the turn, the zoom, the places
// he saves. Client only. The view itself is RA3View.

#pragma once

#include "GameClient/CommandXlatExtension.h"

namespace RA3ViewControls
{

/// CSE_RA3_SCROLL_SPEED_OLD=1 (and Command & Conquer 3, Kane's Wrath): Zero Hour's speeds, FALSE. On: scrollBy's offset is the map's own
/// units with the eye at the greatest height over the sea (RA3View::scrollBy)
Bool scrollOn();
Bool scroll( CommandXlatExtension::ScrollWay way, const Coord2D &toward, Real held, Real frames, Coord2D &offset );
void dragStops( Bool &inX, Bool &inY );

Real turnOfPixel();			///< CSE_RA3_VIEW_TURN_OLD=1: 0
Bool zoom( Real steps );	///< CSE_RA3_VIEW_ZOOM_OLD=1: FALSE

Bool savesHeight();			///< CSE_RA3_VIEW_SAVED_OLD=1: FALSE. A saved place has the height the player chose, not the zoom of the moment
void saved();				///< its sound

}
