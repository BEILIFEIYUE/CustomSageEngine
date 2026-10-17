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
// RA3ModelPreview.h -- first use of Red Alert 3 art in the engine: draws one
// RA3 model (W3DContainer) with its own converted shaders in a corner of the
// screen, turning slowly.
//
//   -ra3game <RA3 folder> [-ra3mod <.skudef>] -ra3view <W3DContainer name>
//
// The model is drawn in its rest pose (no animation), lit by the effects'
// default lights, with the team colour of -ra3color (RRGGBB, default blue).
// This is a test bed for the RA3 render path, not game logic: nothing here
// knows about objects, players or the map.
// ---------------------------------------------------------------------------

#pragma once

class RA3ModelPreview
{
public:
	/// draws the preview into the current frame (call between Begin_Render and End_Render)
	static void render(unsigned screenWidth, unsigned screenHeight);
	/// releases GPU resources (textures, programs)
	static void shutdown();
};
