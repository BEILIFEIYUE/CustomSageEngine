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

// RA3Particles.cpp -- see RA3Particles.h.

#include <windows.h>

#include "W3DDevice/GameClient/RA3/RA3Particles.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/PerfStats.h"
#include "Common/SageAssetManager.h"
#include "GameClient/FXList.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"

#include "gfxprogram.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>

namespace RA3Particles
{

namespace
{

const float FRAMES_PER_SECOND = 30.0f;     // particle time (CommonParticle.fxh CLIENT_FRAMES_PER_SECOND)
const size_t MAX_PARTICLES_PER_SYSTEM = 4096;
const size_t MAX_SYSTEMS = 2048;

// FXParticleSystemTemplate ("Xml" group, tools/sage/layout.py): offsets inside the instance
enum TemplateOffset
{
	T_SHADER = 8, T_TYPE = 12, T_TEXTURE = 16, T_DRAWABLE = 20, T_SYSTEM_LIFETIME = 32, T_SORT_LEVEL = 36,
	T_LIFETIME = 56, T_SIZE = 68, T_START_SIZE_RATE = 80, T_BURST_DELAY = 92, T_BURST_COUNT = 104,
	T_INITIAL_DELAY = 116, T_ALPHAS = 128, T_COLORS = 132, T_WIND = 136, T_PHYSICS = 140, T_DRAW = 144,
	T_VOLUME = 148, T_VELOCITY = 152, T_UPDATE = 164, T_IS_ONE_SHOT = 168, T_SIZE_BYTES = 176
};
enum ParticleType { TYPE_PARTICLE = 1, TYPE_DRAWABLE = 2, TYPE_GPU_PARTICLE = 5 };
enum ShaderType { SHADER_ADDITIVE = 1, SHADER_ADDITIVE_ALPHA_TEST, SHADER_ALPHA, SHADER_ALPHA_TEST, SHADER_MULTIPLY,
                  SHADER_ADDITIVE_NO_DEPTH_TEST, SHADER_ALPHA_NO_DEPTH_TEST, SHADER_W3D_ALPHA };
enum Distribution { DIST_CONSTANT, DIST_UNIFORM, DIST_GAUSSIAN, DIST_TRIANGULAR, DIST_LOW_BIAS, DIST_HIGH_BIAS };
enum Geometry { GEOMETRY_SIMPLE_QUAD = 1, GEOMETRY_CENTERED_QUAD, GEOMETRY_TWO_CONCENTRIC_QUADS, GEOMETRY_TWO_QUADS };
enum Volume { VOLUME_POINT, VOLUME_SPHERE, VOLUME_BOX, VOLUME_CYLINDER, VOLUME_LINE };
enum Velocity { VELOCITY_NONE, VELOCITY_ORTHO, VELOCITY_SPHERE, VELOCITY_HEMISPHERE, VELOCITY_CYLINDER, VELOCITY_OUTWARD };

/// effects that draw GPU particles (converted and packed), by the hash of "<name>.fx"
const char *const GPU_EFFECTS[] = {"GpuParticle", "GpuParticleDistort", "GPUParticleLit", "GpuParticleXY",
                                   "GpuParticlePerpendicularBottom", "GpuParticlePerpendicularCenter"};

struct RandomValue
{
	int type = DIST_CONSTANT;
	float low = 0, high = 0;
	float mean() const { return type == DIST_CONSTANT ? low : 0.5f * (low + high); }
};

} // namespace

struct Template
{
	const Sage::Asset *asset = nullptr;
	std::string name;
	bool drawn = false;             // a GPU_PARTICLE template with an effect we have
	int shaderType = SHADER_ADDITIVE;   // GpuParticle.fx ShaderType_* (1..5)
	bool noDepthTest = false;
	int sortLevel = 0;
	const Sage::Asset *texture = nullptr;
	const Sage::Asset *detailTexture = nullptr;
	float systemLifetime = 0;       // frames, 0 = until stopped
	RandomValue lifetime, size, burstDelay, burstCount, initialDelay;
	bool oneShot = false;
	// Particle.Draw
	float videoTexture[4] = {1, 1, 0, 0};    // frames per row, total frames, single row, random frame
	float colorFunctions[6][4] = {};         // per segment: slope, offset (rgba against the relative age)
	float timeKeys[4] = {0, 1, 1, 1};
	float speedMultiplier = 1;
	RandomValue colorScale;
	float misc[4] = {1, 1, 1, 1};
	int geometry = GEOMETRY_SIMPLE_QUAD;
	std::string effect = "GpuParticle";
	std::string unknownEffect;      // an effect not converted (for the log)
	// (R10.19) Draw LightSource (FXParticleDrawLightSource: the "...Light" systems of the muzzle flashes, explosions,
	// burning wrecks): each particle is a point light, its colour and size, full out to MaximumIntensityRadiusRatio of
	// it; nothing of it is drawn
	bool lightSource = false;
	float lightRatio = 0;
	// (R10.16) Particle.Update RenderObject (FXParticleUpdateRenderObject): the geometry particles' (two quads lying along
	// the velocity: GpuParticlePerpendicularBottom/Center) size in three directions, turning, rotation
	bool renderObject = false;
	// (V3 of the comparison with the original) Type DRAWABLE: each particle is this W3DContainer (Drawable, its id)
	uint32_t drawable = 0;
	int rotationType = 1;           // FXParticleSystem_RotationType: 1 ROTATION_OFF, 2 ROTATE_AROUND_VELOCITY ...
	RandomValue angle3[3], angularRate3[3], angularDamping, startSize3[3], sizeRate3[3], sizeDamping3[3];
	// Particle.Physics
	float gravity = 0;
	RandomValue damping;
	float drift[3] = {0, 0, 0};
	// Particle.Update
	RandomValue sizeRate, sizeDamping, angleZ, rateZ, dampingZ, angleXY, rateXY, dampingXY;
	// emission
	int volume = VOLUME_POINT;
	bool hollow = false;
	float volumeValues[7] = {};     // sphere: radius; box: half size; cylinder: radius, length, offset; line: start, end
	int velocity = VELOCITY_NONE;
	RandomValue velocityValues[3];
};

namespace
{

struct Particle
{
	float position[3];
	float velocity[3];
	float life;                     // frames
	float created;                  // particle clock frame
	float seed;
};

struct System
{
	SystemId id = 0;
	const Template *t = nullptr;
	RA3Render::Xform where;
	float age = 0;                  // frames since created
	float start = 0;                // frames before the first burst (InitialDelay)
	float lifeLimit = 0;            // frames after the start it stops emitting (0: the template's lifetime)
	float nextBurst = 0;
	unsigned bursts = 0;
	bool stopped = false;
	uint32_t random = 1;
	std::vector<Particle> particles;
	float rand01()
	{
		random = random * 1664525u + 1013904223u;
		return (random >> 8) / 16777216.0f;
	}
	float sample(const RandomValue &v)
	{
		const float u = rand01();
		float f = u;
		switch (v.type)
		{
		case DIST_CONSTANT: return v.low;
		case DIST_TRIANGULAR: f = 0.5f * (u + rand01()); break;
		case DIST_GAUSSIAN: f = (u + rand01() + rand01()) / 3.0f; break;
		case DIST_LOW_BIAS: f = u * u; break;
		case DIST_HIGH_BIAS: f = 1 - (1 - u) * (1 - u); break;
		default: break;
		}
		return v.low + (v.high - v.low) * f;
	}
};

struct State
{
	std::map<uint32_t, std::unique_ptr<Template>> templates;     // by instance id; null = not there
	std::vector<std::unique_ptr<System>> systems;
	SystemId nextId = 1;
	double clock = 0;               // seconds of particle time
	DWORD lastTick = 0;
	UnsignedInt lastLogicFrame = 0;
	bool logicFrameKnown = false;
	bool logged = false;
	unsigned drawnLogged = 0;
};
State g;

uint32_t u32(const Sage::Asset &a, uint32_t off)
{
	return off + 4 <= a.size ? a.u32(off) : 0;
}

float f32(const Sage::Asset &a, uint32_t off)
{
	float v = 0;
	if (off + 4 <= a.size)
		memcpy(&v, a.data + off, 4);
	return v;
}

/// the offset of what the pointer slot at `slot` points to (0: none)
uint32_t follow(const Sage::Asset &a, uint32_t slot)
{
	const void *p = a.pointer(slot);
	return p ? (uint32_t)((const uint8_t *)p - a.data) : 0;
}

RandomValue randomAt(const Sage::Asset &a, uint32_t off)
{
	RandomValue v;
	v.type = (int)u32(a, off);
	v.low = f32(a, off + 4);
	v.high = f32(a, off + 8);
	return v;
}

/// the keys of the colour and alpha (each piecewise linear against the relative age) merged into the
/// shader's 3 linear segments (Particle_ComputeColor)
void colorKeys(const Sage::Asset &a, Template &t)
{
	struct Key
	{
		float time;
		float value[4];
	};
	std::vector<Key> colors, alphas;
	if (const uint32_t c = follow(a, T_COLORS))
	{
		// FXParticleColor: HouseColorSaturation, Color {count, pointer} of RGBColorKeyframe (20 bytes), ColorScale
		const uint32_t n = u32(a, c + 4), arr = follow(a, c + 8);
		for (uint32_t i = 0; arr && i < n && i < 16; ++i)
		{
			const uint32_t k = arr + i * 20;
			Key key = {f32(a, k), {f32(a, k + 8), f32(a, k + 12), f32(a, k + 16), 0}};   // (age, frame, r, g, b)
			colors.push_back(key);
		}
		// (ColorScale is optional: all zero when the template has none, then the colours stay)
		const RandomValue scale = randomAt(a, c + 12);
		if (scale.low != 0 || scale.high != 0)
			t.colorScale = scale;
	}
	if (const uint32_t al = follow(a, T_ALPHAS))
	{
		// FXParticleAlpha: Alpha {count, pointer} of RandomAlphaKeyframe (20 bytes: type, low, high, age, frame)
		const uint32_t n = u32(a, al), arr = follow(a, al + 4);
		for (uint32_t i = 0; arr && i < n && i < 16; ++i)
		{
			const uint32_t k = arr + i * 20;
			RandomValue r;
			r.type = (int)u32(a, k);
			r.low = f32(a, k + 4);
			r.high = f32(a, k + 8);
			Key key = {f32(a, k + 12), {0, 0, 0, r.mean()}};
			alphas.push_back(key);
		}
	}
	auto byTime = [](const Key &x, const Key &y) { return x.time < y.time; };
	std::stable_sort(colors.begin(), colors.end(), byTime);
	std::stable_sort(alphas.begin(), alphas.end(), byTime);
	auto at = [](const std::vector<Key> &keys, float time, int channel, float fallback) {
		if (keys.empty())
			return fallback;
		if (time <= keys.front().time)
			return keys.front().value[channel];
		for (size_t i = 1; i < keys.size(); ++i)
			if (time <= keys[i].time)
			{
				const float span = keys[i].time - keys[i - 1].time;
				const float u = span > 1e-6f ? (time - keys[i - 1].time) / span : 1.0f;
				return keys[i - 1].value[channel] + (keys[i].value[channel] - keys[i - 1].value[channel]) * u;
			}
		return keys.back().value[channel];
	};
	std::vector<float> times;
	for (const Key &k : colors)
		times.push_back(k.time);
	for (const Key &k : alphas)
		times.push_back(k.time);
	std::sort(times.begin(), times.end());
	times.erase(std::unique(times.begin(), times.end(), [](float x, float y) { return fabsf(x - y) < 1e-4f; }), times.end());
	if (times.size() > 4)
		times.resize(4);
	if (times.empty())
		times.push_back(0);
	float value[4][4];
	for (size_t i = 0; i < times.size(); ++i)
	{
		for (int c = 0; c < 3; ++c)
			value[i][c] = at(colors, times[i], c, 1.0f);
		value[i][3] = at(alphas, times[i], 3, 1.0f);
	}
	// segment s runs from key s to key s+1; past the last key the colour stays
	for (int s = 0; s < 3; ++s)
	{
		const size_t k0 = (size_t)s < times.size() ? (size_t)s : times.size() - 1;
		const size_t k1 = k0 + 1 < times.size() ? k0 + 1 : k0;
		const float span = times[k1] - times[k0];
		for (int c = 0; c < 4; ++c)
		{
			const float slope = span > 1e-6f ? (value[k1][c] - value[k0][c]) / span : 0.0f;
			t.colorFunctions[s * 2][c] = slope;
			t.colorFunctions[s * 2 + 1][c] = value[k0][c] - slope * times[k0];
		}
	}
	t.timeKeys[0] = times[0];
	t.timeKeys[1] = times.size() > 1 ? times[1] : 1.0f;
	t.timeKeys[2] = times.size() > 2 ? times[2] : (times.size() > 1 ? times[1] : 1.0f);
	t.timeKeys[3] = times.size() > 3 ? times[3] : t.timeKeys[2];
	if (times.size() <= 1)
		t.timeKeys[1] = t.timeKeys[2] = t.timeKeys[3] = 2.0f;    // one key: segment 0 throughout
}

std::unique_ptr<Template> readTemplate(const Sage::Asset &a)
{
	std::unique_ptr<Template> t(new Template);
	t->asset = &a;
	t->name = a.instanceName();
	if (!a.data || a.size < T_SIZE_BYTES)
		return t;
	const int shader = (int)u32(a, T_SHADER);
	t->shaderType = shader == SHADER_ADDITIVE_NO_DEPTH_TEST ? SHADER_ADDITIVE
	              : shader == SHADER_ALPHA_NO_DEPTH_TEST || shader == SHADER_W3D_ALPHA ? SHADER_ALPHA
	              : shader >= SHADER_ADDITIVE && shader <= SHADER_MULTIPLY ? shader : SHADER_ADDITIVE;
	t->noDepthTest = shader == SHADER_ADDITIVE_NO_DEPTH_TEST || shader == SHADER_ALPHA_NO_DEPTH_TEST;
	const int type = (int)u32(a, T_TYPE);
	t->texture = a.reference(T_TEXTURE);
	t->systemLifetime = (float)u32(a, T_SYSTEM_LIFETIME);
	t->sortLevel = (int)u32(a, T_SORT_LEVEL);
	t->lifetime = randomAt(a, T_LIFETIME);
	t->size = randomAt(a, T_SIZE);
	t->burstDelay = randomAt(a, T_BURST_DELAY);
	t->burstCount = randomAt(a, T_BURST_COUNT);
	t->initialDelay = randomAt(a, T_INITIAL_DELAY);
	t->oneShot = a.data[T_IS_ONE_SHOT] != 0;
	t->damping.low = t->damping.high = 1;
	t->sizeDamping.low = t->sizeDamping.high = 1;
	t->dampingZ.low = t->dampingZ.high = 1;
	t->dampingXY.low = t->dampingXY.high = 1;
	t->colorScale.low = t->colorScale.high = 1;
	colorKeys(a, *t);

	// polymorphic modules: the hash of the concrete type first
	if (const uint32_t p = follow(a, T_PHYSICS))
		if (u32(a, p) == Sage::hash("FXParticleDefaultPhysics"))
		{
			t->gravity = f32(a, p + 4);
			t->damping = randomAt(a, p + 8);
			for (int k = 0; k < 3; ++k)
				t->drift[k] = f32(a, p + 20 + 4 * k);
		}
	if (const uint32_t u = follow(a, T_UPDATE))
		if (u32(a, u) == Sage::hash("FXParticleUpdateRenderObject"))
		{
			// its type, Rotation, then AngleX, AngularRateX, AngleY, AngularRateY, AngleZ, AngularRateZ, AngularDamping,
			// StartSize, SizeRate, SizeDamping (RandCoord3Ds: x, y, z), all by value
			t->renderObject = true;
			t->rotationType = (int)u32(a, u + 4);
			for (int k = 0; k < 3; ++k)
			{
				t->angle3[k] = randomAt(a, u + 8 + 24 * k);
				t->angularRate3[k] = randomAt(a, u + 20 + 24 * k);
			}
			t->angularDamping = randomAt(a, u + 80);
			RandomValue *const sizes[3] = {t->startSize3, t->sizeRate3, t->sizeDamping3};
			for (int v = 0; v < 3; ++v)
				for (int k = 0; k < 3; ++k)
					sizes[v][k] = randomAt(a, u + 92 + 36 * v + 12 * k);
		}
		else if (u32(a, u) == Sage::hash("FXParticleUpdateDefault"))
		{
			t->sizeRate = randomAt(a, u + 8);
			t->sizeDamping = randomAt(a, u + 20);
			t->angleZ = randomAt(a, u + 32);
			t->rateZ = randomAt(a, u + 44);
			t->dampingZ = randomAt(a, u + 56);
			t->angleXY = randomAt(a, u + 68);
			t->rateXY = randomAt(a, u + 80);
			t->dampingXY = randomAt(a, u + 92);
		}
	bool gpuDraw = false;
	if (const uint32_t d = follow(a, T_DRAW))
	{
		if (u32(a, d) == Sage::hash("FXParticleDrawLightSource"))
		{
			t->lightSource = true;
			const float ratio = f32(a, d + 4);
			t->lightRatio = ratio >= 0.0f && ratio < 1.0f ? ratio : 0.0f;
		}
		if (u32(a, d) == Sage::hash("FXParticleDrawGpu"))
		{
			gpuDraw = true;
			// Shader: the effect's file name as a string {length, pointer} ("GpuParticleDistort.fx");
			// none = GpuParticle.fx
			const uint32_t length = u32(a, d + 4), text = follow(a, d + 8);
			if (length && text && text + length <= a.size)
			{
				std::string fx((const char *)a.data + text, length);
				if (fx.size() > 3 && _stricmp(fx.c_str() + fx.size() - 3, ".fx") == 0)
					fx.resize(fx.size() - 3);
				t->effect.clear();
				for (const char *e : GPU_EFFECTS)
					if (_stricmp(e, fx.c_str()) == 0)
						t->effect = e;
				if (t->effect.empty())
					t->unknownEffect = fx;
			}
			const float perRow = (float)(int)u32(a, d + 12), total = (float)(int)u32(a, d + 16);
			t->videoTexture[0] = perRow > 0 ? perRow : 1;
			t->videoTexture[1] = total > 0 ? total : 1;
			t->videoTexture[2] = (float)(int)u32(a, d + 20);
			t->videoTexture[3] = (float)(int)u32(a, d + 24);
			t->detailTexture = a.reference(d + 28);
			t->speedMultiplier = f32(a, d + 32);
			const int geometry = (int)u32(a, d + 36);
			t->geometry = geometry >= GEOMETRY_SIMPLE_QUAD && geometry <= GEOMETRY_TWO_QUADS ? geometry : GEOMETRY_SIMPLE_QUAD;
			for (int k = 0; k < 4; ++k)
				t->misc[k] = f32(a, d + 40 + 4 * k);
		}
	}
	if (const uint32_t v = follow(a, T_VOLUME))
	{
		const uint32_t h = u32(a, v);
		t->hollow = a.data[v + 4] != 0;
		if (h == Sage::hash("FXParticleEmissionVolumeSphere"))
		{
			t->volume = VOLUME_SPHERE;
			t->volumeValues[0] = f32(a, v + 8);
		}
		else if (h == Sage::hash("FXParticleEmissionVolumeBox"))
		{
			t->volume = VOLUME_BOX;
			for (int k = 0; k < 3; ++k)
				t->volumeValues[k] = f32(a, v + 8 + 4 * k);
		}
		else if (h == Sage::hash("FXParticleEmissionVolumeCylinder"))
		{
			t->volume = VOLUME_CYLINDER;
			t->volumeValues[0] = f32(a, v + 8);      // radius
			t->volumeValues[1] = f32(a, v + 16);     // length
			for (int k = 0; k < 3; ++k)
				t->volumeValues[2 + k] = f32(a, v + 20 + 4 * k);     // offset
		}
		else if (h == Sage::hash("FXParticleEmissionVolumeLine"))
		{
			t->volume = VOLUME_LINE;
			for (int k = 0; k < 6; ++k)
				t->volumeValues[k] = f32(a, v + 8 + 4 * k);
		}
	}
	if (const uint32_t v = follow(a, T_VELOCITY))
	{
		const uint32_t h = u32(a, v);
		if (h == Sage::hash("FXParticleEmissionVelocityOrtho"))
		{
			t->velocity = VELOCITY_ORTHO;
			for (int k = 0; k < 3; ++k)
				t->velocityValues[k] = randomAt(a, v + 4 + 12 * k);
		}
		else if (h == Sage::hash("FXParticleEmissionVelocitySphere") || h == Sage::hash("FXParticleEmissionVelocityHemisphere"))
		{
			t->velocity = h == Sage::hash("FXParticleEmissionVelocitySphere") ? VELOCITY_SPHERE : VELOCITY_HEMISPHERE;
			t->velocityValues[0] = randomAt(a, v + 4);
		}
		else if (h == Sage::hash("FXParticleEmissionVelocityCylinder") || h == Sage::hash("FXParticleEmissionVelocityOutward"))
		{
			t->velocity = h == Sage::hash("FXParticleEmissionVelocityCylinder") ? VELOCITY_CYLINDER : VELOCITY_OUTWARD;
			t->velocityValues[0] = randomAt(a, v + 4);
			t->velocityValues[1] = randomAt(a, v + 16);
		}
	}
	// (PARTICLE: Red Alert 3's CPU particles, the same values: drawn as GPU particles)
	t->drawn = (type == TYPE_GPU_PARTICLE && gpuDraw && !t->effect.empty()) || type == TYPE_PARTICLE;
	// (V3 of the comparison with the original) DRAWABLE: each particle a model (Drawable: the W3DContainer's id), sized and
	// turned by its FXParticleUpdateRenderObject, faded by its alphas -- the Proton Collider's beams (FXAlliedProtonCollider
	// Hit01-06, Shockwave), the dog's stun ring, the Mirage's disguise rays: not drawn before. GGC_RA3_DRAWABLE_PARTICLES=0:
	// not drawn (as before)
	static const bool drawables = !getenv("GGC_RA3_DRAWABLE_PARTICLES") || getenv("GGC_RA3_DRAWABLE_PARTICLES")[0] != '0';
	if (type == TYPE_DRAWABLE && drawables)
	{
		// (a reference slot: 1 + the index of the asset it names among the instance's references)
		const uint32_t v = u32(a, T_DRAWABLE);
		if (v >= 1 && v <= a.refCount && a.refs)
			t->drawable = a.refs[v - 1].instanceId;
		t->drawn = t->drawable != 0 && RA3Render::model(t->drawable) != nullptr;
	}
	if (type == TYPE_DRAWABLE)
		fprintf(stderr, "[ra3particles] %s: type %d, drawable %08x (type %08x), model %s\n", t->name.c_str(), type, t->drawable,
		        u32(a, T_DRAWABLE) >= 1 && u32(a, T_DRAWABLE) <= a.refCount && a.refs ? a.refs[u32(a, T_DRAWABLE) - 1].typeId : 0u,
		        t->drawn ? "found" : "not found");
	return t;
}

void emit(System &s, float createdFrame)
{
	const Template &t = *s.t;
	if (s.particles.size() >= MAX_PARTICLES_PER_SYSTEM)
		return;
	Particle p;
	float pos[3] = {0, 0, 0}, vel[3] = {0, 0, 0};
	const float *v = t.volumeValues;
	auto unitVector = [&s](float out[3], bool upper) {
		const float z = upper ? s.rand01() : 2 * s.rand01() - 1;
		const float a = 6.2831853f * s.rand01(), r = sqrtf(std::max(0.0f, 1 - z * z));
		out[0] = r * cosf(a);
		out[1] = r * sinf(a);
		out[2] = z;
	};
	switch (t.volume)
	{
	case VOLUME_SPHERE:
	{
		float d[3];
		unitVector(d, false);
		const float r = v[0] * (t.hollow ? 1.0f : cbrtf(s.rand01()));
		for (int k = 0; k < 3; ++k)
			pos[k] = d[k] * r;
		break;
	}
	case VOLUME_BOX:
		for (int k = 0; k < 3; ++k)
			pos[k] = (2 * s.rand01() - 1) * v[k];
		if (t.hollow)
		{
			const int axis = (int)(s.rand01() * 3) % 3;
			pos[axis] = s.rand01() < 0.5f ? -v[axis] : v[axis];
		}
		break;
	case VOLUME_CYLINDER:
	{
		const float a = 6.2831853f * s.rand01(), r = v[0] * (t.hollow ? 1.0f : sqrtf(s.rand01()));
		pos[0] = r * cosf(a) + v[2];
		pos[1] = r * sinf(a) + v[3];
		pos[2] = v[1] * s.rand01() + v[4];
		break;
	}
	case VOLUME_LINE:
	{
		const float u = s.rand01();
		for (int k = 0; k < 3; ++k)
			pos[k] = v[k] + (v[3 + k] - v[k]) * u;
		break;
	}
	default:
		break;
	}
	switch (t.velocity)
	{
	case VELOCITY_ORTHO:
		for (int k = 0; k < 3; ++k)
			vel[k] = s.sample(t.velocityValues[k]);
		break;
	case VELOCITY_SPHERE:
	case VELOCITY_HEMISPHERE:
	{
		float d[3];
		unitVector(d, t.velocity == VELOCITY_HEMISPHERE);
		const float speed = s.sample(t.velocityValues[0]);
		for (int k = 0; k < 3; ++k)
			vel[k] = d[k] * speed;
		break;
	}
	case VELOCITY_CYLINDER:
	case VELOCITY_OUTWARD:
	{
		// out from the volume's centre (in xy for the cylinder), plus the other speed along z
		float d[3] = {pos[0], pos[1], t.velocity == VELOCITY_OUTWARD ? pos[2] : 0.0f};
		float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		if (len < 1e-4f)
		{
			const float a = 6.2831853f * s.rand01();
			d[0] = cosf(a);
			d[1] = sinf(a);
			d[2] = 0;
			len = 1;
		}
		const float speed = s.sample(t.velocityValues[0]), other = s.sample(t.velocityValues[1]);
		for (int k = 0; k < 3; ++k)
			vel[k] = d[k] / len * speed;
		vel[2] += other;
		break;
	}
	default:
		break;
	}
	float wp[3], wv[3];
	RA3Render::qrot(s.where.q, pos, wp);
	RA3Render::qrot(s.where.q, vel, wv);
	for (int k = 0; k < 3; ++k)
	{
		p.position[k] = wp[k] + s.where.t[k];
		p.velocity[k] = wv[k];
	}
	p.life = std::max(1.0f, s.sample(t.lifetime));
	// (R10.16) GGC_RA3_PARTICLE_LIFE=<factor>: every particle lives that many times longer (to look at short ones)
	static const float lifeFactor = getenv("GGC_RA3_PARTICLE_LIFE") ? (float)atof(getenv("GGC_RA3_PARTICLE_LIFE")) : 1.0f;
	if (lifeFactor > 0)
		p.life *= lifeFactor;
	p.created = createdFrame;
	p.seed = s.rand01() * 16.0f;
	s.particles.push_back(p);
}

/// emits what is due by the particle clock now; false when the system is finished
bool update(System &s, float dtFrames, float clockFrame)
{
	const Template &t = *s.t;
	s.age += dtFrames;
	if (!s.stopped && t.drawn)
	{
		while (s.nextBurst <= s.age && !(t.oneShot && s.bursts > 0) &&
		       (t.systemLifetime <= 0 || s.nextBurst < s.start + t.systemLifetime))
		{
			const int count = (int)floorf(s.sample(t.burstCount) + 0.5f);
			const float created = clockFrame - (s.age - s.nextBurst);
			for (int i = 0; i < count && i < 512; ++i)
				emit(s, created);
			++s.bursts;
			s.nextBurst += std::max(1.0f, s.sample(t.burstDelay));
		}
	}
	// the dead go
	size_t keep = 0;
	for (size_t i = 0; i < s.particles.size(); ++i)
		if (clockFrame - s.particles[i].created <= s.particles[i].life)
			s.particles[keep++] = s.particles[i];
	s.particles.resize(keep);
	if (s.lifeLimit > 0 && s.age >= s.start + s.lifeLimit)
		s.stopped = true;
	const bool emitting = !s.stopped && t.drawn && !(t.oneShot && s.bursts > 0) &&
	                      (t.systemLifetime <= 0 || s.age < s.start + t.systemLifetime);
	return emitting || !s.particles.empty();
}

System *findSystem(SystemId id)
{
	if (!id)
		return nullptr;
	for (auto &s : g.systems)
		if (s->id == id)
			return s.get();
	return nullptr;
}

RA3Render::Mat inverse(const RA3Render::Mat &m)
{
	// Gauss-Jordan on the 4x4
	float a[4][8];
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
		{
			a[i][j] = m.m[i][j];
			a[i][4 + j] = i == j ? 1.0f : 0.0f;
		}
	for (int c = 0; c < 4; ++c)
	{
		int pivot = c;
		for (int r = c + 1; r < 4; ++r)
			if (fabsf(a[r][c]) > fabsf(a[pivot][c]))
				pivot = r;
		if (fabsf(a[pivot][c]) < 1e-12f)
			return RA3Render::Mat::identity();
		if (pivot != c)
			for (int j = 0; j < 8; ++j)
				std::swap(a[c][j], a[pivot][j]);
		const float inv = 1.0f / a[c][c];
		for (int j = 0; j < 8; ++j)
			a[c][j] *= inv;
		for (int r = 0; r < 4; ++r)
			if (r != c)
			{
				const float f = a[r][c];
				for (int j = 0; j < 8; ++j)
					a[r][j] -= f * a[c][j];
			}
	}
	RA3Render::Mat out;
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			out.m[i][j] = a[i][4 + j];
	return out;
}

/// (R10.19) the damping integral of the shaders (CalculateDampingIntegral): how far a rate damped by `damping` a frame
/// goes in `age` frames
float dampedIntegral(float damping, float age)
{
	if (fabsf(damping - 1.0f) < 1e-4f || damping <= 0.0f)
		return age;
	return (powf(damping, age) - 1.0f) / logf(damping);
}

/// (R10.19) a LightSource system's particles as point lights (as GpuParticle.fx would colour and size them: its colour
/// keys, the middle of its ColorScale, its size, rate and damping); the colour from the shader's gamma to the scene's
/// linear light
void addLights(const System &s, float clockFrame, std::vector<RA3Render::PointLight> &out)
{
	const Template &t = *s.t;
	const float scale = 0.5f * (t.colorScale.low + t.colorScale.high);
	for (const Particle &p : s.particles)
	{
		if (out.size() >= 512)
			return;
		const float age = clockFrame - p.created;
		if (age < 0 || p.life <= 0)
			continue;
		const float rel = age / p.life;
		const int seg = rel < t.timeKeys[1] ? 0 : rel < t.timeKeys[2] ? 1 : 2;
		RA3Render::PointLight l;
		float strongest = 0;
		for (int c = 0; c < 3; ++c)
		{
			const float g = std::max(0.0f, t.colorFunctions[seg * 2][c] * rel + t.colorFunctions[seg * 2 + 1][c]);
			l.color[c] = powf(g, 2.2f) * scale;
			strongest = std::max(strongest, l.color[c]);
		}
		const float size = 0.5f * (t.size.low + t.size.high) +
		                   0.5f * (t.sizeRate.low + t.sizeRate.high) * dampedIntegral(0.5f * (t.sizeDamping.low + t.sizeDamping.high), age);
		if (strongest < 0.01f || size < 1.0f)
			continue;
		for (int k = 0; k < 3; ++k)
			l.position[k] = p.position[k] + p.velocity[k] * age;
		l.outer = size;
		l.inner = size * t.lightRatio;
		out.push_back(l);
	}
}

struct Vertex
{
	float position[3];
	float life;
	float velocity[3];
	float created;
	float seed;
	float index;
};

/// (R7.8 (4)) the systems of one template in one draw: what the effect gets comes from the template (the particles
/// are in world space), so systems of the same template can share it (a battle has hundreds of systems of a few
/// dozen templates; each draw's set-up took more time than its particles)
/// (V3) the sum of a per-frame damped rate over n frames: n when it is not damped
float dampedSum(float damping, float n)
{
	return fabsf(1.0f - damping) < 1e-4f ? n : (1.0f - powf(damping, n)) / (1.0f - damping);
}

/// (V3) a DRAWABLE system's particles as its model, each placed, turned, sized (along x, y, z) and faded as its age says;
/// at most `budget` of them; returns how many were drawn
unsigned drawDrawables(const System &s, float clockFrame, const RA3Render::View &view, unsigned budget)
{
	const Template &t = *s.t;
	const RA3Render::Model *m = RA3Render::model(t.drawable);
	if (!m)
		return 0;
	static std::vector<RA3Render::Xform> pivots;
	unsigned drawn = 0;
	for (const Particle &p : s.particles)
	{
		if (drawn >= budget)
			break;
		const float age = std::max(0.0f, clockFrame - p.created);
		const float rel = p.life > 0 ? age / p.life : 1.0f;
		const int seg = rel < t.timeKeys[1] ? 0 : rel < t.timeKeys[2] ? 1 : 2;
		const float alpha = std::min(1.0f, t.colorFunctions[seg * 2][3] * rel + t.colorFunctions[seg * 2 + 1][3]);
		if (alpha <= 0.01f)
			continue;
		// its own random values, the same every frame (from its seed)
		uint32_t r = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + 1u;
		auto rnd = [&r](const RandomValue &v)
		{
			r = r * 1664525u + 1013904223u;
			return v.low + (v.high - v.low) * ((r >> 8) / 16777216.0f);
		};
		RA3Render::DrawOptions o;
		bool flat = false;
		for (int k = 0; k < 3; ++k)
		{
			const float s0 = rnd(t.startSize3[k]), rate = rnd(t.sizeRate3[k]), damp = rnd(t.sizeDamping3[k]);
			o.axisScale[k] = s0 + rate * dampedSum(damp, age);
			flat = flat || o.axisScale[k] <= 0.001f;
		}
		if (flat)
			continue;
		const float angularDamping = rnd(t.angularDamping);
		float angle[3];
		for (int k = 0; k < 3; ++k)
			angle[k] = rnd(t.angle3[k]) + rnd(t.angularRate3[k]) * dampedSum(angularDamping, age);
		const float moved = dampedSum(rnd(t.damping), age);
		RA3Render::Xform w;
		for (int k = 0; k < 3; ++k)
			w.t[k] = p.position[k] + p.velocity[k] * moved;
		w.t[2] += 0.5f * t.gravity * age * age;
		float qx[4], qy[4], qz[4], qyx[4];
		RA3Render::qaxis(1, 0, 0, angle[0], qx);
		RA3Render::qaxis(0, 1, 0, angle[1], qy);
		RA3Render::qaxis(0, 0, 1, angle[2], qz);
		RA3Render::qmul(qy, qx, qyx);
		RA3Render::qmul(qz, qyx, w.q);
		o.opacity = alpha;
		RA3Render::pose(*m, w, nullptr, 0.0f, nullptr, 0, pivots);
		RA3Render::draw(*m, pivots, view, 0u, false, RA3Render::ALL_PARTS, &o);
		++drawn;
	}
	return drawn;
}

void drawSystems(const System *const *systems, size_t count, const RA3Render::View &view, const RA3Render::Mat &viewMat,
                 const RA3Render::Mat &proj, const RA3Render::Mat &projInverse)
{
	if (count == 0)
		return;
	const Template &t = *systems[0]->t;
	size_t total = 0;
	for (size_t i = 0; i < count; ++i)
		total += systems[i]->particles.size();
	if (total == 0)
		return;
	RA3Render::EffectDraw fx;
	if (!fx.begin(t.effect.c_str(), "Default", view) && !fx.begin(t.effect.c_str(), "Default_M", view))
		return;
	// Particle.Draw: video texture, colour functions, time keys, shader type, speed, colour scale
	float draw[11 * 4] = {};
	memcpy(draw, t.videoTexture, 16);
	memcpy(draw + 4, t.colorFunctions, sizeof(t.colorFunctions));
	memcpy(draw + 28, t.timeKeys, 16);
	draw[32] = (float)t.shaderType;
	draw[36] = t.speedMultiplier;
	draw[40] = t.colorScale.low;
	draw[41] = t.colorScale.high - t.colorScale.low;
	fx.set("Particle.Draw", draw, 44);
	fx.define("Draw.ShaderType", (float)t.shaderType);
	fx.define("ShouldDrawParticleSoft", 0);
	// Particle.Physics: gravity, drift, velocity damping (minimum, spread)
	const float physics[12] = {0, 0, t.gravity, 0, t.drift[0], t.drift[1], t.drift[2], 0,
	                           t.damping.low, t.damping.high - t.damping.low, 0, 0};
	fx.set("Particle.Physics", physics, 12);
	// Particle.Update: (size, rate, damping), xy rotation, z rotation: minimum, spread
	const float update[24] = {
		t.size.low, t.sizeRate.low, t.sizeDamping.low, 0,
		t.size.high - t.size.low, t.sizeRate.high - t.sizeRate.low, t.sizeDamping.high - t.sizeDamping.low, 0,
		t.angleXY.low, t.rateXY.low, t.dampingXY.low, 0,
		t.angleXY.high - t.angleXY.low, t.rateXY.high - t.rateXY.low, t.dampingXY.high - t.dampingXY.low, 0,
		t.angleZ.low, t.rateZ.low, t.dampingZ.low, 0,
		t.angleZ.high - t.angleZ.low, t.rateZ.high - t.rateZ.low, t.dampingZ.high - t.dampingZ.low, 0};
	fx.set("Particle.Update", update, 24);
	// (R10.16) the geometry particles' (a register each: minimums, spreads)
	const bool geometryParticles = t.effect.find("Perpendicular") != std::string::npos;
	if (geometryParticles)
	{
		float g[12 * 4] = {};
		const RandomValue *const rows[5] = {t.startSize3, t.sizeRate3, t.sizeDamping3, t.angle3, t.angularRate3};
		for (int r = 0; r < 5; ++r)
			for (int k = 0; k < 3; ++k)
			{
				g[(r * 2) * 4 + k] = rows[r][k].low;
				g[(r * 2 + 1) * 4 + k] = rows[r][k].high - rows[r][k].low;
			}
		g[10 * 4 + 0] = t.angularDamping.low;
		g[10 * 4 + 1] = t.angularDamping.high - t.angularDamping.low;
		g[11 * 4 + 0] = (float)t.rotationType;
		fx.set("Particle.GeometryUpdate", g, 48);
		static std::set<const Template *> shown;
		if (getenv("GGC_RA3_PARTICLES") && shown.insert(&t).second)
		{
			std::string v;
			char b[32];
			for (int k = 0; k < 48; ++k)
			{
				snprintf(b, sizeof(b), "%s%.3g", k % 4 ? " " : " |", g[k]);
				v += b;
			}
			fprintf(stderr, "[ra3particles] %s: geometry update%s; colour keys %.3f %.3f %.3f %.3f, scale %.2f..%.2f\n", t.name.c_str(),
			        v.c_str(), t.timeKeys[0], t.timeKeys[1], t.timeKeys[2], t.timeKeys[3], t.colorScale.low, t.colorScale.high);
			fflush(stderr);
		}
		fx.define("GeometryUpdate.RotationType", (float)t.rotationType);
	}
	fx.set("Particle.Draw.MiscValues", t.misc, 4);
	fx.setMatrix("World", RA3Render::Mat::identity(), 3);     // (GPUParticleLit turns its normals by it)
	fx.setMatrix("WorldView", viewMat, 4);
	fx.setMatrix("View", viewMat, 3);
	fx.setMatrix("Projection", proj, 4);
	fx.setMatrix("WorldViewProjection", view.viewProj, 4);
	fx.setMatrix("ProjectionInverse", projInverse, 4);
	fx.texture("Particle.Draw.Texture", RA3Render::assetTexture(t.texture));
	if (t.detailTexture)
		fx.texture("Particle.Draw.DetailTexture", RA3Render::assetTexture(t.detailTexture));

	// the particles: 4 corners (5 with the centre), indexed
	static std::vector<Vertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();
	const bool centred = t.geometry == GEOMETRY_CENTERED_QUAD && !geometryParticles;
	// (R10.16) a geometry particle: its two quads (corners 0-3, 4-7)
	const unsigned corners = geometryParticles ? 8 : centred ? 5 : 4;
	vertices.reserve(total * corners);
	indices.reserve(total * (centred || geometryParticles ? 12 : 6));
	for (size_t i = 0; i < count; ++i)
	for (const Particle &p : systems[i]->particles)
	{
		const uint32_t first = (uint32_t)vertices.size();
		for (unsigned c = 0; c < corners; ++c)
		{
			Vertex v;
			memcpy(v.position, p.position, 12);
			v.life = p.life;
			memcpy(v.velocity, p.velocity, 12);
			v.created = p.created;
			v.seed = p.seed;
			v.index = (float)c;
			vertices.push_back(v);
		}
		if (geometryParticles)
		{
			static const uint32_t QUADS[12] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
			for (uint32_t k : QUADS)
				indices.push_back(first + k);
		}
		else if (centred)
		{
			static const uint32_t FAN[12] = {0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4};
			for (uint32_t k : FAN)
				indices.push_back(first + k);
		}
		else
		{
			static const uint32_t QUAD[6] = {0, 1, 2, 0, 2, 3};
			for (uint32_t k : QUAD)
				indices.push_back(first + k);
		}
	}
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT4, offsetof(Vertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT4, offsetof(Vertex, velocity)},
		{"TEXCOORD1", VK8_ATTR_FLOAT2, offsetof(Vertex, seed)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(Vertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
	              (unsigned)indices.size(), 4);
}

} // namespace

const Template *findTemplate(uint32_t instanceId)
{
	if (!instanceId)
		return nullptr;
	auto it = g.templates.find(instanceId);
	if (it != g.templates.end())
		return it->second.get();
	const Sage::Asset *a = TheSageAssetManager ? TheSageAssetManager->find(Sage::hash("FXParticleSystemTemplate"), instanceId) : nullptr;
	std::unique_ptr<Template> t;
	if (a)
	{
		t = readTemplate(*a);
		if (t->renderObject)
			fprintf(stderr, "[ra3particles] %s: render object, rotation %d, start size %.1f..%.1f %.1f..%.1f %.1f..%.1f, rate x %.1f..%.1f, "
			        "gravity %.3f, drift %.2f %.2f %.2f, velocity %d %.3f..%.3f, damping %.3f..%.3f\n",
			        t->name.c_str(), t->rotationType, t->startSize3[0].low, t->startSize3[0].high, t->startSize3[1].low,
			        t->startSize3[1].high, t->startSize3[2].low, t->startSize3[2].high, t->sizeRate3[0].low, t->sizeRate3[0].high,
			        t->gravity, t->drift[0], t->drift[1], t->drift[2], t->velocity, t->velocityValues[0].low,
			        t->velocityValues[0].high, t->damping.low, t->damping.high);
		fprintf(stderr, "[ra3particles] %s: %s, effect %s, %s, lifetime %.0f..%.0f, size %.1f..%.1f, burst %.0f every %.0f%s\n",
		        t->name.c_str(), t->drawn ? "drawn" : "not drawn", t->effect.empty() ? t->unknownEffect.c_str() : t->effect.c_str(),
		        t->texture ? t->texture->instanceName() : "no texture", t->lifetime.low, t->lifetime.high, t->size.low,
		        t->size.high, t->burstCount.mean(), t->burstDelay.mean(), t->oneShot ? ", once" : "");
		fflush(stderr);
	}
	const Template *r = t.get();
	g.templates[instanceId] = std::move(t);
	return r;
}

const Template *findTemplate(const char *name)
{
	return name && *name ? findTemplate(Sage::instanceHash(name)) : nullptr;
}

const char *templateName(const Template *t)
{
	return t ? t->name.c_str() : "-";
}

SystemId create(const Template *t, const RA3Render::Xform &where, float delayFrames, float lifeFrames)
{
	if (!t || !t->drawn || g.systems.size() >= MAX_SYSTEMS)
		return 0;
	std::unique_ptr<System> s(new System);
	s->id = g.nextId++;
	if (!g.nextId)
		g.nextId = 1;
	s->t = t;
	s->where = where;
	s->random = 2654435761u * s->id + 977u;
	s->start = s->nextBurst = std::max(0.0f, s->sample(t->initialDelay)) + std::max(0.0f, delayFrames);
	s->lifeLimit = lifeFrames;
	const SystemId id = s->id;
	// (R10.16) GGC_RA3_PARTICLES=2: every system made, where
	static const bool logMade = getenv("GGC_RA3_PARTICLES") && getenv("GGC_RA3_PARTICLES")[0] == '2';
	if (logMade)
	{
		fprintf(stderr, "[ra3particles] t=%.1f made %s #%u at %.0f %.0f %.0f\n", g.clock, t->name.c_str(), (unsigned)id, where.t[0],
		        where.t[1], where.t[2]);
		fflush(stderr);
	}
	g.systems.push_back(std::move(s));
	return id;
}

void move(SystemId id, const RA3Render::Xform &where)
{
	if (System *s = findSystem(id))
		s->where = where;
}

void stop(SystemId id)
{
	if (System *s = findSystem(id))
		s->stopped = true;
}

bool alive(SystemId id)
{
	return findSystem(id) != nullptr;
}

// --- FXList (Red Alert 3: "Xml" group, tools/sage/layout.py) ------------------------------------
// FXList: NuggetList {count @16, pointer @20} of pointers to nuggets (the hash of the concrete type
// first). Each nugget starts with the conditions of FXNugget (44 bytes); its own fields follow.

namespace
{

std::map<uint32_t, unsigned> s_unknownNuggets;     // type hash -> times met (for the log)

const Sage::Asset *referenced(const Sage::Asset &a, uint32_t slot, const char *type)
{
	if (const Sage::Asset *r = a.reference(slot))
		return r;
	const uint32_t h = u32(a, slot);
	return h && TheSageAssetManager ? TheSageAssetManager->find(Sage::hash(type), h) : nullptr;
}

void particleNugget(const Sage::Asset &a, uint32_t n, const RA3Render::Xform &where)
{
	const Sage::Asset *ta = referenced(a, n + 44, "FXParticleSystemTemplate");
	const Template *t = ta ? findTemplate(ta->instanceId) : nullptr;
	if (!t || !t->drawn)
		return;
	int count = (int)u32(a, n + 48);
	count = count < 1 ? 1 : count > 16 ? 16 : count;
	const float systemLife = f32(a, n + 72) * FRAMES_PER_SECOND;    // Time: seconds
	float offset[3];
	for (int k = 0; k < 3; ++k)
		offset[k] = f32(a, n + 88 + 4 * k);
	const RandomValue radius = randomAt(a, n + 104), height = randomAt(a, n + 116), delay = randomAt(a, n + 128);
	const bool orient = a.data[n + 140] != 0, atGround = a.data[n + 142] != 0;
	static uint32_t random = 12345;
	auto rand01 = []() {
		random = random * 1664525u + 1013904223u;
		return (random >> 8) / 16777216.0f;
	};
	auto sample = [&rand01](const RandomValue &v) { return v.type == DIST_CONSTANT ? v.low : v.low + (v.high - v.low) * rand01(); };
	for (int i = 0; i < count; ++i)
	{
		RA3Render::Xform x = where;
		if (!orient)
		{
			x.q[0] = x.q[1] = x.q[2] = 0;
			x.q[3] = 1;
		}
		float off[3] = {offset[0], offset[1], offset[2]};
		const float r = sample(radius);
		if (r != 0)
		{
			const float angle = 6.2831853f * rand01();
			off[0] += r * cosf(angle);
			off[1] += r * sinf(angle);
		}
		off[2] += sample(height);
		float turned[3];
		RA3Render::qrot(x.q, off, turned);
		for (int k = 0; k < 3; ++k)
			x.t[k] += turned[k];
		if (atGround && TheTerrainRenderObject)
			x.t[2] = TheTerrainRenderObject->getHeightMapHeight(x.t[0], x.t[1], nullptr) + off[2];
		create(t, x, std::max(0.0f, sample(delay)), systemLife);
	}
}

} // namespace

void playFXList(uint32_t fxListId, const RA3Render::Xform &where, int depth)
{
	const Sage::Asset *a = TheSageAssetManager ? TheSageAssetManager->find(Sage::hash("FXList"), fxListId) : nullptr;
	if (!a || !a->data || a->size < 28 || depth > 4)
		return;
	static const uint32_t PARTICLES = Sage::hash("ParticleSystemFXNugget"), SOUND = Sage::hash("SoundFXNugget"),
	                      SHAKE = Sage::hash("ViewShakeFXNugget"), AT_BONE = Sage::hash("FXListAtBonePosFXNugget");
	const uint32_t count = u32(*a, 16), list = follow(*a, 20);
	for (uint32_t i = 0; list && i < count && i < 64; ++i)
	{
		const uint32_t n = follow(*a, list + 4 * i);
		if (!n)
			continue;
		const uint32_t type = u32(*a, n);
		if (type == PARTICLES)
			particleNugget(*a, n, where);
		else if (type == SOUND)
		{
			// the audio event, imported under its own name (Common/SageAudio.h)
			const Sage::Asset *ev = referenced(*a, n + 44, "AudioEvent");
			if (ev && TheAudio)
			{
				AudioEventRTS sound(AsciiString(ev->instanceName()));
				const Coord3D pos = {where.t[0], where.t[1], where.t[2]};
				sound.setPosition(&pos);
				TheAudio->addAudioEvent(&sound);
			}
		}
		else if (type == SHAKE)
		{
			const int shake = (int)u32(*a, n + 44);
			if (TheTacticalView && shake >= View::SHAKE_SUBTLE && shake < View::SHAKE_COUNT)
			{
				const Coord3D pos = {where.t[0], where.t[1], where.t[2]};
				TheTacticalView->shake(&pos, (View::CameraShakeType)shake);
			}
		}
		else if (type == AT_BONE)
		{
			// (at the place itself: the source's bones are not known here)
			if (const Sage::Asset *fx = referenced(*a, n + 44, "FXList"))
				playFXList(fx->instanceId, where, depth + 1);
		}
		else if (s_unknownNuggets[type]++ == 0)
		{
			fprintf(stderr, "[ra3fx] %s: nugget %08X not played (light pulses, scorch marks, decals... not yet)\n",
			        a->instanceName(), type);
			fflush(stderr);
		}
	}
}

namespace
{

/// the engine's RA3FXList nugget plays Red Alert 3 FXLists through this
void playForEngine(UnsignedInt fxListId, const Coord3D *pos, const Matrix3D *mtx, const Object *)
{
	if (!pos)
		return;
	RA3Render::Xform where;
	where.t[0] = pos->x;
	where.t[1] = pos->y;
	where.t[2] = pos->z;
	if (mtx)
	{
		float rows[3][3];
		for (int i = 0; i < 3; ++i)
		{
			float len = 0;
			for (int k = 0; k < 3; ++k)
			{
				rows[i][k] = (*mtx)[k][i];
				len += rows[i][k] * rows[i][k];
			}
			len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
			for (int k = 0; k < 3; ++k)
				rows[i][k] *= len;
		}
		RA3Render::quatFromRows(rows, where.q);
	}
	playFXList(fxListId, where, 0);
}

struct InstallPlayer
{
	InstallPlayer() { TheRA3FXListPlayer = &playForEngine; }
} s_installPlayer;

} // namespace

void render(CameraClass *camera)
{
	if (!camera || !RA3Render::ready())
		return;
	// the particle clock: client time, at most a quarter second a frame
	const DWORD now = RA3Render::clientMilliseconds();
	double dt = g.lastTick ? std::min(0.25, (now - g.lastTick) / 1000.0) : 0.0;
	g.lastTick = now;
	// (R10.16) GGC_RA3_LOGIC_CLOCK=1: the logic's frames instead (pictures of a scenario, each taken a logic frame on,
	// however long taking one takes: a muzzle flash of 8 frames is in 8 of them)
	static const bool logicClock = getenv("GGC_RA3_LOGIC_CLOCK") && getenv("GGC_RA3_LOGIC_CLOCK")[0] == '1';
	if (logicClock && TheGameLogic)
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		dt = g.logicFrameKnown && frame >= g.lastLogicFrame ? (frame - g.lastLogicFrame) / (double)LOGICFRAMES_PER_SECOND : 0.0;
		g.lastLogicFrame = frame;
		g.logicFrameKnown = true;
	}
	g.clock += dt;
	const float clockFrame = (float)(g.clock * FRAMES_PER_SECOND), dtFrames = (float)(dt * FRAMES_PER_SECOND);
	{
		PerfStats::PartScope perf(PerfStats::PART_PARTICLE_UPDATE);	// (R7.8 (4) -perfReport)
		size_t keep = 0;
		for (size_t i = 0; i < g.systems.size(); ++i)
			if (update(*g.systems[i], dtFrames, clockFrame))
				g.systems[keep++] = std::move(g.systems[i]);
		g.systems.resize(keep);
	}
	if (g.systems.empty())
	{
		RA3Render::setPointLights(std::vector<RA3Render::PointLight>());
		return;
	}

