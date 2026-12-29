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
// RA3Terrain.h -- Red Alert 3 terrain textures for the engine's terrain.
//
// A Red Alert 3 map names its terrain textures in BlendTileData, like a
// Generals map names its texture classes. The pictures are in the map's
// TerrainTextureAtlas asset (its own stream): a 2048x2048 DXT5 atlas of the
// map's textures, each 256x256 (with a 16 pixel border), found by the hash of
// its name, plus a normal map atlas. A texture covers 4x4 cells, like a
// Generals texture class of width 4, so it becomes 16 of the engine's 64x64
// tiles (WorldHeightMap::readTexClass).
//
// Atlas layout (runtime form, from the original data): +4 tile count,
// +8 -> tiles {u32 texture id (instance hash of the name), u16 upper left x, y,
// bottom right x, y}, +12 -> base atlas DDS, +16 its size, +20 -> normal atlas
// DDS, +24 its size.
// ---------------------------------------------------------------------------

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace RA3Terrain
{
/// a Red Alert 3 map's EnvironmentData chunk: the textures its shaders are given besides
/// their own (WorldHeightMap reads it with the terrain)
struct MapEnvironment
{
	bool valid = false;
	float waterMaxAlphaDepth = 0;
	float deepWaterAlpha = 0;
	std::string macroTexture;       ///< e.g. "TS_MacrotextureWhite" (Terrain.MacroTexture)
	std::string cloudTexture;       ///< e.g. "CM2_cloud" (Terrain.Cloud.Texture)
	std::string environmentMap;     ///< a cube map, e.g. "EVDefault" (Objects.LightSpaceEnvironmentMap)
};
MapEnvironment &mapEnvironment();

/// (R10.5) a Red Alert 3 map's PostEffectsChunk: the post-processing of its picture (the ones the engine does; Red
/// Alert 3's maps also name "Distortion", which has no settings)
struct MapPostEffects
{
	bool valid = false;
	bool lookupTable = false;       ///< "LookupTable": a colour lookup table (a 3D texture) blended in
	std::string lookupTexture;      ///< its LookupTexture, e.g. "LUSaturateColors_Vol"
	float lookupBlend = 0;          ///< its BlendFactor (x)
	bool bloom = false;             ///< "Bloom": a glow of the bright parts
	float bloomIntensity = 0;       ///< its Intensity
};
MapPostEffects &mapPostEffects();

/// Command & Conquer 3 / Kane's Wrath GlobalWaterSettings chunk (version 1, CC3 1.9 0x75EDDB -> 0x7489CB)
struct MapWaterSettings
{
	bool valid = false;
	bool reflection = false;        ///< planar water reflection enabled (0x47003D)
	float reflectionHeight = 0;     ///< planar reflection height in world units (0x47004E)
};
MapWaterSettings &mapWaterSettings();

/// the picture of a terrain texture of the loaded map, size x size pixels, BGRA, rows from the
/// bottom (the order of TileData); false when the map's atlas does not have it
bool texturePixels(const char *name, int size, std::vector<uint8_t> &bgra);

/// the loaded map's atlases (DDS files in its TerrainTextureAtlas asset); false when it has none
struct Atlas
{
	const uint8_t *base = nullptr;      ///< DXT5, alpha = specular strength
	uint32_t baseSize = 0;
	const uint8_t *normal = nullptr;    ///< 16-bit X1R5G5B5
	uint32_t normalSize = 0;
	int width = 0, height = 0;          ///< of the base atlas, pixels
};
bool atlas(Atlas &out);
/// a texture's place in the atlas: pixels, top left (x0, y0) to bottom right (x1, y1)
/// a DXT1 / DXT5 DDS file's first level: B, G, R, A, its top row first
bool ddsPixels(const uint8_t *dds, uint32_t size, int &width, int &height, std::vector<uint8_t> &bgra);
bool atlasRegion(const char *name, int &x0, int &y0, int &x1, int &y1);
/// forgets the map's environment (a new map)
void reset();
}
