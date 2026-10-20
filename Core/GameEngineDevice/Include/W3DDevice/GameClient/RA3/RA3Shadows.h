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
// RA3Shadows.h -- the sun's shadows of a Red Alert 3 map, as Red Alert 3 casts
// them: one shadow map (ShadowMap.fxh, Sas.Shadow[0]).
//
// Each frame, before the terrain and the models are drawn:
//   1. the part of the ground the camera sees is found (the corners of the view
//      on the ground) and a square around it is looked at from the sun (light 0
//      of the map's terrain lights) with an orthographic camera, its position
//      snapped to whole texels so that shadows do not crawl while the camera moves;
//   2. the terrain and the models in view draw their depth (z / w) into a
//      2048 x 2048 R32F target with their effects' _CreateShadowMap technique;
//   3. the effects get the map (RA3Render::setShadow): Sas.HasShadow = 1 picks
//      their shadowed pixel shaders, which compare four texels around the point
//      (shadow(), ShadowMap_win32.fxh).
//
// Client only: nothing here reaches the game logic. GGC_RA3_SHADOWS=0 turns it off.
// ---------------------------------------------------------------------------

#pragma once

class CameraClass;

namespace RA3Shadows
{
/// draws the shadow map for this camera's view and hands it to the effects; no shadows when the
/// map has no sun above the horizon. `groundHeight`: the terrain's height at a point.
void render(CameraClass *camera, float (*groundHeight)(float x, float y));
/// no shadows (until the next render)
void off();
/// frees the shadow map (shutdown, device lost)
void reset();
}
