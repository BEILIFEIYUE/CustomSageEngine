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
// RA3FXParticleSystemTemplate.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleSystemTemplate asset class (AssetTypeFXParticleSystem.xsd,
// TypeId = 0x28E7FD7F, retail builder = 0x006CA240).
// Owns polymorphic Physics, Draw, Volume, Velocity, Event, and Update modules.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleAlpha.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleColor.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleWind.h"

#include <memory>
#include <string>
#include <vector>

class RA3FXParticleSystemTemplate
{
public:
	static constexpr uint32_t kTypeId = 0x28E7FD7Fu;

	enum BinaryOffset : uint32_t
	{
		T_PRIORITY = 4,
		T_SHADER = 8,
		T_TYPE = 12,
		T_TEXTURE = 16,
		T_DRAWABLE = 20,
		T_SLAVE_SYSTEM = 24,
		T_PER_PARTICLE_ATTACHED = 28,
		T_SYSTEM_LIFETIME = 32,
		T_SORT_LEVEL = 36,
		T_EMITTER_SOUND = 40,
		T_SLAVE_POS_OFFSET = 44,
		T_LIFETIME = 56,
		T_SIZE = 68,
		T_START_SIZE_RATE = 80,
		T_BURST_DELAY = 92,
		T_BURST_COUNT = 104,
		T_INITIAL_DELAY = 116,
		T_ALPHAS = 128,
		T_COLORS = 132,
		T_WIND = 136,
		T_PHYSICS = 140,
		T_DRAW = 144,
		T_VOLUME = 148,
		T_VELOCITY = 152,
		T_EVENT = 156,
		T_UPDATE = 164,
		T_IS_ONE_SHOT = 168,
		T_IS_GROUND_ALIGNED = 169,
		T_IS_EMIT_ABOVE_GROUND_ONLY = 170,
		T_IS_UP_TOWARDS_EMITTER = 171,
		T_USE_MAX_HEIGHT = 172,
		T_SIZE_BYTES = 176
	};

	RA3FXParticleSystemTemplate();
	virtual ~RA3FXParticleSystemTemplate() = default;

	virtual void initFromAsset(const Sage::Asset &a);

	// Asset identity
	const Sage::Asset *asset = nullptr;
	std::string name;

	// Core attributes
	int priority = 0;
	int rawShader = RA3_FXSHADER_ADDITIVE;
	int shaderType = RA3_FXSHADER_ADDITIVE;
	bool noDepthTest = false;
	int type = RA3_FXPARTICLE_PARTICLE;
	int sortLevel = 0;
	const Sage::Asset *texture = nullptr;
	const Sage::Asset *detailTexture = nullptr;
	const Sage::Asset *emitterSound = nullptr;
	uint32_t drawable = 0;

	// Slave & PerParticleAttachedSystem links
	uint32_t slaveId = 0;
	float slaveOffset[3] = {0.0f, 0.0f, 0.0f};
	mutable const RA3FXParticleSystemTemplate *slave = nullptr;
	mutable bool slaveLooked = false;

	uint32_t attachedId = 0;
	mutable const RA3FXParticleSystemTemplate *attached = nullptr;
	mutable bool attachedLooked = false;

	// Timing & emission parameters
	float systemLifetime = 0.0f;
	RA3FXParticleRandomValue lifetime;
	RA3FXParticleRandomValue size;
	RA3FXParticleRandomValue startSizeRate;
	RA3FXParticleRandomValue burstDelay;
	RA3FXParticleRandomValue burstCount;
	RA3FXParticleRandomValue initialDelay;

	bool oneShot = false;
	bool groundAligned = false;
	bool aboveGroundOnly = false;
	bool upTowardsEmitter = false;
	bool useMaxHeight = false;

	// Standalone subcomponents
	RA3FXParticleAlpha alphas;
	RA3FXParticleColor colors;
	RA3FXParticleWind wind;

	// Polymorphic submodules (1:1 with retail 0x006CA240)
	std::unique_ptr<RA3FXParticlePhysicsModule> physicsModule;
	std::unique_ptr<RA3FXParticleDrawModule> drawModule;
	std::unique_ptr<RA3FXParticleVolumeModule> volumeModule;
	std::unique_ptr<RA3FXParticleVelocityModule> velocityModule;
	std::unique_ptr<RA3FXParticleUpdateModule> updateModule;
	std::vector<std::unique_ptr<RA3FXParticleEventModule>> eventModules;

	// Cached / compiled GPU & fast-path parameters derived from subcomponents
	bool drawn = false;
	bool invisible = false;
	int bin = RA3_FXBIN_SCENE;

	float colorFunctions[6][4] = {};
	float timeKeys[4] = {0.0f, 1.0f, 1.0f, 1.0f};
	RA3FXParticleRandomValue colorScale;
	bool useHouseColor = false;
	float houseSaturation = 1.0f;

	// Cached Draw parameters
	float videoTexture[4] = {1.0f, 1.0f, 0.0f, 0.0f};
	float speedMultiplier = 1.0f;
	bool softParticles = true;
	bool sortParticles = false;
	float misc[4] = {1.0f, 1.0f, 1.0f, 1.0f};
	int geometry = RA3_FXGEOM_SIMPLE_QUAD;
	std::string effect = "GpuParticle";
	std::string unknownEffect;

	bool lightSource = false;
	float lightRatio = 0.0f;

	bool trail = false;
	float trailLife = 30.0f;
	float trailTile[2] = {1.0f, 1.0f};
	float trailScroll[2] = {0.0f, 0.0f};

	bool lightning = false;
	float lightningStart[3] = {0.0f, 0.0f, 0.0f};
	float lightningEnd[3] = {0.0f, 0.0f, 0.0f};

	bool swarm = false;
	float swarmAttract = 0.0f;

	bool wave = false;

	// Cached Physics parameters
	bool hasPhysics = false;
	bool swarmPhysics = false;
	bool attachToBone = false;
	bool swirly = false;
	float gravity = 0.0f;
	RA3FXParticleRandomValue damping;
	float drift[3] = {0.0f, 0.0f, 0.0f};

	// Cached Update parameters
	bool renderObject = false;
	int rotationType = RA3_FXROT_OFF;
	RA3FXParticleRandomValue sizeRate;
	RA3FXParticleRandomValue sizeDamping;
	RA3FXParticleRandomValue angleZ;
	RA3FXParticleRandomValue rateZ;
	RA3FXParticleRandomValue dampingZ;
	RA3FXParticleRandomValue angleXY;
	RA3FXParticleRandomValue rateXY;
	RA3FXParticleRandomValue dampingXY;
	RA3FXParticleRandomValue angle3[3];
	RA3FXParticleRandomValue angularRate3[3];
	RA3FXParticleRandomValue angularDamping;
	RA3FXParticleRandomValue startSize3[3];
	RA3FXParticleRandomValue sizeRate3[3];
	RA3FXParticleRandomValue sizeDamping3[3];
};

namespace RA3Particles
{
struct Template : public RA3FXParticleSystemTemplate
{
};
} // namespace RA3Particles
