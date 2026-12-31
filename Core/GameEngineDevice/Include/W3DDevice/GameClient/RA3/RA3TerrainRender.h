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
// RA3TerrainRender.h -- the terrain of a Red Alert 3 map drawn with Red Alert 3's
// own terrain shader (Terrain.fx, technique TerrainTile with the texture atlas).
//
// The map's cells are those the engine reads (WorldHeightMap): heights, the tile
// of each cell and up to two blend layers (BlendTileData). Each cell is drawn as
// a quad of its own (four vertices, the shader's vertex format):
//   POSITION0  float4  x, y, z, weight of blend layer 1 + 1
//   NORMAL0    ubyte4  (normal + 1) * 100, weight of blend layer 2 + 1
//   TEXCOORD0  float2  atlas UV * 30000 of the cell's tile
//   TEXCOORD1  float2  ... of blend layer 1 (BlendTileData blend)
//   TEXCOORD2  float2  ... of blend layer 2 (the extra, three way blend)
// A tile is a 64 pixel square of a texture (8 x 8 cells per 256 pixel texture),
// a cell a quarter of it (32 pixels); the low two bits of a tile index pick the
// quarter. The blend weights at the corners follow the blend direction (Terrain.fx
// BLENDWEIGHT_LUT; the same corners as the engine's alpha blends) and run from -1
// to 2, so that diagonal blends stay planar whichever way a cell is split.
//
// Cliff cells (BlendTileData's cliff texture mappings) are drawn a second time on
// top with technique Cliff: the class's stand-alone texture (its TGA in Terrain.big,
// which the game mounts for this) and normal map, repeating, with the map's UVs (in
// units of the texture).
//
// Lights: the map's terrain lights (Environment::terrain). Geometry is built in
// chunks of 32 x 32 cells on first sight and kept in GPU buffers until the map
// changes.
// ---------------------------------------------------------------------------

#pragma once

class CameraClass;
class WorldHeightMap;

namespace RA3Render
{
struct Mat;
struct View;
}

namespace RA3TerrainRender
{
/// draws the map's terrain; false when it cannot (no atlas, no shader: the engine's terrain
/// renderer draws it then)
bool draw(WorldHeightMap *map, CameraClass *camera);
/// the parts below the water a second time: darkened by depth and with caustics (Red Alert 3's
/// underwater passes, tools/ra3shaders/customsage/CustomSageEngineUnderwater.fx), for the water to show
/// through; textures: the depth colours and the caustics
void drawUnderwater(const RA3Render::View &view, unsigned long long depthLut, unsigned long long caustics);
/// the camera as RA3Render takes it
void makeView(CameraClass *camera, RA3Render::View &view);
/// the camera's view and projection matrices (row vectors, D3D clip space)
void cameraMatrices(CameraClass *camera, RA3Render::Mat &view, RA3Render::Mat &projection);
/// the terrain once more with another view (into the water's reflection): the parts entirely below
/// the water are left out (the view's projection clips at the water)
void drawReflection(const RA3Render::View &view, float waterLevel = 200.0f);
/// the terrain from another view with technique _CreateShadowMap: its depth into the sun's shadow
/// map (RA3Shadows); the chunks that view sees (built when needed)
void drawShadowCasters(const RA3Render::View &view);
/// forgets the geometry and textures (a new map, shutdown)
void reset();
/// (V4, step 3) the terrain class at a place (TerrainAssetStore's Class of the cell's texture: TerrainClassType, 0
/// UNSPECIFIED, 1 Misc, 2 Dirt, 3 Cliff, 4 Grass, 5 Rock, 6 Road, 7 Mud, 8 Sand, 9 Shrub, 10 Snow); 0 when unknown
int terrainClassAt(float x, float y);
/// (V4, step 3) a scorch mark on the ground (an FXList's TerrainScorch): its type 1..16 (SCORCH_n, a tile of
/// EXScorch01), drawn with Terrain.fx technique Scorch after the terrain; the oldest goes when there are too many
void addScorch(float x, float y, float radius, int type, float turn = 0.0f);
/// as the original does it: turned any way, at a place that may be too high over the ground for one
void addScorch(const float at[3], float radius, int type, float turn);
/// (V4, step 3) a decal on the ground for a while (an FXList's DynamicDecal): its texture, ADDITIVE or ALPHA, Size (the
/// square's side), turned by angle (radians), its colour (0..1) and opacity: OpacityStart, to OpacityPeak over
/// OpacityFadeTimeOne, held OpacityPeakTime, to OpacityEnd over OpacityFadeTimeTwo, gone after Lifetime; it shows after
/// StartingDelay (seconds). Drawn with Decal.fx over the terrain
struct DecalSpec
{
	const char *texture = nullptr;
	bool additive = false;
	float size = 10, angle = 0;
	float color[3] = {1, 1, 1};
	float opacityStart = 0, opacityPeak = 1, opacityEnd = 0;
	float fadeOne = 0, peakTime = 0, fadeTwo = 0, delay = 0, lifetime = 1;
};
void addDecal(float x, float y, const DecalSpec &d);
}
