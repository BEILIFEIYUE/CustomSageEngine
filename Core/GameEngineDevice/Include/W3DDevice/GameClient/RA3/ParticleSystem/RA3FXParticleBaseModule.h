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
// RA3FXParticleBaseModule.h -- Standalone 1:1 Red Alert 3 / Uprising base
// types & polymorphic module hierarchy for FXParticleSystem/FXParticleBase.xsd
// (TypeId = 0x67216041, retail vtable = 0x00C19130, builder = 0x006CA240).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetManager.h"
#include "Common/SageTokenized.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

class RA3FXParticleSystem;
class RA3FXParticleSystemTemplate;
struct RA3FXParticle;

enum RA3FXParticleSystemType : int
{
	RA3_FXPARTICLE_INVALID_TYPE = 0,
	RA3_FXPARTICLE_PARTICLE = 1,
	RA3_FXPARTICLE_DRAWABLE = 2,
	RA3_FXPARTICLE_STREAK = 3,
	RA3_FXPARTICLE_VOLUME_PARTICLE = 4,
	RA3_FXPARTICLE_GPU_PARTICLE = 5,
	RA3_FXPARTICLE_GPU_TERRAINFIRE = 6,
	RA3_FXPARTICLE_SWARM = 7,
	RA3_FXPARTICLE_TRAIL = 8,
	RA3_FXPARTICLE_WAVE_PARTICLE = 9
};

enum RA3FXParticleShaderType : int
{
	RA3_FXSHADER_INVALID = 0,
	RA3_FXSHADER_ADDITIVE = 1,
	RA3_FXSHADER_ADDITIVE_ALPHA_TEST = 2,
	RA3_FXSHADER_ALPHA = 3,
	RA3_FXSHADER_ALPHA_TEST = 4,
	RA3_FXSHADER_MULTIPLY = 5,
	RA3_FXSHADER_ADDITIVE_NO_DEPTH_TEST = 6,
	RA3_FXSHADER_ALPHA_NO_DEPTH_TEST = 7,
	RA3_FXSHADER_W3D_ALPHA = 8
};

enum RA3FXParticleDistribution : int
{
	RA3_FXDIST_CONSTANT = 0,
	RA3_FXDIST_UNIFORM = 1,
	RA3_FXDIST_GAUSSIAN = 2,
	RA3_FXDIST_TRIANGULAR = 3,
	RA3_FXDIST_LOW_BIAS = 4,
	RA3_FXDIST_HIGH_BIAS = 5
};

enum RA3FXParticleGeometryType : int
{
	RA3_FXGEOM_INVALID = 0,
	RA3_FXGEOM_SIMPLE_QUAD = 1,
	RA3_FXGEOM_CENTERED_QUAD = 2,
	RA3_FXGEOM_TWO_CONCENTRIC_QUADS = 3,
	RA3_FXGEOM_TWO_QUADS = 4
};

enum RA3FXParticleWindMotion : int
{
	RA3_FXWIND_INVALID = 0,
	RA3_FXWIND_NOT_USED = 1,
	RA3_FXWIND_PING_PONG = 2,
	RA3_FXWIND_CIRCULAR = 3
};

enum RA3FXParticleRotationType : int
{
	RA3_FXROT_INVALID = 0,
	RA3_FXROT_OFF = 1,
	RA3_FXROT_AROUND_VELOCITY = 2,
	RA3_FXROT_IN_WORLD_SPACE = 3
};

enum RA3FXParticleWavefrontShape : int
{
	RA3_FXWAVE_INVALID = 0,
	RA3_FXWAVE_CIRCLE = 1,
	RA3_FXWAVE_LINE = 2
};

enum RA3FXParticleRenderBin : int
{
	RA3_FXBIN_SCENE = 0,
	RA3_FXBIN_DISPLACEMENT = 1,
	RA3_FXBIN_DISTORTION = 2
};

enum RA3FXParticleVolumeKind : int
{
	RA3_FXVOL_POINT = 0,
	RA3_FXVOL_SPHERE = 1,
	RA3_FXVOL_BOX = 2,
	RA3_FXVOL_CYLINDER = 3,
	RA3_FXVOL_LINE = 4,
	RA3_FXVOL_SPLINE = 5,
	RA3_FXVOL_TERRAIN_FIRE = 6,
	RA3_FXVOL_LIGHTNING = 7
};

enum RA3FXParticleVelocityKind : int
{
	RA3_FXVEL_NONE = 0,
	RA3_FXVEL_ORTHO = 1,
	RA3_FXVEL_SPHERE = 2,
	RA3_FXVEL_HEMISPHERE = 3,
	RA3_FXVEL_CYLINDER = 4,
	RA3_FXVEL_OUTWARD = 5,
	RA3_FXVEL_WAVEFRONT = 6
};