	RA3Render::View view;
	RA3TerrainRender::makeView(camera, view);
	view.time = (float)g.clock;
	RA3Render::Mat viewMat, proj;
	RA3TerrainRender::cameraMatrices(camera, viewMat, proj);
	const RA3Render::Mat projInverse = inverse(proj);
	static std::vector<const System *> order;
	order.clear();
	for (const auto &s : g.systems)
		order.push_back(s.get());
	// by sort level; (R7.8 (4)) in a level, a template's systems together (one draw), in the order of their first
	std::stable_sort(order.begin(), order.end(), [](const System *a, const System *b) { return a->t->sortLevel < b->t->sortLevel; });
	{
		std::map<const Template *, size_t> first;
		for (size_t i = 0; i < order.size();)
		{
			size_t end = i;
			while (end < order.size() && order[end]->t->sortLevel == order[i]->t->sortLevel)
				++end;
			if (end - i > 1)
			{
				first.clear();
				for (size_t k = i; k < end; ++k)
					first.insert(std::make_pair(order[k]->t, k));
				std::stable_sort(order.begin() + i, order.begin() + end, [&first](const System *a, const System *b)
				                 { return first[a->t] < first[b->t]; });
			}
			i = end;
		}
	}
	unsigned particles = 0, draws = 0;
	// (R10.19) the light sources: point lights for the models and the ground (the next frame's: they are drawn before the
	// particles), not drawn; GGC_RA3_LIGHTSOURCE=sprite: drawn as their sprites instead (as before, to compare), =off:
	// neither
	static const char *lightMode = getenv("GGC_RA3_LIGHTSOURCE") ? getenv("GGC_RA3_LIGHTSOURCE") : "";
	static const bool lightSprites = _stricmp(lightMode, "sprite") == 0, lightsOff = _stricmp(lightMode, "off") == 0;
	static std::vector<RA3Render::PointLight> lights;
	lights.clear();
	for (size_t i = 0; i < order.size();)
	{
		size_t end = i + 1;
		while (end < order.size() && order[end]->t == order[i]->t)
			++end;
		if (order[i]->t->lightSource && !lightSprites)
		{
			if (!lightsOff)
				for (size_t k = i; k < end; ++k)
					addLights(*order[k], clockFrame, lights);
			i = end;
			continue;
		}
		if (order[i]->t->drawable)
		{
			// (V3) model particles: at most 400 a frame
			unsigned budget = 400;
			for (size_t k = i; k < end && budget > 0; ++k)
			{
				const unsigned n = drawDrawables(*order[k], clockFrame, view, budget);
				budget -= n;
				particles += n;
			}
			++draws;
			i = end;
			continue;
		}
		drawSystems(&order[i], end - i, view, viewMat, proj, projInverse);
		++draws;
		for (size_t k = i; k < end; ++k)
			particles += (unsigned)order[k]->particles.size();
		i = end;
	}
	RA3Render::setPointLights(lights);
	// GGC_RA3_PARTICLES=1: the systems, every 2 seconds
	static const bool logSystems = getenv("GGC_RA3_PARTICLES") && getenv("GGC_RA3_PARTICLES")[0] == '1';
	static double lastLog = 0;
	if (logSystems && g.clock - lastLog >= 2)
	{
		lastLog = g.clock;
		for (const System *s : order)
		{
			const Particle *p = s->particles.empty() ? nullptr : &s->particles.back();
			fprintf(stderr, "[ra3particles] t=%.1f %s #%u: %u particles, age %.0f, bursts %u%s, at %.0f %.0f %.0f; newest at %.0f %.0f %.0f v %.2f %.2f %.2f\n",
			        g.clock, s->t->name.c_str(), (unsigned)s->id, (unsigned)s->particles.size(), s->age, s->bursts,
			        s->stopped ? " (stopped)" : "", s->where.t[0], s->where.t[1], s->where.t[2], p ? p->position[0] : 0,
			        p ? p->position[1] : 0, p ? p->position[2] : 0, p ? p->velocity[0] : 0, p ? p->velocity[1] : 0,
			        p ? p->velocity[2] : 0);
		}
		fflush(stderr);
	}
	if (g.drawnLogged < 3 && particles)
	{
		++g.drawnLogged;
		fprintf(stderr, "[ra3particles] %u systems, %u particles drawn (%u draws)\n", (unsigned)order.size(), particles, draws);
		fflush(stderr);
	}
}

void reset()
{
	// (the templates stay: the draw modules' states keep pointers to them)
	g.systems.clear();
	g.drawnLogged = 0;
}

} // namespace RA3Particles
