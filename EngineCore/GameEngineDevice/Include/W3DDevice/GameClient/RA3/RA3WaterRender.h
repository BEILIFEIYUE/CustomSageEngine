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
// RA3WaterRender.h -- the water of a Red Alert 3 map (StandingWaterAreas), drawn
// with Red Alert 3's own water effect after the opaque scene (in place of the
// engine's water, from WaterRenderObjClass::Render).
//
// Each frame, as Red Alert 3 does it:
//   0. the reflection: the terrain drawn mirrored at the water height into a 512 x 512
//      target (cleared black: no sky), with the near plane on the water so that
//      nothing below it shows, upside down as Ocean.fx looks it up;
//   1. what lies below the water is darkened by depth and gets caustics
//      (RA3TerrainRender::drawUnderwater; Red Alert 3 does this with full-screen
//      passes over a depth texture);
//   2. the scene drawn so far is copied: the "refraction" the water shows through;
//   3. each area is drawn with the effect of its W3DMesh (FXOceanRA3: Ocean.fx,
//      its material: foam, colours) on a mesh of the area's outline. PositionXY
//      runs 0..1 over the area's box and World places it at the water height.
// Engine-bound textures: the static wave normals (the mesh's Octave texture),
// the environment (FXOceanCubeMap, turned into light space), the depth colours (FXDepthLut), the caustics
// (FXCaustics). Not yet: objects in the reflection, the waves' dynamic displacement
// (Red Alert 3 simulates it on the GPU), shore waves (StandingWaveAreas).
// ---------------------------------------------------------------------------

#pragma once

class CameraClass;

namespace RA3WaterRender
{
/// draws the water areas; false when there are none it can draw (the engine's water then)
bool draw(CameraClass *camera);
/// forgets the areas and the textures (a new map, shutdown)
void reset();
/// (perf) whether an object's mirror at the water plane lands on water the camera sees: the rays from
/// the camera's eye through the mirrored bounds' centre and its extremes must meet a water area's mask
/// at a point on the screen. Only meaningful between draw()'s reflection setup and the frame's end;
/// true when it cannot be told (no reflection this frame, the camera under the water), so as to draw.
/// CSE_RA3_REFLECTION_CULL=0: never culls.
bool reflectionHitsVisibleWater(const float center[3], float radius);
/// (soft particles) this frame's scene depth as view-space depth (DepthMap.scrapeh: WW3D.DepthTexture), made before the
/// water by draw() when there is water, else made now from the depth buffer; 0 when it cannot be had
unsigned long long sceneDepth(CameraClass *camera);
}