enum RA3FXParticleDrawKind : int
{
	RA3_FXDRAW_NONE = 0,
	RA3_FXDRAW_DEFAULT = 1,
	RA3_FXDRAW_GPU = 2,
	RA3_FXDRAW_RENDER_OBJECT = 3,
	RA3_FXDRAW_LIGHT_SOURCE = 4,
	RA3_FXDRAW_TRAIL = 5,
	RA3_FXDRAW_STREAK = 6,
	RA3_FXDRAW_LIGHTNING = 7,
	RA3_FXDRAW_SWARM = 8
};

struct RA3FXParticleRandomValue
{
	int type = RA3_FXDIST_CONSTANT;
	float low = 0.0f;
	float high = 0.0f;

	float mean() const { return type == RA3_FXDIST_CONSTANT ? low : 0.5f * (low + high); }

	float sampleWithSeed(uint32_t &rng) const
	{
		if (type == RA3_FXDIST_CONSTANT)
			return low;
		static const bool manCannonOld = getenv("CSE_RA3_MANCANNON_FX_BONE_OLD") && getenv("CSE_RA3_MANCANNON_FX_BONE_OLD")[0] == '1';
		if (!manCannonOld && low >= high)
			return high;
		auto next01 = [&rng]() -> float {
			rng = rng * 1664525u + 1013904223u;
			return (rng >> 8) / 16777216.0f;
		};
		const float u = next01();
		float f = u;
		switch (type)
		{
		case RA3_FXDIST_TRIANGULAR: f = 0.5f * (u + next01()); break;
		case RA3_FXDIST_GAUSSIAN: f = (u + next01() + next01()) / 3.0f; break;
		case RA3_FXDIST_LOW_BIAS: f = u * u; break;
		case RA3_FXDIST_HIGH_BIAS: f = 1.0f - (1.0f - u) * (1.0f - u); break;
		default: break;
		}
		return low + (high - low) * f;
	}
};

struct RA3FXParticle
{
	float position[3] = {0.0f, 0.0f, 0.0f};
	float velocity[3] = {0.0f, 0.0f, 0.0f};
	float life = 1.0f;
	float created = 0.0f;
	float seed = 0.0f;
	float sizeBonus = 0.0f;
	uint32_t attached = 0;
	uint8_t eventFiredMask = 0;
};

struct RA3FXPendingEventFX
{
	uint32_t fxListId = 0;
	RA3Render::Xform where;
	int houseRGB = -1;
};

namespace RA3FXBinary
{

inline constexpr float kParticleFramesPerSecond = 30.0f;

inline uint32_t u32(const Sage::Asset &a, uint32_t off)
{
	return off + 4 <= a.size ? a.u32(off) : 0;
}

inline float f32(const Sage::Asset &a, uint32_t off)
{
	float v = 0.0f;
	if (off + 4 <= a.size)
		memcpy(&v, a.data + off, 4);
	return v;
}

inline uint32_t follow(const Sage::Asset &a, uint32_t slot)
{
	const void *p = a.pointer(slot);
	return p ? (uint32_t)((const uint8_t *)p - a.data) : 0;
}

inline RA3FXParticleRandomValue randomAt(const Sage::Asset &a, uint32_t off)
{
	RA3FXParticleRandomValue v;
	v.type = (int)u32(a, off);
	v.low = f32(a, off + 4);
	v.high = f32(a, off + 8);
	return v;
}

inline std::string stringAt(const Sage::Asset &a, uint32_t slot)
{
	const uint32_t len = u32(a, slot), p = follow(a, slot + 4);
	if (len && p && p + len <= a.size)
		return std::string((const char *)a.data + p, len);
	return std::string();
}

inline const Sage::Asset *referenced(const Sage::Asset &a, uint32_t slot, const char *type)
{
	if (const Sage::Asset *r = a.reference(slot))
		return r;
	const uint32_t h = u32(a, slot);
	return h ? SageAssetManager::findAny(Sage::hash(type), h) : nullptr;
}

inline const Sage::Asset *referencedAudio(const Sage::Asset &a, uint32_t slot)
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

inline float dampedIntegral(float damping, float age)
{
	if (fabsf(damping - 1.0f) < 1e-4f || damping <= 0.0f)
		return age;
	return (powf(damping, age) - 1.0f) / logf(damping);
}

inline float dampedSum(float damping, float n)
{
	return fabsf(1.0f - damping) < 1e-4f ? n : (1.0f - powf(damping, n)) / (1.0f - damping);
}

inline void sampleUnitVector(uint32_t &rng, float out[3], bool upperHemisphere)
{
	auto next01 = [&rng]() -> float {
		rng = rng * 1664525u + 1013904223u;
		return (rng >> 8) / 16777216.0f;
	};
	const float z = upperHemisphere ? next01() : 2.0f * next01() - 1.0f;
	const float a = 6.2831853f * next01();
	const float r = sqrtf(std::max(0.0f, 1.0f - z * z));
	out[0] = r * cosf(a);
	out[1] = r * sinf(a);
	out[2] = z;
}

} // namespace RA3FXBinary

