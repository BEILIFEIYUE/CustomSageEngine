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
// RA3Render.h -- drawing Red Alert 3 models (W3DContainer) with their own
// converted shaders through the Vulkan backend's shader programs.
//
// Used by RA3ModelPreview (-ra3view) and RA3ModelDraw (RA3 units in the world).
//
// How a W3DMesh is drawn:
//   1. its FXShader names an effect ("ObjectsAllied.fx"); the converted effect is
//      looked up in RA3EffectData (technique "Default", else TechniqueIndex);
//   2. the effect's registers start from their default values; engine-bound
//      parameters (camera, world/bone transforms, team colour, time) are filled by
//      their SasBindAddress or semantic, material parameters by the mesh's
//      FXShader constants (by name; textures by the sampler's texture name);
//   3. the vertex and pixel shader of pass 0 are picked with the effect's index
//      tables from the current parameter values (NumJointsPerVertex, ...);
//   4. the mesh's vertex declaration ("p0:00:3f32 ...") is matched to the vertex
//      shader's inputs by semantic; inputs the mesh lacks get constants;
//   5. the pass's render states (cull, depth, blend, alpha test) are evaluated
//      from their expressions and applied.
//
// Pivot transforms follow WW3D's HTreeClass::Anim_Update:
//   pivot = parent * base translation * base rotation * animated translation
//           * animated rotation [* controlled rotation (turrets, like Control_Bone)]
// Skinned vertices are in the space of their pivot (bone palette); a non-skinned
// mesh is in the space of the pivot it hangs off.
// ---------------------------------------------------------------------------

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Sage
{
struct Asset;
struct W3DAnimationData;
}

namespace RA3Render
{

/// row-vector matrix (v' = v * M), like D3D
struct Mat
{
	float m[4][4];
	static Mat identity();
	Mat operator*(const Mat &o) const;
};

/// a rigid transform: rotation quaternion (x, y, z, w) then translation, plus visibility
struct Xform
{
	float q[4] = {0, 0, 0, 1};
	float t[3] = {0, 0, 0};
	float visibility = 1;
};

void qmul(const float a[4], const float b[4], float out[4]);    ///< a * b: b first, then a
void qrot(const float q[4], const float v[3], float out[3]);    ///< q v q*
void qaxis(float axisX, float axisY, float axisZ, float angle, float out[4]);
/// rotation (row vectors in rows 0..2, i.e. the transpose of a column-vector matrix) -> quaternion
void quatFromRows(const float r[3][3], float out[4]);
Xform compose(const Xform &parent, const Xform &child);
Mat toMat(const Xform &x);
Mat lookAtRH(const float eye[3], const float at[3], const float up[3]);
Mat perspectiveRH(float fovY, float aspect, float zn, float zf);

struct View
{
	Mat viewProj;               ///< world -> clip space (D3D conventions, z in 0..1)
	float eye[3] = {0, 0, 0};
	unsigned x = 0, y = 0, width = 0, height = 0;   ///< viewport in pixels
	float minZ = 0, maxZ = 1;
	float time = 0;             ///< seconds, for animated materials
};

/// an extra rotation of one pivot after the animation (turret yaw/pitch)
struct BoneControl
{
	int pivot = -1;
	float q[4] = {0, 0, 0, 1};
};

class Model
{
public:
	const Sage::Asset *container = nullptr;
	float center[3] = {0, 0, 0};    ///< bounds of the rest pose (opaque parts)
	float radius = 1;
	/// pivot by name ("Bone_Turret", any case) or by hash ("#A1B2C3D4"); -1 when absent
	int pivotIndex(const std::string &nameOrHash) const;
	size_t pivotCount() const;
	/// a sub-object id contains one of these: shown only while firing (muzzle flashes)
	bool hasFlashes() const;

	struct Impl;
	Impl *impl = nullptr;
};

/// whether the Vulkan backend can draw shader programs (looked up once)
bool ready();
/// a model by W3DContainer instance id or name; loaded once, nullptr when it cannot be drawn
const Model *model(uint32_t containerId);
const Model *model(const char *name);
/// animations: by W3DAnimation instance id; all animations of a hierarchy
const Sage::W3DAnimationData *animation(uint32_t animationId);
std::vector<const Sage::W3DAnimationData *> animationsFor(const Model &m);

/// pivot transforms in world space; anim may be null (rest pose)
void pose(const Model &m, const Xform &world, const Sage::W3DAnimationData *anim, float frame,
          const BoneControl *controls, unsigned controlCount, std::vector<Xform> &out);
/// draws the model with the pivots from pose(); opaque parts first unless `blendedOnly`
enum Pass { OPAQUE_PARTS = 1, BLENDED_PARTS = 2, ALL_PARTS = 3 };
void draw(const Model &m, const std::vector<Xform> &pivots, const View &view, unsigned teamRGB, bool showFlashes,
          Pass pass = ALL_PARTS);
/// What lights and surrounds the models: the shader parameters Red Alert 3's engine binds
/// (Sas.AmbientLight, Sas.DirectionalLight, Terrain.Cloud, the environment cube map...).
/// Colours are linear, as the maps store them; directions point towards the light.
struct Environment
{
	unsigned lightCount = 0;                    ///< 0: the effects' own default lights
	float ambient[3] = {0.3f, 0.3f, 0.3f};
	float lightColor[3][3] = {};
	float lightDirection[3][3] = {};
	const Sage::Asset *environmentMap = nullptr; ///< cube map (Objects.LightSpaceEnvironmentMap)
	const Sage::Asset *cloudTexture = nullptr;   ///< Terrain.Cloud.Texture (shadows of clouds, light 0)
	const Sage::Asset *macroTexture = nullptr;   ///< Terrain.MacroTexture
	float cloudScale = 1.0f / 660.0f;           ///< cloud texture repeats per world unit
	float cloudSpeed[2] = {-0.03f, -0.02f};     ///< cloud texture offset per second
};
void setEnvironment(const Environment &env);
const Environment &environment();

/// clears a rectangle of the back buffer (colour and depth)
void clear(unsigned x, unsigned y, unsigned width, unsigned height, uint32_t argb);
/// releases GPU resources and the model cache
void shutdown();

} // namespace RA3Render
