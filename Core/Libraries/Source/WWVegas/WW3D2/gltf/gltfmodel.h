// SPDX-License-Identifier: GPL-3.0-only
// TheSuperHackers @feature Load glTF 2.0 and GLB without an offline conversion step.
// This layer has no renderer or game dependencies. Coordinates remain glTF's
// right-handed, Y-up coordinates until enginePosition() is applied.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Gltf
{
using Vec2 = std::array<float, 2>;
using Vec3 = std::array<float, 3>;
using Vec4 = std::array<float, 4>;

struct Matrix
{
	std::array<float, 16> v = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}; // column vectors
	Matrix operator*(const Matrix &other) const;
	Vec3 point(const Vec3 &p) const;
	Vec3 vector(const Vec3 &p) const;
	Vec3 normal(const Vec3 &p) const;
	static Matrix trs(const Vec3 &t, const Vec4 &r, const Vec3 &s);
};
Vec3 enginePosition(const Vec3 &p); // (x, y, z) -> (x, -z, y); 1 glTF unit = 1 engine unit
Matrix engineMatrix(const Matrix &m);

struct Vertex
{
	Vec3 position = {};
	Vec3 normal = {0, 0, 1};
	Vec4 tangent = {1, 0, 0, 1};
	Vec4 color = {1, 1, 1, 1};
	Vec2 uv[2] = {};
	std::array<uint32_t, 8> joints = {};
	std::array<float, 8> weights = {};
};
struct MorphTarget
{
	std::vector<Vec3> positions, normals, tangents;
};
struct Primitive
{
	std::string name;
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices; // triangle list, including converted strips/fans
	std::vector<MorphTarget> targets;
	int material = -1;
	bool hasTangents = false;
	bool hasJoints = false;
	bool flatNormals = false; // missing NORMAL: split faces and regenerate after morphing
};
struct Mesh
{
	std::vector<Primitive> primitives;
	std::vector<float> weights;
};
struct Image
{
	std::string name;
	std::vector<uint8_t> bytes; // PNG/JPEG, external, data URI, or a GLB buffer view
};
struct Texture
{
	int image = -1;
	int wrapS = 10497, wrapT = 10497; // glTF repeat
	int magFilter = 9729, minFilter = 9987;
};
struct TextureView
{
	int texture = -1;
	unsigned texcoord = 0;
	Vec2 offset = {0, 0}, scale = {1, 1};
	float rotation = 0;
};
struct Material
{
	std::string name;
	Vec4 baseColor = {1, 1, 1, 1};
	Vec3 emissive = {};
	float metallic = 1, roughness = 1, normalScale = 1, occlusionStrength = 1;
	TextureView colorTexture, metalRoughTexture, normalTexture, occlusionTexture, emissiveTexture;
	enum Alpha { ALPHA_OPAQUE, ALPHA_MASK, ALPHA_BLEND } alpha = ALPHA_OPAQUE;
	float alphaCutoff = 0.5f;
	bool doubleSided = false, unlit = false;
};
struct Node
{
	std::string name;
	int parent = -1, mesh = -1, skin = -1;
	Vec3 translation = {}, scale = {1, 1, 1};
	Vec4 rotation = {0, 0, 0, 1};
	Matrix matrix;
	bool hasMatrix = false;
	std::vector<float> weights;
};
struct Skin
{
	std::vector<unsigned> joints;
	std::vector<Matrix> inverseBind;
};
struct Channel
{
	enum Path { TRANSLATION, ROTATION, SCALE, WEIGHTS } path = TRANSLATION;
	enum Interpolation { LINEAR, STEP, CUBIC } interpolation = LINEAR;
	unsigned node = 0, components = 0;
	std::vector<float> times, values;
};
struct Animation
{
	std::string name;
	float duration = 0;
	std::vector<Channel> channels;
};
struct Scene
{
	std::string source;
	std::vector<Mesh> meshes;
	std::vector<Node> nodes;
	std::vector<unsigned> order;     // all nodes, parents before children
	std::vector<unsigned> drawNodes; // mesh instances reachable from the selected scene
	std::vector<Skin> skins;
	std::vector<Image> images;
	std::vector<Texture> textures;
	std::vector<Material> materials;
	std::vector<Animation> animations;
};
struct Pose
{
	std::vector<Matrix> world; // model-space global node transforms, before Y-up -> Z-up conversion
	std::vector<std::vector<float>> weights;
};
struct Bounds
{
	Vec3 min = {}, max = {};
	bool empty = true;
};

bool isModelPath(const char *path);
// Failure leaves out empty and returns a useful diagnostic. Only local files
// and data URIs are read; unsupported required extensions are reported.
bool load(const std::string &filename, Scene &out, std::string &error);
// clip < 0 selects the rest pose. Times are seconds; looping is explicit.
Pose sample(const Scene &scene, int clip, float time, bool loop = true,
            const std::vector<Matrix> *localPostTransforms = nullptr);
// Produces engine-space vertices, applying morph weights, skinning, node
// transforms and the basis conversion. Normals use the inverse transpose.
void deform(const Scene &scene, unsigned node, const Primitive &primitive,
            const Pose &pose, std::vector<Vertex> &out);
Bounds bounds(const Scene &scene, const Pose &pose);
int animationIndex(const Scene &scene, const std::string &name);
}