// ---------------------------------------------------------------------------
// Polymorphic Base Module (FXParticleBaseModule, 0x67216041, vtable 0x00C19130)
// ---------------------------------------------------------------------------
class RA3FXParticleBaseModule
{
public:
	virtual ~RA3FXParticleBaseModule() = default;
	virtual uint32_t getTypeId() const = 0;
};

class RA3FXParticlePhysicsModule : public RA3FXParticleBaseModule
{
public:
	virtual bool isSwarmPhysics() const { return false; }
	virtual float getGravity() const { return 0.0f; }
	virtual RA3FXParticleRandomValue getDamping() const
	{
		RA3FXParticleRandomValue d;
		d.low = d.high = 1.0f;
		return d;
	}
	virtual const float *getDrift() const
	{
		static const float s_zero[3] = {0.0f, 0.0f, 0.0f};
		return s_zero;
	}
	virtual bool isSwirly() const { return false; }
	virtual bool isAttachToBone() const { return false; }
	virtual float getSwarmAttract() const { return 0.0f; }

	virtual void stepSystem(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const = 0;
};

class RA3FXParticleDrawModule : public RA3FXParticleBaseModule
{
public:
	virtual RA3FXParticleDrawKind getDrawKind() const = 0;
	virtual void onSystemCreated(RA3FXParticleSystem & /*sys*/) const {}

	virtual void drawBatch(const RA3FXParticleSystem *const * /*systems*/, size_t /*count*/,
	                       const RA3Render::View & /*view*/, const RA3Render::Mat & /*viewMat*/,
	                       const RA3Render::Mat & /*proj*/, const RA3Render::Mat & /*projInverse*/,
	                       float /*clockFrame*/, unsigned long long /*softDepth*/) const {}

	virtual unsigned drawSingleBudgeted(const RA3FXParticleSystem & /*sys*/, float /*clockFrame*/,
	                                    const RA3Render::View & /*view*/, unsigned /*budget*/) const
	{
		return 0;
	}

	virtual void collectLights(const RA3FXParticleSystem & /*sys*/, float /*clockFrame*/,
	                           std::vector<RA3Render::PointLight> & /*out*/) const {}
};

class RA3FXParticleVolumeModule : public RA3FXParticleBaseModule
{
public:
	explicit RA3FXParticleVolumeModule(bool hollow = false) : m_hollow(hollow) {}

	bool isHollow() const { return m_hollow; }
	virtual RA3FXParticleVolumeKind getVolumeKind() const = 0;
	virtual float getInitialCylinderRadius() const { return 0.0f; }
	virtual void updateVolume(RA3FXParticleSystem & /*sys*/, float /*activeDt*/) const {}

	/// Sample local emission position; returns false if emission was skipped (e.g. TerrainFire chance)
	virtual bool samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const = 0;

	/// Outward reference geometry for FXParticleEmissionVelocityOutward (0x006B74E0)
	virtual void getOutwardDirection(RA3FXParticleSystem &sys, const float localPos[3],
	                                 float speed, float otherSpeed, float outVel[3]) const;

protected:
	bool m_hollow = false;
};

class RA3FXParticleVelocityModule : public RA3FXParticleBaseModule
{
public:
	virtual RA3FXParticleVelocityKind getVelocityKind() const = 0;
	virtual bool isWavefront() const { return false; }

	virtual void sampleVelocity(RA3FXParticleSystem &sys, const RA3FXParticleVolumeModule *volume,
	                            const float localPos[3], float outLocalVel[3]) const = 0;
};

class RA3FXParticleEventModule : public RA3FXParticleBaseModule
{
public:
	bool isPerParticle() const { return m_perParticle; }
	bool isKillAfterEvent() const { return m_killAfter; }
	uint32_t getEventFXListId() const { return m_fxListId; }
	const RA3FXParticleRandomValue &getParam() const { return m_param; }

	virtual void evaluateSystem(RA3FXParticleSystem &sys, size_t eventIndex, float clockFrame,
	                            int houseRGB, std::vector<RA3FXPendingEventFX> &outPending) const = 0;

protected:
	void initBaseFromAsset(const Sage::Asset &a, uint32_t offset)
	{
		if (const Sage::Asset *fxA = RA3FXBinary::referenced(a, offset + 4, "FXList"))
			m_fxListId = fxA->instanceId;
		else
			m_fxListId = RA3FXBinary::u32(a, offset + 4);
		m_perParticle = offset + 9 <= a.size && a.data[offset + 8] != 0;
		m_killAfter = offset + 10 <= a.size && a.data[offset + 9] != 0;
		m_param = RA3FXBinary::randomAt(a, offset + 12);
	}

	uint32_t m_fxListId = 0;
	bool m_perParticle = false;
	bool m_killAfter = false;
	RA3FXParticleRandomValue m_param;
};

class RA3FXParticleUpdateModule : public RA3FXParticleBaseModule
{
public:
	virtual bool isRenderObjectUpdate() const = 0;
	virtual int getRotationType() const { return m_rotationType; }

protected:
	int m_rotationType = RA3_FXROT_OFF;
};
