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
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

class TextureClass;

namespace Sage
{
struct Asset;
struct ShaderConstant;
struct W3DAnimationData;
class TokenObject;
}

namespace RA3Render
{

/// row-vector matrix (v' = v * M), like D3D
struct Mat
{
	float m[4][4];
	static Mat identity();
	Mat operator*(const Mat &o) const;
	Mat inverse() const;		///< the identity when there is none
};

/// a rigid transform: rotation quaternion (x, y, z, w) then translation, plus visibility
struct Xform
{
	float q[4] = {0, 0, 0, 1};
	float t[3] = {0, 0, 0};
	float visibility = 1;
};

// TheSuperHackers @feature Keep glTF affine transforms and morph weights with
// each instance's pose. Native W3D pivots keep their existing representation.
struct GltfPoseData;
struct Pose : std::vector<Xform>
{
	std::shared_ptr<const GltfPoseData> gltf;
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
/// orthographic projection (right handed, D3D clip space: z 0..1 from zn to zf)
Mat orthoRH(float width, float height, float zn, float zf);
/// the inverse of a 4 x 4 matrix; false when it has none
bool invert(const Mat &in, Mat &out);

struct View
{
	Mat viewProj;               ///< world -> clip space (D3D conventions, z in 0..1)
	Mat viewMat = Mat::identity();  ///< world -> view space (when hasCameraMatrices)
	Mat proj = Mat::identity();     ///< view -> clip space (when hasCameraMatrices)
	bool hasCameraMatrices = false;
	unsigned long long depthTexture = 0;    ///< optional WW3D.DepthTexture (soft shields / FX meshes)
	float eye[3] = {0, 0, 0};
	unsigned x = 0, y = 0, width = 0, height = 0;   ///< viewport in pixels
	float minZ = 0, maxZ = 1;
	float time = 0;             ///< seconds, for animated materials
};

/// an extra local transform (rotation + translation) of one pivot after the animation (turret yaw/pitch, recoil, wheels)
struct BoneControl
{
	int pivot = -1;
	float q[4] = {0, 0, 0, 1};
	float t[3] = {0, 0, 0};
};

class Model
{
public:
	const Sage::Asset *container = nullptr;
	float center[3] = {0, 0, 0};    ///< bounds of the rest pose (opaque parts)
	float radius = 1;
	float sphereRadius = 1;         ///< W3D mesh bounding-sphere radius (0x00527650 ObjSpaceRadius +112)
	float extent[3] = {1, 1, 1};    ///< (R10.9) ... half its size along each axis (a box about center: picking)
	/// pivot by name ("Bone_Turret", any case) or by hash ("#A1B2C3D4"); -1 when absent
	int pivotIndex(const std::string &nameOrHash) const;
	size_t pivotCount() const;
	/// (R10.18) a pivot's parent (-1: the root's, or no such pivot)
	int pivotParent(size_t i) const;
	/// a sub-object id contains one of these: shown only while firing (muzzle flashes)
	bool hasFlashes() const;
	/// the parts (meshes) in drawing order; whether part i is the sub-object named ("FX_Lights": the
	/// whole id "ABCONYARD_LIGHTS.FX_LIGHTS" or the part after the dot, any case); whether it is
	/// hidden until shown (the mesh's Hidden flag)
	size_t partCount() const;
	bool partIs(size_t i, const char *subObject) const;
	/// (R10.18) whether part i hangs off that pivot or one under it
	bool partUnder(size_t i, int pivot) const;
	bool partHidden(size_t i) const;
	/// the W3DHierarchy the model is skinned to (animations made for it fit)
	const Sage::Asset *hierarchy() const;
	bool isGltf() const;

	struct CollisionBox
	{
		unsigned bone = 0;
		std::string subObject;
		float center[3] = {};
		float extent[3] = {};
		bool joypadPickingOnly = false;
	};
	size_t collisionBoxCount() const;
	const CollisionBox *collisionBox(size_t i) const;

