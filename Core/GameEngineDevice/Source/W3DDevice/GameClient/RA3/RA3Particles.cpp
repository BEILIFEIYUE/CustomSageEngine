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
#include "Common/DisabledTypes.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/ModelState.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/PerfStats.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/GameClient.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/CameraShakeSystem.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "W3DDevice/GameClient/RA3/RA3WaterRender.h"

#include "gfxprogram.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <queue>
#include <string>
#include <vector>

namespace RA3Particles
{

namespace
{

const float FRAMES_PER_SECOND = 30.0f;     // particle time (CommonParticle.fxh CLIENT_FRAMES_PER_SECOND)

/// (V4, step 2) the wave particles' clock (their pool: emitted, moved, split, deleted; RenderWaveParticles): the sea's
/// (RA3Render::waterTime, 1x) times GGC_RA3_WAVE_TIME_RATE, default 2 -- the shaders' Time, as the GPU particles' (IDA
/// round 7, 7.2: the pool's creation times are on the shaders' Time). Measured on test3 (the power plant landing on the
/// water, f208-420: the share of white pixels around it): the original's foam is gone 30 frames after the splash, ours
/// at 1x stayed 2-3 times as long; at 2x it goes as the original's. The sea's own waves stay at 1x (IDA round 8, 8.1)
float waveTime()
{
	static float rate = -1;
	if (rate < 0)
	{
		const char *e = getenv("GGC_RA3_WAVE_TIME_RATE");
		rate = e && atof(e) > 0 ? (float)atof(e) : 2.0f;
	}
	return RA3Render::waterTime() * rate;
}

const size_t MAX_PARTICLES_PER_SYSTEM = 4096;
const size_t MAX_SYSTEMS = 2048;

// FXParticleSystemTemplate ("Xml" group, tools/sage/layout.py): offsets inside the instance
enum TemplateOffset
{
	T_PRIORITY = 4, T_SHADER = 8, T_TYPE = 12, T_TEXTURE = 16, T_DRAWABLE = 20, T_SLAVE_SYSTEM = 24,
	T_PER_PARTICLE_ATTACHED = 28, T_SYSTEM_LIFETIME = 32, T_SORT_LEVEL = 36, T_EMITTER_SOUND = 40, T_SLAVE_POS_OFFSET = 44,
	T_LIFETIME = 56, T_SIZE = 68, T_START_SIZE_RATE = 80, T_BURST_DELAY = 92, T_BURST_COUNT = 104,
	T_INITIAL_DELAY = 116, T_ALPHAS = 128, T_COLORS = 132, T_WIND = 136, T_PHYSICS = 140, T_DRAW = 144,
	T_VOLUME = 148, T_VELOCITY = 152, T_EVENT = 156, T_UPDATE = 164,
	T_IS_ONE_SHOT = 168, T_IS_GROUND_ALIGNED = 169, T_IS_EMIT_ABOVE_GROUND_ONLY = 170,
	T_IS_UP_TOWARDS_EMITTER = 171, T_USE_MAX_HEIGHT = 172,
	T_SIZE_BYTES = 176
};
enum ParticleType { TYPE_PARTICLE = 1, TYPE_DRAWABLE = 2, TYPE_STREAK = 3, TYPE_GPU_PARTICLE = 5, TYPE_SWARM = 7, TYPE_TRAIL = 8,
                    TYPE_WAVE_PARTICLE = 9 };
enum ShaderType { SHADER_ADDITIVE = 1, SHADER_ADDITIVE_ALPHA_TEST, SHADER_ALPHA, SHADER_ALPHA_TEST, SHADER_MULTIPLY,
                  SHADER_ADDITIVE_NO_DEPTH_TEST, SHADER_ALPHA_NO_DEPTH_TEST, SHADER_W3D_ALPHA };
enum Distribution { DIST_CONSTANT, DIST_UNIFORM, DIST_GAUSSIAN, DIST_TRIANGULAR, DIST_LOW_BIAS, DIST_HIGH_BIAS };
enum Geometry { GEOMETRY_SIMPLE_QUAD = 1, GEOMETRY_CENTERED_QUAD, GEOMETRY_TWO_CONCENTRIC_QUADS, GEOMETRY_TWO_QUADS };
enum Volume { VOLUME_POINT, VOLUME_SPHERE, VOLUME_BOX, VOLUME_CYLINDER, VOLUME_LINE, VOLUME_SPLINE, VOLUME_TERRAIN_FIRE };
enum Velocity { VELOCITY_NONE, VELOCITY_ORTHO, VELOCITY_SPHERE, VELOCITY_HEMISPHERE, VELOCITY_CYLINDER, VELOCITY_OUTWARD };

/// effects that draw GPU particles (converted and packed), by the hash of "<name>.fx"
const char *const GPU_EFFECTS[] = {"GpuParticle", "GpuParticleDistort", "GPUParticleLit", "GPUParticleLitAccumLight",
                                   "GpuParticleXY", "GpuParticlePerpendicularBottom", "GpuParticlePerpendicularCenter",
                                   "GPUParticleOceanDisplacement", "GPUParticleDistortion",
                                   "GpuParticleUnderwater", "GPUParticleNormalMap"};
/// (V3) where a template's particles are drawn: the scene; the sea's displacement (OceanDisplacement.scrapeh: renderbin
/// OceanDisplacement -- GPUParticleOceanDisplacement's particles, the wave particles); the distortion
/// (PostFX_Distortion.scrapeh: renderbin Distorter -- GPUParticleDistortion's)
enum Bin { BIN_SCENE, BIN_DISPLACEMENT, BIN_DISTORTION };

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
	// (2026-10-29, test4) Colors UseHouseColor (+24), HouseColorSaturation (+0): the colours times the maker's player colour
	// with its saturation scaled by that
	bool useHouseColor = false;
	float houseSaturation = 1;
	float timeKeys[4] = {0, 1, 1, 1};
	float speedMultiplier = 1;
	bool softParticles = true;      // (soft particles) FXParticleDrawGpu EnableSoftParticles (+57; the schema's default true)
	RandomValue colorScale;
	float misc[4] = {1, 1, 1, 1};
	int geometry = GEOMETRY_SIMPLE_QUAD;
	std::string effect = "GpuParticle";
	std::string unknownEffect;      // an effect not converted (for the log)
	// (R10.19) Draw LightSource (FXParticleDrawLightSource: the "...Light" systems of the muzzle flashes, explosions,
	// burning wrecks): each particle is a point light, its colour and size, full out to MaximumIntensityRadiusRatio of
	// it; nothing of it is drawn
	bool lightSource = false;
	bool aboveGroundOnly = false;   // (V4, step 3) IsEmitAboveGroundOnly: nothing emitted over water
	float lightRatio = 0;
	// (R10.16) Particle.Update RenderObject (FXParticleUpdateRenderObject): the geometry particles' (two quads lying along
	// the velocity: GpuParticlePerpendicularBottom/Center) size in three directions, turning, rotation
	bool renderObject = false;
	// (V3 of the comparison with the original) Type DRAWABLE: each particle is this W3DContainer (Drawable, its id)
	uint32_t drawable = 0;
	int type = TYPE_PARTICLE;
	// (2026-10-28, the user: the Allied refinery put down on land, an obvious white mist) a PARTICLE template without a Draw
	// module (<Draw/>: the build-up's "...SparksSeed" systems, ParticleTexture FXWaterFall) is not drawn: its particles
	// only carry their PerParticleAttachedSystem (the sparks). Drawn as sprites before: a big white mist round every
	// Allied building put down
	bool invisible = false;
	// (2026-10-28) PerParticleAttachedSystem: each particle carries a system of this template (made with the particle, going
	// with it, stopped when it dies: attachSystems); its instance id, the template looked for once
	uint32_t attachedId = 0;
	mutable const Template *attached = nullptr;
	mutable bool attachedLooked = false;
	// (V3) Draw Trail (FXParticleDrawTrail: the TRAIL and STREAK systems -- the jets' trails, sparks, tracers): each particle
	// draws a ribbon through where it was over its last TrailLife frames (Trail.fx: the world positions, colours and texture
	// coordinates are made here)
	bool trail = false;
	float trailLife = 30, trailTile[2] = {1, 1}, trailScroll[2] = {0, 0};
	// (IDA round 7, 7.9) Draw Lightning (the STREAK systems of the Tesla bolts): a bolt from StartPoint to EndPoint (the
	// system's place to its target, when an FXList's UseTarget made it) through as many points as it has particles,
	// waved by two RandomSets {StartAmplitude, EndAmplitudeChange, StartFrequency, EndFrequencyChange, StartPhase,
	// EndPhaseChange}
	bool lightning = false;
	float lightningStart[3] = {0, 0, 0}, lightningEnd[3] = {0, 0, 0};
	RandomValue lightningSets[2][6];
	int rawShader = SHADER_ADDITIVE;    // (the data's Shader, before shaderType folds the no-depth-test ones)
	// (IDA round 7, 7.8) Draw Swarm (the SWARM systems: the Japanese nanites, the Tsunami tank's nano armor): each step a
	// particle's velocity is pulled towards the system's place (AttractStrength), then moves it; drawn with SwarmParticle.fx
	// (a quad of 1 stretched along its velocity by SpeedStretchAmount, faded by its speed from OpaqueSpeed to
	// TransparentSpeed; EnvironmentTexture)
	bool swarm = false;
	float swarmOpaqueSpeed = 0, swarmTransparentSpeed = 100, swarmStretch = 1, swarmAttract = 0;
	const Sage::Asset *swarmEnvironment = nullptr;
	bool attachToBone = false;      // Physics ParticlesAttachToBone: the particles move with the emitter (its bone)
	int bin = BIN_SCENE;
	// (V3) WAVE_PARTICLE: each particle a wavefront on the sea (FXParticleEmissionVelocityWavefront: Velocity, Amplitude,
	// InitialRadius; Shape CIRCLE / LINE)
	bool wave = false;
	int waveShape = 1;              // 1 CIRCLE, 2 LINE
	RandomValue waveSpeed, waveAmplitude, waveRadius, waveLineWidth, waveLineAngle;
	int rotationType = 1;           // FXParticleSystem_RotationType: 1 ROTATION_OFF, 2 ROTATE_AROUND_VELOCITY ...
	RandomValue angle3[3], angularRate3[3], angularDamping, startSize3[3], sizeRate3[3], sizeDamping3[3];
	// Top-level FXParticleSystemTemplate attributes
	int priority = 0;
	uint32_t slaveId = 0;
	float slaveOffset[3] = {0, 0, 0};
	mutable const Template *slave = nullptr;
	mutable bool slaveLooked = false;
	const Sage::Asset *emitterSound = nullptr;
	bool upTowardsEmitter = false;
	bool useMaxHeight = false;
	// Particle.Wind (FXParticleWind)
	int windMotion = 1;             // 1 NOT_USED, 2 PING_PONG, 3 CIRCULAR
	float windStrength = 0, windFullDist = 0, windZeroDist = 0;
	float windChangeMin = 0, windChangeMax = 0, windStartMin = 0, windStartMax = 0, windEndMin = 0, windEndMax = 0;
	float windTurbAmp = 0, windTurbFreq = 0;
	// Particle.Physics
	bool hasPhysics = false;
	float gravity = 0;
	RandomValue damping;
	float drift[3] = {0, 0, 0};
	bool swirly = false;
	bool swarmPhysics = false;
	// Particle.Draw extra fields
	bool sortParticles = false;
	float sinkRate = 0;
	bool multiRenderObjects = false;
	bool sinkOnTerrainCollision = false;
	std::vector<uint32_t> objectSetDrawables;
	// Particle.Update
	RandomValue startSizeRate;
	RandomValue sizeRate, sizeDamping, angleZ, rateZ, dampingZ, angleXY, rateXY, dampingXY;
	// emission
	int volume = VOLUME_POINT;
	bool hollow = false;
	float volumeValues[7] = {};     // sphere: radius; box: half size; cylinder: radius, length, offset; line/spline: start, end
	float cylinderRadiusRate = 0;
	float terrainFireChance = 1.0f;
	RandomValue terrainFireOffset[3];
	int velocity = VELOCITY_NONE;
	RandomValue velocityValues[3];
	// Particle.Event (FXParticleEventLife / FXParticleEventCollision)
	struct ParticleEvent
	{
		enum EventType { EVENT_LIFE, EVENT_COLLISION } type = EVENT_LIFE;
		uint32_t fxListId = 0;
		bool perParticle = false;
		bool killAfter = false;
		bool orientToTerrain = false;
		RandomValue param;          // EventTime (frames) for Life; HeightOffset for Collision
	};
	std::vector<ParticleEvent> events;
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
	float sizeBonus = 0;            // emitter StartSizeRate bonus at birth (0x006C12A0)
	SystemId attached = 0;          // (2026-10-28) its PerParticleAttachedSystem's system (attachSystems)
	uint8_t eventFiredMask = 0;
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
	bool paused = false;            // (2026-10-28) not emitting for now (its drawable hidden or in the fog: pause)
	uint32_t random = 1;
	std::vector<Particle> particles;
	std::vector<std::pair<float, RA3Render::Xform>> history;   // (V3) an attached trail's places, by particle clock frame
	bool aimed = false;             // (IDA round 7, 7.9) made by an FXList's UseTarget nugget at a target
	float house[3] = {1, 1, 1};     // (test4) its colours' factor: a UseHouseColor template's, the maker's player colour
	bool houseScale = false;        // (IDA round 9, 9.6) a UseHouseColor system that took a colour: its ColorScale is 1
	float target[3] = {0, 0, 0};
	float bolt[2][6] = {};          // (a Lightning system's waves: amplitude, frequency, phase at its start and its end)
	float swarmSteps = 0;           // (a Swarm system's particles: the part of a step not yet taken)
	SystemId slave = 0;             // SlaveSystem companion system
	uint8_t sysEventFiredMask = 0;  // non-PerParticle event fired mask
	float cylinderRadius = 0;       // evolving FXParticleEmissionVolumeCylinder radius (Radius + RadiusRate * age)
	int windMotion = 1;
	float windAngle = 0, windStart = 0, windEnd = 0, windRate = 0, windSteps = 0;
	bool windForward = true;
	float startSizeBonus = 0;       // accumulated StartSizeRate bonus (capped at 500.0f, 0x006C12A0)
	float lastAt[3] = {0, 0, 0};    // (2026-10-29) where it was at the last update (the bursts since are spread from there)
	bool fresh = true;              // (2026-10-29) not updated yet: made since the last frame (its first update ages it 0)
	float rand01()
	{
		random = random * 1664525u + 1013904223u;
		return (random >> 8) / 16777216.0f;
	}
	float sample(const RandomValue &v)
	{
		if (v.type == DIST_CONSTANT)
			return v.low;
		// Retail 0x00600B10 (Rand_rangeReal): when low >= high (e.g. Bullfrog ManCannon SovietZuckovManCannon6
		// StartSizeRate Low="100" High="-0.5"), returns high (-0.5) immediately without interpolating 100 -> -0.5!
		static const bool manCannonOld = getenv("GGC_RA3_MANCANNON_FX_BONE_OLD") && getenv("GGC_RA3_MANCANNON_FX_BONE_OLD")[0] == '1';
		if (!manCannonOld && v.low >= v.high)
			return v.high;
		const float u = rand01();
		float f = u;
		switch (v.type)
		{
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
	double gpuClock = 0;            // (IDA round 7, 7.5) seconds of the GPU particles' time (gpuParticleRate)
	DWORD lastTick = 0;
	UnsignedInt lastLogicFrame = 0;
	bool logicFrameKnown = false;
	bool logged = false;
	unsigned drawnLogged = 0;
	// (V3) the wavefronts going out on the sea (WAVE_PARTICLE systems' particles), in the effects' time
	struct Wavefront
	{
		float center[2];
		float radius0, speed, amplitude, created, phase;
	};
	std::vector<Wavefront> wavefronts;     // (GGC_RA3_WAVE_RINGS=1: the rings drawn before IDA round 7)
	// (IDA round 7, 7.2) Red Alert 3's wave particles: points that stand still where they were made (the shader moves
	// them: start + velocity x age), each for an arc of its wavefront (angle; 0: a LINE's); split in three when that arc
	// is 13 long, gone when a third of the amplitude would be below 0.1; at a slope of the shore reflected
	struct WavePoint
	{
		float start[2];
		float velocity[2];
		float amplitude;            // 0: free
		float created;              // the effects' time (seconds)
		float angle;
	};
	std::vector<WavePoint> wavePoints;
	std::vector<uint32_t> waveFree;
	typedef std::pair<float, uint32_t> WaveEvent;      // (when, which point)
	typedef std::priority_queue<WaveEvent, std::vector<WaveEvent>, std::greater<WaveEvent>> WaveEvents;
	WaveEvents waveSplits, waveEnds, waveShores;
	// (V3) the distortion's copy of the scene and its offsets (made at the view's size)
	unsigned long long distortScene = 0, distortOffsets = 0;
	unsigned distortWidth = 0, distortHeight = 0;
	// AssetTypeFXList.xsd: CullTracking timestamps per FXList instanceId, AttachedModelFXNugget client attachments, and Laser/RayEffect client beams
	std::map<uint32_t, std::deque<double>> fxCullTimes;
	struct AttachedModel
	{
		DrawableID drawableId = INVALID_DRAWABLE_ID;
		const RA3Render::Model *model = nullptr;
		float localPos[3] = {0, 0, 0};
		float localQuat[4] = {0, 0, 0, 1};
		RA3Render::Xform worldWhere;
		double expireClock = 0;
		unsigned teamRGB = 0;
	};
	std::vector<AttachedModel> attachedModels;
	struct FxBeam
	{
		float start[3] = {0, 0, 0};
		float end[3] = {0, 0, 0};
		double startClock = 0;
		double expireClock = 0;
		float width = 4.0f;
		float color[4] = {1.0f, 0.6f, 0.3f, 1.0f};
	};
	std::vector<FxBeam> fxBeams;
	struct PendingEventFX
	{
		uint32_t fxListId = 0;
		RA3Render::Xform where;
		int houseRGB = -1;
	};
	std::vector<PendingEventFX> pendingEventFX;
	UnsignedInt totalFxListsPlayed = 0;
	UnsignedInt totalSystemsCreated = 0;
	UnsignedInt totalParticlesEmitted = 0;
};
State g;

/// (IDA round 7, 7.5) Red Alert 3's GPU particles age by the effects' Time: their creation frame and their expiry are
/// Time x 30 (GpuParticle.fx; the expiry heap 0x6C1770, 0xCDBC5C = 30 x 0.001 of the same sync clock as Time). Its CPU
/// particles go a frame a step. So the GPU_PARTICLE systems go by a clock as many times faster than the particle clock as
/// the effects' Time is (2): their particles' ages, and (not known from the code: the videos' building smoke, too long,
/// too dense) their bursts and lifetimes. GGC_RA3_GPU_PARTICLE_RATE=<n>: that many times. (IDA round 8: Time itself is
/// 1x, RA3Render::effectTimeRate.) (2026-10-29, test4, the same run at 2 and at 1: at 1 the V4's explosion goes as the
/// original's frame for frame after its impact (fireball +14, smoke +27, gone +40), the bear's roar shows at f2085 and
/// fades by f2088 as there, the Iron Curtain's hits stay as long; at 2 all of them are over in half the time. So 1 by
/// default; GGC_RA3_GPU_PARTICLE_RATE=2: as before)
float gpuParticleRate()
{
	static float rate = -1;
	if (rate < 0)
	{
		const char *e = getenv("GGC_RA3_GPU_PARTICLE_RATE");
		rate = e && atof(e) > 0 ? (float)atof(e) : 1.0f;
	}
	return rate;
}

bool onGpuClock(const Template &t)
{
	return t.type == TYPE_GPU_PARTICLE;
}

/// the particle clock a system's particles age on: seconds, frames
double clockOf(const Template &t)
{
	return onGpuClock(t) ? g.gpuClock : g.clock;
}

float frameOf(const Template &t)
{
	return ((float)clockOf(t)) * FRAMES_PER_SECOND;
}

void emitWaveCircle(const float center[3], float radius, float amplitude, float speed, float now);
void emitWaveLine(const float center[3], const float q[4], float width, float lineAngle, float amplitude, float speed, float now);
void updateWavePoints(float now);
float dampedIntegral(float damping, float age);
const Sage::Asset *referenced(const Sage::Asset &a, uint32_t slot, const char *type);
const Sage::Asset *referencedAudio(const Sage::Asset &a, uint32_t slot);
std::string stringAt(const Sage::Asset &a, uint32_t slot);
void mtxToQuat(const Matrix3D &mtx, float outQ[4]);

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
		// FXParticleColor (0x006B8760): HouseColorSaturation, Color {count, pointer} of RGBColorKeyframe (20 bytes),
		// ColorScale, UseHouseColor. SAGE zero-initializes 8 slots (Frame 1..8 -> index 0..7) so an omitted Frame="1"
		// starts at {time 0, rgb 0,0,0}, and trailing unused slots after time >= 1.0 stay unreached.
		t.houseSaturation = f32(a, c);
		t.useHouseColor = (u32(a, c + 24) & 0xFFu) != 0;
		const uint32_t n = u32(a, c + 4), arr = follow(a, c + 8);
		Key slots[8] = {};
		bool used[8] = {};
		bool anySlot = false;
		for (uint32_t i = 0; arr && i < n && i < 16; ++i)
		{
			const uint32_t k = arr + i * 20;
			const uint32_t frame = u32(a, k + 4);
			if (frame >= 1 && frame <= 8)
			{
				Key &dst = slots[frame - 1];
				dst.time = std::max(0.0f, f32(a, k));
				dst.value[0] = std::max(0.0f, f32(a, k + 8));
				dst.value[1] = std::max(0.0f, f32(a, k + 12));
				dst.value[2] = std::max(0.0f, f32(a, k + 16));
				used[frame - 1] = true;
				anySlot = true;
			}
		}
		if (anySlot)
		{
			colors.push_back(slots[0]);
			for (int i = 1; i < 8; ++i)
			{
				if (!used[i])
					continue;
				if (colors.back().time >= 1.0f - 1e-5f || slots[i].time + 1e-5f < colors.back().time)
					break;
				colors.push_back(slots[i]);
			}
		}
		// (ColorScale is optional: all zero when the template has none, then the colours stay)
		const RandomValue scale = randomAt(a, c + 12);
		if (scale.low != 0 || scale.high != 0)
			t.colorScale = scale;
	}
	if (const uint32_t al = follow(a, T_ALPHAS))
	{
		// FXParticleAlpha (0x006B85F0): Alpha {count, pointer} of RandomAlphaKeyframe (20 bytes: type, low, high, age, frame).
		// 8 zero-initialized slots (Frame 1..8 -> index 0..7), so an omitted Frame="1" starts at {time 0, alpha 0}.
		const uint32_t n = u32(a, al), arr = follow(a, al + 4);
		Key slots[8] = {};
		bool used[8] = {};
		bool anySlot = false;
		for (uint32_t i = 0; arr && i < n && i < 16; ++i)
		{
			const uint32_t k = arr + i * 20;
			const uint32_t frame = u32(a, k + 16);
			if (frame >= 1 && frame <= 8)
			{
				RandomValue r;
				r.type = (int)u32(a, k);
				r.low = f32(a, k + 4);
				r.high = f32(a, k + 8);
				Key &dst = slots[frame - 1];
				dst.time = std::max(0.0f, f32(a, k + 12));
				dst.value[3] = std::max(0.0f, r.mean());
				used[frame - 1] = true;
				anySlot = true;
			}
		}
		if (anySlot)
		{
			alphas.push_back(slots[0]);
			for (int i = 1; i < 8; ++i)
			{
				if (!used[i])
					continue;
				if (alphas.back().time >= 1.0f - 1e-5f || slots[i].time + 1e-5f < alphas.back().time)
					break;
				alphas.push_back(slots[i]);
			}
		}
	}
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
	std::vector<float> allTimes;
	for (const Key &k : colors)
		allTimes.push_back(k.time);
	for (const Key &k : alphas)
		allTimes.push_back(k.time);
	std::sort(allTimes.begin(), allTimes.end());
	allTimes.erase(std::unique(allTimes.begin(), allTimes.end(), [](float x, float y) { return fabsf(x - y) < 1e-4f; }),
	               allTimes.end());
	if (allTimes.empty())
		allTimes.push_back(0.0f);
	auto evalRgba = [&](float time, float out[4]) {
		for (int c = 0; c < 3; ++c)
			out[c] = at(colors, time, c, 1.0f);
		out[3] = at(alphas, time, 3, 1.0f);
	};
	std::vector<float> times = allTimes;
	if (times.size() > 4)
	{
		// Keep the first (start / fade-in) and last (end / fade-out) time keys, and pick the two interior keys
		// that minimize the piecewise-linear RGBA approximation error across all merged keys.
		const size_t m = allTimes.size();
		std::vector<std::array<float, 4>> exact(m);
		for (size_t k = 0; k < m; ++k)
			evalRgba(allTimes[k], exact[k].data());
		size_t bestI = 1, bestJ = m - 2;
		float bestErr = 1e30f;
		for (size_t i = 1; i + 1 < m - 1; ++i)
			for (size_t j = i + 1; j < m - 1; ++j)
			{
				const float cand[4] = {allTimes[0], allTimes[i], allTimes[j], allTimes[m - 1]};
				const float *cv[4] = {exact[0].data(), exact[i].data(), exact[j].data(), exact[m - 1].data()};
				float err = 0.0f;
				for (size_t k = 1; k + 1 < m; ++k)
				{
					const float tk = allTimes[k];
					const int seg = tk <= cand[1] ? 0 : tk <= cand[2] ? 1 : 2;
					const float span = cand[seg + 1] - cand[seg];
					const float u = span > 1e-6f ? (tk - cand[seg]) / span : 1.0f;
					for (int c = 0; c < 4; ++c)
					{
						const float approx = cv[seg][c] + (cv[seg + 1][c] - cv[seg][c]) * u;
						err = std::max(err, fabsf(approx - exact[k][c]));
					}
				}
				if (err < bestErr)
				{
					bestErr = err;
					bestI = i;
					bestJ = j;
				}
			}
		times = {allTimes[0], allTimes[bestI], allTimes[bestJ], allTimes[m - 1]};
	}
	float value[4][4];
	for (size_t i = 0; i < times.size(); ++i)
		evalRgba(times[i], value[i]);
	// segment s runs from key s to key s+1; past the last key the colour stays. Keep RGB >= 5e-4f across [tLo, tHi]
	// (including +/-2% FMA/rcp age overshoot) so GpuParticle*.fx's Pow(tex.rgb * color.rgb, 2.2) never receives < 0 -> NaN.
	for (int s = 0; s < 3; ++s)
	{
		const size_t k0 = (size_t)s < times.size() ? (size_t)s : times.size() - 1;
		const size_t k1 = k0 + 1 < times.size() ? k0 + 1 : k0;
		const float span = times[k1] - times[k0];
		const float tLo = s == 0 ? std::min(times[k0], -0.02f) : times[k0];
		const float tHi = (s == 2 || k1 + 1 >= times.size()) ? std::max(times[k1], 1.02f) : times[k1];
		for (int c = 0; c < 4; ++c)
		{
			const float slope = span > 1e-6f ? (value[k1][c] - value[k0][c]) / span : 0.0f;
			float offset = value[k0][c] - slope * times[k0];
			if (c < 3)
			{
				const float end0 = slope * tLo + offset;
				const float end1 = slope * tHi + offset;
				const float minEnd = std::min(end0, end1);
				if (minEnd < 5e-4f)
					offset += 5e-4f - minEnd;
			}
			t.colorFunctions[s * 2][c] = slope;
			t.colorFunctions[s * 2 + 1][c] = offset;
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
	t->priority = (int)u32(a, T_PRIORITY);
	const int shader = (int)u32(a, T_SHADER);
	t->rawShader = shader;
	t->shaderType = shader == SHADER_ADDITIVE_NO_DEPTH_TEST ? SHADER_ADDITIVE
	              : shader == SHADER_ALPHA_NO_DEPTH_TEST || shader == SHADER_W3D_ALPHA ? SHADER_ALPHA
	              : shader >= SHADER_ADDITIVE && shader <= SHADER_MULTIPLY ? shader : SHADER_ADDITIVE;
	t->noDepthTest = shader == SHADER_ADDITIVE_NO_DEPTH_TEST || shader == SHADER_ALPHA_NO_DEPTH_TEST;
	const int type = (int)u32(a, T_TYPE);
	t->texture = a.reference(T_TEXTURE);
	t->slaveId = u32(a, T_SLAVE_SYSTEM);
	for (int k = 0; k < 3; ++k)
		t->slaveOffset[k] = f32(a, T_SLAVE_POS_OFFSET + 4 * k);
	if (const uint32_t ep = follow(a, T_EMITTER_SOUND))
		t->emitterSound = referencedAudio(a, ep);
	t->systemLifetime = (float)u32(a, T_SYSTEM_LIFETIME);
	t->sortLevel = (int)u32(a, T_SORT_LEVEL);
	t->lifetime = randomAt(a, T_LIFETIME);
	t->size = randomAt(a, T_SIZE);
	const RandomValue startSizeRate = randomAt(a, T_START_SIZE_RATE);
	t->burstDelay = randomAt(a, T_BURST_DELAY);
	t->burstCount = randomAt(a, T_BURST_COUNT);
	t->initialDelay = randomAt(a, T_INITIAL_DELAY);
	t->oneShot = a.data[T_IS_ONE_SHOT] != 0;
	t->aboveGroundOnly = a.data[T_IS_EMIT_ABOVE_GROUND_ONLY] != 0;
	t->upTowardsEmitter = a.data[T_IS_UP_TOWARDS_EMITTER] != 0;
	t->useMaxHeight = a.data[T_USE_MAX_HEIGHT] != 0;
	t->damping.low = t->damping.high = 1;
	t->sizeDamping.low = t->sizeDamping.high = 1;
	t->dampingZ.low = t->dampingZ.high = 1;
	t->dampingXY.low = t->dampingXY.high = 1;
	t->colorScale.low = t->colorScale.high = 1;
	colorKeys(a, *t);

	if (const uint32_t w = follow(a, T_WIND))
	{
		// FXParticleWind: Motion (+0: 1 NOT_USED, 2 PING_PONG, 3 CIRCULAR), Strength (+4), FullStrengthDist (+8),
		// ZeroStrengthDist (+12), AngleChangeMin/Max (+16..20), PingPongStartAngleMin/Max (+24..28),
		// PingPongEndAngleMin/Max (+32..36), TurbulenceAmplitude (+40), TurbulenceFrequency (+44)
		const int wm = (int)u32(a, w);
		t->windMotion = (wm >= 1 && wm <= 3) ? wm : 1;
		t->windStrength = f32(a, w + 4);
		t->windFullDist = f32(a, w + 8);
		t->windZeroDist = f32(a, w + 12);
		t->windChangeMin = f32(a, w + 16);
		t->windChangeMax = f32(a, w + 20);
		t->windStartMin = f32(a, w + 24);
		t->windStartMax = f32(a, w + 28);
		t->windEndMin = f32(a, w + 32);
		t->windEndMax = f32(a, w + 36);
		t->windTurbAmp = f32(a, w + 40);
		t->windTurbFreq = f32(a, w + 44);
	}

	// polymorphic modules: the hash of the concrete type first
	if (const uint32_t p = follow(a, T_PHYSICS))
	{
		if (u32(a, p) == Sage::hash("FXParticleDefaultPhysics"))
		{
			t->hasPhysics = true;
			t->gravity = f32(a, p + 4);
			t->damping = randomAt(a, p + 8);
			for (int k = 0; k < 3; ++k)
				t->drift[k] = f32(a, p + 20 + 4 * k);
			t->swirly = p + 33 <= a.size && a.data[p + 32] != 0;
			t->attachToBone = p + 34 <= a.size && a.data[p + 33] != 0;
		}
		else if (u32(a, p) == Sage::hash("FXParticleSwarmPhysics"))
		{
			t->hasPhysics = true;
			t->swarmPhysics = true;
			t->swarmAttract = f32(a, p + 4);
		}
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
	t->startSizeRate = startSizeRate;
	static const bool particleParityOld = getenv("GGC_RA3_PARTICLE_PARITY_OLD") && getenv("GGC_RA3_PARTICLE_PARITY_OLD")[0] == '1';
	// Legacy behaviour (GGC_RA3_PARTICLE_PARITY_OLD=1): fold StartSizeRate onto per-frame Update.SizeRate.
	// Retail 0x006C12A0: StartSizeRate (+80) increments the emitter's initial-size bonus per emitted particle (capped at 500.0f).
	if (particleParityOld && (startSizeRate.low != 0.0f || startSizeRate.high != 0.0f))
	{
		if (t->sizeRate.low == 0.0f && t->sizeRate.high == 0.0f)
			t->sizeRate = startSizeRate;
		else
		{
			if (t->sizeRate.type == DIST_CONSTANT && startSizeRate.type != DIST_CONSTANT)
			{
				t->sizeRate.high = t->sizeRate.low;
				t->sizeRate.type = startSizeRate.type;
			}
			t->sizeRate.low += startSizeRate.low;
			t->sizeRate.high += (startSizeRate.type == DIST_CONSTANT ? startSizeRate.low : startSizeRate.high);
		}
	}
	bool gpuDraw = false;
	if (const uint32_t d = follow(a, T_DRAW))
	{
		const uint32_t dh = u32(a, d);
		if (dh == Sage::hash("FXParticleDrawTrail") || dh == Sage::hash("FXParticleDrawStreak"))
		{
			// TrailLife (frames), UTile, VTile, UScrollRate, VScrollRate
			t->trail = true;
			const int life = (int)u32(a, d + 4);
			t->trailLife = life > 0 ? (float)life : 1.0f;
			for (int k = 0; k < 2; ++k)
			{
				t->trailTile[k] = f32(a, d + 8 + 4 * k);
				t->trailScroll[k] = f32(a, d + 16 + 4 * k);
			}
		}
		if (dh == Sage::hash("FXParticleDrawRenderObject"))
		{
			// SinkRate (+4), ObjectSet {count @8, ptr @12} of 16-byte {RenderGroup string @0, NumObjects @8, Percent @12},
			// MultiRenderObjects (+16), SinkOnTerrainCollision (+17)
			t->sinkRate = f32(a, d + 4);
			t->multiRenderObjects = d + 17 <= a.size && a.data[d + 16] != 0;
			t->sinkOnTerrainCollision = d + 18 <= a.size && a.data[d + 17] != 0;
			const uint32_t osCount = std::min(8u, u32(a, d + 8)), osArr = follow(a, d + 12);
			for (uint32_t i = 0; osArr && i < osCount; ++i)
			{
				const uint32_t os = osArr + 16 * i;
				const std::string grp = stringAt(a, os);
				const int numObj = std::max(1, std::min(16, (int)u32(a, os + 8)));
				if (grp.empty())
					continue;
				const uint32_t bareId = Sage::instanceHash(grp.c_str());
				if (RA3Render::model(bareId))
					t->objectSetDrawables.push_back(bareId);
				for (int idx = 1; idx <= numObj; ++idx)
				{
					char cand[128];
					snprintf(cand, sizeof(cand), "%s%02d", grp.c_str(), idx);
					uint32_t cid = Sage::instanceHash(cand);
					if (!RA3Render::model(cid))
					{
						snprintf(cand, sizeof(cand), "%s%d", grp.c_str(), idx);
						cid = Sage::instanceHash(cand);
					}
					if (RA3Render::model(cid))
						t->objectSetDrawables.push_back(cid);
				}
			}
		}
		if (dh == Sage::hash("FXParticleDrawSwarm"))
		{
			t->swarm = true;
			t->swarmOpaqueSpeed = f32(a, d + 4);
			t->swarmTransparentSpeed = f32(a, d + 8);
			t->swarmStretch = f32(a, d + 12);
			t->swarmAttract = f32(a, d + 16);
			t->swarmEnvironment = a.reference(d + 20);
		}
		if (u32(a, d) == Sage::hash("FXParticleDrawLightning"))
		{
			t->lightning = true;
			for (int k = 0; k < 3; ++k)
			{
				t->lightningStart[k] = f32(a, d + 4 + 4 * k);
				t->lightningEnd[k] = f32(a, d + 16 + 4 * k);
			}
			// RandomSet: a list {count, pointer} of two, each six ClientRandomVariables (72 bytes)
			const uint32_t sets = std::min(2u, u32(a, d + 28)), at = follow(a, d + 32);
			for (uint32_t k = 0; at && k < sets; ++k)
				for (int f = 0; f < 6; ++f)
					t->lightningSets[k][f] = randomAt(a, at + 72 * k + 12 * f);
		}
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
				static const bool manCannonOld = getenv("GGC_RA3_MANCANNON_FX_BONE_OLD") && getenv("GGC_RA3_MANCANNON_FX_BONE_OLD")[0] == '1';
				if (!manCannonOld && _stricmp(fx.c_str(), "GPUParticleLitAccumLight") == 0)
					fx = "GPUParticleLit";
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
			t->sortParticles = d + 57 <= a.size && a.data[d + 56] != 0;
			t->softParticles = d + 58 <= a.size && a.data[d + 57] != 0;
			const int geometry = (int)u32(a, d + 36);
			t->geometry = geometry >= GEOMETRY_SIMPLE_QUAD && geometry <= GEOMETRY_TWO_QUADS ? geometry : GEOMETRY_SIMPLE_QUAD;
			for (int k = 0; k < 4; ++k)
				t->misc[k] = f32(a, d + 40 + 4 * k);
		}
	}
	if (const uint32_t v = follow(a, T_VOLUME))
	{
		const uint32_t h = u32(a, v);
		t->hollow = v + 5 <= a.size && a.data[v + 4] != 0;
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
			t->cylinderRadiusRate = f32(a, v + 12);  // radiusRate
			t->volumeValues[1] = f32(a, v + 16);     // length
			for (int k = 0; k < 3; ++k)
				t->volumeValues[2 + k] = f32(a, v + 20 + 4 * k);     // offset
		}
		else if (h == Sage::hash("FXParticleEmissionVolumeLine") || h == Sage::hash("FXParticleEmissionVolumeSpline"))
		{
			t->volume = h == Sage::hash("FXParticleEmissionVolumeSpline") ? VOLUME_SPLINE : VOLUME_LINE;
			for (int k = 0; k < 6; ++k)
				t->volumeValues[k] = f32(a, v + 8 + 4 * k);
		}
		else if (h == Sage::hash("FXParticleEmissionVolumeTerrainFire"))
		{
			t->volume = VOLUME_TERRAIN_FIRE;
			t->terrainFireChance = f32(a, v + 8);
			for (int k = 0; k < 3; ++k)
				t->terrainFireOffset[k] = randomAt(a, v + 12 + 12 * k);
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
		else if (h == Sage::hash("FXParticleEmissionVelocityWavefront"))
		{
			t->wave = true;
			const int ws = (int)u32(a, v + 4);
			t->waveShape = (ws == 2) ? 2 : 1;
			t->waveSpeed = randomAt(a, v + 8);
			t->waveAmplitude = randomAt(a, v + 20);
			t->waveRadius = randomAt(a, v + 32);
			t->waveLineWidth = randomAt(a, v + 44);
			t->waveLineAngle = randomAt(a, v + 56);
		}
		else if (h == Sage::hash("FXParticleEmissionVelocityCylinder") || h == Sage::hash("FXParticleEmissionVelocityOutward"))
		{
			t->velocity = h == Sage::hash("FXParticleEmissionVelocityCylinder") ? VELOCITY_CYLINDER : VELOCITY_OUTWARD;
			t->velocityValues[0] = randomAt(a, v + 4);
			t->velocityValues[1] = randomAt(a, v + 16);
		}
	}
	{
		const uint32_t evCount = u32(a, T_EVENT), evList = follow(a, T_EVENT + 4);
		for (uint32_t i = 0; evList && i < evCount && i < 8; ++i)
		{
			const uint32_t e = follow(a, evList + 4 * i);
			if (!e)
				continue;
			const uint32_t eh = u32(a, e);
			if (eh != Sage::hash("FXParticleEventLife") && eh != Sage::hash("FXParticleEventCollision"))
				continue;
			Template::ParticleEvent pe;
			pe.type = eh == Sage::hash("FXParticleEventCollision") ? Template::ParticleEvent::EVENT_COLLISION
			                                                       : Template::ParticleEvent::EVENT_LIFE;
			if (const Sage::Asset *fxA = referenced(a, e + 4, "FXList"))
				pe.fxListId = fxA->instanceId;
			else
				pe.fxListId = u32(a, e + 4);
			pe.perParticle = e + 9 <= a.size && a.data[e + 8] != 0;
			pe.killAfter = e + 10 <= a.size && a.data[e + 9] != 0;
			pe.param = randomAt(a, e + 12);
			if (pe.type == Template::ParticleEvent::EVENT_COLLISION)
				pe.orientToTerrain = e + 25 <= a.size && a.data[e + 24] != 0;
			if (pe.fxListId != 0 || pe.killAfter)
				t->events.push_back(pe);
		}
	}
	// (PARTICLE: Red Alert 3's CPU particles, the same values: drawn as GPU particles)
	if (type == TYPE_PARTICLE && t->effect.empty())
		t->effect = "GpuParticle";
	t->drawn = (type == TYPE_GPU_PARTICLE && gpuDraw && !t->effect.empty()) || type == TYPE_PARTICLE;
	// (2026-10-30, test6) IsGroundAligned of a CPU system: its quads lie on the ground's plane (GpuParticleXY: the spy's
	// bribe, the bombs' shockwaves, the wakes); before, they faced the camera. The GPU systems name their effect
	// (GpuParticleXY) themselves. GGC_RA3_GROUND_ALIGNED_OLD=1: facing the camera, as before
	static const bool groundAlignedOld = getenv("GGC_RA3_GROUND_ALIGNED_OLD") && getenv("GGC_RA3_GROUND_ALIGNED_OLD")[0] == '1';
	if (type == TYPE_PARTICLE && a.data[T_IS_GROUND_ALIGNED] != 0 && !groundAlignedOld && _stricmp(t->effect.c_str(), "GpuParticle") == 0)
		t->effect = "GpuParticleXY";
	t->type = type;
	t->attachedId = u32(a, T_PER_PARTICLE_ATTACHED);
	// (2026-10-28) no Draw module: not drawn (its particles carry their attached systems). GGC_RA3_SEEDS_DRAWN=1: drawn as
	// before
	static const bool seedsDrawn = getenv("GGC_RA3_SEEDS_DRAWN") && getenv("GGC_RA3_SEEDS_DRAWN")[0] == '1';
	t->invisible = type == TYPE_PARTICLE && !follow(a, T_DRAW) && !seedsDrawn;
	// (V3) TRAIL, STREAK with Draw Trail: ribbons (drawTrails). GGC_RA3_TRAILS=0: not drawn (as before)
	static const bool trails = !getenv("GGC_RA3_TRAILS") || getenv("GGC_RA3_TRAILS")[0] != '0';
	if ((type == TYPE_TRAIL || type == TYPE_STREAK) && t->trail && trails)
		t->drawn = true;
	// (IDA round 7, 7.9) the Tesla bolts (drawLightning). GGC_RA3_LIGHTNING=0: not drawn (as before)
	static const bool lightning = !getenv("GGC_RA3_LIGHTNING") || getenv("GGC_RA3_LIGHTNING")[0] != '0';
	if (t->lightning && lightning)
		t->drawn = true;
	// (IDA round 7, 7.8) the nanites (drawSwarm). GGC_RA3_SWARM=0: not drawn (as before)
	static const bool swarms = !getenv("GGC_RA3_SWARM") || getenv("GGC_RA3_SWARM")[0] != '0';
	if (type == TYPE_SWARM && t->swarm && swarms)
		t->drawn = true;
	if (_stricmp(t->effect.c_str(), "GPUParticleOceanDisplacement") == 0)
		t->bin = BIN_DISPLACEMENT;
	else if (_stricmp(t->effect.c_str(), "GPUParticleDistortion") == 0)
		t->bin = BIN_DISTORTION;
	// (V3) WAVE_PARTICLE: wavefronts into the sea's displacement. GGC_RA3_WAVES=0: not drawn (as before)
	static const bool waves = !getenv("GGC_RA3_WAVES") || getenv("GGC_RA3_WAVES")[0] != '0';
	if (type == TYPE_WAVE_PARTICLE)
	{
		t->drawn = t->wave && waves;
		t->bin = BIN_DISPLACEMENT;
	}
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
		if (t->drawable == 0 && !t->objectSetDrawables.empty())
			t->drawable = t->objectSetDrawables[0];
		const RA3Render::Model *dmdl = t->drawable != 0 ? RA3Render::model(t->drawable) : nullptr;
		t->drawn = dmdl != nullptr;
		// OpenCNC (Soviet Playtest-20 S10): TYPE_DRAWABLE particles whose W3D mesh uses DistortingObject.fx / LaserDistortion.fx
		// (e.g. FXMagneticBeamPulse -> FX_SU_MAGNETICBEAM1 whose Texture_0 is a distortion normal map) must route to
		// BIN_DISTORTION (g.distortOffsets -> PostFX_Distortion) instead of rendering raw normal-map RGB onto BIN_SCENE!
		static const bool magSatDistortOld = getenv("GGC_RA3_MAGSAT_DISTORT_OLD") && getenv("GGC_RA3_MAGSAT_DISTORT_OLD")[0] == '1';
		if (!magSatDistortOld && dmdl && RA3Render::modelIsDistorter(*dmdl))
			t->bin = BIN_DISTORTION;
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
		const float baseR = s.cylinderRadius > 0.0f ? s.cylinderRadius : v[0];
		const float a = 6.2831853f * s.rand01(), r = baseR * (t.hollow ? 1.0f : sqrtf(s.rand01()));
		pos[0] = r * cosf(a) + v[2];
		pos[1] = r * sinf(a) + v[3];
		pos[2] = v[1] * s.rand01() + v[4];
		break;
	}
	case VOLUME_LINE:
	case VOLUME_SPLINE:
	{
		const float u = s.rand01();
		for (int k = 0; k < 3; ++k)
			pos[k] = v[k] + (v[3 + k] - v[k]) * u;
		break;
	}
	case VOLUME_TERRAIN_FIRE:
	{
		if (t.terrainFireChance > 0.0f && t.terrainFireChance < 1.0f && s.rand01() > t.terrainFireChance)
			return;
		for (int k = 0; k < 3; ++k)
			pos[k] = s.sample(t.terrainFireOffset[k]);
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
	{
		// FXParticleEmissionVelocityCylinder (0x006B9370): independent random azimuth in XY + Normal along Z
		const float a = 6.2831853f * s.rand01();
		const float radial = s.sample(t.velocityValues[0]), normal = s.sample(t.velocityValues[1]);
		vel[0] = cosf(a) * radial;
		vel[1] = sinf(a) * radial;
		vel[2] = normal;
		break;
	}
	case VELOCITY_OUTWARD:
	{
		// FXParticleEmissionVelocityOutward (0x006B74E0 / 0x006BCAD0): outward from emission volume geometry
		const float speed = s.sample(t.velocityValues[0]), other = s.sample(t.velocityValues[1]);
		if (t.volume == VOLUME_LINE || t.volume == VOLUME_SPLINE)
		{
			const float dx = v[3] - v[0], dy = v[4] - v[1];
			const float len = sqrtf(dx * dx + dy * dy);
			if (len > 1e-4f)
			{
				vel[0] = (dy / len) * speed;
				vel[1] = (-dx / len) * speed;
			}
			vel[2] = other;
		}
		else if (t.volume == VOLUME_CYLINDER)
		{
			float dx = pos[0] - v[2], dy = pos[1] - v[3];
			float len = sqrtf(dx * dx + dy * dy);
			if (len < 1e-4f)
			{
				const float a = 6.2831853f * s.rand01();
				dx = cosf(a);
				dy = sinf(a);
				len = 1.0f;
			}
			vel[0] = (dx / len) * speed;
			vel[1] = (dy / len) * speed;
			vel[2] = other;
		}
		else
		{
			float d[3] = {pos[0], pos[1], pos[2]};
			float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
			if (len < 1e-4f)
			{
				unitVector(d, false);
				len = 1.0f;
			}
			for (int k = 0; k < 3; ++k)
				vel[k] = d[k] / len * speed;
			if (t.volume == VOLUME_POINT)
				vel[2] += other;
		}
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
	// (V3) an attached trail's particles stay in the emitter's space (placed by its history when drawn)
	if (t.trail && t.attachToBone)
		for (int k = 0; k < 3; ++k)
		{
			p.position[k] = pos[k];
			p.velocity[k] = vel[k];
		}
	p.life = std::max(1.0f, s.sample(t.lifetime));
	// (R10.16) GGC_RA3_PARTICLE_LIFE=<factor>: every particle lives that many times longer (to look at short ones)
	static const float lifeFactor = getenv("GGC_RA3_PARTICLE_LIFE") ? (float)atof(getenv("GGC_RA3_PARTICLE_LIFE")) : 1.0f;
	if (lifeFactor > 0)
		p.life *= lifeFactor;
	p.created = createdFrame;
	p.seed = s.rand01() * 16.0f;
	static const bool particleParityOld = getenv("GGC_RA3_PARTICLE_PARITY_OLD") && getenv("GGC_RA3_PARTICLE_PARITY_OLD")[0] == '1';
	if (!particleParityOld && (t.startSizeRate.low != 0.0f || t.startSizeRate.high != 0.0f))
	{
		p.sizeBonus = s.startSizeBonus;
		s.startSizeBonus = std::min(500.0f, std::max(0.0f, s.startSizeBonus + s.sample(t.startSizeRate)));
	}
	// (V3) a wave particle system's particle: a wavefront from there (drawn into the sea's displacement), nothing else
	if (t.wave)
	{
		static const bool rings = getenv("GGC_RA3_WAVE_RINGS") && getenv("GGC_RA3_WAVE_RINGS")[0] == '1';
		if (rings && g.wavefronts.size() < 8000)
		{
			State::Wavefront w;
			w.center[0] = p.position[0];
			w.center[1] = p.position[1];
			w.radius0 = std::max(0.0f, s.sample(t.waveRadius));
			w.speed = s.sample(t.waveSpeed);
			w.amplitude = s.sample(t.waveAmplitude);
			w.created = waveTime();
			w.phase = s.rand01();
			g.wavefronts.push_back(w);
		}
		else if (!rings)
		{
			const float speed = s.sample(t.waveSpeed);
			const float amplitude = s.sample(t.waveAmplitude);
			if (t.waveShape == 2)
			{
				const float width = std::max(0.0f, s.sample(t.waveLineWidth));
				const float lAngle = s.sample(t.waveLineAngle);
				emitWaveLine(p.position, s.where.q, width, lAngle, amplitude, speed, waveTime());
			}
			else
			{
				const float radius = std::max(0.0f, s.sample(t.waveRadius));
				emitWaveCircle(p.position, radius, amplitude, speed, waveTime());
			}
		}
		return;
	}
	s.particles.push_back(p);
}

// --- (IDA round 7, 7.2) Red Alert 3's wave particles --------------------------------------------------------------------
const size_t WAVE_POINTS_MOST = 1000000;
const float WAVE_SPACING = 13.0f;      // (the arc of a point when it splits)
const float WAVE_SHORE_STEP = 20.0f;   // (the shore looked for this far apart)
const float WAVE_TWO_PI = 6.28318548f;

size_t liveWavePoints()
{
	return g.wavePoints.size() - g.waveFree.size();
}

uint32_t addWavePoint(const State::WavePoint &w)
{
	if (!g.waveFree.empty())
	{
		const uint32_t i = g.waveFree.back();
		g.waveFree.pop_back();
		g.wavePoints[i] = w;
		return i;
	}
	g.wavePoints.push_back(w);
	return (uint32_t)(g.wavePoints.size() - 1);
}

void freeWavePoint(uint32_t i)
{
	g.wavePoints[i].amplitude = 0;
	g.waveFree.push_back(i);
}

/// whether there is water over the ground there (the shore: where there is none)
bool inWater(float x, float y)
{
	Real waterZ = 0, groundZ = 0;
	return TheTerrainLogic && TheTerrainLogic->isUnderwater(x, y, &waterZ, &groundZ) && waterZ > groundZ;
}

/// when the point splits next (its arc 13 long); split children (shore) first look along their way for the shore, every 20
/// units till then: at the last place still in water it meets the shore instead
void scheduleWavePoint(uint32_t i, bool shore, float now)
{
	const State::WavePoint &w = g.wavePoints[i];
	const float speed = sqrtf(w.velocity[0] * w.velocity[0] + w.velocity[1] * w.velocity[1]);
	const float arcRate = w.angle * speed;
	if (!(arcRate > 0))
		return;
	const float splitAge = WAVE_SPACING / arcRate;
	if (shore)
	{
		const float stepAge = WAVE_SHORE_STEP / speed;
		const float step[2] = {w.velocity[0] / speed * WAVE_SHORE_STEP, w.velocity[1] / speed * WAVE_SHORE_STEP};
		const float age = now - w.created;
		float x = w.start[0] + w.velocity[0] * age, y = w.start[1] + w.velocity[1] * age;
		float at = age + stepAge;
		if (inWater(x, y) && splitAge > at)
		{
			x += step[0];
			y += step[1];
			bool splits = false;
			while (inWater(x, y))
			{
				x += step[0];
				y += step[1];
				splits = splitAge <= at + stepAge;
				at += stepAge;
				if (splits)
					break;
			}
			if (!splits)
			{
				g.waveShores.push(State::WaveEvent(w.created + at - stepAge, i));
				return;
			}
		}
	}
	g.waveSplits.push(State::WaveEvent(w.created + splitAge, i));
}

/// a CIRCLE wavefront: max(1, trunc(2 pi radius / 13)) points from the centre, as if they had gone the radius already
void emitWaveCircle(const float center[3], float radius, float amplitude, float speed, float now)
{
	if (!(amplitude > 0) || !(speed > 0))
		return;
	int n = std::max(1, (int)(WAVE_TWO_PI * radius * 0.07692308f));
	n = (int)std::min((size_t)n, WAVE_POINTS_MOST - std::min(WAVE_POINTS_MOST, liveWavePoints()));
	const float angle = 1.0f / (float)std::max(1, n) * WAVE_TWO_PI, created = now - radius / speed;
	for (int j = 0; j < n; ++j)
	{
		State::WavePoint w;
		w.start[0] = center[0];
		w.start[1] = center[1];
		w.velocity[0] = cosf(j * angle) * speed;
		w.velocity[1] = sinf(j * angle) * speed;
		w.amplitude = amplitude;
		w.created = created;
		w.angle = angle;
		scheduleWavePoint(addWavePoint(w), false, now);
	}
}

/// a LINE wavefront (Shape="LINE"): non-splitting points (angle = 0) spaced along LineWidth perpendicular to travel direction
void emitWaveLine(const float center[3], const float q[4], float width, float lineAngle, float amplitude, float speed, float now)
{
	if (!(amplitude > 0) || !(speed > 0))
		return;
	const float localDir[3] = {cosf(lineAngle), sinf(lineAngle), 0.0f};
	float worldDir[3];
	RA3Render::qrot(q, localDir, worldDir);
	float dirLen = sqrtf(worldDir[0] * worldDir[0] + worldDir[1] * worldDir[1]);
	if (dirLen < 1e-4f)
	{
		worldDir[0] = localDir[0];
		worldDir[1] = localDir[1];
		dirLen = 1.0f;
	}
	const float dx = worldDir[0] / dirLen, dy = worldDir[1] / dirLen;
	const float px = -dy, py = dx;
	int n = std::max(1, (int)ceilf(width / WAVE_SPACING) + 1);
	n = (int)std::min((size_t)n, WAVE_POINTS_MOST - std::min(WAVE_POINTS_MOST, liveWavePoints()));
	for (int j = 0; j < n; ++j)
	{
		const float u = n > 1 ? ((float)j / (float)(n - 1) - 0.5f) * width : 0.0f;
		State::WavePoint w;
		w.start[0] = center[0] + px * u;
		w.start[1] = center[1] + py * u;
		w.velocity[0] = dx * speed;
		w.velocity[1] = dy * speed;
		w.amplitude = -amplitude;
		w.created = now;
		w.angle = 0.0f;
		g.waveEnds.push(State::WaveEvent(now + 18.0f, addWavePoint(w)));
	}
}

/// the points' splits, the LINE points' ends, the shores, till now (in that order, as Red Alert 3 does them)
void updateWavePoints(float now)
{
	while (!g.waveSplits.empty() && g.waveSplits.top().first <= now)
	{
		const uint32_t i = g.waveSplits.top().second;
		g.waveSplits.pop();
		if (i >= g.wavePoints.size() || g.wavePoints[i].amplitude == 0)
			continue;
		const float third = g.wavePoints[i].amplitude * 0.33333334f;
		if (third < 0.1f || liveWavePoints() >= WAVE_POINTS_MOST)
		{
			freeWavePoint(i);
			continue;
		}
		g.wavePoints[i].amplitude = third;
		g.wavePoints[i].angle *= 0.33333334f;
		scheduleWavePoint(i, true, now);
		for (int side = 0; side < 2; ++side)
		{
			State::WavePoint c = g.wavePoints[i];
			const float a = side ? -c.angle : c.angle, ca = cosf(a), sa = sinf(a);
			const float vx = c.velocity[0], vy = c.velocity[1];
			c.velocity[0] = vx * ca - vy * sa;
			c.velocity[1] = vy * ca + vx * sa;
			scheduleWavePoint(addWavePoint(c), true, now);
		}
	}
	while (!g.waveEnds.empty() && g.waveEnds.top().first <= now)
	{
		const uint32_t i = g.waveEnds.top().second;
		g.waveEnds.pop();
		if (i < g.wavePoints.size() && g.wavePoints[i].amplitude != 0)
			freeWavePoint(i);
	}
	while (!g.waveShores.empty() && g.waveShores.top().first <= now)
	{
		const float when = g.waveShores.top().first;
		const uint32_t i = g.waveShores.top().second;
		g.waveShores.pop();
		if (i >= g.wavePoints.size() || g.wavePoints[i].amplitude == 0)
			continue;
		State::WavePoint &w = g.wavePoints[i];
		const float age = when - w.created;
		const float d[2] = {w.velocity[0] * age, w.velocity[1] * age};
		Coord3D normal = {0, 0, 1};
		if (TheTerrainLogic)
			TheTerrainLogic->getGroundHeight(w.start[0] + d[0], w.start[1] + d[1], &normal);
		if (normal.z < 0.999f)
		{
			// reflected off the slope, where it is then (the start moved with it), slower and higher
			const float len = sqrtf(normal.x * normal.x + normal.y * normal.y);
			const float nx = len > 0 ? normal.x / len : 0.0f, ny = len > 0 ? normal.y / len : 0.0f;
			const float k = 2 * (nx * d[0] + ny * d[1]);
			w.start[0] += nx * k;
			w.start[1] += ny * k;
			const float kv = 2 * (nx * w.velocity[0] + ny * w.velocity[1]);
			w.velocity[0] = (w.velocity[0] - nx * kv) * 0.75f;
			w.velocity[1] = (w.velocity[1] - ny * kv) * 0.75f;
			w.amplitude *= 1.25f;
		}
		scheduleWavePoint(i, false, now);
	}
}

/// emits what is due by the particle clock now; false when the system is finished. dtFrames, clockFrame: of the clock the
/// system goes by (frameOf)
bool update(System &s, float dtFrames, float clockFrame)
{
	const Template &t = *s.t;
	// (2026-10-29, test4) a system made since the last frame (by the logic, at its time: the frame's) is not aged by the
	// time before it was made: its first burst comes out now, at age 0. It used to be dated a whole frame back -- at
	// the 15 frames a second of the pictures 2 particle frames, so an explosion's flash (SovietV4RocketExplosionFlash,
	// white for 5 % of its 50 frames) was always drawn orange and dim already; the original's first picture shows it
	// white over half the screen (test4 f8468). GGC_RA3_FRESH_OLD=1: aged by the whole frame, as before
	static const bool freshOld = getenv("GGC_RA3_FRESH_OLD") && getenv("GGC_RA3_FRESH_OLD")[0] == '1';
	if (s.fresh)
	{
		s.fresh = false;
		if (!freshOld)
			dtFrames = 0;
	}
	s.age += dtFrames;
	// (2026-10-28) paused: what would be due meanwhile is not made up for when it goes on
	if (s.paused && s.nextBurst < s.age)
		s.nextBurst = s.age;
	// (2026-10-29, test4) the bursts since the last update come from along the way it moved meanwhile, each from where
	// it was at its time: a fast missile's smoke was clumps a logic frame apart (the V4's, the Dreadnought's, the
	// Aircraft Carrier's; the original's a continuous trail). Not an attached trail's (in the emitter's space), not a jump
	// (more than 300). GGC_RA3_EMIT_SPREAD_OLD=1: all from where it is now, as before
	static const bool spreadOld = getenv("GGC_RA3_EMIT_SPREAD_OLD") && getenv("GGC_RA3_EMIT_SPREAD_OLD")[0] == '1';
	const float now[3] = {s.where.t[0], s.where.t[1], s.where.t[2]};
	const float moved[3] = {now[0] - s.lastAt[0], now[1] - s.lastAt[1], now[2] - s.lastAt[2]};
	const bool spread = !spreadOld && dtFrames > 0 && !(t.trail && t.attachToBone) &&
	                    moved[0] * moved[0] + moved[1] * moved[1] + moved[2] * moved[2] < 300.0f * 300.0f;
	const float before = s.age - dtFrames;
	// Retail RA3 1.12 ParticleSystem::update (0x006CF0C0 / 0x00A10F30):
	// When an impact/projectile/death system with InitialDelay == 0 is created and its owning Drawable is hidden or destroyed
	// on the same GameLogic tick before render(), still emit its initial t=0 burst before retiring instead of dropping 100% of
	// its particles.
	const char *hitLifeOldEnv = getenv("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	const bool hitLifeNew = !(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');
	const bool allowInitialBurstOnStop = hitLifeNew && s.stopped && s.bursts == 0 && s.nextBurst <= s.age;
	if ((!s.stopped || allowInitialBurstOnStop) && !s.paused && t.drawn)
	{
		if (t.volume == VOLUME_CYLINDER && t.cylinderRadiusRate != 0.0f && dtFrames > 0.0f)
		{
			// OpenCNC (Soviet Playtest-20 S12: 0x006C1060 / 0x00A14320): FXParticleEmissionVolumeCylinder::update only expands
			// cylinderRadius during the active emission window [s.start, s.start + systemLifetime], NOT while waiting in
			// InitialDelay (e.g. SovietToxicHit_Embers InitialDelay=15 frames, Radius=10, RadiusRate=5, SystemLifetime=1 was
			// growing to 10 + 15*5 = 85 before its first burst!).
			static const bool delayRadiusOld = getenv("GGC_RA3_PARTICLE_DELAY_RADIUS_OLD") && getenv("GGC_RA3_PARTICLE_DELAY_RADIUS_OLD")[0] == '1';
			float activeDt = dtFrames;
			if (!delayRadiusOld)
			{
				const float activeStart = std::max(before, s.start);
				const float activeEnd = t.systemLifetime > 0.0f ? std::min(s.age, s.start + t.systemLifetime) : s.age;
				activeDt = std::max(0.0f, activeEnd - activeStart);
			}
			if (activeDt > 0.0f)
				s.cylinderRadius = std::max(0.1f, s.cylinderRadius + t.cylinderRadiusRate * activeDt);
		}
		while (s.nextBurst <= s.age && !(t.oneShot && s.bursts > 0) &&
		       (t.systemLifetime <= 0 || s.nextBurst < s.start + t.systemLifetime))
		{
			const int count = (int)floorf(s.sample(t.burstCount) + 0.5f);
			const float created = clockFrame - (s.age - s.nextBurst);
			if (spread)
			{
				const float f = std::max(0.0f, std::min(1.0f, (s.nextBurst - before) / dtFrames));
				for (int k = 0; k < 3; ++k)
					s.where.t[k] = s.lastAt[k] + moved[k] * f;
			}
			// (V4, step 3) IsEmitAboveGroundOnly (41 systems: bullet casings, ground glows, the construction's flashes
			// Con_Flash): not over water (test3: no flashes while the power plant goes up on the bay, ours had two)
			static const bool aboveGround = !getenv("GGC_RA3_ABOVE_GROUND_ONLY") || getenv("GGC_RA3_ABOVE_GROUND_ONLY")[0] != '0';
			const bool skip = aboveGround && t.aboveGroundOnly && inWater(s.where.t[0], s.where.t[1]);
			if (s.bursts == 0 && !skip && t.emitterSound && TheAudio)
			{
				AudioEventRTS sound(AsciiString(t.emitterSound->instanceName()));
				const Coord3D pos = {s.where.t[0], s.where.t[1], s.where.t[2]};
				sound.setPosition(&pos);
				TheAudio->addAudioEvent(&sound);
			}
			for (int i = 0; i < count && i < 512 && !skip; ++i)
			{
				emit(s, created);
				++g.totalParticlesEmitted;
			}
			++s.bursts;
			s.nextBurst += std::max(1.0f, s.sample(t.burstDelay));
			if (allowInitialBurstOnStop)
				break;
		}
	}
	for (int k = 0; k < 3; ++k)
		s.where.t[k] = s.lastAt[k] = now[k];
	// (IDA round 7, 7.8: SwarmPhysicsParticleModule) a Swarm system's particles go a step a frame: velocity += AttractStrength x
	// (the system's place - position), then position += velocity (in the world; no damping, no gravity)
	if (t.swarm)
	{
		s.swarmSteps += dtFrames;
		for (; s.swarmSteps >= 1.0f; s.swarmSteps -= 1.0f)
			for (Particle &p : s.particles)
				for (int k = 0; k < 3; ++k)
				{
					p.velocity[k] += t.swarmAttract * (s.where.t[k] - p.position[k]);
					p.position[k] += p.velocity[k];
				}
	}
	else if (t.swarmPhysics && !t.attachToBone && t.swarmAttract != 0.0f)
	{
		// FXParticleSwarmPhysics paired with non-Swarm draw (e.g. Trail / GpuParticle): pull rendered trajectory toward emitter
		s.swarmSteps += dtFrames;
		const float dampMean = 0.5f * (t.damping.low + t.damping.high);
		for (; s.swarmSteps >= 1.0f; s.swarmSteps -= 1.0f)
			for (Particle &p : s.particles)
			{
				const float age = std::max(0.0f, clockFrame - p.created);
				const float moved = dampedIntegral(dampMean, age);
				for (int k = 0; k < 3; ++k)
				{
					const float cur = p.position[k] + p.velocity[k] * moved + t.drift[k] * age + (k == 2 ? 0.5f * t.gravity * age * age : 0.0f);
					p.position[k] += t.swarmAttract * (s.where.t[k] - cur);
				}
			}
	}
	// FXParticleWind (0x006C39E0 / 0x006C3C60 / 0x006C3D40): PING_PONG (2) & CIRCULAR (3) wind displacement + turbulence.
	// Retail 0x006C39E0 checks (ZeroStrengthDist * ZeroStrengthDist) > distSq, so ZeroStrengthDist == 0 (e.g. Shinobi_Leaves)
	// disables wind displacement, and CPU WindParticle_apply adds onto velocity scaled per frame rather than shifting GPU birth origins.
	static const bool particleParityOld = getenv("GGC_RA3_PARTICLE_PARITY_OLD") && getenv("GGC_RA3_PARTICLE_PARITY_OLD")[0] == '1';
	if ((s.windMotion == 2 || s.windMotion == 3) && !t.attachToBone && (t.windStrength != 0.0f || t.windTurbAmp > 0.0f) &&
	    (particleParityOld || (t.windZeroDist > 0.0f && t.type != TYPE_GPU_PARTICLE)))
	{
		s.windSteps += dtFrames;
		const float dampMean = 0.5f * (t.damping.low + t.damping.high);
		for (; s.windSteps >= 1.0f; s.windSteps -= 1.0f)
		{
			if (s.windMotion == 2)
			{
				const float halfSpan = 0.5f * (s.windEnd - s.windStart);
				const float absHalf = fabsf(halfSpan);
				const float mid = s.windStart + halfSpan;
				const float step = absHalf > 1e-5f
				                 ? std::max(0.005f, (1.0f - std::min(1.0f, fabsf(mid - s.windAngle) / absHalf)) * s.windRate)
				                 : std::max(0.005f, s.windRate);
				if (s.windForward)
				{
					s.windAngle += step;
					if ((s.windEnd >= s.windStart && s.windAngle >= s.windEnd) || (s.windEnd < s.windStart && s.windAngle <= s.windEnd))
					{
						s.windForward = false;
						s.windRate = t.windChangeMin + (t.windChangeMax - t.windChangeMin) * s.rand01();
						s.windStart = t.windStartMin + (t.windStartMax - t.windStartMin) * s.rand01();
					}
				}
				else
				{
					s.windAngle -= step;
					if ((s.windEnd >= s.windStart && s.windAngle <= s.windStart) || (s.windEnd < s.windStart && s.windAngle >= s.windStart))
					{
						s.windForward = true;
						s.windRate = t.windChangeMin + (t.windChangeMax - t.windChangeMin) * s.rand01();
						s.windEnd = t.windEndMin + (t.windEndMax - t.windEndMin) * s.rand01();
					}
				}
			}
			else
			{
				s.windAngle = fmodf(s.windAngle + s.windRate, 6.2831853f);
			}
			const float wc = cosf(s.windAngle), ws = sinf(s.windAngle);
			for (Particle &p : s.particles)
			{
				const float age = std::max(0.0f, clockFrame - p.created);
				const float moved = dampedIntegral(dampMean, age);
				const float cx = p.position[0] + p.velocity[0] * moved + t.drift[0] * age;
				const float cy = p.position[1] + p.velocity[1] * moved + t.drift[1] * age;
				const float cz = p.position[2] + p.velocity[2] * moved + t.drift[2] * age + 0.5f * t.gravity * age * age;
				const float dx = cx - s.where.t[0], dy = cy - s.where.t[1], dz = cz - s.where.t[2];
				const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
				if (t.windZeroDist > 0.0f && dist >= t.windZeroDist)
					continue;
				float atten = 1.0f;
				if (t.windZeroDist > t.windFullDist && dist > t.windFullDist)
					atten = 1.0f - (dist - t.windFullDist) / (t.windZeroDist - t.windFullDist);
				const float pScale = 0.7f + 0.6f * (p.seed * 0.0625f);
				const float disp = pScale * t.windStrength * atten * (particleParityOld ? 1.0f : (1.0f / FRAMES_PER_SECOND));
				p.position[0] += wc * disp;
				p.position[1] += ws * disp;
				if (t.windTurbAmp > 0.0f)
				{
					const float ta = cz * t.windTurbFreq + p.seed;
					const float tb = (2.0f * s.rand01() - 1.0f) * t.windTurbAmp * atten * (particleParityOld ? 1.0f : (1.0f / FRAMES_PER_SECOND));
					p.position[0] += cosf(ta) * tb;
					p.position[1] += sinf(ta) * tb;
				}
			}
		}
	}
	// FXParticleDefaultPhysics.@Swirly (0x006B9C90): gentle helical curl around particle motion
	if (t.swirly && !t.attachToBone && dtFrames > 0.0f && !s.particles.empty())
	{
		const float swirlStep = std::min(4.0f, dtFrames) * 0.15f;
		for (Particle &p : s.particles)
		{
			const float age = std::max(0.0f, clockFrame - p.created);
			const float phase = age * 0.25f + p.seed * 1.5707963f;
			p.position[0] += cosf(phase) * swirlStep;
			p.position[1] += sinf(phase) * swirlStep;
		}
	}
	// FXParticleEventLife & FXParticleEventCollision (0x006C01F0 / 0x006C4A10)
	if (!t.events.empty())
	{
		const int houseRGB = s.houseScale
		                   ? (((int)std::min(255.0f, std::max(0.0f, s.house[0] * 255.0f)) << 16) |
		                      ((int)std::min(255.0f, std::max(0.0f, s.house[1] * 255.0f)) << 8) |
		                      (int)std::min(255.0f, std::max(0.0f, s.house[2] * 255.0f)))
		                   : -1;
		const float dampMean = 0.5f * (t.damping.low + t.damping.high);
		for (size_t ei = 0; ei < t.events.size() && ei < 8; ++ei)
		{
			const Template::ParticleEvent &ev = t.events[ei];
			const uint8_t bit = (uint8_t)(1u << ei);
			if (!ev.perParticle && (s.sysEventFiredMask & bit))
				continue;
			if (!ev.perParticle && ev.type == Template::ParticleEvent::EVENT_LIFE)
			{
				uint32_t sr = 2654435761u * (s.id + (uint32_t)ei * 31u) + 17u;
				sr = sr * 1664525u + 1013904223u;
				const float evTime = ev.param.type == DIST_CONSTANT
				                   ? ev.param.low
				                   : ev.param.low + (ev.param.high - ev.param.low) * ((sr >> 8) / 16777216.0f);
				if (s.age >= std::max(0.0f, evTime))
				{
					s.sysEventFiredMask |= bit;
					if (ev.fxListId && g.pendingEventFX.size() < 32)
					{
						State::PendingEventFX pfx;
						pfx.fxListId = ev.fxListId;
						pfx.where = s.where;
						pfx.houseRGB = houseRGB;
						g.pendingEventFX.push_back(pfx);
					}
					if (ev.killAfter)
						s.stopped = true;
				}
				continue;
			}
			for (Particle &p : s.particles)
			{
				if (ev.perParticle ? (p.eventFiredMask & bit) != 0 : (s.sysEventFiredMask & bit) != 0)
					continue;
				const float age = std::max(0.0f, clockFrame - p.created);
				uint32_t pr = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + (uint32_t)ei * 97u + 13u;
				pr = pr * 1664525u + 1013904223u;
				const float val = ev.param.type == DIST_CONSTANT
				                ? ev.param.low
				                : ev.param.low + (ev.param.high - ev.param.low) * ((pr >> 8) / 16777216.0f);
				const float moved = dampedIntegral(dampMean, age);
				const float cx = p.position[0] + p.velocity[0] * moved + t.drift[0] * age;
				const float cy = p.position[1] + p.velocity[1] * moved + t.drift[1] * age;
				const float cz = p.position[2] + p.velocity[2] * moved + t.drift[2] * age + 0.5f * t.gravity * age * age;
				bool fired = false;
				RA3Render::Xform fxWhere;
				fxWhere.t[0] = cx;
				fxWhere.t[1] = cy;
				fxWhere.t[2] = cz;
				if (ev.type == Template::ParticleEvent::EVENT_LIFE)
				{
					fired = age >= std::max(0.0f, val);
				}
				else if (TheTerrainLogic)
				{
					Coord3D normal = {0, 0, 1};
					const float gz = TheTerrainLogic->getGroundHeight(cx, cy, ev.orientToTerrain ? &normal : nullptr);
					if (cz <= gz + val)
					{
						fired = true;
						fxWhere.t[2] = gz + val;
						if (ev.orientToTerrain && normal.z < 0.9999f)
						{
							const float axisLen = sqrtf(normal.y * normal.y + normal.x * normal.x);
							if (axisLen > 1e-5f)
								RA3Render::qaxis(-normal.y / axisLen, normal.x / axisLen, 0.0f, acosf(std::max(-1.0f, std::min(1.0f, normal.z))), fxWhere.q);
						}
					}
				}
				if (fired)
				{
					if (ev.perParticle)
						p.eventFiredMask |= bit;
					else
						s.sysEventFiredMask |= bit;
					if (ev.fxListId && g.pendingEventFX.size() < 32)
					{
						State::PendingEventFX pfx;
						pfx.fxListId = ev.fxListId;
						pfx.where = fxWhere;
						pfx.houseRGB = houseRGB;
						g.pendingEventFX.push_back(pfx);
					}
					if (ev.killAfter)
					{
						if (ev.perParticle)
							p.life = 0.0f;
						else
							s.stopped = true;
					}
					if (!ev.perParticle)
						break;
				}
			}
		}
	}
	// the dead go (and stop their attached systems)
	size_t keep = 0;
	for (size_t i = 0; i < s.particles.size(); ++i)
		if (clockFrame - s.particles[i].created < s.particles[i].life)
			s.particles[keep++] = s.particles[i];
		else if (s.particles[i].attached)
			RA3Particles::stop(s.particles[i].attached);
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
	// (a dead particle stops its attached system while render() packs the systems: the ones already moved are null)
	for (auto &s : g.systems)
		if (s && s->id == id)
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
		const float moved = dampedIntegral(0.5f * (t.damping.low + t.damping.high), age);
		for (int k = 0; k < 3; ++k)
			l.position[k] = p.position[k] + p.velocity[k] * moved + t.drift[k] * age;
		l.position[2] += 0.5f * t.gravity * age * age;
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
	const RA3Render::Model *baseModel = RA3Render::model(t.drawable);
	if (!baseModel)
		return 0;
	static RA3Render::Pose pivots;
	unsigned drawn = 0;
	for (const Particle &p : s.particles)
	{
		if (drawn >= budget)
			break;
		const RA3Render::Model *m = baseModel;
		if (t.multiRenderObjects && t.objectSetDrawables.size() > 1)
		{
			const size_t idx = (size_t)(p.seed * 997.0f) % t.objectSetDrawables.size();
			if (const RA3Render::Model *alt = RA3Render::model(t.objectSetDrawables[idx]))
				m = alt;
		}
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
		static const bool particleParityOld = getenv("GGC_RA3_PARTICLE_PARITY_OLD") && getenv("GGC_RA3_PARTICLE_PARITY_OLD")[0] == '1';
		const float moved = (particleParityOld || t.hasPhysics) ? dampedSum(rnd(t.damping), age) : 0.0f;
		RA3Render::Xform w;
		for (int k = 0; k < 3; ++k)
			w.t[k] = p.position[k] + p.velocity[k] * moved + t.drift[k] * age;
		w.t[2] += 0.5f * t.gravity * age * age;
		if (t.sinkOnTerrainCollision && TheTerrainLogic)
		{
			const float gz = TheTerrainLogic->getGroundHeight(w.t[0], w.t[1], nullptr);
			if (w.t[2] < gz)
				w.t[2] = t.sinkRate > 0.0f ? std::max(gz - 20.0f, gz - t.sinkRate * 0.1f * (gz - w.t[2])) : gz;
		}
		float qx[4], qy[4], qz[4], qyx[4], turn[4];
		RA3Render::qaxis(1, 0, 0, angle[0], qx);
		RA3Render::qaxis(0, 1, 0, angle[1], qy);
		RA3Render::qaxis(0, 0, 1, angle[2], qz);
		RA3Render::qmul(qy, qx, qyx);
		RA3Render::qmul(qz, qyx, turn);
		// (2026-10-29) its Rotation: ROTATE_IN_WORLD_SPACE (3): its angles in the world (as before for all of them, so
		// the muzzle flashes and shots all pointed along the world's x: to the right on the screen); ROTATE_AROUND_VELOCITY
		// (2): its x along its velocity (the IFV's and the anti-air guns' shots: along the barrel; the Proton Collider's
		// shock ring: flat on the ground), turned by its angles about its own axes; ROTATION_OFF (1, the default: the
		// tanks' and the Peacekeeper's muzzle flashes): the emitter's orientation (the weapon's fire bone, OrientToObject),
		// its angles not used. GGC_RA3_DRAWABLE_TURN_OLD=1: as before
		static const bool turnOld = getenv("GGC_RA3_DRAWABLE_TURN_OLD") && getenv("GGC_RA3_DRAWABLE_TURN_OLD")[0] == '1';
		const int ROTATE_AROUND_VELOCITY = 2, ROTATE_IN_WORLD_SPACE = 3;
		if (turnOld || t.rotationType == ROTATE_IN_WORLD_SPACE)
			memcpy(w.q, turn, sizeof(w.q));
		else if (t.rotationType == ROTATE_AROUND_VELOCITY)
		{
			float base[4];
			memcpy(base, s.where.q, sizeof(base));
			const float v[3] = {p.velocity[0], p.velocity[1], p.velocity[2] + t.gravity * age};
			const float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
			if (len > 1e-5f)
			{
				// the shortest turn of the emitter's x onto the velocity (its roll kept)
				const float one[3] = {1, 0, 0};
				float ex[3];
				RA3Render::qrot(base, one, ex);
				const float d[3] = {v[0] / len, v[1] / len, v[2] / len};
				const float dot = ex[0] * d[0] + ex[1] * d[1] + ex[2] * d[2];
				float arc[4];
				if (dot < -0.9999f)
				{
					// half a turn: about the emitter's z
					const float upAxis[3] = {0, 0, 1};
					float ez[3];
					RA3Render::qrot(base, upAxis, ez);
					arc[0] = ez[0], arc[1] = ez[1], arc[2] = ez[2], arc[3] = 0;
				}
				else
				{
					arc[0] = ex[1] * d[2] - ex[2] * d[1];
					arc[1] = ex[2] * d[0] - ex[0] * d[2];
					arc[2] = ex[0] * d[1] - ex[1] * d[0];
					arc[3] = 1 + dot;
					const float n = 1.0f / sqrtf(arc[0] * arc[0] + arc[1] * arc[1] + arc[2] * arc[2] + arc[3] * arc[3]);
					for (int k = 0; k < 4; ++k)
						arc[k] *= n;
				}
				float turned[4];
				RA3Render::qmul(arc, base, turned);
				memcpy(base, turned, sizeof(base));
			}
			RA3Render::qmul(base, turn, w.q);
		}
		else
			memcpy(w.q, s.where.q, sizeof(w.q));
		o.opacity = alpha;
		RA3Render::pose(*m, w, nullptr, 0.0f, nullptr, 0, pivots);
		RA3Render::draw(*m, pivots, view, 0u, false, RA3Render::ALL_PARTS, &o);
		++drawn;
	}
	return drawn;
}

/// (V3) where an attached trail's emitter was at an earlier particle clock frame (between the places of its history)
RA3Render::Xform placeAt(const System &s, float frame)
{
	if (s.history.empty() || frame >= s.history.back().first)
		return s.where;
	if (frame <= s.history.front().first)
		return s.history.front().second;
	size_t k = s.history.size() - 1;
	while (k > 1 && s.history[k - 1].first > frame)
		--k;
	const RA3Render::Xform &a = s.history[k - 1].second, &b = s.history[k].second;
	const float fa = s.history[k - 1].first, fb = s.history[k].first;
	const float u = fb > fa ? std::min(1.0f, std::max(0.0f, (frame - fa) / (fb - fa))) : 1.0f;
	RA3Render::Xform x = b;
	for (int i = 0; i < 3; ++i)
		x.t[i] = a.t[i] + (b.t[i] - a.t[i]) * u;
	float dot = 0, len = 0;
	for (int i = 0; i < 4; ++i)
		dot += a.q[i] * b.q[i];
	const float sign = dot < 0 ? -1.0f : 1.0f;
	for (int i = 0; i < 4; ++i)
	{
		x.q[i] = a.q[i] * (1 - u) + sign * b.q[i] * u;
		len += x.q[i] * x.q[i];
	}
	len = len > 1e-12f ? 1.0f / sqrtf(len) : 1.0f;
	for (int i = 0; i < 4; ++i)
		x.q[i] *= len;
	return x;
}

struct TrailVertex
{
	float position[3];
	float color[4];
	float uv[2];
};

/// (V3) the TRAIL / STREAK systems of one template (Draw Trail): each particle a ribbon facing the camera through where it
/// was, as wide as its size then, coloured as its colour keys say at that age (times its ColorScale). The motion is the GPU
/// particles' (velocity damped, drift, gravity); an attached system's (ParticlesAttachToBone) in the emitter's space at
/// each of those moments.
/// (IDA round 7, 7.1) as Red Alert 3's TrailDrawModule draws it: a particle keeps where it was at each of its last
/// TrailLife steps (a point a frame: TrailLife points, TrailLife - 1 segments; with its size and colour then); the side is
/// normalize(cross(towards the newer point, point - eye)), half the size each way; U across from UScroll to UScroll + UTile,
/// V along from VTile at the oldest point to 0 at the newest (+ VScroll); the scrolls are the rates times the seconds since
/// the system was made. GGC_RA3_TRAIL_OLD=1: as before (TrailLife frames in up to 24 segments, the scroll a frame)
void drawTrails(const System *const *systems, size_t count, const RA3Render::View &view, float clockFrame)
{
	const Template &t = *systems[0]->t;
	static std::vector<TrailVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();
	static const bool old = getenv("GGC_RA3_TRAIL_OLD") && getenv("GGC_RA3_TRAIL_OLD")[0] == '1';
	const int segments = old ? (int)std::min(24.0f, std::max(2.0f, ceilf(t.trailLife)))
	                         : (int)std::min(128.0f, std::max(1.0f, floorf(t.trailLife) - 1));
	const float step = old ? t.trailLife / segments : 1.0f;     // (frames between points)
	for (size_t i = 0; i < count; ++i)
	{
		const System &s = *systems[i];
		const float scrollTime = old ? clockFrame : s.age / FRAMES_PER_SECOND;
		for (const Particle &p : s.particles)
		{
			const float age = clockFrame - p.created;
			if (age < 0 || age > p.life || vertices.size() > 60000)
				continue;
			// its own random values, the same every frame (from its seed)
			uint32_t r = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + 7u;
			auto rnd = [&r](const RandomValue &v)
			{
				r = r * 1664525u + 1013904223u;
				return v.low + (v.high - v.low) * ((r >> 8) / 16777216.0f);
			};
			const float damping = rnd(t.damping), size0 = rnd(t.size) + p.sizeBonus, sizeRate = rnd(t.sizeRate), sizeDamping = rnd(t.sizeDamping);
			const float scale = rnd(t.colorScale);
			float points[129][3], ages[129];
			int n = 0;
			for (int k = 0; k <= segments && n < 129; ++k)
			{
				float a = age - step * k;
				const bool last = a <= 0;
				if (last)
					a = 0;
				const float moved = dampedIntegral(damping, a);
				float local[3];
				for (int c = 0; c < 3; ++c)
					local[c] = p.position[c] + p.velocity[c] * moved + t.drift[c] * a;
				local[2] += 0.5f * t.gravity * a * a;
				if (t.attachToBone)
				{
					const RA3Render::Xform x = placeAt(s, clockFrame - (age - a));
					RA3Render::qrot(x.q, local, points[n]);
					for (int c = 0; c < 3; ++c)
						points[n][c] += x.t[c];
				}
				else
					memcpy(points[n], local, sizeof(local));
				ages[n++] = a;
				if (last)
					break;
			}
			if (n < 2)
				continue;
			const uint32_t first = (uint32_t)vertices.size();
			for (int k = 0; k < n; ++k)
			{
				// (towards the newer point; the newest: from the one before it. Before: across both neighbours)
				const float *ahead = old ? points[k > 0 ? k - 1 : 0] : points[k > 0 ? k - 1 : 0];
				const float *behind = old ? points[k + 1 < n ? k + 1 : n - 1] : points[k > 0 ? k : 1];
				const float along[3] = {ahead[0] - behind[0], ahead[1] - behind[1], ahead[2] - behind[2]};
				const float sign = old ? 1.0f : -1.0f;    // (Red Alert 3's: towards the point from the eye)
				const float toEye[3] = {sign * (view.eye[0] - points[k][0]), sign * (view.eye[1] - points[k][1]),
				                        sign * (view.eye[2] - points[k][2])};
				float side[3] = {along[1] * toEye[2] - along[2] * toEye[1], along[2] * toEye[0] - along[0] * toEye[2],
				                 along[0] * toEye[1] - along[1] * toEye[0]};
				const float len = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
				const float half = 0.5f * std::max(0.0f, size0 + sizeRate * dampedIntegral(sizeDamping, ages[k]));
				for (int c = 0; c < 3; ++c)
					side[c] = len > 1e-6f ? side[c] / len * half : 0.0f;
				const float rel = p.life > 0 ? ages[k] / p.life : 1.0f;
				const int seg = rel < t.timeKeys[1] ? 0 : rel < t.timeKeys[2] ? 1 : 2;
				TrailVertex v;
				for (int c = 0; c < 4; ++c)
					v.color[c] = std::max(0.0f, t.colorFunctions[seg * 2][c] * rel + t.colorFunctions[seg * 2 + 1][c]) * scale;
				// (the trails' textures are long in V: FXMissileStreak 16 x 64, bright at V 0)
				v.uv[1] = (float)k / (n - 1) * t.trailTile[1] + t.trailScroll[1] * scrollTime;
				for (int e = 0; e < 2; ++e)
				{
					for (int c = 0; c < 3; ++c)
						v.position[c] = points[k][c] + (e ? -side[c] : side[c]);
					v.uv[0] = e * t.trailTile[0] + t.trailScroll[0] * scrollTime;
					vertices.push_back(v);
				}
			}
			static std::set<const Template *> logged;
			if (getenv("GGC_RA3_PARTICLES") && logged.insert(&t).second)
			{
				float length = 0;
				for (int k = 0; k + 1 < n; ++k)
					length += sqrtf((points[k][0] - points[k + 1][0]) * (points[k][0] - points[k + 1][0]) +
					                (points[k][1] - points[k + 1][1]) * (points[k][1] - points[k + 1][1]) +
					                (points[k][2] - points[k + 1][2]) * (points[k][2] - points[k + 1][2]));
				fprintf(stderr, "[ra3particles] %s: trail of %d points, %.1f long (life %.0f frames, age %.1f, %s, %u places), width %.2f, "
				        "colour %.2f %.2f %.2f %.2f, tile %.2f %.2f\n", t.name.c_str(), n, length, t.trailLife, age,
				        t.attachToBone ? "attached" : "free", (unsigned)s.history.size(), size0, vertices[first].color[0],
				        vertices[first].color[1], vertices[first].color[2], vertices[first].color[3], t.trailTile[0], t.trailTile[1]);
				fflush(stderr);
			}
			for (int k = 0; k + 1 < n; ++k)
			{
				const uint32_t q = first + 2 * k;
				const uint32_t quad[6] = {q, q + 1, q + 2, q + 1, q + 3, q + 2};
				indices.insert(indices.end(), quad, quad + 6);
			}
		}
	}
	if (indices.empty())
		return;
	RA3Render::EffectDraw fx;
	if (!fx.begin("Trail", "Default", view))
		return;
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
	fx.texture("Particle.Draw.Texture", RA3Render::assetTexture(t.texture));
	if (indices.empty())
		return;
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(TrailVertex, position)},
		{"COLOR0", VK8_ATTR_FLOAT4, offsetof(TrailVertex, color)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(TrailVertex, uv)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(TrailVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
	              (unsigned)indices.size(), 4);
}

struct LineVertex
{
	float position[3];
	float uv[2];
	float color[4];
};

/// (IDA round 7, 7.9: LightningDrawModule, 0x6C1BB0) the Lightning systems of one template (the Tesla bolts): a bolt from
/// the system's place to its target (UseTarget; else from StartPoint to EndPoint about the system) through as many points
/// as the system has particles (2 .. 512), the i-th as wide and coloured as the i-th particle is. Its two waves go from
/// their start to their end values over the first particle's life; the amplitudes, frequencies and phases times a hundredth
/// of the bolt's length; the i-th point (u = i / (n - 1)) moved across the bolt (horizontally) by
/// (0.5 - |0.5 - u|) x (A1 sin(F1 u + P1) + A2 sin(F2 u + P2)). Drawn as a ribbon facing the camera with LineRenderers.fx
/// (by the system's Shader: ADDITIVE_ALPHA_TEST is its technique for lightning, a distortion of the texture scrolling by
/// Time), V the distance along the bolt
void drawLightning(const System *const *systems, size_t count, const RA3Render::View &view, float clockFrame)
{
	const Template &t = *systems[0]->t;
	static std::vector<LineVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();
	for (size_t i = 0; i < count; ++i)
	{
		const System &s = *systems[i];
		const size_t n = std::min<size_t>(512, s.particles.size());
		if (n < 2)
			continue;
		float start[3], end[3];
		if (s.aimed)
		{
			memcpy(start, s.where.t, sizeof(start));
			memcpy(end, s.target, sizeof(end));
		}
		else
		{
			RA3Render::qrot(s.where.q, t.lightningStart, start);
			RA3Render::qrot(s.where.q, t.lightningEnd, end);
			for (int c = 0; c < 3; ++c)
			{
				start[c] += s.where.t[c];
				end[c] += s.where.t[c];
			}
		}
		const float d[3] = {end[0] - start[0], end[1] - start[1], end[2] - start[2]};
		const float length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		if (length < 1e-3f)
			continue;
		const float across[2] = {-d[1] / length, d[0] / length};     // (horizontal, as long as the bolt is level)
		const Particle &first = s.particles[0];
		const float along = first.life > 0 ? std::min(1.0f, std::max(0.0f, (clockFrame - first.created) / first.life)) : 0.0f;
		float wave[2][3];
		for (int k = 0; k < 2; ++k)
			for (int f = 0; f < 3; ++f)
				wave[k][f] = (s.bolt[k][2 * f] + (s.bolt[k][2 * f + 1] - s.bolt[k][2 * f]) * along) * length * 0.01f;
		const uint32_t base = (uint32_t)vertices.size();
		float points[512][3];
		for (size_t k = 0; k < n; ++k)
		{
			const float u = (float)k / (float)(n - 1), envelope = 0.5f - fabsf(0.5f - u);
			const float off = envelope * (wave[0][0] * sinf(wave[0][1] * u + wave[0][2]) + wave[1][0] * sinf(wave[1][1] * u + wave[1][2]));
			points[k][0] = start[0] + d[0] * u + across[0] * off;
			points[k][1] = start[1] + d[1] * u + across[1] * off;
			points[k][2] = start[2] + d[2] * u;
		}
		for (size_t k = 0; k < n; ++k)
		{
			const Particle &p = s.particles[k];
			uint32_t r = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + 7u;
			auto rnd = [&r](const RandomValue &v)
			{
				r = r * 1664525u + 1013904223u;
				return v.low + (v.high - v.low) * ((r >> 8) / 16777216.0f);
			};
			(void)rnd(t.damping);
			const float size0 = rnd(t.size), sizeRate = rnd(t.sizeRate), sizeDamping = rnd(t.sizeDamping);
			const float scale = rnd(t.colorScale);
			const float age = std::max(0.0f, clockFrame - p.created);
			const float half = std::max(0.0f, size0 + sizeRate * dampedIntegral(sizeDamping, age));
			const float rel = p.life > 0 ? std::min(1.0f, age / p.life) : 1.0f;
			const int seg = rel < t.timeKeys[1] ? 0 : rel < t.timeKeys[2] ? 1 : 2;
			const float *ahead = points[k + 1 < n ? k + 1 : k], *behind = points[k + 1 < n ? k : k - 1];
			const float tangent[3] = {ahead[0] - behind[0], ahead[1] - behind[1], ahead[2] - behind[2]};
			const float toEye[3] = {view.eye[0] - points[k][0], view.eye[1] - points[k][1], view.eye[2] - points[k][2]};
			float side[3] = {tangent[1] * toEye[2] - tangent[2] * toEye[1], tangent[2] * toEye[0] - tangent[0] * toEye[2],
			                 tangent[0] * toEye[1] - tangent[1] * toEye[0]};
			const float len = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
			for (int c = 0; c < 3; ++c)
				side[c] = len > 1e-6f ? side[c] / len * half : 0.0f;
			LineVertex v;
			// (the vertex colours are bytes: the scaled colour at most 1)
			for (int c = 0; c < 4; ++c)
				v.color[c] = std::min(1.0f, std::max(0.0f, t.colorFunctions[seg * 2][c] * rel + t.colorFunctions[seg * 2 + 1][c]) *
				                                (c < 3 ? scale : 1.0f));
			v.uv[1] = length * (float)k / (float)(n - 1);
			for (int e = 0; e < 2; ++e)
			{
				for (int c = 0; c < 3; ++c)
					v.position[c] = points[k][c] + (e ? -side[c] : side[c]);
				v.uv[0] = (float)e;
				vertices.push_back(v);
			}
		}
		for (uint32_t k = 0; k + 1 < n; ++k)
		{
			const uint32_t q = base + 2 * k;
			const uint32_t quad[6] = {q, q + 1, q + 2, q + 1, q + 3, q + 2};
			indices.insert(indices.end(), quad, quad + 6);
		}
		static std::set<const Template *> logged;
		if (getenv("GGC_RA3_PARTICLES") && logged.insert(&t).second)
		{
			fprintf(stderr, "[ra3particles] %s: bolt of %u points, %.1f long (%s), waves %.1f %.2f %.2f / %.1f %.2f %.2f at %.2f, colour "
			        "%.2f %.2f %.2f %.2f\n", t.name.c_str(), (unsigned)n, length, s.aimed ? "at its target" : "start to end point",
			        wave[0][0], wave[0][1], wave[0][2], wave[1][0], wave[1][1], wave[1][2], along, vertices[base].color[0],
			        vertices[base].color[1], vertices[base].color[2], vertices[base].color[3]);
			fflush(stderr);
		}
	}
	if (indices.empty())
		return;
	static const char *const TECHNIQUES[] = {"Additive", "Additive", "AdditiveAlphaTest", "Alpha", "AlphaTest", "Multiplicative",
	                                         "AdditiveNoDepthTest", "AlphaNoDepthTest"};
	const char *technique = t.rawShader >= SHADER_ADDITIVE && t.rawShader <= SHADER_ALPHA_NO_DEPTH_TEST ? TECHNIQUES[t.rawShader]
	                      : t.rawShader == SHADER_W3D_ALPHA ? "Alpha" : "Additive";
	RA3Render::View v = view;
	v.time = RA3Render::effectTime();
	RA3Render::EffectDraw fx;
	if (!fx.begin("LineRenderers", technique, v))
		return;
	// (its positions are the view's in Red Alert 3, only Projection applied: here the world's, with the whole of it)
	fx.setMatrix("Projection", view.viewProj, 4);
	fx.texture("WW3D.MiscTexture", RA3Render::assetTexture(t.texture));
	if (indices.empty())
		return;
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(LineVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(LineVertex, uv)},
		{"COLOR0", VK8_ATTR_FLOAT4, offsetof(LineVertex, color)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(LineVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
	              (unsigned)indices.size(), 4);
}

struct SwarmVertex
{
	float position[3];
	float uv[2];
	float velocity[3];
};

/// (IDA round 7, 7.8: SwarmDrawModule, 0x6C2D50) the Swarm systems of one template (the nanites): each particle (at most
/// 256 a system) a quad -- its place, its corner (0 0, 0 1, 1 0, 1 1), its velocity -- that SwarmParticle.fx makes 1 wide,
/// stretched along the velocity by SpeedStretchAmount, faded by the speed from OpaqueSpeed (opaque) to TransparentSpeed
/// (gone). All five of Red Alert 3's have TransparentSpeed 0, the same as OpaqueSpeed: the shader's fade divides by 0 (in
/// Direct3D 9 every moving particle then fades out entirely); here they fade over the default 100 from OpaqueSpeed.
/// GGC_RA3_SWARM_FADE=raw: the data's speeds as they are
void drawSwarm(const System *const *systems, size_t count, const RA3Render::View &view, const RA3Render::Mat &viewMat)
{
	const Template &t = *systems[0]->t;
	static std::vector<SwarmVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();
	for (size_t i = 0; i < count; ++i)
	{
		const System &s = *systems[i];
		const size_t n = std::min<size_t>(256, s.particles.size());
		for (size_t k = 0; k < n; ++k)
		{
			const Particle &p = s.particles[k];
			const uint32_t first = (uint32_t)vertices.size();
			static const float CORNERS[4][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
			for (int c = 0; c < 4; ++c)
			{
				SwarmVertex v;
				memcpy(v.position, p.position, sizeof(v.position));
				v.uv[0] = CORNERS[c][0];
				v.uv[1] = CORNERS[c][1];
				memcpy(v.velocity, p.velocity, sizeof(v.velocity));
				vertices.push_back(v);
			}
			const uint32_t quad[6] = {first, first + 1, first + 2, first + 2, first + 1, first + 3};
			indices.insert(indices.end(), quad, quad + 6);
		}
	}
	if (indices.empty())
		return;
	RA3Render::EffectDraw fx;
	if (!fx.begin("SwarmParticle", "Default", view))
		return;
	static const bool raw = getenv("GGC_RA3_SWARM_FADE") && _stricmp(getenv("GGC_RA3_SWARM_FADE"), "raw") == 0;
	const float opaque = t.swarmOpaqueSpeed;
	const float transparent = raw || t.swarmTransparentSpeed > opaque ? t.swarmTransparentSpeed : opaque + 100.0f;
	fx.set("OpaqueSpeed", opaque);
	fx.set("TransparentSpeed", transparent);
	fx.set("SpeedStretchAmount", t.swarmStretch);
	fx.setMatrix("View", viewMat, 4);
	fx.setMatrix("ViewInverse", inverse(viewMat), 3);
	fx.setMatrix("WorldViewProjection", view.viewProj, 4);
	fx.texture("Particle.Draw.Texture", RA3Render::assetTexture(t.texture));
	if (t.swarmEnvironment)
		fx.texture("Particle.Draw.DetailTexture", RA3Render::assetTexture(t.swarmEnvironment));
	if (indices.empty())
		return;
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(SwarmVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(SwarmVertex, uv)},
		{"TEXCOORD1", VK8_ATTR_FLOAT3, offsetof(SwarmVertex, velocity)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(SwarmVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
	              (unsigned)indices.size(), 4);
	static std::set<const Template *> logged;
	if (getenv("GGC_RA3_PARTICLES") && logged.insert(&t).second)
	{
		const Particle &p = systems[0]->particles.empty() ? Particle() : systems[0]->particles[0];
		fprintf(stderr, "[ra3particles] %s: swarm of %u particles, attract %.3f, speeds %.1f..%.1f, stretch %.1f; the first at %.0f %.0f %.0f "
		        "(the system at %.0f %.0f %.0f), speed %.2f\n", t.name.c_str(), (unsigned)(vertices.size() / 4), t.swarmAttract,
		        opaque, transparent, t.swarmStretch, p.position[0], p.position[1], p.position[2], systems[0]->where.t[0],
		        systems[0]->where.t[1], systems[0]->where.t[2],
		        sqrtf(p.velocity[0] * p.velocity[0] + p.velocity[1] * p.velocity[1] + p.velocity[2] * p.velocity[2]));
		fflush(stderr);
	}
}

unsigned long long softDepth = 0;   // (soft particles) the scene's view-space depth while render() draws into the scene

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
	// (2026-10-29, test4) a MULTIPLY system's colours go in as 1 - colour: the GPU effects multiply by it inverted
	// (CommonParticle.fxh: SrcBlend ZERO, DestBlend INVSRCCOLOR), while the data's colours are for a plain multiply (white
	// leaves the ground as it is, as CPUParticle.fx's DESTCOLOR / ZERO: all 8 such systems start and end white). The bear's
	// roar (Soviet_BearGrowl: a red-brown shadow, not a black hole), the Iron Curtain's hit (FXIronCurtainHitDarkMatter:
	// dark red, not a cyan ring), the toxins (dark green). GGC_RA3_MULTIPLY_OLD=1: as they are
	static const bool multiplyOld = getenv("GGC_RA3_MULTIPLY_OLD") && getenv("GGC_RA3_MULTIPLY_OLD")[0] == '1';
	if (t.shaderType == SHADER_MULTIPLY && !multiplyOld)
		for (int s = 0; s < 3; ++s)
		{
			const float t0 = s == 0 ? std::min(t.timeKeys[0], -0.02f) : t.timeKeys[s];
			const float rawT1 = t.timeKeys[s + 1 < 4 ? s + 1 : 3];
			const float t1 = s == 2 ? std::max(std::min(rawT1, 1.0f), 1.02f) : (rawT1 <= 1.0f ? rawT1 : 1.0f);
			for (int c = 0; c < 3; ++c)
			{
				const float slope = -t.colorFunctions[s * 2][c];
				float offset = 1.0f - t.colorFunctions[s * 2 + 1][c];
				const float minEnd = std::min(slope * t0 + offset, slope * t1 + offset);
				if (minEnd < 5e-4f)
					offset += 5e-4f - minEnd;
				draw[4 + s * 8 + c] = slope;
				draw[4 + s * 8 + 4 + c] = offset;
			}
		}
	// (test4) a UseHouseColor system's colours times its player colour (the systems drawn together have the same: render)
	const float *house = systems[0]->house;
	if (house[0] != 1 || house[1] != 1 || house[2] != 1)
		for (int s = 0; s < 3; ++s)
			for (int c = 0; c < 3; ++c)
			{
				draw[4 + s * 8 + c] *= house[c];
				draw[4 + s * 8 + 4 + c] *= house[c];
			}
	memcpy(draw + 28, t.timeKeys, 16);
	draw[32] = (float)t.shaderType;
	draw[36] = t.speedMultiplier;
	// (IDA round 9, 9.6.1) a UseHouseColor system's ColorScale is 1
	const bool unitScale = systems[0]->houseScale;
	draw[40] = unitScale ? 1.0f : t.colorScale.low;
	draw[41] = unitScale ? 0.0f : t.colorScale.high - t.colorScale.low;
	fx.set("Particle.Draw", draw, 44);
	fx.define("Draw.ShaderType", (float)t.shaderType);
	// (soft particles) InGame.scrape turns them on before renderParticles (setbool Particle ReallyRenderSoftParticles true):
	// a particle fades where it meets what is behind it (GpuParticle.fx SoftParticlePixelShader: the scene's view-space
	// depth, WW3D.DepthTexture, over one particle size), unless its draw module says EnableSoftParticles="false" (54
	// systems); GGC_RA3_SOFT_PARTICLES=0: hard edges, as before
	static const bool softOn = !getenv("GGC_RA3_SOFT_PARTICLES") || getenv("GGC_RA3_SOFT_PARTICLES")[0] != '0';
	const unsigned long long depth = softOn && t.softParticles ? softDepth : 0;
	fx.define("ShouldDrawParticleSoft", depth ? 1.0f : 0.0f);
	if (depth)
		fx.texture("WW3D.DepthTexture", depth);
	// Particle.Physics: gravity, drift, velocity damping (minimum, spread)
	const float physics[12] = {0, 0, t.gravity, 0, t.drift[0], t.drift[1], t.drift[2], 0,
	                           t.damping.low, t.damping.high - t.damping.low, 0, 0};
	fx.set("Particle.Physics", physics, 12);
	// Particle.Update: (size, rate, damping), xy rotation, z rotation: minimum, spread
	static const bool particleParityOld = getenv("GGC_RA3_PARTICLE_PARITY_OLD") && getenv("GGC_RA3_PARTICLE_PARITY_OLD")[0] == '1';
	float startBonusMean = 0.0f;
	if (!particleParityOld && count > 0 && (t.startSizeRate.low != 0.0f || t.startSizeRate.high != 0.0f))
	{
		for (size_t i = 0; i < count; ++i)
			startBonusMean += 0.5f * systems[i]->startSizeBonus;
		startBonusMean /= (float)count;
	}
	const float moveScale = (particleParityOld || t.hasPhysics) ? 1.0f : 0.0f;
	if (moveScale == 0.0f)
	{
		const float zeroPhysics[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
		fx.set("Particle.Physics", zeroPhysics, 12);
	}
	const float update[24] = {
		t.size.low + startBonusMean, t.sizeRate.low, t.sizeDamping.low, 0,
		t.size.high - t.size.low, t.sizeRate.high - t.sizeRate.low, t.sizeDamping.high - t.sizeDamping.low, 0,
		t.angleXY.low, t.rateXY.low, t.dampingXY.low, 0,
		t.angleXY.high - t.angleXY.low, t.rateXY.high - t.rateXY.low, t.dampingXY.high - t.dampingXY.low, 0,
		t.angleZ.low, t.rateZ.low, t.dampingZ.low, 0,
		t.angleZ.high - t.angleZ.low, t.rateZ.high - t.rateZ.low, t.dampingZ.high - t.dampingZ.low, 0};
	fx.set("Particle.Update", update, 24);
	// (R10.16) the geometry particles' (a register each: minimums, spreads)
	const bool geometryParticles = t.effect.find("Perpendicular") != std::string::npos;
	const bool twoQuads = geometryParticles && (particleParityOld || t.geometry == GEOMETRY_TWO_QUADS);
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

	// the particles: 4 corners (5 with the centre, 9 for two concentric quads, 8 for geometry), indexed
	static std::vector<Vertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();
	const bool centred = t.geometry == GEOMETRY_CENTERED_QUAD && !geometryParticles;
	const bool concentric = t.geometry == GEOMETRY_TWO_CONCENTRIC_QUADS && !geometryParticles;
	// (R10.16) a TWO_QUADS geometry particle: its two quads (corners 0-3, 4-7); SIMPLE_QUAD perpendicular (e.g. JapSchoolgirl_BlastRays): 4 corners
	const unsigned corners = twoQuads ? 8 : concentric ? 9 : centred ? 5 : 4;
	// SPIR-V GpuParticle*_spv0 evaluates age = Fma(Time, 30.0f, -CreationFrame). Round gpuFrameFloor down so
	// (double)view.time * 30.0 - created >= 0 always holds (preventing negative birth age at large view.time),
	// and round gpuFrameCeil up so boundary-ULP dead particles never exceed relativeAge = 1.0 on GPU.
	const double exactGpuFrame = (double)view.time * (double)FRAMES_PER_SECOND;
	float gpuFrameFloor = (float)exactGpuFrame;
	if ((double)gpuFrameFloor > exactGpuFrame)
		gpuFrameFloor = std::nextafter(gpuFrameFloor, -INFINITY);
	float gpuFrameCeil = (float)exactGpuFrame;
	if ((double)gpuFrameCeil < exactGpuFrame)
		gpuFrameCeil = std::nextafter(gpuFrameCeil, INFINITY);
	vertices.reserve(total * corners);
	indices.reserve(total * (concentric ? 36 : (centred || twoQuads ? 12 : 6)));
	auto emitParticleVertices = [&](const Particle &p) {
		if (p.life <= 0.0f || gpuFrameCeil - p.created >= p.life * (1.0f - 1e-5f))
			return;
		const float created = std::min(p.created, gpuFrameFloor);
		const uint32_t first = (uint32_t)vertices.size();
		for (unsigned c = 0; c < corners; ++c)
		{
			Vertex v;
			memcpy(v.position, p.position, 12);
			v.life = p.life;
			for (int k = 0; k < 3; ++k)
				v.velocity[k] = p.velocity[k] * moveScale;
			v.created = created;
			v.seed = p.seed;
			v.index = (float)c;
			vertices.push_back(v);
		}
		if (twoQuads)
		{
			static const uint32_t QUADS[12] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
			for (uint32_t k : QUADS)
				indices.push_back(first + k);
		}
		else if (concentric)
		{
			static const uint32_t CONCENTRIC[36] = {
				5, 6, 4, 6, 7, 4, 7, 8, 4, 8, 5, 4,
				0, 1, 6, 0, 6, 5, 1, 2, 7, 1, 7, 6,
				2, 3, 8, 2, 8, 7, 3, 0, 5, 3, 5, 8
			};
			for (uint32_t k : CONCENTRIC)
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
	};
	if (t.sortParticles && total > 1 && total <= MAX_PARTICLES_PER_SYSTEM)
	{
		static std::vector<std::pair<float, const Particle *>> sorted;
		sorted.clear();
		sorted.reserve(total);
		const float dampMean = 0.5f * (t.damping.low + t.damping.high);
		for (size_t i = 0; i < count; ++i)
			for (const Particle &p : systems[i]->particles)
			{
				const float age = std::max(0.0f, gpuFrameFloor - p.created);
				const float moved = dampedIntegral(dampMean, age);
				const float dx = (p.position[0] + p.velocity[0] * moved + t.drift[0] * age) - view.eye[0];
				const float dy = (p.position[1] + p.velocity[1] * moved + t.drift[1] * age) - view.eye[1];
				const float dz = (p.position[2] + p.velocity[2] * moved + t.drift[2] * age + 0.5f * t.gravity * age * age) - view.eye[2];
				sorted.push_back(std::make_pair(dx * dx + dy * dy + dz * dz, &p));
			}
		std::sort(sorted.begin(), sorted.end(), [](const std::pair<float, const Particle *> &a, const std::pair<float, const Particle *> &b) {
			return a.first > b.first;
		});
		for (const auto &sp : sorted)
			emitParticleVertices(*sp.second);
	}
	else
	{
		for (size_t i = 0; i < count; ++i)
			for (const Particle &p : systems[i]->particles)
				emitParticleVertices(p);
	}
	if (indices.empty())
		return;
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
	const Sage::Asset *a = SageAssetManager::findAny(Sage::hash("FXParticleSystemTemplate"), instanceId);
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

namespace
{
int g_houseColor = -1;      // setHouseColor
}

void setHouseColor(int rgb)
{
	g_houseColor = rgb;
}

HouseColorScope::HouseColorScope(int rgb) : before(g_houseColor)
{
	g_houseColor = rgb;
}

HouseColorScope::~HouseColorScope()
{
	g_houseColor = before;
}

SystemId create(const Template *t, const RA3Render::Xform &where, float delayFrames, float lifeFrames)
{
	if (!t || !t->drawn || g.systems.size() >= MAX_SYSTEMS)
		return 0;
	std::unique_ptr<System> s(new System);
	// (2026-10-29, test4) UseHouseColor: the maker's player colour times the colours (the Vacuum Imploder's BeaconSmoke,
	// 0.5: pink for a red player; it was white). (IDA round 9, 9.6.1: 0x6B52E0) the factor is white and the player colour
	// mixed by HouseColorSaturation, (1 - s) + s x colour, not clamped (0: white), and the ColorScale becomes 1.
	// GGC_RA3_HOUSE_PARTICLES_OLD=1: white, as before; GGC_RA3_HOUSE_HSV=1: the saturation scaled in HSV, as before round 9
	static const bool houseOld = getenv("GGC_RA3_HOUSE_PARTICLES_OLD") && getenv("GGC_RA3_HOUSE_PARTICLES_OLD")[0] == '1';
	static const bool houseHsv = getenv("GGC_RA3_HOUSE_HSV") && getenv("GGC_RA3_HOUSE_HSV")[0] == '1';
	if (t->useHouseColor && g_houseColor >= 0 && !houseOld)
	{
		const float rgb[3] = {((g_houseColor >> 16) & 0xFF) / 255.0f, ((g_houseColor >> 8) & 0xFF) / 255.0f, (g_houseColor & 0xFF) / 255.0f};
		const float v = std::max(rgb[0], std::max(rgb[1], rgb[2]));
		const float sat = houseHsv ? std::max(0.0f, std::min(1.0f, t->houseSaturation)) : t->houseSaturation;
		for (int c = 0; c < 3; ++c)
			s->house[c] = houseHsv ? v - (v - rgb[c]) * sat : (1.0f - sat) + sat * rgb[c];
		s->houseScale = !houseHsv;
	}
	s->id = g.nextId++;
	if (!g.nextId)
		g.nextId = 1;
	s->t = t;
	s->where = where;
	for (int k = 0; k < 3; ++k)
		s->lastAt[k] = where.t[k];
	s->random = 2654435761u * s->id + 977u;
	s->start = s->nextBurst = std::max(0.0f, s->sample(t->initialDelay)) + std::max(0.0f, delayFrames);
	s->lifeLimit = lifeFrames;
	s->cylinderRadius = t->volumeValues[0];
	s->windMotion = t->windMotion;
	if (t->windMotion == 2)
	{
		s->windStart = t->windStartMin + (t->windStartMax - t->windStartMin) * s->rand01();
		s->windEnd = t->windEndMin + (t->windEndMax - t->windEndMin) * s->rand01();
		s->windRate = t->windChangeMin + (t->windChangeMax - t->windChangeMin) * s->rand01();
		s->windAngle = s->windStart + (s->windEnd - s->windStart) * s->rand01();
		s->windForward = s->rand01() >= 0.5f;
	}
	else if (t->windMotion == 3)
	{
		s->windRate = t->windChangeMin + (t->windChangeMax - t->windChangeMin) * s->rand01();
		s->windAngle = 6.2831853f * s->rand01();
	}
	if (t->lightning)
	{
		// (IDA round 7, 7.9: LightningDrawModule, made with the system) each wave's start values, its end values the start
		// plus the changes; the phases negative
		for (int k = 0; k < 2; ++k)
		{
			const RandomValue *r = t->lightningSets[k];
			s->bolt[k][0] = s->sample(r[0]);
			s->bolt[k][1] = s->bolt[k][0] + s->sample(r[1]);
			s->bolt[k][2] = s->sample(r[2]);
			s->bolt[k][3] = s->bolt[k][2] + s->sample(r[3]);
			s->bolt[k][4] = -s->sample(r[4]);
			s->bolt[k][5] = s->bolt[k][4] - s->sample(r[5]);
		}
	}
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
	++g.totalSystemsCreated;
	// Retail RA3 1.12 ParticleSystem::ctor (0x00A10F30): instantiate SlaveSystem immediately on creation so one-shot or
	// same-frame-stopped impact particle systems never lose their slave burst before attachSystems() runs in render().
	const char *hitLifeOldEnv = getenv("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
	if (!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1') && t->slaveId)
	{
		if (!t->slaveLooked)
		{
			t->slaveLooked = true;
			t->slave = findTemplate(t->slaveId);
			if (t->slave == t)
				t->slave = nullptr;
		}
		if (t->slave && g.systems.size() < MAX_SYSTEMS)
		{
			RA3Render::Xform slaveAt = where;
			float worldOff[3];
			RA3Render::qrot(where.q, t->slaveOffset, worldOff);
			for (int k = 0; k < 3; ++k)
				slaveAt.t[k] += worldOff[k];
			const SystemId slaveSysId = create(t->slave, slaveAt, delayFrames, lifeFrames);
			if (System *master = findSystem(id))
				master->slave = slaveSysId;
		}
	}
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
	{
		s->stopped = true;
		const char *hitLifeOldEnv = getenv("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
		if (!(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1') && s->slave)
			if (System *sl = findSystem(s->slave))
				sl->stopped = true;
	}
}

void pause(SystemId id, bool paused)
{
	if (System *s = findSystem(id))
		s->paused = paused;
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
	return h ? SageAssetManager::findAny(Sage::hash(type), h) : nullptr;
}

const Sage::Asset *referencedAudio(const Sage::Asset &a, uint32_t slot)
{
	if (const Sage::Asset *r = a.reference(slot))
		return r;
	const uint32_t h = u32(a, slot);
	if (!h)
		return nullptr;
	if (const Sage::Asset *r = SageAssetManager::findAny(Sage::hash("AudioEvent"), h))
		return r;
	if (const Sage::Asset *r = SageAssetManager::findAny(Sage::hash("Multisound"), h))
		return r;
	return SageAssetManager::findAny(Sage::hash("AudioEventOverridable"), h);
}

std::string stringAt(const Sage::Asset &a, uint32_t slot)
{
	const uint32_t len = u32(a, slot), p = follow(a, slot + 4);
	if (len && p && p + len <= a.size)
		return std::string((const char *)a.data + p, len);
	return std::string();
}

uint32_t fxRandNext()
{
	static uint32_t s_rand = 12345u;
	s_rand = s_rand * 1664525u + 1013904223u;
	return s_rand;
}

float fxRand01()
{
	return (fxRandNext() >> 8) / 16777216.0f;
}

void mtxToQuat(const Matrix3D &mtx, float outQ[4])
{
	float rows[3][3];
	for (int i = 0; i < 3; ++i)
	{
		float len = 0;
		for (int k = 0; k < 3; ++k)
		{
			rows[i][k] = mtx[k][i];
			len += rows[i][k] * rows[i][k];
		}
		len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
		for (int k = 0; k < 3; ++k)
			rows[i][k] *= len;
	}
	RA3Render::quatFromRows(rows, outQ);
}

bool lookupObjectBoneWorld(const Object *obj, const std::string &boneName, RA3Render::Xform &outWhere)
{
	if (!obj || boneName.empty())
		return false;
	Drawable *draw = obj->getDrawable();
	if (!draw)
		return false;
	Coord3D bonePos;
	Matrix3D boneMtx;
	Int found = draw->getCurrentClientBonePositions(boneName.c_str(), 0, &bonePos, &boneMtx, 1);
	if (found <= 0)
		found = draw->getCurrentClientBonePositions(boneName.c_str(), 1, &bonePos, &boneMtx, 1);
	if (found <= 0)
		return false;
	Coord3D worldPos;
	Matrix3D worldMtx;
	obj->convertBonePosToWorldPos(&bonePos, &boneMtx, &worldPos, &worldMtx);
	outWhere.t[0] = worldPos.x;
	outWhere.t[1] = worldPos.y;
	outWhere.t[2] = worldPos.z;
	mtxToQuat(worldMtx, outWhere.q);
	return true;
}

Int fxEngineCondition(const char *ra3Name)
{
	if (!ra3Name || !*ra3Name)
		return -1;
	if (!strcmp(ra3Name, "STRUCTURE_UNPACKING"))
		return MODELCONDITION_PARTIALLY_CONSTRUCTED;
	return ModelConditionFlags::getSingleBitFromName(ra3Name);
}

bool checkNuggetModelConditions(const Sage::TokenObject &n, const char *field, const Object *obj, bool required)
{
	if (!obj)
		return true;
	const Drawable *draw = obj->getDrawable();
	static const ModelConditionFlags s_emptyCond;
	const ModelConditionFlags &cur = draw ? draw->getModelConditionFlags() : s_emptyCond;
	const std::vector<uint32_t> bits = n.getFlags(field, Sage::ModelConditionWords);
	for (size_t w = 0; w < bits.size(); ++w)
	{
		if (!bits[w])
			continue;
		for (int b = 0; b < 32; ++b)
		{
			if (!((bits[w] >> b) & 1u))
				continue;
			const char *name = Sage::enumName(Sage::ModelConditionNames, (int)(w * 32 + b));
			const Int engBit = fxEngineCondition(name);
			const bool has = engBit >= 0 && cur.test(engBit);
			if (required && !has)
				return false;
			if (!required && has)
				return false;
		}
	}
	return true;
}

uint32_t rawGameObjectHash(const Object *obj)
{
	if (!obj || !obj->getTemplate())
		return 0;
	const char *tn = obj->getTemplate()->getName().str();
	if (_strnicmp(tn, "RA3_", 4) == 0 || _strnicmp(tn, "RAU:", 4) == 0)
		tn += 4;
	return Sage::instanceHash(tn);
}

bool objHasRa3Kind(const Object *obj, int bit, const char *kindName)
{
	if (!obj || !obj->getTemplate())
		return false;
	const ThingTemplate *tt = obj->getTemplate();
	if (tt->hasRA3KindOf())
		return tt->hasRA3KindOfBit(bit);
	if (kindName && *kindName)
		if (SageAssetManager *mgr = SageAssetManager::forEngineName(tt->getName().str()))
			return mgr->gameObjectKindOf(tt->getName().str(), kindName) != FALSE;
	return false;
}

bool evalFxObjectFilter(const Sage::TokenObject &f, const Object *obj, const Object *refObj)
{
	if (!f.valid() || !obj)
		return true;
	const uint32_t objHash = rawGameObjectHash(obj);
	for (uint32_t exId : f.ids("ExcludeThing"))
		if (exId && exId == objHash)
			return false;
	const std::vector<uint32_t> exKinds = f.getFlags("Exclude", Sage::KindOfWords);
	for (size_t w = 0; w < exKinds.size(); ++w)
		if (exKinds[w])
			for (int b = 0; b < 32; ++b)
				if ((exKinds[w] >> b) & 1u)
				{
					const int bit = (int)(w * 32 + b);
					if (objHasRa3Kind(obj, bit, Sage::enumName(Sage::KindOfNames, bit)))
						return false;
				}
	const std::vector<uint32_t> exSt = f.getFlags("StatusBitFlagsExclude", Sage::ObjectStatusWords);
	for (size_t w = 0; w < exSt.size(); ++w)
		if (exSt[w])
			for (int b = 0; b < 32; ++b)
				if ((exSt[w] >> b) & 1u)
					if (const char *sn = Sage::enumName(Sage::ObjectStatusNames, (int)(w * 32 + b)))
					{
						const Int sb = ObjectStatusMaskType::getSingleBitFromName(sn);
						if (sb >= 0 && obj->getStatusBits().test(sb))
							return false;
					}
	const std::vector<uint32_t> reqSt = f.getFlags("StatusBitFlags", Sage::ObjectStatusWords);
	for (size_t w = 0; w < reqSt.size(); ++w)
		if (reqSt[w])
			for (int b = 0; b < 32; ++b)
				if ((reqSt[w] >> b) & 1u)
					if (const char *sn = Sage::enumName(Sage::ObjectStatusNames, (int)(w * 32 + b)))
					{
						const Int sb = ObjectStatusMaskType::getSingleBitFromName(sn);
						if (sb < 0 || !obj->getStatusBits().test(sb))
							return false;
					}
	const std::vector<uint32_t> relWords = f.getFlags("Relationship", 1);
	const uint32_t rel = relWords.empty() ? 0u : relWords[0];
	if (rel && refObj)
	{
		const bool samePlayer = refObj->getControllingPlayer() && refObj->getControllingPlayer() == obj->getControllingPlayer();
		const Relationship r = refObj->getRelationship(obj);
		bool relOk = false;
		if ((rel & 1u) && r == ALLIES) relOk = true;
		if ((rel & 2u) && r == ENEMIES) relOk = true;
		if ((rel & 4u) && r == NEUTRAL) relOk = true;
		if ((rel & 8u) && samePlayer) relOk = true;
		if (!relOk)
			return false;
	}
	const int rule = f.has("Rule") ? f.getInt("Rule", 3) : 3;
	if (rule == 0) // UNPARSED
		return false;
	bool matchedThing = false;
	const std::vector<uint32_t> incThings = f.ids("IncludeThing");
	for (uint32_t id : incThings)
		if (id && id == objHash)
			matchedThing = true;
	const std::vector<uint32_t> incKinds = f.getFlags("Include", Sage::KindOfWords);
	bool anyIncKindBit = false, anyIncKindMatch = false, allIncKindMatch = true;
	for (size_t w = 0; w < incKinds.size(); ++w)
		if (incKinds[w])
			for (int b = 0; b < 32; ++b)
				if ((incKinds[w] >> b) & 1u)
				{
					anyIncKindBit = true;
					const int bit = (int)(w * 32 + b);
					if (objHasRa3Kind(obj, bit, Sage::enumName(Sage::KindOfNames, bit)))
						anyIncKindMatch = true;
					else
						allIncKindMatch = false;
				}
	if (rule == 2) // ANY
		return matchedThing || anyIncKindMatch;
	if (rule == 1) // ALL
	{
		if (matchedThing)
			return true;
		if (anyIncKindBit)
			return allIncKindMatch;
		return incThings.empty();
	}
	// NONE (3)
	if (matchedThing || anyIncKindMatch)
		return false;
	return true;
}

bool checkBaseFxNugget(const Sage::Asset &a, uint32_t n, uint32_t idx, std::vector<Sage::TokenObject> &items,
                       const Object *primary, const Object *secondaryObj)
{
	if (n + 43 > a.size)
		return true;
	// Weather (+20): 6 = INVALID (any weather); 0 = NORMAL, 1 = SNOWY...
	const int weather = (int)u32(a, n + 20);
	if (weather != 6 && weather >= 0 && TheGlobalData && (int)TheGlobalData->m_weather != weather)
		return false;

	auto getTok = [&]() -> const Sage::TokenObject * {
		if (items.empty())
			items = Sage::TokenObject::root(a).list("NuggetList");
		return idx < items.size() ? &items[idx] : nullptr;
	};

	if (primary)
	{
		// PlayIfSourceIsStealthed (+42, default false): skip if stealthed & undetected enemy/neutral to observed player
		if (!a.data[n + 42])
		{
			const ObjectStatusMaskType &st = primary->getStatusBits();
			if (st.test(OBJECT_STATUS_STEALTHED) && !st.test(OBJECT_STATUS_DETECTED) && !st.test(OBJECT_STATUS_DISGUISED))
			{
				const Player *obs = rts::getObservedOrLocalPlayer();
				if (obs && primary->getTeam() && obs->getRelationship(primary->getTeam()) != ALLIES)
					return false;
			}
		}
		if (follow(a, n + 12))
			if (const Sage::TokenObject *tok = getTok())
				if (!checkNuggetModelConditions(*tok, "RequiredSourceModelConditions", primary, true))
					return false;
		if (follow(a, n + 16))
			if (const Sage::TokenObject *tok = getTok())
				if (!checkNuggetModelConditions(*tok, "ExcludedSourceModelConditions", primary, false))
					return false;
		if (follow(a, n + 28))
			if (const Sage::TokenObject *tok = getTok())
				if (!evalFxObjectFilter(tok->object("SourceObjectFilter"), primary, secondaryObj))
					return false;
		const uint32_t disCount = u32(a, n + 32), disArr = follow(a, n + 36);
		for (uint32_t k = 0; disArr && k < disCount && k < 16; ++k)
		{
			const int dv = (int)u32(a, disArr + 4 * k);
			if (const char *dn = Sage::enumName(Sage::DisabledTypeNames, dv))
			{
				const Int db = DisabledMaskType::getSingleBitFromName(dn);
				if (db >= 0 && db < DISABLED_COUNT && primary->isDisabledByType((DisabledType)db))
					return false;
			}
		}
	}
	if (secondaryObj)
	{
		if (follow(a, n + 4))
			if (const Sage::TokenObject *tok = getTok())
				if (!checkNuggetModelConditions(*tok, "RequiredSecondaryModelConditions", secondaryObj, true))
					return false;
		if (follow(a, n + 8))
			if (const Sage::TokenObject *tok = getTok())
				if (!checkNuggetModelConditions(*tok, "ExcludedSecondaryModelConditions", secondaryObj, false))
					return false;
		if (follow(a, n + 24))
			if (const Sage::TokenObject *tok = getTok())
				if (!evalFxObjectFilter(tok->object("SecondaryObjectFilter"), secondaryObj, primary))
					return false;
	}
	return true;
}

void particleNugget(const Sage::Asset &a, uint32_t n, const RA3Render::Xform &whereIn, const float *targetIn,
                    const Object *primary, const Object *secondaryObj)
{
	const Sage::Asset *ta = referenced(a, n + 44, "FXParticleSystemTemplate");
	const Template *t = ta ? findTemplate(ta->instanceId) : nullptr;
	if (!t || !t->drawn)
		return;
	int count = (int)u32(a, n + 48);
	count = count < 1 ? 1 : count > 16 ? 16 : count;
	const std::string createBone = stringAt(a, n + 52);
	const std::string targetBone = stringAt(a, n + 60);
	const float targetCoeff = f32(a, n + 68);
	const float systemLife = f32(a, n + 72) * FRAMES_PER_SECOND;    // Time: seconds
	const float rotAngles[3] = {f32(a, n + 76), f32(a, n + 80), f32(a, n + 84)};
	float offset[3];
	for (int k = 0; k < 3; ++k)
		offset[k] = f32(a, n + 88 + 4 * k);
	const uint32_t targetOffsetPtr = follow(a, n + 100);
	const RandomValue radius = randomAt(a, n + 104), height = randomAt(a, n + 116), delay = randomAt(a, n + 128);
	bool orient = a.data[n + 140] != 0;
	const bool ricochet = a.data[n + 141] != 0;
	const bool atGround = a.data[n + 142] != 0;
	const bool rawUseTarget = a.data[n + 143] != 0;
	const bool setTargetMatrix = a.data[n + 144] != 0;

	RA3Render::Xform baseWhere = whereIn;
	if (!createBone.empty())
	{
		const Object *boneOwner = (rawUseTarget && secondaryObj) ? secondaryObj : primary;
		lookupObjectBoneWorld(boneOwner, createBone, baseWhere);
	}

	float targetPos[3] = {0, 0, 0};
	bool hasTarget = false;
	if (targetIn)
	{
		memcpy(targetPos, targetIn, sizeof(targetPos));
		hasTarget = true;
	}
	else if (secondaryObj)
	{
		targetPos[0] = secondaryObj->getPosition()->x;
		targetPos[1] = secondaryObj->getPosition()->y;
		targetPos[2] = secondaryObj->getPosition()->z;
		hasTarget = true;
	}
	if (!targetBone.empty() && secondaryObj)
	{
		RA3Render::Xform tbWhere;
		if (lookupObjectBoneWorld(secondaryObj, targetBone, tbWhere))
		{
			memcpy(targetPos, tbWhere.t, sizeof(targetPos));
			hasTarget = true;
		}
	}
	if (hasTarget && targetOffsetPtr && targetOffsetPtr + 12 <= a.size)
	{
		for (int k = 0; k < 3; ++k)
			targetPos[k] += f32(a, targetOffsetPtr + 4 * k);
	}
	if (ricochet && hasTarget)
	{
		// OpenCNC (Soviet Playtest-20 S5): ActiveBody::ra3DamageFX passes secondaryObj = shooter (targetPos) and baseWhere = hitPos;
		// Ricochet="true" (BulletHitAlliesSpark/Flash in FX_BulletHitSoviet) sprays OUTWARD from the hit surface toward the shooter!
		static const bool hammerMgOld = getenv("GGC_RA3_HAMMER_MG_HITFX_OLD") && getenv("GGC_RA3_HAMMER_MG_HITFX_OLD")[0] == '1';
		const float dx = hammerMgOld ? (baseWhere.t[0] - targetPos[0]) : (targetPos[0] - baseWhere.t[0]);
		const float dy = hammerMgOld ? (baseWhere.t[1] - targetPos[1]) : (targetPos[1] - baseWhere.t[1]);
		if (dx * dx + dy * dy > 1e-6f)
		{
			RA3Render::qaxis(0, 0, 1, atan2f(dy, dx), baseWhere.q);
			orient = true;
		}
	}
	const bool useTarget = rawUseTarget && hasTarget;
	static const bool manCannonOld = getenv("GGC_RA3_MANCANNON_FX_BONE_OLD") && getenv("GGC_RA3_MANCANNON_FX_BONE_OLD")[0] == '1';
	auto sample = [](const RandomValue &v) {
		if (v.type == DIST_CONSTANT) return v.low;
		if (!manCannonOld && v.low >= v.high) return v.high;
		return v.low + (v.high - v.low) * fxRand01();
	};
	for (int i = 0; i < count; ++i)
	{
		RA3Render::Xform x = baseWhere;
		if (!orient)
		{
			x.q[0] = x.q[1] = x.q[2] = 0;
			x.q[3] = 1;
		}
		if (setTargetMatrix && hasTarget)
		{
			const float dx = targetPos[0] - x.t[0], dy = targetPos[1] - x.t[1], dz = targetPos[2] - x.t[2];
			const float flat = sqrtf(dx * dx + dy * dy);
			if (flat > 1e-5f || fabsf(dz) > 1e-5f)
			{
				float qYaw[4], qPitch[4];
				RA3Render::qaxis(0, 0, 1, atan2f(dy, dx), qYaw);
				RA3Render::qaxis(0, 1, 0, -atan2f(dz, flat), qPitch);
				RA3Render::qmul(qYaw, qPitch, x.q);
			}
		}
		if (rotAngles[0] != 0.0f || rotAngles[1] != 0.0f || rotAngles[2] != 0.0f)
		{
			static const float AXES[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
			for (int axis = 0; axis < 3; ++axis)
				if (rotAngles[axis] != 0.0f)
				{
					float qr[4], tmp[4];
					RA3Render::qaxis(AXES[axis][0], AXES[axis][1], AXES[axis][2], rotAngles[axis], qr);
					RA3Render::qmul(x.q, qr, tmp);
					memcpy(x.q, tmp, sizeof(x.q));
				}
		}
		float off[3] = {offset[0], offset[1], offset[2]};
		const float r = sample(radius);
		if (r != 0)
		{
			const float angle = 6.2831853f * fxRand01();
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
		const SystemId id = create(t, x, std::max(0.0f, sample(delay)), systemLife);
		if (System *s = useTarget ? findSystem(id) : nullptr)
		{
			s->aimed = true;
			for (int k = 0; k < 3; ++k)
				s->target[k] = x.t[k] + targetCoeff * (targetPos[k] - x.t[k]);
		}
	}
}

} // namespace

/// (V4, step 3) TerrainScorchFXNugget (55 in the data, the explosions'): a scorch mark on the ground there (none on the
/// water). Type (+44, TerrainScorchType, numbered from -1: RANDOM -1, SCORCH_1..16 0..15, TERRAIN_MAPPED 16), Radius
/// (+48), RandomRange (+52: Low, High). TERRAIN_MAPPED: one of the marks ScorchMarkSettings lists for the terrain class there (TerrainAssetStore);
/// a class it does not list, and RANDOM without a range: SCORCH_1..4
static void scorchNugget(const Sage::Asset &a, uint32_t n, const RA3Render::Xform &where)
{
	const float x = where.t[0], y = where.t[1];
	if (TheTerrainLogic && TheTerrainLogic->isUnderwater(x, y))
		return;
	static uint32_t random = 12345u;
	auto pick = [](int lo, int hi) {
		random = random * 1664525u + 1013904223u;
		return hi > lo ? lo + (int)((random >> 8) % (uint32_t)(hi - lo + 1)) : lo;
	};
	int type = (int)u32(a, n + 44);
	const float radius = f32(a, n + 48);
	if (type == 16)
	{
		static std::map<int, std::vector<int>> byClass;
		static bool read = false;
		if (!read)
		{
			read = true;
			const Sage::Asset *s = TheSageAssetManager ? TheSageAssetManager->find("ScorchMarkSettings", "Settings_ScorchMarks") : nullptr;
			if (s)
				for (const Sage::TokenObject &m : Sage::TokenObject::root(*s).list("ScorchMarkSetting"))
				{
					std::vector<int> &marks = byClass[m.getInt("TerrainClass", 0)];
					for (uint32_t off : m.valueList("Scorch"))
						marks.push_back((int)m.u32At(off) + 1);
				}
			fprintf(stderr, "[ra3fx] scorch marks for %d terrain classes%s\n", (int)byClass.size(), s ? "" : " (no ScorchMarkSettings)");
			fflush(stderr);
		}
		const auto it = byClass.find(RA3TerrainRender::terrainClassAt(x, y));
		type = it != byClass.end() && !it->second.empty() ? it->second[pick(0, (int)it->second.size() - 1)] : pick(1, 4);
	}
	else if (type < 0)
	{
		int lo = 1, hi = 4;
		if (const uint32_t r = follow(a, n + 52))
		{
			lo = (int)u32(a, r) + 1;
			hi = (int)u32(a, r + 4) + 1;
		}
		type = pick(lo, hi);
	}
	else
		type += 1;
	RA3TerrainRender::addScorch(x, y, radius, type);
}

/// (V4, step 3) an FXList's DynamicDecal (DynamicDecalFXNugget, through the compiled layout): a decal on the ground there
/// (not on water when OnlyIfOnLand), turned with the source (OrientToObject), Offset from it. Its Color is 0..255: the
/// dark marks (impacts, footprints, holes: FXNukeMarkA...) are white masks given 1 1 1, a toxic pool 25 255 25, a sand
/// splash 255 183 90; Size is the square's side (the irradiation's, 200, for its damage Radius 80; the survey grid's,
/// 400, for its VisionRange 300)
static void decalNugget(const Sage::TokenObject &n, const RA3Render::Xform &where)
{
	const std::string texture = n.getString("Decal");
	if (texture.empty())
		return;
	RA3TerrainRender::DecalSpec d;
	d.texture = texture.c_str();
	d.additive = n.getInt("Shader", 0) == 1;
	d.size = n.getFloat("Size", 10);
	d.opacityStart = n.getFloat("OpacityStart", 0);
	d.opacityPeak = n.getFloat("OpacityPeak", 1);
	d.opacityEnd = n.getFloat("OpacityEnd", 0);
	d.fadeOne = n.getFloat("OpacityFadeTimeOne", 0);
	d.fadeTwo = n.getFloat("OpacityFadeTimeTwo", 0);
	d.peakTime = n.getFloat("OpacityPeakTime", 0);
	d.delay = n.getFloat("StartingDelay", 0);
	d.lifetime = n.getFloat("Lifetime", 1);
	const Sage::TokenObject color = n.object("Color");
	if (color.valid())
	{
		d.color[0] = color.getFloat("R", 255) / 255.0f;
		d.color[1] = color.getFloat("G", 255) / 255.0f;
		d.color[2] = color.getFloat("B", 255) / 255.0f;
	}
	// the source's heading (the quaternion's turn about Z)
	const float *q = where.q;
	const float yaw = n.getBool("OrientToObject", true) ? atan2f(2 * (q[3] * q[2] + q[0] * q[1]), 1 - 2 * (q[1] * q[1] + q[2] * q[2])) : 0.0f;
	d.angle = yaw;
	float x = where.t[0], y = where.t[1];
	const Sage::TokenObject offset = n.object("Offset");
	if (offset.valid())
	{
		const float ox = offset.getFloat("x", 0), oy = offset.getFloat("y", 0);
		x += ox * cosf(yaw) - oy * sinf(yaw);
		y += ox * sinf(yaw) + oy * cosf(yaw);
	}
	Real seaZ = 0;
	if (n.getBool("OnlyIfOnLand") && TheTerrainLogic && TheTerrainLogic->isUnderwater(x, y, &seaZ))
		return;
	RA3TerrainRender::addDecal(x, y, d);
}

void playFXList(uint32_t fxListId, const RA3Render::Xform &where, int depth, const float *target,
                const Object *primary, const Object *secondaryObj)
{
	const Sage::Asset *a = SageAssetManager::findAny(Sage::hash("FXList"), fxListId);
	if (!a || !a->data || a->size < 28 || depth > 4)
		return;
	SageAssetManager *ownerMgr = SageAssetManager::ownerOf(a);
	Sage::ScopedGame sg(ownerMgr ? ownerMgr->game() : Sage::currentGame());

	// FXList.@PlayEvenIfShrouded (+24, default false): check shroud when called directly outside FXList::doFX*
	static const bool shroudOff = getenv("GGC_RA3_FX_SHROUD") && getenv("GGC_RA3_FX_SHROUD")[0] == '0';
	const bool playEvenIfShrouded = a->data[24] != 0;
	if (!shroudOff && !playEvenIfShrouded && ThePartitionManager)
	{
		if (const Player *obs = rts::getObservedOrLocalPlayer())
		{
			const Int pIdx = obs->getPlayerIndex();
			const char *hitLifeOldEnv = getenv("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
			const bool hitLifeNew = !(hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1');
			if (primary && !(hitLifeNew && (primary->isEffectivelyDead() || primary->isDestroyed() ||
			    primary->isKindOf(KINDOF_PROJECTILE) || primary->friend_getPartitionData() == nullptr ||
			    primary->friend_getPartitionData()->friend_getCoiInUseCount() == 0)))
			{
				if (primary->getShroudedStatus(pIdx) > OBJECTSHROUD_PARTIAL_CLEAR)
					return;
			}
			else
			{
				const Coord3D c = {where.t[0], where.t[1], where.t[2]};
				if (ThePartitionManager->getShroudStatusForPlayer(pIdx, &c) != CELLSHROUD_CLEAR)
					return;
			}
		}
	}

	// FXList.@CullTracking (+4 Time sec), @CullTrackingMin (+8), @CullTrackingMax (+12) -- 0x0053A6F0
	const float cullWindowSec = f32(*a, 4);
	if (cullWindowSec > 0.0f)
	{
		const int cullMin = (int)u32(*a, 8), cullMax = (int)u32(*a, 12);
		std::deque<double> &hist = g.fxCullTimes[a->instanceId];
		while (!hist.empty() && g.clock - hist.front() > (double)cullWindowSec)
			hist.pop_front();
		const int cur = (int)hist.size();
		if (cur > cullMax)
			return;
		if (cur > cullMin && cullMax > cullMin)
		{
			const float cullProb = (float)(cur - cullMin) / (float)(cullMax - cullMin);
			if (fxRand01() < cullProb)
				return;
		}
		hist.push_back(g.clock);
	}

	++g.totalFxListsPlayed;
	static const uint32_t PARTICLES = Sage::hash("ParticleSystemFXNugget"), SOUND = Sage::hash("SoundFXNugget"),
	                      SHAKE = Sage::hash("ViewShakeFXNugget"), AT_BONE = Sage::hash("FXListAtBonePosFXNugget"),
	                      SCORCH = Sage::hash("TerrainScorchFXNugget"), DECAL = Sage::hash("DynamicDecalFXNugget"),
	                      CAM_SHAKE_VOL = Sage::hash("CameraShakerVolumeFXNugget"), EVA_NUG = Sage::hash("EvaEventFXNugget"),
	                      RAY_EFFECT = Sage::hash("RayEffectFXNugget"), LIGHT_PULSE = Sage::hash("LightPulseFXNugget"),
	                      ATTACHED_MDL = Sage::hash("AttachedModelFXNugget"), SYS_BONE = Sage::hash("FXParticleSysBoneNugget"),
	                      LASER_FX = Sage::hash("LaserFXNugget"), TINT_DRAW = Sage::hash("TintDrawableFXNugget"),
	                      FORCE_FB = Sage::hash("ForceFeedbackFXNugget");
	const uint32_t count = u32(*a, 16), list = follow(*a, 20);
	std::vector<Sage::TokenObject> items;
	static const bool waterLandOff = getenv("GGC_RA3_FX_WATERLAND") && getenv("GGC_RA3_FX_WATERLAND")[0] == '0';
	int onWater = -1;
	auto water = [&]() {
		if (onWater < 0)
			onWater = TheTerrainLogic && TheTerrainLogic->isUnderwater(where.t[0], where.t[1]) ? 1 : 0;
		return onWater == 1;
	};
	for (uint32_t i = 0; list && i < count && i < 64; ++i)
	{
		const uint32_t n = follow(*a, list + 4 * i);
		if (!n)
			continue;
		const uint32_t type = u32(*a, n);
		if (!waterLandOff && n + 42 <= a->size && a->data[n + 41] && water())
			continue;
		if (!waterLandOff && type == PARTICLES && n + 146 <= a->size && a->data[n + 145] && !water())
			continue;
		if (!checkBaseFxNugget(*a, n, i, items, primary, secondaryObj))
			continue;

		if (type == PARTICLES)
			particleNugget(*a, n, where, target, primary, secondaryObj);
		else if (type == SOUND)
		{
			const Sage::Asset *ev = referencedAudio(*a, n + 44);
			if (ev && TheAudio)
			{
				AudioEventRTS sound(AsciiString(ev->instanceName()));
				if (primary && primary->getControllingPlayer())
					sound.setPlayerIndex(primary->getControllingPlayer()->getPlayerIndex());
				const Coord3D pos = {where.t[0], where.t[1], where.t[2]};
				sound.setPosition(&pos);
				TheAudio->addAudioEvent(&sound);
			}
		}
		else if (type == EVA_NUG)
		{
			// EvaEventFXNugget (0x0053D790): +44 EvaEventOwner, +48 EvaEventAlly, +52 EvaEventEnemy
			uint32_t slotOff = n + 44;
			if (primary && primary->getControllingPlayer())
			{
				if (const Player *obs = rts::getObservedOrLocalPlayer())
				{
					if (obs == primary->getControllingPlayer())
						slotOff = n + 44;
					else if (primary->getTeam() && obs->getRelationship(primary->getTeam()) == ALLIES)
						slotOff = n + 48;
					else
						slotOff = n + 52;
				}
			}
			if (const Sage::Asset *ev = referenced(*a, slotOff, "EvaEvent"))
				if (TheEva)
					TheEva->playRA3(AsciiString(ev->instanceName()));
		}
		else if (type == CAM_SHAKE_VOL)
		{
			// CameraShakerVolumeFXNugget (0x005296C0): +44 Radius, +48 Duration (s), +52 Amplitude (rad)
			const float radius = f32(*a, n + 44);
			const float duration = f32(*a, n + 48);
			const float amplitude = f32(*a, n + 52);
			if (radius > 0.0f && duration > 0.0f && amplitude > 0.0f)
				CameraShakerSystem.Add_Camera_Shake(Vector3(where.t[0], where.t[1], where.t[2]), radius, duration, amplitude);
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
		else if (type == SCORCH)
			scorchNugget(*a, n, where);
		else if (type == DECAL)
		{
			if (items.empty())
				items = Sage::TokenObject::root(*a).list("NuggetList");
			if (i < items.size() && items[i].isType("DynamicDecalFXNugget"))
				decalNugget(items[i], where);
		}
		else if (type == AT_BONE)
		{
			// FXListAtBonePosFXNugget (0x0053D840): +44 FX, +48 Bone
			if (const Sage::Asset *fx = referenced(*a, n + 44, "FXList"))
			{
				const std::string bone = stringAt(*a, n + 48);
				bool playedAtBone = false;
				if (primary && primary->getDrawable() && !bone.empty())
				{
					Drawable *draw = primary->getDrawable();
					Coord3D bonePos[40];
					Matrix3D boneMtx[40];
					for (Int startIdx = 0; startIdx <= 1; ++startIdx)
					{
						const Int found = draw->getCurrentClientBonePositions(bone.c_str(), startIdx, bonePos, boneMtx, 40);
						for (Int bi = 0; bi < found; ++bi)
						{
							Coord3D wp;
							Matrix3D wm;
							primary->convertBonePosToWorldPos(&bonePos[bi], &boneMtx[bi], &wp, &wm);
							RA3Render::Xform bw;
							bw.t[0] = wp.x;
							bw.t[1] = wp.y;
							bw.t[2] = wp.z;
							mtxToQuat(wm, bw.q);
							playFXList(fx->instanceId, bw, depth + 1, target, primary, secondaryObj);
							playedAtBone = true;
						}
					}
				}
				if (!playedAtBone)
					playFXList(fx->instanceId, where, depth + 1, target, primary, secondaryObj);
			}
		}
		else if (type == ATTACHED_MDL)
		{
			// AttachedModelFXNugget (0x005297A0): +44 Model (W3DContainer), +48 ExpireTimer (s), +52 RandomlyRotate (bool)
			const Sage::Asset *mdlAsset = referenced(*a, n + 44, "W3DContainer");
			const RA3Render::Model *mdl = mdlAsset ? RA3Render::model(mdlAsset->instanceId) : nullptr;
			const float expireSec = f32(*a, n + 48);
			const bool randRot = n + 53 <= a->size && a->data[n + 52] != 0;
			if (mdl && expireSec > 0.0f && g.attachedModels.size() < 256)
			{
				State::AttachedModel am;
				am.model = mdl;
				am.expireClock = g.clock + (double)expireSec;
				am.teamRGB = primary ? ((unsigned)primary->getIndicatorColor() & 0xFFFFFFu) : 0u;
				RA3Render::Xform w = where;
				if (randRot)
				{
					float qz[4], qy[4], qx[4], tmp[4];
					RA3Render::qaxis(0, 0, 1, 6.2831853f * fxRand01(), qz);
					RA3Render::qaxis(0, 1, 0, 6.2831853f * fxRand01(), qy);
					RA3Render::qaxis(1, 0, 0, 6.2831853f * fxRand01(), qx);
					RA3Render::qmul(qz, qy, tmp);
					RA3Render::qmul(tmp, qx, w.q);
				}
				am.worldWhere = w;
				if (primary && primary->getDrawable())
				{
					am.drawableId = primary->getDrawable()->getID();
					RA3Render::Xform objXf;
					objXf.t[0] = primary->getPosition()->x;
					objXf.t[1] = primary->getPosition()->y;
					objXf.t[2] = primary->getPosition()->z;
					if (primary->getTransformMatrix())
						mtxToQuat(*primary->getTransformMatrix(), objXf.q);
					const float invObjQ[4] = {-objXf.q[0], -objXf.q[1], -objXf.q[2], objXf.q[3]};
					const float diff[3] = {w.t[0] - objXf.t[0], w.t[1] - objXf.t[1], w.t[2] - objXf.t[2]};
					RA3Render::qrot(invObjQ, diff, am.localPos);
					RA3Render::qmul(invObjQ, w.q, am.localQuat);
				}
				g.attachedModels.push_back(am);
			}
		}
		else if (type == TINT_DRAW)
		{
			// TintDrawableFXNugget (0x00529CD0): +44 PreColorTime, +48 PostColorTime, +52 SustainedColorTime, +64 Color RGB
			if (primary && primary->getDrawable())
			{
				const float preSec = std::max(0.0f, f32(*a, n + 44));
				const float postSec = std::max(0.0f, f32(*a, n + 48));
				const float susSec = std::max(0.0f, f32(*a, n + 52));
				RGBColor col = {f32(*a, n + 64), f32(*a, n + 68), f32(*a, n + 72)};
				if (col.red > 1.0f || col.green > 1.0f || col.blue > 1.0f)
				{
					col.red /= 255.0f;
					col.green /= 255.0f;
					col.blue /= 255.0f;
				}
				const UnsignedInt attackFrames = (UnsignedInt)ceilf(preSec * LOGICFRAMES_PER_SECOND);
				const UnsignedInt decayFrames = std::max<UnsignedInt>(1u, (UnsignedInt)ceilf(postSec * LOGICFRAMES_PER_SECOND));
				const UnsignedInt sustainFrames = (UnsignedInt)ceilf(susSec * LOGICFRAMES_PER_SECOND);
				primary->getDrawable()->colorFlash(&col, decayFrames, attackFrames, sustainFrames);
			}
		}
		else if (type == LIGHT_PULSE)
		{
			// LightPulseFXNugget: +44 Radius, +48 RadiusAsPercentOfObjectSize, +52 IncreaseTime (ms), +56 DecreaseTime (ms), +60 Color RGB
			float radius = f32(*a, n + 44);
			const float pct = f32(*a, n + 48);
			if (pct > 0.0f && primary)
				radius = primary->getGeometryInfo().getBoundingCircleRadius() * pct;
			if (radius > 0.0f && TheDisplay)
			{
				RGBColor col = {f32(*a, n + 60), f32(*a, n + 64), f32(*a, n + 68)};
				if (col.red > 1.0f || col.green > 1.0f || col.blue > 1.0f)
				{
					col.red /= 255.0f;
					col.green /= 255.0f;
					col.blue /= 255.0f;
				}
				const UnsignedInt incFrames = std::max<UnsignedInt>(1u, (UnsignedInt)((u32(*a, n + 52) * LOGICFRAMES_PER_SECOND + 999u) / 1000u));
				const UnsignedInt decFrames = std::max<UnsignedInt>(1u, (UnsignedInt)((u32(*a, n + 56) * LOGICFRAMES_PER_SECOND + 999u) / 1000u));
				const Coord3D pos = {where.t[0], where.t[1], where.t[2]};
				TheDisplay->createLightPulse(&pos, &col, 1.0f, radius, incFrames, decFrames);
			}
		}
		else if (type == RAY_EFFECT || type == LASER_FX)
		{
			// RayEffectFXNugget (0x005295A0) & LaserFXNugget (0x00531380): client-only visual beam (0 GameLogic / DrawableID impact)
			float sPos[3] = {where.t[0], where.t[1], where.t[2]};
			float ePos[3] = {0, 0, 0};
			bool validBeam = false;
			if (type == RAY_EFFECT)
			{
				if (target || secondaryObj)
				{
					for (int k = 0; k < 3; ++k)
						sPos[k] += f32(*a, n + 48 + 4 * k);
					ePos[0] = (target ? target[0] : secondaryObj->getPosition()->x) + f32(*a, n + 60);
					ePos[1] = (target ? target[1] : secondaryObj->getPosition()->y) + f32(*a, n + 64);
					ePos[2] = (target ? target[2] : secondaryObj->getPosition()->z) + f32(*a, n + 68);
					validBeam = true;
				}
			}
			else
			{
				if (target || secondaryObj)
				{
					ePos[0] = target ? target[0] : secondaryObj->getPosition()->x;
					ePos[1] = target ? target[1] : secondaryObj->getPosition()->y;
					ePos[2] = target ? target[2] : secondaryObj->getPosition()->z;
					validBeam = true;
				}
				else
				{
					for (int k = 0; k < 3; ++k)
						ePos[k] = sPos[k] + f32(*a, n + 48 + 4 * k);
					if (n + 61 <= a->size && a->data[n + 60])
						for (int k = 0; k < 3; ++k)
							std::swap(sPos[k], ePos[k]);
					validBeam = true;
				}
			}
			if (validBeam && g.fxBeams.size() < 128)
			{
				State::FxBeam bm;
				memcpy(bm.start, sPos, sizeof(bm.start));
				memcpy(bm.end, ePos, sizeof(bm.end));
				bm.startClock = g.clock;
				bm.expireClock = g.clock + 0.35;
				g.fxBeams.push_back(bm);
			}
		}
		else if (type == SYS_BONE || type == FORCE_FB)
		{
			// FXParticleSysBoneNugget (animation table nugget, doFX is nullsub 0x00637400) & ForceFeedbackFXNugget (gamepad rumble)
		}
		else if (s_unknownNuggets[type]++ == 0)
		{
			fprintf(stderr, "[ra3fx] %s: nugget %08X not played\n", a->instanceName(), type);
			fflush(stderr);
		}

		// FXNugget.@StopIfPlayed (+40): stop evaluating subsequent nuggets once a nugget passes filters and plays
		if (n + 41 <= a->size && a->data[n + 40])
			break;
	}
}

namespace
{

/// the engine's RA3FXList nugget plays Red Alert 3 FXLists through this
void playForEngine(UnsignedInt fxListId, const Coord3D *pos, const Matrix3D *mtx, const Object *primary,
                   const Coord3D *target, const Object *secondaryObj)
{
	if (!pos)
		return;
	RA3Render::Xform where;
	where.t[0] = pos->x;
	where.t[1] = pos->y;
	where.t[2] = pos->z;
	if (mtx)
		mtxToQuat(*mtx, where.q);
	const float at[3] = {target ? target->x : 0, target ? target->y : 0, target ? target->z : 0};
	// (test4) the systems of UseHouseColor take the colour of the object it is played for
	HouseColorScope house(primary ? (int)((unsigned)primary->getIndicatorColor() & 0xFFFFFFu) : -1);
	playFXList(fxListId, where, 0, target ? at : nullptr, primary, secondaryObj);
}

void getStatsForEngine(RA3ParticleDebugStats &out, Bool resetCounters)
{
	if (resetCounters)
	{
		g.totalFxListsPlayed = 0;
		g.totalSystemsCreated = 0;
		g.totalParticlesEmitted = 0;
	}
	out.fxListsPlayed = g.totalFxListsPlayed;
	out.systemsCreated = g.totalSystemsCreated;
	out.particlesEmitted = g.totalParticlesEmitted;
	out.liveSystems = (UnsignedInt)g.systems.size();
	UnsignedInt liveP = 0;
	for (const auto &sp : g.systems)
		if (sp)
			liveP += (UnsignedInt)sp->particles.size();
	out.liveParticles = liveP;
}

struct InstallPlayer
{
	InstallPlayer()
	{
		TheRA3FXListPlayer = &playForEngine;
		TheRA3ParticleStatsGetter = &getStatsForEngine;
	}
} s_installPlayer;

} // namespace

/// (2026-10-28) PerParticleAttachedSystem: a system of that template for each particle that has none yet, at the particle; those
/// it has go with it (the systems that die with their particles: update)
static void attachSystems()
{
	const size_t n = g.systems.size();
	for (size_t i = 0; i < n; ++i)
	{
		System *sp = g.systems[i].get();
		const Template &t = *sp->t;
		if (t.slaveId)
		{
			if (!t.slaveLooked)
			{
				t.slaveLooked = true;
				t.slave = findTemplate(t.slaveId);
				if (t.slave == &t)
					t.slave = nullptr;
			}
			if (t.slave)
			{
				RA3Render::Xform slaveAt = sp->where;
				float worldOff[3];
				RA3Render::qrot(sp->where.q, t.slaveOffset, worldOff);
				for (int k = 0; k < 3; ++k)
					slaveAt.t[k] += worldOff[k];
				if (sp->stopped)
				{
					if (sp->slave)
						stop(sp->slave);
				}
				else
				{
					if (!sp->slave)
					{
						const int rgb = sp->houseScale
						              ? (((int)std::min(255.0f, std::max(0.0f, sp->house[0] * 255.0f)) << 16) |
						                 ((int)std::min(255.0f, std::max(0.0f, sp->house[1] * 255.0f)) << 8) |
						                 (int)std::min(255.0f, std::max(0.0f, sp->house[2] * 255.0f)))
						              : -1;
						HouseColorScope hc(rgb);
						sp->slave = create(t.slave, slaveAt, 0, sp->lifeLimit);
					}
					else
						move(sp->slave, slaveAt);
					if (sp->slave)
						pause(sp->slave, sp->paused);
				}
			}
		}
		if (!t.attachedId)
			continue;
		if (!t.attachedLooked)
		{
			t.attachedLooked = true;
			t.attached = findTemplate(t.attachedId);
			if (t.attached == &t)
				t.attached = nullptr;
		}
		if (!t.attached)
			continue;
		for (size_t pi = 0; pi < sp->particles.size(); ++pi)
		{
			RA3Render::Xform at;
			memcpy(at.t, sp->particles[pi].position, sizeof(at.t));
			if (!sp->particles[pi].attached)
				sp->particles[pi].attached = create(t.attached, at);
			else
				move(sp->particles[pi].attached, at);
		}
	}
}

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
	g.gpuClock += dt * gpuParticleRate();
	const float dtFrames = (float)(dt * FRAMES_PER_SECOND);
	updateWavePoints(waveTime());
	// (V3) the attached trails' places (their particles are drawn along them)
	for (const auto &s : g.systems)
		if (s->t->trail && s->t->attachToBone)
		{
			const float frame = frameOf(*s->t);
			if (s->history.empty() || s->history.back().first < frame)
				s->history.push_back(std::make_pair(frame, s->where));
			size_t old = 0;
			while (old + 2 < s->history.size() && s->history[old + 1].first < frame - s->t->trailLife - 2)
				++old;
			if (old)
				s->history.erase(s->history.begin(), s->history.begin() + old);
		}
	{
		PerfStats::PartScope perf(PerfStats::PART_PARTICLE_UPDATE);	// (R7.8 (4) -perfReport)
		size_t keep = 0;
		for (size_t i = 0; i < g.systems.size(); ++i)
			if (update(*g.systems[i], onGpuClock(*g.systems[i]->t) ? dtFrames * gpuParticleRate() : dtFrames, frameOf(*g.systems[i]->t)))
				g.systems[keep++] = std::move(g.systems[i]);
			else if (g.systems[i]->slave)
				RA3Particles::stop(g.systems[i]->slave);
		g.systems.resize(keep);
	}
	if (!g.pendingEventFX.empty())
	{
		std::vector<State::PendingEventFX> fired;
		fired.swap(g.pendingEventFX);
		for (const State::PendingEventFX &pfx : fired)
		{
			HouseColorScope hc(pfx.houseRGB);
			playFXList(pfx.fxListId, pfx.where, 1);
		}
	}
	attachSystems();
	// Prune expired AttachedModelFXNugget & Laser/RayEffectFXNugget entries
	{
		size_t keepM = 0;
		for (size_t i = 0; i < g.attachedModels.size(); ++i)
		{
			State::AttachedModel &am = g.attachedModels[i];
			if (!am.model || g.clock >= am.expireClock)
				continue;
			if (am.drawableId != INVALID_DRAWABLE_ID)
			{
				Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(am.drawableId) : nullptr;
				if (!d)
				{
					const char *hitLifeOldEnv = getenv("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
					if (hitLifeOldEnv != nullptr && hitLifeOldEnv[0] == '1')
						continue;
					// Target died and destroyed its Drawable on impact: detach and finish expireClock at last worldWhere (0x005297A0).
					am.drawableId = INVALID_DRAWABLE_ID;
				}
				else
				{
					RA3Render::Xform objXf;
					objXf.t[0] = d->getPosition()->x;
					objXf.t[1] = d->getPosition()->y;
					objXf.t[2] = d->getPosition()->z;
					if (d->getTransformMatrix())
						mtxToQuat(*d->getTransformMatrix(), objXf.q);
					float worldOff[3];
					RA3Render::qrot(objXf.q, am.localPos, worldOff);
					for (int k = 0; k < 3; ++k)
						am.worldWhere.t[k] = objXf.t[k] + worldOff[k];
					RA3Render::qmul(objXf.q, am.localQuat, am.worldWhere.q);
				}
			}
			g.attachedModels[keepM++] = am;
		}
		g.attachedModels.resize(keepM);
		size_t keepB = 0;
		for (size_t i = 0; i < g.fxBeams.size(); ++i)
			if (g.clock < g.fxBeams[i].expireClock)
				g.fxBeams[keepB++] = g.fxBeams[i];
		g.fxBeams.resize(keepB);
	}
	if (g.systems.empty() && g.attachedModels.empty() && g.fxBeams.empty())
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
		if (!s->t->invisible)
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
	softDepth = RA3WaterRender::sceneDepth(camera);
	view.depthTexture = softDepth;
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
		// (test4: a template's systems of one player colour together)
		while (end < order.size() && order[end]->t == order[i]->t && !memcmp(order[end]->house, order[i]->house, sizeof(order[i]->house)) &&
		       order[end]->houseScale == order[i]->houseScale)
			++end;
		if (order[i]->t->bin != BIN_SCENE)
		{
			i = end;
			continue;
		}
		if (order[i]->t->lightSource && !lightSprites)
		{
			if (!lightsOff)
				for (size_t k = i; k < end; ++k)
					addLights(*order[k], frameOf(*order[k]->t), lights);
			i = end;
			continue;
		}
		if (order[i]->t->drawable)
		{
			// (V3) model particles: at most 400 a frame
			unsigned budget = 400;
			for (size_t k = i; k < end && budget > 0; ++k)
			{
				const unsigned n = drawDrawables(*order[k], frameOf(*order[k]->t), view, budget);
				budget -= n;
				particles += n;
			}
			++draws;
			i = end;
			continue;
		}
		if (order[i]->t->swarm)
		{
			drawSwarm(&order[i], end - i, view, viewMat);
			++draws;
			for (size_t k = i; k < end; ++k)
				particles += (unsigned)order[k]->particles.size();
			i = end;
			continue;
		}
		if (order[i]->t->lightning)
		{
			drawLightning(&order[i], end - i, view, frameOf(*order[i]->t));
			++draws;
			for (size_t k = i; k < end; ++k)
				particles += (unsigned)order[k]->particles.size();
			i = end;
			continue;
		}
		if (order[i]->t->trail)
		{
			drawTrails(&order[i], end - i, view, frameOf(*order[i]->t));
			++draws;
			for (size_t k = i; k < end; ++k)
				particles += (unsigned)order[k]->particles.size();
			i = end;
			continue;
		}
		view.time = (float)clockOf(*order[i]->t);
		drawSystems(&order[i], end - i, view, viewMat, proj, projInverse);
		view.time = (float)g.clock;
		++draws;
		for (size_t k = i; k < end; ++k)
			particles += (unsigned)order[k]->particles.size();
		i = end;
	}
	softDepth = 0;
	view.depthTexture = 0;
	RA3Render::setPointLights(lights);
	// Draw AttachedModelFXNugget client attachments (e.g. EXNINJASTAR shurikens) & RayEffect/LaserFXNugget client beams
	if (!g.attachedModels.empty())
	{
		static RA3Render::Pose pivots;
		for (const State::AttachedModel &am : g.attachedModels)
		{
			if (!am.model)
				continue;
			RA3Render::DrawOptions opt;
			const double rem = am.expireClock - g.clock;
			if (rem < 0.5)
				opt.opacity = (float)std::max(0.0, rem * 2.0);
			RA3Render::pose(*am.model, am.worldWhere, nullptr, 0.0f, nullptr, 0, pivots);
			RA3Render::draw(*am.model, pivots, view, am.teamRGB, false, RA3Render::ALL_PARTS, &opt);
		}
	}
	if (!g.fxBeams.empty())
	{
		static std::vector<TrailVertex> bVerts;
		static std::vector<uint32_t> bIdx;
		bVerts.clear();
		bIdx.clear();
		for (const State::FxBeam &bm : g.fxBeams)
		{
			const float along[3] = {bm.end[0] - bm.start[0], bm.end[1] - bm.start[1], bm.end[2] - bm.start[2]};
			const float toEye[3] = {view.eye[0] - bm.start[0], view.eye[1] - bm.start[1], view.eye[2] - bm.start[2]};
			float side[3] = {along[1] * toEye[2] - along[2] * toEye[1], along[2] * toEye[0] - along[0] * toEye[2],
			                 along[0] * toEye[1] - along[1] * toEye[0]};
			const float len = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
			if (len < 1e-5f)
				continue;
			for (int c = 0; c < 3; ++c)
				side[c] = side[c] / len * (0.5f * bm.width);
			const float dur = std::max(0.01f, (float)(bm.expireClock - bm.startClock));
			const float fade = std::max(0.0f, std::min(1.0f, (float)(bm.expireClock - g.clock) / dur));
			const uint32_t base = (uint32_t)bVerts.size();
			const float *pts[2] = {bm.start, bm.end};
			for (int p = 0; p < 2; ++p)
				for (int e = 0; e < 2; ++e)
				{
					TrailVertex v;
					for (int c = 0; c < 3; ++c)
						v.position[c] = pts[p][c] + (e ? -side[c] : side[c]);
					v.color[0] = bm.color[0] * fade;
					v.color[1] = bm.color[1] * fade;
					v.color[2] = bm.color[2] * fade;
					v.color[3] = bm.color[3] * fade;
					v.uv[0] = (float)e;
					v.uv[1] = (float)p;
					bVerts.push_back(v);
				}
			const uint32_t q[6] = {base, base + 1, base + 2, base + 1, base + 3, base + 2};
			bIdx.insert(bIdx.end(), q, q + 6);
		}
		RA3Render::EffectDraw fx;
		if (!bIdx.empty() && fx.begin("Trail", "Default", view))
		{
			fx.define("Draw.ShaderType", (float)SHADER_ADDITIVE);
			fx.texture("Particle.Draw.Texture", RA3Render::solidTexture(0xFFFFFFFFu));
			static const RA3Render::Attribute ATTRIBUTES[] = {
				{"POSITION0", VK8_ATTR_FLOAT3, offsetof(TrailVertex, position)},
				{"COLOR0", VK8_ATTR_FLOAT4, offsetof(TrailVertex, color)},
				{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(TrailVertex, uv)},
			};
			fx.drawClient(ATTRIBUTES, 3, sizeof(TrailVertex), bVerts.data(), (unsigned)bVerts.size(), bIdx.data(), (unsigned)bIdx.size(), 4);
		}
	}
	// (V3) the distortion (PostFX_Distortion.scrapeh): the scene so far copied; the Distorter particles (GPUParticleDistortion:
	// the power plants' heat, the Proton Collider's shock) drawn into a texture of offsets (cleared to 0.5 0.5: none) -- here
	// without the scene's depth, so they show through what is in front of them; the scene drawn again from the copy, each
	// pixel moved by its offset (PostFX_Distortion: at most 0.08 of the view). GGC_RA3_DISTORTION=0: none
	static const bool distortion = !getenv("GGC_RA3_DISTORTION") || getenv("GGC_RA3_DISTORTION")[0] != '0';
	static std::vector<const System *> distorters;
	distorters.clear();
	for (const System *s : order)
		if (s->t->bin == BIN_DISTORTION && !s->particles.empty())
			distorters.push_back(s);
	unsigned width = 0, height = 0;
	if (distortion && !distorters.empty() && RA3Render::sceneSize(view, width, height) && width && height)
	{
		if (width != g.distortWidth || height != g.distortHeight)
		{
			RA3Render::destroyTexture(g.distortScene);
			RA3Render::destroyTexture(g.distortOffsets);
			g.distortScene = RA3Render::createLinearTarget(width, height);   // (as the water's refraction: decoded when sampled)
			g.distortOffsets = RA3Render::createFloatTarget(width, height);
			g.distortWidth = width;
			g.distortHeight = height;
		}
		RA3Render::View target = view;
		target.x = target.y = target.width = target.height = 0;
		if (g.distortScene && g.distortOffsets && RA3Render::copyScene(view, g.distortScene) &&
		    RA3Render::beginTarget(g.distortOffsets, 0xFF8080FFu))
		{
			for (size_t i = 0; i < distorters.size();)
			{
				size_t end = i + 1;
				while (end < distorters.size() && distorters[end]->t == distorters[i]->t)
					++end;
				if (distorters[i]->t->drawable)
				{
					unsigned budget = 400;
					for (size_t k = i; k < end && budget > 0; ++k)
						budget -= drawDrawables(*distorters[k], frameOf(*distorters[k]->t), target, budget);
				}
				else
				{
					target.time = (float)clockOf(*distorters[i]->t);
					drawSystems(&distorters[i], end - i, target, viewMat, proj, projInverse);
				}
				i = end;
			}
			RA3Render::endTarget();
			static const RA3Render::Attribute QUAD[] = {{"POSITION0", VK8_ATTR_FLOAT3, 0}, {"TEXCOORD0", VK8_ATTR_FLOAT2, 3 * sizeof(float)}};
			static const float quad[4][5] = {{-1, 1, 0, 0, 0}, {1, 1, 0, 1, 0}, {-1, -1, 0, 0, 1}, {1, -1, 0, 1, 1}};
			static const uint16_t corners[6] = {0, 1, 2, 2, 1, 3};
			RA3Render::EffectDraw fx;
			if (fx.begin("PostFX_Distortion", "Default_M", view))
			{
				fx.texture("PostEffect.FrameBufferTexture", g.distortScene);
				fx.texture("PostEffect.Distortion.DistortionOffsetTexture", g.distortOffsets);
				fx.drawClient(QUAD, 2, 5 * sizeof(float), quad, 4, corners, 6, 2);
			}
		}
	}
	// (V3) GGC_RA3_WAVE_SHOW=<height>: the wavefronts drawn on the scene too, as rings at that height (where they are)
	static const float showWaves = getenv("GGC_RA3_WAVE_SHOW") ? (float)atof(getenv("GGC_RA3_WAVE_SHOW")) : -1e9f;
	if (showWaves > -1e8f && !g.wavefronts.empty())
	{
		static std::vector<TrailVertex> vertices;
		static std::vector<uint32_t> indices;
		vertices.clear();
		indices.clear();
		const float now = waveTime();
		for (size_t i = 0; i < g.wavefronts.size() && vertices.size() < 60000; i += 4)
		{
			const State::Wavefront &w = g.wavefronts[i];
			const float radius = w.radius0 + w.speed * std::max(0.0f, now - w.created);
			const uint32_t first = (uint32_t)vertices.size();
			for (int k = 0; k <= 32; ++k)
			{
				const float a = 6.2831853f * k / 32;
				for (int e = 0; e < 2; ++e)
				{
					TrailVertex v = {{w.center[0] + (radius + e * 2) * cosf(a), w.center[1] + (radius + e * 2) * sinf(a), showWaves},
					                 {1, 0.2f, 0.2f, 1}, {0.5f, 0.5f}};
					vertices.push_back(v);
				}
			}
			for (int k = 0; k < 32; ++k)
			{
				const uint32_t q = first + 2 * k;
				const uint32_t quad[6] = {q, q + 1, q + 2, q + 1, q + 3, q + 2};
				indices.insert(indices.end(), quad, quad + 6);
			}
		}
		RA3Render::EffectDraw fx;
		if (!indices.empty() && fx.begin("Trail", "Default", view))
		{
			fx.define("Draw.ShaderType", (float)SHADER_ADDITIVE);
			fx.texture("Particle.Draw.Texture", RA3Render::solidTexture(0xFFFFFFFFu));
			if (indices.empty())
		return;
	static const RA3Render::Attribute ATTRIBUTES[] = {
				{"POSITION0", VK8_ATTR_FLOAT3, offsetof(TrailVertex, position)},
				{"COLOR0", VK8_ATTR_FLOAT4, offsetof(TrailVertex, color)},
				{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(TrailVertex, uv)},
			};
			fx.drawClient(ATTRIBUTES, 3, sizeof(TrailVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
			              (unsigned)indices.size(), 4);
		}
	}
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

/** (2026-10-29, test4) The water's reflection (WaterReflection.scrapeh: renderParticles after the units and buildings,
	soft particles off): the systems as they are (no update: the last frame's), from the mirrored camera. Not the light
	sources (point lights), not the distorters. In the original the Dreadnought's and the Aircraft Carrier's rockets and
	their smoke show again in the sea (it looked like a second salvo, curving the other way). GGC_RA3_REFLECT_PARTICLES=0:
	none, as before */
void renderReflection(const RA3Render::View &mirrored, const RA3Render::Mat &viewMat, const RA3Render::Mat &proj)
{
	static const bool off = getenv("GGC_RA3_REFLECT_PARTICLES") && getenv("GGC_RA3_REFLECT_PARTICLES")[0] == '0';
	if (off || g.systems.empty() || !RA3Render::ready())
		return;
	static std::vector<const System *> order;
	order.clear();
	for (const auto &s : g.systems)
		if (s && !s->t->invisible && s->t->bin == BIN_SCENE && !s->t->lightSource && !s->particles.empty())
			order.push_back(s.get());
	if (order.empty())
		return;
	// (by sort level, a template's systems of one player colour together, as render)
	std::stable_sort(order.begin(), order.end(), [](const System *a, const System *b) {
		if (a->t->sortLevel != b->t->sortLevel)
			return a->t->sortLevel < b->t->sortLevel;
		return a->t < b->t;
	});
	RA3Render::View view = mirrored;
	view.time = (float)g.clock;
	const RA3Render::Mat projInverse = inverse(proj);
	const unsigned long long soft = softDepth;
	softDepth = 0;
	view.depthTexture = 0;
	unsigned budget = 200;	// (model particles)
	for (size_t i = 0; i < order.size();)
	{
		size_t end = i + 1;
		while (end < order.size() && order[end]->t == order[i]->t && !memcmp(order[end]->house, order[i]->house, sizeof(order[i]->house)) &&
		       order[end]->houseScale == order[i]->houseScale)
			++end;
		const Template &t = *order[i]->t;
		if (t.drawable)
		{
			for (size_t k = i; k < end && budget > 0; ++k)
				budget -= drawDrawables(*order[k], frameOf(t), view, budget);
		}
		else if (t.swarm)
			drawSwarm(&order[i], end - i, view, viewMat);
		else if (t.lightning)
			drawLightning(&order[i], end - i, view, frameOf(t));
		else if (t.trail)
			drawTrails(&order[i], end - i, view, frameOf(t));
		else
		{
			view.time = (float)clockOf(t);
			drawSystems(&order[i], end - i, view, viewMat, proj, projInverse);
			view.time = (float)g.clock;
		}
		i = end;
	}
	softDepth = soft;
}

struct WaveVertex
{
	float position[2];
	float amplitude;
};

void drawDisplacement(const RA3Render::Mat &toTarget, float texel)
{
	if (!RA3Render::ready() || texel <= 0)
		return;
	// 1. the wave particles.
	// (IDA round 7, 7.2) as Red Alert 3 has them (emitWaveCircle, updateWavePoints): each point drawn where the shader puts
	// it (start + velocity x age), a texel (a point, in Direct3D 9: 1 pixel) of its amplitude, at most 1; a LINE's points
	// (angle 0, uploaded with a negative amplitude) faded in over 2 seconds and out by exp(-age / 4), a CIRCLE's never.
	// GGC_RA3_WAVE_SCALE: times that (1). GGC_RA3_WAVE_RINGS=1: the rings as before, below:
	// Each wavefront is a ring of them going out at its speed from its first radius, as
	// OceanDisplacement.fx moves them (in the effects' time: position = start + age x velocity). Red Alert 3 subdivides the
	// particles as the ring grows (their amplitudes divided with them); here the ring is drawn with a particle every
	// GGC_RA3_WAVE_SPACING texels (3), each of the amplitude spread so thin (x first radius / radius), as a quad of 1.5
	// texels (Vulkan points have no size here); gone when that is below GGC_RA3_WAVE_LEAST (0.04). GGC_RA3_WAVE_SCALE:
	// times that much (1). OceanDisplacement.fx fades those "uploaded with a negative amplitude" in over 2 and out by
	// exp(-age / 4); here they are faded out so (without it the rings of a ship cover 600 units around it in foam), not
	// in (that would start the wakes only well behind the ships). GGC_RA3_WAVE_FADE: 0 neither, 1 both.
	static const float spacing = getenv("GGC_RA3_WAVE_SPACING") && atof(getenv("GGC_RA3_WAVE_SPACING")) > 0
	                           ? (float)atof(getenv("GGC_RA3_WAVE_SPACING")) : 3.0f;
	static const float scale = getenv("GGC_RA3_WAVE_SCALE") ? (float)atof(getenv("GGC_RA3_WAVE_SCALE")) : 1.0f;
	static const float least = getenv("GGC_RA3_WAVE_LEAST") ? (float)atof(getenv("GGC_RA3_WAVE_LEAST")) : 0.04f;
	static const int fade = getenv("GGC_RA3_WAVE_FADE") ? atoi(getenv("GGC_RA3_WAVE_FADE")) : 2;
	const float now = waveTime();
	// GGC_RA3_WAVE_TEST=<x>,<y>: a wavefront there every second (to look at where they come out)
	static float test[2] = {0, 0}, lastTest = -10;
	static const bool testing = getenv("GGC_RA3_WAVE_TEST") && sscanf(getenv("GGC_RA3_WAVE_TEST"), "%f,%f", &test[0], &test[1]) == 2;
	static const bool rings = getenv("GGC_RA3_WAVE_RINGS") && getenv("GGC_RA3_WAVE_RINGS")[0] == '1';
	if (testing && now - lastTest >= 1.0f)
	{
		lastTest = now;
		State::Wavefront w = {{test[0], test[1]}, 20, 40, 8, now, 0};
		if (rings)
			g.wavefronts.push_back(w);
		else
		{
			const float at[3] = {test[0], test[1], 0};
			emitWaveCircle(at, 20, 8, 40, now);
		}
	}
	static std::vector<WaveVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();
	if (!rings)
	{
		const float px = 0.5f * texel * fabsf(toTarget.m[0][0]), py = 0.5f * texel * fabsf(toTarget.m[1][1]);
		for (const State::WavePoint &w : g.wavePoints)
		{
			if (w.amplitude == 0 || vertices.size() > 400000)
				continue;
			const float age = now - w.created;
			float amplitude = fabsf(w.amplitude);
			if (w.angle == 0)
				amplitude *= expf(-age / 4.0f) * std::min(1.0f, std::max(0.0f, age / 2.0f));
			amplitude = scale * std::min(amplitude, 1.0f);
			if (amplitude <= 0)
				continue;
			const float x = w.start[0] + w.velocity[0] * age, y = w.start[1] + w.velocity[1] * age;
			const float cx = x * toTarget.m[0][0] + y * toTarget.m[1][0] + toTarget.m[3][0];
			const float cy = x * toTarget.m[0][1] + y * toTarget.m[1][1] + toTarget.m[3][1];
			if (cx < -1.01f || cx > 1.01f || cy < -1.01f || cy > 1.01f)
				continue;
			const uint32_t first = (uint32_t)vertices.size();
			const WaveVertex corners[4] = {{{cx - px, cy - py}, amplitude}, {{cx + px, cy - py}, amplitude},
			                               {{cx + px, cy + py}, amplitude}, {{cx - px, cy + py}, amplitude}};
			vertices.insert(vertices.end(), corners, corners + 4);
			const uint32_t quad[6] = {first, first + 1, first + 2, first, first + 2, first + 3};
			indices.insert(indices.end(), quad, quad + 6);
		}
	}
	const float hx = 0.75f * texel * fabsf(toTarget.m[0][0]), hy = 0.75f * texel * fabsf(toTarget.m[1][1]);
	// (the blur sums 21 texels: in bigger texels more of a ship's rings fall into it; the amplitudes are set for 1.5 units a
	// texel, the waves' region at the default view)
	const float perTexel = std::min(1.0f, 1.5f / texel);
	// (the newest first: past 100 000 quads the oldest, weakest, are left out)
	size_t keep = 0;
	for (size_t i = 0; i < g.wavefronts.size(); ++i)
		if (std::max(0.0f, now - g.wavefronts[i].created) * g.wavefronts[i].speed + g.wavefronts[i].radius0 <= 4000)
			g.wavefronts[keep++] = g.wavefronts[i];
	g.wavefronts.resize(keep);
	keep = g.wavefronts.size();
	for (size_t i = g.wavefronts.size(); i-- > 0;)
	{
		State::Wavefront &w = g.wavefronts[i];
		const float age = std::max(0.0f, now - w.created);
		const float radius = w.radius0 + w.speed * age;
		const float spread = radius > 1e-3f && w.radius0 > 0 ? std::min(1.0f, w.radius0 / radius) : 1.0f;
		const float left = fabsf(w.amplitude) * (fade ? expf(-age / 4.0f) : 1.0f) * spread;
		const float fadeIn = fade == 1 ? std::min(1.0f, age / 2.0f) : 1.0f;
		if (left < least)
		{
			w.amplitude = 0;     // (gone below)
			continue;
		}
		// (each particle's at most 1, as RenderWaveParticles has it; a quad is GGC_RA3_WAVE_SCALE particles)
		const float amplitude = scale * perTexel * std::min(1.0f, left * fadeIn);
		if (amplitude <= 0 || vertices.size() > 400000)
			continue;
		const int n = (int)std::min(4096.0f, std::max(3.0f, ceilf(6.2831853f * radius / (spacing * texel))));
		for (int k = 0; k < n; ++k)
		{
			const float angle = 6.2831853f * (k + w.phase) / n;
			const float x = w.center[0] + radius * cosf(angle), y = w.center[1] + radius * sinf(angle);
			const float cx = x * toTarget.m[0][0] + y * toTarget.m[1][0] + toTarget.m[3][0];
			const float cy = x * toTarget.m[0][1] + y * toTarget.m[1][1] + toTarget.m[3][1];
			if (cx < -1.01f || cx > 1.01f || cy < -1.01f || cy > 1.01f)
				continue;
			const uint32_t first = (uint32_t)vertices.size();
			const WaveVertex corners[4] = {{{cx - hx, cy - hy}, amplitude}, {{cx + hx, cy - hy}, amplitude},
			                               {{cx + hx, cy + hy}, amplitude}, {{cx - hx, cy + hy}, amplitude}};
			vertices.insert(vertices.end(), corners, corners + 4);
			const uint32_t quad[6] = {first, first + 1, first + 2, first, first + 2, first + 3};
			indices.insert(indices.end(), quad, quad + 6);
		}
	}
	keep = 0;
	for (size_t i = 0; i < g.wavefronts.size(); ++i)
		if (g.wavefronts[i].amplitude != 0)
			g.wavefronts[keep++] = g.wavefronts[i];
	g.wavefronts.resize(keep);
	RA3Render::View view;
	view.viewProj = toTarget;
	view.time = now;
	if (!indices.empty())
	{
		RA3Render::EffectDraw fx;
		if (fx.begin("OpenCNCWaveParticles", "Default", view))
		{
			if (indices.empty())
		return;
	static const RA3Render::Attribute ATTRIBUTES[] = {
				{"POSITION0", VK8_ATTR_FLOAT2, offsetof(WaveVertex, position)},
				{"TEXCOORD0", VK8_ATTR_FLOAT1, offsetof(WaveVertex, amplitude)},
			};
			fx.drawClient(ATTRIBUTES, 2, sizeof(WaveVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
			              (unsigned)indices.size(), 4);
		}
	}
	// 2. the GPU particles of GPUParticleOceanDisplacement (the idle ships' rings: SmallShipWakeIdle ...), in the particles'
	// clock, by the target's projection
	view.time = (float)g.clock;
	static std::vector<const System *> order;
	order.clear();
	for (const auto &s : g.systems)
		if (s->t->bin == BIN_DISPLACEMENT && !s->t->wave && !s->particles.empty())
			order.push_back(s.get());
	std::stable_sort(order.begin(), order.end(), [](const System *a, const System *b) { return a->t < b->t; });
	const RA3Render::Mat identity = RA3Render::Mat::identity();
	for (size_t i = 0; i < order.size();)
	{
		size_t end = i + 1;
		while (end < order.size() && order[end]->t == order[i]->t)
			++end;
		view.time = (float)clockOf(*order[i]->t);
		drawSystems(&order[i], end - i, view, identity, identity, identity);
		i = end;
	}
	static double lastLogged = -10;
	if (getenv("GGC_RA3_PARTICLES") && g.clock - lastLogged >= 2 && (!g.wavefronts.empty() || !order.empty() || liveWavePoints()))
	{
		lastLogged = g.clock;
		float amax = 0, asum = 0;
		for (const WaveVertex &v : vertices)
		{
			amax = std::max(amax, v.amplitude);
			asum += v.amplitude;
		}
		const State::Wavefront *w = g.wavefronts.empty() ? nullptr : &g.wavefronts.back();
		fprintf(stderr, "[ra3particles] displacement: %u wave points (%u splits, %u shores due), %u wavefronts (%u quads, amplitude "
		        "up to %.3f, mean %.3f), %u systems of GPU particles; texel %.2f; the newest at %.0f %.0f, radius %.0f + %.0f a second, "
		        "amplitude %.1f, made %.1f (now %.1f)\n", (unsigned)liveWavePoints(), (unsigned)g.waveSplits.size(),
		        (unsigned)g.waveShores.size(), (unsigned)g.wavefronts.size(), (unsigned)(indices.size() / 6), amax, vertices.empty() ? 0.0f : asum / vertices.size(),
		        (unsigned)order.size(), texel, w ? w->center[0] : 0, w ? w->center[1] : 0, w ? w->radius0 : 0, w ? w->speed : 0,
		        w ? w->amplitude : 0, w ? w->created : 0, now);
		fflush(stderr);
	}
}

void reset()
{
	// (the templates stay: the draw modules' states keep pointers to them)
	g.systems.clear();
	g.fxCullTimes.clear();
	g.attachedModels.clear();
	g.fxBeams.clear();
	g.pendingEventFX.clear();
	g.wavefronts.clear();
	g.wavePoints.clear();
	g.waveFree.clear();
	g.waveSplits = State::WaveEvents();
	g.waveEnds = State::WaveEvents();
	g.waveShores = State::WaveEvents();
	RA3Render::destroyTexture(g.distortScene);
	RA3Render::destroyTexture(g.distortOffsets);
	g.distortScene = g.distortOffsets = 0;
	g.distortWidth = g.distortHeight = 0;
	g.drawnLogged = 0;
}

namespace
{
/// (2026-10-28) the map's streams are about to go (RA3Render::whenMapAssetsGo): the templates (they keep their textures'
/// and drawables' assets; the draw modules' states, which keep the templates, go too) are read again when next asked
/// for. No system is left from the game before (reset)
void forgetTemplates(const std::unordered_set<const Sage::Asset *> &)
{
	g.systems.clear();
	g.attachedModels.clear();
	g.fxBeams.clear();
	g.pendingEventFX.clear();
	g.fxCullTimes.clear();
	g.templates.clear();
}
const bool s_forgets = (RA3Render::whenMapAssetsGo(&forgetTemplates), true);
} // namespace

} // namespace RA3Particles
