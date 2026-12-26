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
// SageW3D.h -- reading Red Alert 3 art assets (W3DContainer, W3DHierarchy,
// W3DMesh, Texture) out of a loaded asset stream.
//
// The instance layouts were derived from the SDK's XSD and checked against
// compiled data with tools/sage (README.md, its section on W3D art):
//
//   W3DMesh (96 bytes)         4 -> vertex data block   8 GeometryType
//                              12 BoundingBox min/max  36 BoundingSphere radius, centre
//                              52 Triangles {count, ->}  60 FXShader (28 bytes)
//                              88 -> AABTree  92 Hidden  93 CastShadow  94 SortLevel
//   vertex data block          vertex count, stride, -> vertices, declaration length,
//                              -> declaration ("p0:00:3f32 n0:0C:3f32 ..."), bone palette
//                              count, -> palette (u16 pivot indices)
//   Triangle (24 bytes)        V {count, -> u32[3]}, normal, distance
//   FXShaderMaterial (28)      ShaderName {len, ->}, TechniqueName {len, ->},
//                              Constants {count, -> array of -> constant}, TechniqueIndex (u8)
//   constant                   type hash, Name {len, ->}, value at 12: Float {count, -> floats},
//                              Int, Bool (u8), Texture (reference slot)
//   W3DContainer (16)          4 Hierarchy (reference)  8 SubObject {count, ->}
//   SubObject (16)             BoneIndex, SubObjectID {len, ->}, RenderObject (reference)
//   W3DHierarchy (12)          4 Pivot {count, ->}
//   Pivot (100)                Name (hash), Parent, Translation xyz, Rotation xyzw, FixupMatrix
//   Texture                    header, -> DDS file, DDS size
//   W3DAnimation (24)          compiled as W3DAnimationRuntime: 4 Hierarchy (reference)
//                              8 NumFrames  12 FrameRate  16 Channels {count, -> array of -> channel}
//   timecoded channel (36)     type hash, Type, NumFrames, VectorLen, Pivot (u16),
//                              FrameAndBinaryFlag {count, -> u16}, Values {count, -> float}
//   delta channel (44)         type hash, Type, NumFrames, VectorLen, Pivot (u16), Scale,
//                              Init {count, -> float}, NumBits, CompressedValues {count, -> u8}
//
// Only the standard library is used, so tools/sage/stream_test.cpp can check
// this code against the real game data outside the engine.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetStream.h"

#include <string>
#include <vector>

namespace Sage
{

struct VertexElement
{
	char usage;         ///< p position, n normal, g tangent, b binormal, c colour, t texcoord, i bone index, w bone weight
	unsigned index;     ///< usage index (t1 = second texture coordinate set)
	unsigned offset;    ///< byte offset inside a vertex
	unsigned count;     ///< components
	/// F32: count floats; U8N: 4 bytes 0..255 -> 0..1 in memory order; U8: 4 bytes as numbers; D3DCOLOR (0.6, Command &
	/// Conquer 3 / Kane's Wrath): 4 bytes B, G, R, A in memory, read as R, G, B, A 0..1 (as Direct3D 9 does: the bone
	/// indices of these games are stored so, their shaders undo it with D3DCOLORtoUBYTE4)
	enum Kind { F32, U8N, U8, D3DCOLOR } kind;
};

struct ShaderConstant
{
	enum Kind { FLOAT, INT, BOOL, TEXTURE } kind;
	std::string name;
	float values[4];
	unsigned count;               ///< FLOAT: number of values
	int intValue;
	bool boolValue;
	const Asset *texture;         ///< TEXTURE: the Texture asset (nullptr if not loaded)
};

struct W3DMeshData
{
	const Asset *asset = nullptr;
	unsigned vertexCount = 0;
	unsigned stride = 0;
	const uint8_t *vertices = nullptr;
	std::string declaration;
	std::vector<VertexElement> elements;
	std::vector<uint16_t> palette;  ///< vertex bone index -> hierarchy pivot
	std::vector<uint32_t> indices;  ///< three per triangle
	std::string shaderName;
	std::string techniqueName;
	unsigned techniqueIndex = 0;
	std::vector<ShaderConstant> constants;
	unsigned geometryType = 0;
	bool hidden = false;
	bool castShadow = false;
	bool hasAABTree = false;
	unsigned sortLevel = 0;
	float boundsMin[3] = {}, boundsMax[3] = {};
	float sphereCenter[3] = {}, sphereRadius = 0;

	const VertexElement *element(char usage, unsigned index = 0) const;
	const ShaderConstant *constant(const char *name) const;
};

struct W3DPivot
{
	uint32_t name = 0;      ///< hash of the pivot name
	int parent = -1;
	float translation[3] = {};
	float rotation[4] = {0, 0, 0, 1};   ///< x, y, z, w
	float fixup[16] = {};
};

struct W3DSubObject
{
	unsigned bone = 0;
	std::string id;
	const Asset *object = nullptr;  ///< W3DMesh, W3DCollisionBox, ... (nullptr if not loaded)
};

struct W3DContainerData
{
	const Asset *hierarchy = nullptr;
	std::vector<W3DSubObject> subObjects;
};

/// one animated property of one pivot, decompressed to a value per frame
struct W3DAnimChannel
{
	enum Type { X_TRANSLATION, Y_TRANSLATION, Z_TRANSLATION, ORIENTATION, VISIBILITY } type;
	unsigned pivot;
	unsigned vectorLen;             ///< 1, or 4 for orientation (quaternion x, y, z, w)
	std::vector<float> values;      ///< frameCount * vectorLen
};

struct W3DAnimationData
{
	const Asset *asset = nullptr;
	const Asset *hierarchy = nullptr;
	unsigned frameCount = 0;
	unsigned frameRate = 30;
	std::vector<W3DAnimChannel> channels;
};

struct W3DCollisionBoxData
{
	const Asset *asset = nullptr;
	float center[3] = {};
	float extent[3] = {};
	bool joypadPickingOnly = false;
};

bool readMesh(const Asset &a, W3DMeshData &out, std::string &error);
bool readCollisionBox(const Asset &a, W3DCollisionBoxData &out, std::string &error);
/// decompresses every channel (timecoded keys are interpolated, delta channels expanded)
bool readAnimation(const Asset &a, W3DAnimationData &out, std::string &error);
bool readHierarchy(const Asset &a, std::vector<W3DPivot> &out, std::string &error);
bool readContainer(const Asset &a, W3DContainerData &out, std::string &error);
/// the DDS file inside a Texture asset
bool textureDDS(const Asset &a, const uint8_t *&dds, uint32_t &size);

} // namespace Sage