	struct Impl;
	Impl *impl = nullptr;
};

/// whether the Vulkan backend can draw shader programs (looked up once)
bool ready();
/// (time) seconds since the renderer was first asked, from the performance counter, from 1: the effects' Time (the clouds'
/// shadows, the waves, scrolling textures). It stays small, so a float keeps it to the millisecond -- GetTickCount() / 1000
/// was the machine's uptime: after two weeks a float holds it only to 1/8 s, and the clouds and the waves moved in jerks
/// eight times a second. clientMilliseconds(): the same in milliseconds (from 1000), for the steps of the clocks (finer
/// than GetTickCount()'s 15.6 ms)
double clientSeconds();
unsigned clientMilliseconds();
/// (effectTime) the effects' Time (the one Time every effect reads: the clouds' offset, the waves and the foam, scrolling and
/// spinning textures): clientSeconds() (CSE_RA3_LOGIC_CLOCK=1: the logic's, 1 + frame / logic frames a second) times
/// effectTimeRate(), 2: in the original's videos the clouds' shadows go twice CloudOffsetPerSecond (test2, the camera still
/// at the start: 47 and 18 pixels a second, ours 23.7 and 8.9, the same direction) and the sea changes 2-2.5 times as fast.
/// CSE_RA3_EFFECT_TIME_RATE=<rate> to compare. (The particles keep their own clock.)
float effectTime();
float effectTimeRate();
/// (test3, 2026-10-28) the sea's Time (Ocean.fx, OceanDisplacement.fx, the wave particles' creation times): the same clock times
/// waterTimeRate(), 1. Measured on the original's test3 video (optical flow over its sea, the camera still, frames 450..480):
/// 0.22 px a frame, the pattern's correlation 0.91 / 0.45 / 0.24 after 1 / 5 / 10 frames; ours at rate 1 on the fine grid 0.22
/// px and 0.91 / 0.51 / 0.28, at rate 2 0.39 px and 0.80 / 0.26 / 0.09 (the sea twice as fast). Why the clouds' shadows want
/// 2 and the sea 1 when the original's effects read one Time is not known (IDA round 8). CSE_RA3_WATER_TIME_RATE=<rate>
float waterTime();
float waterTimeRate();
/// a model by W3DContainer instance id or name; loaded once, nullptr when it cannot be drawn
const Model *model(uint32_t containerId);
const Model *model(const char *name);
/// true when any mesh part of the model renders with DistortingObject.fx or LaserDistortion.fx (screen-space offset normal map)
bool modelIsDistorter(const Model &m);
/// animations: by W3DAnimation instance id; all animations of a hierarchy
const Sage::W3DAnimationData *animation(uint32_t animationId);
const Sage::W3DAnimationData *animation(const Model &model, const char *name);
std::vector<const Sage::W3DAnimationData *> animationsFor(const Model &m);

/// whether an animation can be played on the model: made for its skeleton, or (1.1.6) for another one whose every pivot
/// it moves (but the root) the model has by name: Command & Conquer 3's stealth Vertigo plays the Vertigo's, Kane's
/// Wrath's heavy harvester the harvester's (pose() then moves the model's pivots of those names)
bool canPlay(const Model &m, const Sage::W3DAnimationData *anim);
/// pivot transforms in world space; anim may be null (rest pose)
void pose(const Model &m, const Xform &world, const Sage::W3DAnimationData *anim, float frame,
          const BoneControl *controls, unsigned controlCount, Pose &out);
/// a texture of the model's materials drawn as another (a model condition state's Texture)
struct TextureSwap
{
	uint32_t original = 0;                      ///< Texture instance id
	const Sage::Asset *replacement = nullptr;
};
/// (R10.15) Red Alert 3's ShaderOverride (an attribute modifier's Shader: frozen, the Iron Curtain, the Chronal Rift):
/// each part drawn with the first rule's effect whose IfOriginalShaderIs is the part's (or that names none), with the
/// part's own textures and constants; Null.fx: the part is not drawn. shaderOverride() reads one once; null: none
struct ShaderOverride;
const ShaderOverride *shaderOverride(const Sage::Asset *asset);
/// its Priority (the highest of an object's wins)
int shaderOverridePriority(const ShaderOverride *o);
/// (2026-10-30, test5) a model condition state's own material (its Material, an FXShaderMaterial: the Japanese buildings'
/// green hologram, BasicW3DHolographic, and their build-up, BuildingsJapanBuildup, while they unpack or are sold): every
/// part drawn with that effect and the material's constants instead of its own. material() reads one once (by where it
/// is); null: none, or its effect is not converted (the parts drawn as they are)
struct Material;
const Material *material(const Sage::TokenObject &fxShaderMaterial);
/// what a model condition state changes in a model: which parts are hidden (by part index; parts
/// past the end keep their default) and which textures are swapped
struct DrawOptions
{
	/// (R10.15) the effects replaced (not in the shadow pass)
	const ShaderOverride *shaderOverride = nullptr;
	/// (2026-10-30) the model condition state's material (a shader override wins over it)
	const Material *material = nullptr;
	const std::vector<uint8_t> *hiddenParts = nullptr;
	const std::vector<TextureSwap> *textures = nullptr;
	/// (R7.8) below 1: the whole model see-through: its opaque parts blended over what is behind by
	/// this much (a constant blend factor), in the blended pass; it casts no shadow
	float opacity = 1.0f;
	/// (R7.8) the effects' TintColor: multiplied into the colour (a building being placed where it cannot be)
	float tint[3] = {1.0f, 1.0f, 1.0f};
	/// (R10.18) per part: drawn that many times its size about its pivot (a part that is not skinned; 1 or none: as it is)
	const std::vector<float> *partScales = nullptr;
	/// (V3 of the comparison with the original) the parts that are not skinned drawn this many times their size along
	/// their own x, y, z (a model particle's StartSize, FXParticleUpdateRenderObject); 1 1 1: as they are
	float axisScale[3] = {1.0f, 1.0f, 1.0f};
};
/// draws the model with the pivots from pose(); opaque parts first unless `blendedOnly`;
/// SHADOW_CASTERS: every shown part except muzzle flashes, with the effect's _CreateShadowMap
/// technique (depth from the view into a shadow map; additive parts leave themselves out);
/// (R10.4) OUTLINE_MARKS: the shown opaque parts again over themselves (drawn already this frame: depth test
/// less or equal), writing nothing but the outline mark (setOutlineMark) into the stencil buffer
enum Pass { OPAQUE_PARTS = 1, BLENDED_PARTS = 2, ALL_PARTS = 3, SHADOW_CASTERS = 4, OUTLINE_MARKS = 8 };
/// a team colour that is none (0x51AD20: the shaders' HasRecolorColors 0)
const unsigned NO_TEAM_COLOR = 0x80000000u;
void draw(const Model &m, const Pose &pivots, const View &view, unsigned teamRGB, bool showFlashes,
          Pass pass = ALL_PARTS, const DrawOptions *options = nullptr);
/// A set of lights as the shaders take them (Sas.AmbientLight[0], Sas.DirectionalLight[*]): linear
/// colours (the maps and the game's XML give gamma colours, 8-bit values with room for overbright;
/// the engine raises them to 2.2 as the effects' own default lights show), directions towards the light.
struct Lights
{
	unsigned count = 0;                         ///< 0: the effects' own default lights
	float ambient[3] = {0.3f, 0.3f, 0.3f};
	float color[3][3] = {};
	float direction[3][3] = {};
};
/// What lights and surrounds the models and the ground: the shader parameters Red Alert 3's engine
/// binds (Sas.AmbientLight, Sas.DirectionalLight, Terrain.Cloud, the environment cube map...).
/// A map has a set of lights for the ground and one for objects (GlobalLighting).
struct Environment
{
	Lights objects;
	Lights terrain;
	Lights terrainGamma;                        ///< gamma-space terrain lights for native CC3/KW terrain/water shaders
	const Sage::Asset *environmentMap = nullptr; ///< cube map (Objects.LightSpaceEnvironmentMap)
	const Sage::Asset *cloudTexture = nullptr;   ///< Terrain.Cloud.Texture (shadows of clouds, light 0)
	const Sage::Asset *macroTexture = nullptr;   ///< Terrain.MacroTexture
	float cloudScale = 0.5f / 660.0f;           ///< cloud texture repeats per world unit (IDA round 8, 8.2.1: 0.5 / the
	                                            ///< texture's size, WorldPositionMultiplier_XYZZ; Common.fxh ScaleUV / 2)
	float cloudSpeed[2] = {-0.03f, -0.02f};     ///< cloud texture offset per second
};
void setEnvironment(const Environment &env);
const Environment &environment();
/// The shroud (fog of war) the effects darken with (Terrain.Shroud, Terrain.Shroud.Texture): the
/// engine's shroud texture (0: none) and where it lies, uv = (world xy + offsetUV) * scaleUV
/// (scaleU, scaleV, offsetU, offsetV); set each frame before the terrain.
void setShroud(unsigned long long vk8Texture, const float scaleUV_offsetUV[4]);
/// the GPU texture of an engine texture (0 when it has none)
unsigned long long engineTexture(TextureClass *texture);
/// The sun's shadow map (Sas.Shadow[0]; RA3Shadows draws it): an R32F render target holding the
/// depth (z / w) of what is nearest the light, 1 where nothing is, and the matrix from the world to
/// its texture coordinates and depth. While one is set the effects take it (Sas.HasShadow = 1, the
/// shadowed variants of their pixel shaders); null: no shadows.
struct Shadow
{
	unsigned long long map = 0;
	unsigned size = 0;                  ///< the map's width and height in texels
	Mat worldToShadow;                  ///< row vectors: (u, v, depth, 1)
};
void setShadow(const Shadow *shadow);

/// One attribute of geometry a caller builds: the shader input it feeds ("POSITION0", "NORMAL0",
/// "TEXCOORD1"...), its format (VK8_AttributeFormat in vk8_core.h) and its offset in a vertex.
struct Attribute
{
	const char *semantic;
	unsigned format;
	unsigned offset;
};

/// Draws geometry a caller builds (terrain, water) with a converted effect's technique: the
/// registers start at the effect's defaults with the camera and the Environment set as for
/// models, then the caller's values; the pass's shaders and render states follow from them.
/// Textures the caller does not give: the engine-bound ones (Environment), else white.
/// (R10.19) a point light: Red Alert 3's LightSource particles (the glow of muzzle flashes, explosions, fires on the
/// ground and the units near them); linear colour, full to `inner`, nothing beyond `outer`
struct PointLight
{
	float position[3] = {0, 0, 0};
	float color[3] = {0, 0, 0};
	float inner = 0, outer = 0;
};
/// this frame's point lights (RA3Particles: the ones of its LightSource systems); each model and piece of ground drawn
/// takes those that reach it, the strongest first, as many as its effect has (Sas.PointLight[*]: 8, the terrain's 6).
/// CSE_RA3_POINTLIGHTS=0: none taken
void setPointLights(const std::vector<PointLight> &lights);

class EffectDraw
{
public:
	EffectDraw();
	~EffectDraw();
	/// (R10.19) the point lights that reach a sphere (setPointLights), for what is drawn next
	void pointLightsAt(const float center[3], float radius);
	/// false when the effect or the technique is not there (or the backend cannot draw);
	/// `terrainLights`: the map's lights for the ground instead of those for objects
	bool begin(const char *effect, const char *technique, const View &view, bool terrainLights = false);
	/// a parameter by name or SasBindAddress
	void set(const char *nameOrBind, float value);
	void set(const char *nameOrBind, const float *values, unsigned count);
	/// a texture by the sampler's name, its texture parameter or its SasBindAddress (every match)
	void texture(const char *nameOrBind, unsigned long long vk8Texture);
	/// a matrix parameter by name, SasBindAddress or semantic ("World"): the first `columns` columns
	/// of a row-vector matrix (float4x3: 3, float4x4: 4), a register each (D3D9's column_major)
	void setMatrix(const char *nameBindOrSemantic, const Mat &m, int columns);
	/// a material's constants (a W3DMesh's FXShader): values by parameter name, textures by the
	/// sampler's texture parameter
	void constants(const Sage::ShaderConstant *constants, size_t count);
	/// the value of a shader input ("NORMAL0") the vertices do not have (otherwise 0, colours 1)
	void input(const char *semantic, float x, float y, float z, float w);
	/// draws a little closer than they are (steps of 4 units of the depth buffer): geometry drawn
	/// again over itself by another shader, which may come out at a slightly different depth
	void depthBias(int steps);
	/// optional overrides for multi-pass stencil decal rendering (CC3 Decal.fx Merge, 0x00787516)
	void setColorWrite(unsigned mask);
	void setAlphaTest(bool enable, unsigned func = 7, unsigned refByte = 0x60);
	void setStencil(bool enable, unsigned func, unsigned passOp, unsigned ref, unsigned mask, unsigned writeMask);
	/// a value the render state and shader choice expressions read by name, for the members of a
	/// struct parameter ("Draw.ShaderType"); the registers themselves are set with set()
	void define(const char *name, float value);
	/// indexed triangles from GPU buffers (createBuffer); indexSize 2 or 4
	bool draw(const Attribute *attributes, unsigned attributeCount, unsigned stride,
	          unsigned long long vertexBuffer, unsigned vertexCount,
	          unsigned long long indexBuffer, unsigned indexCount, unsigned indexSize);
	/// the same from the caller's memory (copied for this frame: geometry that changes every frame)
	bool drawClient(const Attribute *attributes, unsigned attributeCount, unsigned stride, const void *vertices,
	                unsigned vertexCount, const void *indices, unsigned indexCount, unsigned indexSize);
	struct Impl;

private:
	bool drawFrom(const Attribute *attributes, unsigned attributeCount, unsigned stride, const void *vertices,
	              unsigned long long vertexBuffer, unsigned vertexCount, const void *indices,
	              unsigned long long indexBuffer, unsigned indexCount, unsigned indexSize);
	Impl *m_impl;
	EffectDraw(const EffectDraw &) = delete;
	EffectDraw &operator=(const EffectDraw &) = delete;
};

/// (R10.4) Red Alert 3's selection outlines: a glow of their colour around what is selected (OUTLINE_SELECTED), under
/// the mouse (OUTLINE_HOVER), under the mouse to be attacked (OUTLINE_ATTACK). The models to outline are drawn again with
/// OUTLINE_MARKS between beginOutlines (the view's stencil cleared) and endOutlines (the kinds marked: the Vulkan
/// backend draws the glow when the scene ends, VK8_SetOutlines); setOutlineMark: the kind of the next draws.
enum OutlineMark { OUTLINE_NONE = 0, OUTLINE_SELECTED = 0x40, OUTLINE_HOVER = 0x80, OUTLINE_ATTACK = 0xC0 };
void beginOutlines(const View &view);
void setOutlineMark(unsigned mark);
void endOutlines(unsigned marked);

/// (R10.5) Red Alert 3's post effects on this frame's scene (a map's PostEffectsChunk; VK8_SetSceneGrade): its resolve
/// curve in place of the gamma curve, a bloom of this intensity (0: none), a colour lookup table (a volume Texture asset,
/// 32-bit, size^3; null: none) blended in by `lutBlend`. Call while the scene is drawn, every frame it applies.
/// `curve`: from linear colours to the screen's (VK8_GRADE_*: Red Alert 3's resolve curve, none, gamma)
enum GradeCurve { CURVE_RESOLVE = 0, CURVE_LINEAR = 1, CURVE_GAMMA = 2 };
void setSceneGrade(const Sage::Asset *lookupTable, float lutBlend, float bloomIntensity, unsigned curve = CURVE_RESOLVE,
                   float exposure = 1.0f);

/// (CustomSageEngine) the options screen's brightness (Options.ini "Gamma"; W3DDisplay::setGamma): the user's gamma,
/// applied on top of every frame's grade (1: as the map's post effects leave it). Red Alert 3's D3D9 gamma ramp,
/// emulated as an exposure matched at the midtone, so it also works in a window (the desktop is not touched).
void setUserGamma(float gamma);
float userGamma();

/// (R11) the scene is of 16-bit floats (GfxSetHdrScene): its draws can give linear colours (Red Alert 3's HDR frame target)
bool sceneCanBeLinear();
/// (R11) from now on the draws into the scene give linear colours (blended in linear space; the grade, which must be
/// set this frame, turns them into the screen's), or the screen's colours again; nothing on a scene of 8 bits
void setSceneLinear(bool linear);
bool sceneLinear();

/// a 1 x 1 texture of one colour (0xAARRGGBB), made once
unsigned long long solidTexture(uint32_t argb);
/// the GPU texture of a Texture asset (loaded once; 0 when it cannot be read); (R7.7) also an OnDemandTexture (its
/// cdata file's)
unsigned long long assetTexture(const Sage::Asset *texture);
/// ... and its size in pixels
unsigned long long assetTexture(const Sage::Asset *texture, unsigned &width, unsigned &height);
/// an environment cube map turned into "light space" (its +Z towards the light, as Red Alert 3
/// turns them for Objects / Water.LightSpaceEnvironmentMap); made once per light direction
unsigned long long environmentCube(const Sage::Asset *cubeMap, const float lightDirection[3]);
/// a 1 x 1 cube map, black on every face
unsigned long long blackCube();
/// a texture that can be drawn into and sampled (the scene's format), transparent black at first;
/// `depth32`: one 32-bit float per texel instead (a shadow map; only effects draw into it)
unsigned long long createRenderTarget(unsigned width, unsigned height, bool depth32 = false);
/// a render target that keeps linear colours (sRGB-encoded storage: what is drawn into it is encoded, sampling it
/// decodes): Red Alert 3's effects sample the water's reflection and refraction as linear colours, while the scene
/// keeps gamma-space ones (copyScene into one of these: decoded when sampled)
unsigned long long createLinearTarget(unsigned width, unsigned height);
/// a render target of four 16-bit floats (signed values, kept as they are: the water's wave displacement)
unsigned long long createFloatTarget(unsigned width, unsigned height);
/// the size of the view's rectangle in the scene's pixels this frame (render scale applied)
bool sceneSize(const View &view, unsigned &width, unsigned &height);
/// the view's rectangle of the scene drawn so far copied into the top left of a render target
/// (what lies behind water: the effects look it up by the position on the view, 0..1)
bool copyScene(const View &view, unsigned long long renderTarget);
/// (gap table, next step 2) the same rectangle of the scene's depth buffer (z / w as it holds it: 0 near .. 1 far) into the
/// top left of a render target of floats (createRenderTarget(..., true)): Red Alert 3's deferred passes rebuild each pixel's
/// world position from it (DepthMap.scrapeh, UnderwaterDeferred.fx); false when the device cannot read its depth buffer
bool copySceneDepth(const View &view, unsigned long long renderTarget);
/// draws go into a render target (cleared to a colour, its own depth buffer cleared) until
/// endTarget; false when it cannot (nothing to draw then)
bool beginTarget(unsigned long long renderTarget, uint32_t clearArgb);
/// back to the scene
void endTarget();

/// GPU buffers and textures for callers that build their own geometry (0 on failure)
unsigned long long createBuffer(const void *data, size_t bytes);
void destroyBuffer(unsigned long long buffer);
/// a texture from a DDS file in memory (see ddsTexture in RA3Render.cpp for the formats)
unsigned long long createTexture(const uint8_t *dds, size_t size, const char *name);
/// (R7.7) the texture of a picture file of the game's (path in its file system: a TGA or DDS file, RefPack or not),
/// made once; 0 when it cannot be read
unsigned long long fileTexture(const char *path);
void destroyTexture(unsigned long long texture);

/// clears a rectangle of the back buffer (colour and depth)
void clear(unsigned x, unsigned y, unsigned width, unsigned height, uint32_t argb);
/// releases GPU resources and the model cache
void shutdown();

/// (2026-10-28) when the map's streams are about to go (the next game's map is loaded: SageAssetManager::onMapAssetsGoing)
/// the renderer lets go of what it made from their assets: the textures of those assets are destroyed; all the models,
/// animations and shader overrides (looked up by id, their parts keep pointers into the assets' data) are forgotten and
/// made again when next asked for. Then f is told, with every asset going: a cache of the device layer that keeps
/// models, animations or assets by pointer (the draw modules' states, the particle systems' templates) lets go too
void whenMapAssetsGo(void (*f)(const std::unordered_set<const Sage::Asset *> &going));

} // namespace RA3Render

/// (CustomSageEngine) timing of the model draw path (CSE_RA3_DRAWSTATS=1): the shadow step's
/// parts -- shadow map, model posing (poseNow's phases), the per-part draw preparation and the
/// vk8 submission -- averaged per frame and printed to stderr every 150 frames.  Off (one
/// flag test) otherwise.
namespace RA3DrawStats
{
	enum Part
	{
		SHADOW_TOTAL,        ///< RA3Shadows::render (from the sun checks on)
		SHADOW_TERRAIN,      ///< the terrain's shadow casters
		SHADOW_MODELS,       ///< RA3ModelDraw::renderShadowCasters (the whole loop)
		SHADOW_MODELRENDER,  ///< the d->render(RENDER_SHADOW) calls of that loop
		SHADOW_POSE,         ///< poseNow() called from render(RENDER_SHADOW)
		SHADOW_VIEW,         ///< modelInView in the shadow pass
		SHADOW_DRAW,         ///< RA3Render::draw (and extra / attached models) in the shadow pass
		SHADOW_PART,         ///< drawPart in the shadow pass (inclusive; SHADOW_PART_SUBMIT is inside)
		SHADOW_PART_SUBMIT,  ///< the vk8 DrawProgram call of drawPart (shadow pass)
		SHADOW_GHOST,        ///< RA3GhostSnapshot::renderShown in the shadow pass (fog snapshots)
		OPAQUE_MODELRENDER,  ///< d->render(RENDER_OPAQUE) calls
		OPAQUE_POSE,         ///< poseNow() called from render(RENDER_OPAQUE) (0 when the shadow pass posed it)
		OPAQUE_VIEW,         ///< modelInView in the opaque pass
		OPAQUE_DRAW,         ///< RA3Render::draw in the opaque pass
		OPAQUE_PART,         ///< drawPart in the opaque pass
		OPAQUE_PART_SUBMIT,  ///< the vk8 DrawProgram call of drawPart (opaque pass)
		PASS_GHOST,          ///< RA3GhostSnapshot::renderShown in the opaque pass
		POSE_TOTAL,          ///< poseNow() whole
		POSE_INIT,           ///< runtime set-up, pending module toggles, entering FX
		POSE_STATES,         ///< updateStates (model conditions -> model / animation state)
		POSE_ANIM,           ///< animation clock and state changes, frame, recoil, sounds, FX events (sum of the three below)
		POSE_ANIMSTEP,       ///< animation clock / speed, state transitions, startAnimation, animationFrame
		POSE_RECOIL,         ///< per-weapon recoil state and its update (sum of the two below)
		POSE_RECOIL_FLAG,    ///< the modelRecoilFix test at its start (getenv / rules tests)
		POSE_RECOIL_LOOP,    ///< the weapon-shot and recoil state loops
		POSE_SOUNDFX,        ///< updateHidden, animation sounds, FX events, script sounds
		POSE_SCRIPT,         ///< (inside POSE_ANIM) the Lua draw scripts (RA3DrawScripts::run)
		POSE_PREP,           ///< world transform, turrets / wheels / controls, spotlight
		POSE_COMPUTE,        ///< the pose() bone transform call
		POSE_POST,           ///< treads, particles, blending, scales, arcs
		COUNT
	};
	struct Mark { long long t0; bool on; };
	bool enabled();
	Mark start();                       ///< captures the clock when enabled
	void lap(Part part, Mark &m);       ///< adds the time since m to part and re-arms m
	struct Scope
	{
		Part part;
		long long t0;
		bool on;
		explicit Scope(Part p);
		~Scope();
	};
	void count(Part part);              ///< one call of this part (calls a frame)
	void frameDone();                   ///< once a frame: reports every 150 frames and resets
}
