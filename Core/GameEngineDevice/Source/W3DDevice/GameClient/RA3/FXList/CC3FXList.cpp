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

// CC3FXList.cpp -- Command & Conquer 3 1.9 Manifest v5 FXList & CC3*FXNugget derived classes

#include "GameClient/RA3FXList/CC3FXList.h"

#include "GameClient/RA3FXList/RA3AttachedModelFXNugget.h"
#include "GameClient/RA3FXList/RA3CameraShakerVolumeFXNugget.h"
#include "GameClient/RA3FXList/RA3DynamicDecalFXNugget.h"
#include "GameClient/RA3FXList/RA3EvaEventFXNugget.h"
#include "GameClient/RA3FXList/RA3FXListAtBonePosFXNugget.h"
#include "GameClient/RA3FXList/RA3FXParticleSysBoneNugget.h"
#include "GameClient/RA3FXList/RA3ForceFeedbackFXNugget.h"
#include "GameClient/RA3FXList/RA3LaserFXNugget.h"
#include "GameClient/RA3FXList/RA3LightPulseFXNugget.h"
#include "GameClient/RA3FXList/RA3ParticleSystemFXNugget.h"
#include "GameClient/RA3FXList/RA3RayEffectFXNugget.h"
#include "GameClient/RA3FXList/RA3SoundFXNugget.h"
#include "GameClient/RA3FXList/RA3TerrainScorchFXNugget.h"
#include "GameClient/RA3FXList/RA3TintDrawableFXNugget.h"
#include "GameClient/RA3FXList/RA3ViewShakeFXNugget.h"

#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace
{

constexpr uint32_t kCC3FXNuggetBaseSize = 364u;
std::map<uint32_t, unsigned> s_cc3UnknownNuggets;

Int mapCC3ModelConditionToEngineBit(const char *name)
{
	if (!name || !*name)
		return -1;
	if (!strcmp(name, "STRUCTURE_UNPACKING"))
		return MODELCONDITION_PARTIALLY_CONSTRUCTED;
	return ModelConditionFlags::getSingleBitFromName(name);
}

bool parseCC3InlineModelConditionMask(const Sage::Asset &a, uint32_t wordOffset, ModelConditionFlags &outMask)
{
	outMask.clear();
	bool any = false;
	const unsigned wordCount = std::min<unsigned>(21u, Sage::ModelConditionWords);
	for (unsigned w = 0; w < wordCount; ++w)
	{
		const uint32_t bits = RA3FXBinary::u32(a, wordOffset + 4u * w);
		if (!bits)
			continue;
		for (int b = 0; b < 32; ++b)
		{
			if (!((bits >> b) & 1u))
				continue;
			const char *name = Sage::enumName(Sage::ModelConditionNames, (int)(w * 32u + (unsigned)b));
			const Int engBit = mapCC3ModelConditionToEngineBit(name);
			if (engBit >= 0)
			{
				outMask.set((ModelConditionFlagType)engBit);
				any = true;
			}
		}
	}
	return any;
}

// CC3 1.9 IDA 0x00473DEC (E1 + E2): 364-byte FXNugget base layout in manifest v5 streams:
// +4/+88/+172/+256 inline 84-byte ModelConditionBitFlags (21 words each), +340 Weather,
// +344 SecondaryObjectFilter*, +348 SourceObjectFilter*, +352/+356 DisabledTypesToProcess,
// +360 StopIfPlayed, +361 OnlyIfOnLand, +362 PlayIfSourceIsStealthed.
template <typename BaseNugget>
class CC3FXNuggetAdapter : public BaseNugget
{
protected:
	void initCC3BaseFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		if (offset + 363 > a.size)
			return;

		this->m_hasReqSecondaryMC = parseCC3InlineModelConditionMask(a, offset + 4, this->m_reqSecondaryMC);
		this->m_hasExclSecondaryMC = parseCC3InlineModelConditionMask(a, offset + 88, this->m_exclSecondaryMC);
		this->m_hasReqSourceMC = parseCC3InlineModelConditionMask(a, offset + 172, this->m_reqSourceMC);
		this->m_hasExclSourceMC = parseCC3InlineModelConditionMask(a, offset + 256, this->m_exclSourceMC);

		this->m_weather = (int)RA3FXBinary::u32(a, offset + 340);
		this->m_stopIfPlayed = a.data[offset + 360] != 0;
		this->m_onlyIfOnLand = a.data[offset + 361] != 0;
		this->m_playIfSourceIsStealthed = a.data[offset + 362] != 0;

		if (tok && tok->valid())
		{
			if (RA3FXBinary::follow(a, offset + 344))
			{
				const Sage::TokenObject sf = tok->object("SecondaryObjectFilter");
				if (sf.valid())
				{
					this->m_secondaryFilter.initFromTokenObject(sf);
					this->m_hasSecondaryFilter = true;
				}
			}
			if (RA3FXBinary::follow(a, offset + 348))
			{
				const Sage::TokenObject pf = tok->object("SourceObjectFilter");
				if (pf.valid())
				{
					this->m_sourceFilter.initFromTokenObject(pf);
					this->m_hasSourceFilter = true;
				}
			}
		}

		this->m_forbiddenDisabledMask.clear();
		this->m_hasForbiddenDisabled = false;
		const uint32_t disCount = RA3FXBinary::u32(a, offset + 352);
		const uint32_t disArr = RA3FXBinary::follow(a, offset + 356);
		for (uint32_t k = 0; disArr && k < disCount && k < 16; ++k)
		{
			const int dv = (int)RA3FXBinary::u32(a, disArr + 4 * k);
			if (const char *dn = Sage::enumName(Sage::DisabledTypeNames, dv))
			{
				const Int db = DisabledMaskType::getSingleBitFromName(dn);
				if (db >= 0 && db < DISABLED_COUNT)
				{
					this->m_forbiddenDisabledMask.set((DisabledType)db);
					this->m_hasForbiddenDisabled = true;
				}
			}
		}
	}
};

// CC3 1.9 IDA 0x0047898E..0x00478F6B (E1 + E2): 476-byte ParticleSystemFXNugget
class CC3ParticleSystemFXNugget : public CC3FXNuggetAdapter<RA3ParticleSystemFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		if (offset + 475 > a.size)
			return;
		auto readRv = [&](uint32_t off) -> RandVar {
			RandVar rv;
			rv.type = (int)RA3FXBinary::u32(a, off);
			rv.low = RA3FXBinary::f32(a, off + 4);
			rv.high = RA3FXBinary::f32(a, off + 8);
			return rv;
		};
		if (const Sage::Asset *ta = RA3FXBinary::referenced(a, offset + 364, "FXParticleSystemTemplate"))
			m_particleTemplateId = ta->instanceId;
		else
			m_particleTemplateId = RA3FXBinary::u32(a, offset + 364);

		const int count = (int)RA3FXBinary::u32(a, offset + 368);
		m_count = count < 1 ? 1 : (count > 16 ? 16 : count);
		m_attachBone = RA3FXBinary::stringAt(a, offset + 372);
		m_createBone = RA3FXBinary::stringAt(a, offset + 380);
		m_targetBone = RA3FXBinary::stringAt(a, offset + 388);
		m_targetCoeff = RA3FXBinary::f32(a, offset + 396);
		m_systemLifeFrames = RA3FXBinary::f32(a, offset + 400) * RA3FXBinary::kParticleFramesPerSecond;
		for (int k = 0; k < 3; ++k)
		{
			m_rotAngles[k] = RA3FXBinary::f32(a, offset + 404 + 4 * k);
			m_offset[k] = RA3FXBinary::f32(a, offset + 416 + 4 * k);
		}
		const uint32_t targetOffsetPtr = RA3FXBinary::follow(a, offset + 428);
		if (targetOffsetPtr && targetOffsetPtr + 12 <= a.size)
		{
			m_hasTargetOffset = true;
			for (int k = 0; k < 3; ++k)
				m_targetOffset[k] = RA3FXBinary::f32(a, targetOffsetPtr + 4 * k);
		}
		m_radius = readRv(offset + 432);
		m_height = readRv(offset + 444);
		m_delay = readRv(offset + 456);
		// 0x00478EEF: InitialDelay in milliseconds -> * 0.03 frames at 30Hz particle clock
		const float msToFrames = 0.001f * RA3FXBinary::kParticleFramesPerSecond;
		m_delay.low *= msToFrames;
		m_delay.high *= msToFrames;

		m_orientToObject = a.data[offset + 468] != 0;
		m_ricochet = a.data[offset + 469] != 0;
		m_attachToObject = a.data[offset + 470] != 0;
		m_createAtGroundHeight = a.data[offset + 471] != 0;
		m_useTarget = a.data[offset + 472] != 0;
		m_setTargetMatrix = a.data[offset + 473] != 0;
		m_onlyIfOnWater = a.data[offset + 474] != 0;
	}

	bool asksLandItself() const override
	{
		static const bool old = getenv("CSE_RA3_FX_LAND_BRIDGE_OLD") != nullptr && getenv("CSE_RA3_FX_LAND_BRIDGE_OLD")[0] == '1';
		return !old;
	}

	bool passesFilter(const RA3FXPlayContext &ctx) const override
	{
		return RA3FXNugget::passesFilter(ctx);
	}

	void doFX(const RA3FXPlayContext &ctx) const override
	{
		if (!ctx.where || !m_particleTemplateId)
			return;
		const RA3Particles::Template *t = RA3Particles::findTemplate(m_particleTemplateId);
		if (!t || !t->drawn)
			return;

		const RA3Render::Xform &where = *ctx.where;
		const Object *on = ctx.isOnObject() ? ctx.primary : nullptr, *other = on != nullptr ? ctx.secondaryObj : nullptr;
		const std::string &spawnBone = !m_createBone.empty() ? m_createBone : (m_attachToObject ? m_attachBone : m_createBone);
		float turn[4];
		memcpy(turn, where.q, sizeof(turn));
		if (m_ricochet && other != nullptr)
			RA3Render::qaxis(0.0f, 0.0f, 1.0f, atan2f(on->getPosition()->y - other->getPosition()->y, on->getPosition()->x - other->getPosition()->x), turn);
		float offset[3];
		RA3Render::qrot(turn, m_offset, offset);
		auto sample = [](const RandVar &v) -> float
		{
			return v.type == RA3_FXDIST_CONSTANT ? v.low : v.low >= v.high ? v.high : v.low + (v.high - v.low) * RA3FXUtil::rand01();
		};

		for (int i = 0; i < m_count; ++i)
		{
			RA3Render::Xform x;
			if (on != nullptr && !spawnBone.empty())
			{
				if (!RA3FXUtil::lookupObjectBoneWorld(m_useTarget && other != nullptr ? other : on, spawnBone, x))
					continue;
			}
			else
			{
				const float r = sample(m_radius), side = r != 0.0f ? 6.2831853f * RA3FXUtil::rand01() : 0.0f;
				x.t[0] = where.t[0] + offset[0] + (r != 0.0f ? r * cosf(side) : 0.0f);
				x.t[1] = where.t[1] + offset[1] + (r != 0.0f ? r * sinf(side) : 0.0f);
				x.t[2] = where.t[2] + offset[2];
				const Coord3D at = {x.t[0], x.t[1], x.t[2]};
				if (m_createAtGroundHeight && TheTerrainLogic != nullptr)
					x.t[2] = TheTerrainLogic->getLayerHeight(at.x, at.y, TheTerrainLogic->getLayerForDestination(&at));
				else
					x.t[2] += sample(m_height);
			}
			if (m_onlyIfOnLand || m_onlyIfOnWater)
			{
				const Coord3D at = {x.t[0], x.t[1], x.t[2]};
				const bool water = TheTerrainLogic != nullptr && TheTerrainLogic->isUnderwater(at.x, at.y) &&
					TheTerrainLogic->getLayerForDestination(&at) == LAYER_GROUND && (on == nullptr || on->getLayer() == LAYER_GROUND);
				if (water ? m_onlyIfOnLand : m_onlyIfOnWater)
					continue;
			}
			x.q[0] = x.q[1] = x.q[2] = 0.0f;
			x.q[3] = 1.0f;
			if (m_orientToObject)
			{
				memcpy(x.q, turn, sizeof(x.q));
				if (m_setTargetMatrix && other != nullptr)
				{
					const Coord3D &to = *other->getPosition();
					const float dx = to.x - x.t[0], dy = to.y - x.t[1], dz = to.z - x.t[2];
					float up[4];
					RA3Render::qaxis(0.0f, 1.0f, 0.0f, 3.1415927f - atan2f(dz + 10.0f, sqrtf(dx * dx + dy * dy)), up);
					RA3Render::qmul(turn, up, x.q);
				}
			}
			for (int axis = 0; axis < 3; ++axis)
				if (m_rotAngles[axis] != 0.0f)
				{
					float one[4], was[4];
					memcpy(was, x.q, sizeof(was));
					RA3Render::qaxis(axis == 0 ? 1.0f : 0.0f, axis == 1 ? 1.0f : 0.0f, axis == 2 ? 1.0f : 0.0f, m_rotAngles[axis], one);
					RA3Render::qmul(was, one, x.q);
				}

			const RA3Particles::SystemId id = RA3Particles::create(t, x, std::max(0.0f, sample(m_delay)), m_systemLifeFrames);
			if (!id)
				continue;
			float target[3] = {0.0f, 0.0f, 0.0f};
			bool aims = false;
			if (!m_targetBone.empty() && other != nullptr)
			{
				RA3Render::Xform bone;
				const Coord3D &there = *other->getPosition();
				const bool found = RA3FXUtil::lookupObjectBoneWorld(other, m_targetBone, bone);
				target[0] = found ? bone.t[0] : there.x;
				target[1] = found ? bone.t[1] : there.y;
				target[2] = found ? bone.t[2] : there.z;
				aims = true;
			}
			if (on == nullptr && ctx.target != nullptr)
			{
				memcpy(target, ctx.target, sizeof(target));
				aims = true;
			}
			if (m_hasTargetOffset)
			{
				for (int k = 0; k < 3; ++k)
					target[k] = x.t[k] + m_targetOffset[k];
				aims = true;
			}
			if (aims)
				RA3FXParticleSystemManager::instance().setSystemTarget(id, target);
		}
	}

private:
	std::string m_attachBone;
	bool m_attachToObject = false;
};

class CC3SoundFXNugget : public CC3FXNuggetAdapter<RA3SoundFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		if (const Sage::Asset *ev = RA3FXBinary::referencedAudio(a, offset + kCC3FXNuggetBaseSize))
			m_soundName.set(ev->instanceName());
	}
};

// CC3 1.9 IDA 0x0047441A: TerrainScorchFXNugget with random yaw rotation
class CC3TerrainScorchFXNugget : public CC3FXNuggetAdapter<RA3TerrainScorchFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		const uint32_t sub = offset + kCC3FXNuggetBaseSize;
		m_scorchType = (int)RA3FXBinary::u32(a, sub);
		m_radius = RA3FXBinary::f32(a, sub + 4);
		m_randomLow = 1;
		m_randomHigh = 4;
		if (const uint32_t r = RA3FXBinary::follow(a, sub + 8))
		{
			m_randomLow = (int)RA3FXBinary::u32(a, r) + 1;
			m_randomHigh = (int)RA3FXBinary::u32(a, r + 4) + 1;
		}
	}

	void doFX(const RA3FXPlayContext &ctx) const override
	{
		if (!ctx.where || m_radius <= 0.0f)
			return;
		Real seaZ = 0.0f;
		if (TheTerrainLogic && TheTerrainLogic->isUnderwater(ctx.where->t[0], ctx.where->t[1], &seaZ))
			return;
		int type = m_scorchType;
		if (type == 4)
		{
			const int lo = std::max(1, std::min(m_randomLow, m_randomHigh));
			const int hi = std::min(4, std::max(m_randomLow, m_randomHigh));
			const int span = std::max(1, hi - lo + 1);
			type = lo + (int)(RA3FXUtil::randNext() % (uint32_t)span);
		}
		else if (type >= 0 && type <= 3)
		{
			type += 1;
		}
		const float turn = 6.2831853f * RA3FXUtil::rand01() - 3.1415927f;
		RA3TerrainRender::addScorch(ctx.where->t, m_radius, type, turn);
	}
};

class CC3DynamicDecalFXNugget : public CC3FXNuggetAdapter<RA3DynamicDecalFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		if (!tok || !tok->valid())
			return;
		m_texture = tok->getString("Decal");
		m_additive = tok->getInt("Shader", 0) == 1;
		m_size = tok->getFloat("Size", 10.0f);
		m_orientToObject = tok->getBool("OrientToObject", true);
		m_allowOnObjects = tok->getBool("AllowOnObjects", true);
		m_opacityStart = tok->getFloat("OpacityStart", 0.0f);
		m_opacityPeak = tok->getFloat("OpacityPeak", 1.0f);
		m_opacityEnd = tok->getFloat("OpacityEnd", 0.0f);
		m_fadeOne = tok->getFloat("OpacityFadeTimeOne", 0.0f);
		m_fadeTwo = tok->getFloat("OpacityFadeTimeTwo", 0.0f);
		m_peakTime = tok->getFloat("OpacityPeakTime", 0.0f);
		m_delay = tok->getFloat("StartingDelay", 0.0f);
		m_lifetime = tok->getFloat("Lifetime", 1.0f);
		const Sage::TokenObject color = tok->object("Color");
		if (color.valid())
		{
			m_color[0] = color.getFloat("R", 255.0f) / 255.0f;
			m_color[1] = color.getFloat("G", 255.0f) / 255.0f;
			m_color[2] = color.getFloat("B", 255.0f) / 255.0f;
		}
		const Sage::TokenObject off = tok->object("Offset");
		if (off.valid())
		{
			m_offset[0] = off.getFloat("x", 0.0f);
			m_offset[1] = off.getFloat("y", 0.0f);
		}
	}
};

class CC3ForceFeedbackFXNugget : public CC3FXNuggetAdapter<RA3ForceFeedbackFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		m_eventId = RA3FXBinary::u32(a, offset + kCC3FXNuggetBaseSize);
	}
};

class CC3CameraShakerVolumeFXNugget : public CC3FXNuggetAdapter<RA3CameraShakerVolumeFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		const uint32_t sub = offset + kCC3FXNuggetBaseSize;
		m_radius = RA3FXBinary::f32(a, sub);
		m_duration = RA3FXBinary::f32(a, sub + 4);
		m_amplitude = RA3FXBinary::f32(a, sub + 8);
	}
};

class CC3ViewShakeFXNugget : public CC3FXNuggetAdapter<RA3ViewShakeFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		m_shakeType = (int)RA3FXBinary::u32(a, offset + kCC3FXNuggetBaseSize);
	}
};

// CC3 1.9 IDA 0x00493A0A: AttachedModelFXNugget attaches only when played on an object with a drawable
class CC3AttachedModelFXNugget : public CC3FXNuggetAdapter<RA3AttachedModelFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		const uint32_t sub = offset + kCC3FXNuggetBaseSize;
		if (const Sage::Asset *mdlAsset = RA3FXBinary::referenced(a, sub, "W3DContainer"))
			m_modelId = mdlAsset->instanceId;
		else
			m_modelId = RA3FXBinary::u32(a, sub);
		m_expireSec = RA3FXBinary::f32(a, sub + 4);
		m_randomlyRotate = sub + 9 <= a.size && a.data[sub + 8] != 0;
	}

	void doFX(const RA3FXPlayContext &ctx) const override
	{
		if (ctx.primary == nullptr || ctx.primary->getDrawable() == nullptr)
			return;
		RA3AttachedModelFXNugget::doFX(ctx);
	}
};

// CC3 1.9 IDA 0x00488008: 388-byte EvaEventFXNugget (8-byte strings at +364/+372/+380)
class CC3EvaEventFXNugget : public CC3FXNuggetAdapter<RA3EvaEventFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		m_evaOwner.set(RA3FXBinary::stringAt(a, offset + 364).c_str());
		m_evaAlly.set(RA3FXBinary::stringAt(a, offset + 372).c_str());
		m_evaEnemy.set(RA3FXBinary::stringAt(a, offset + 380).c_str());
	}
};

class CC3RayEffectFXNugget : public CC3FXNuggetAdapter<RA3RayEffectFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		const uint32_t sub = offset + kCC3FXNuggetBaseSize;
		const Sage::Asset *thingAsset = RA3FXBinary::referenced(a, sub, "GameObject");
		RA3FXUtil::resolveLaserOrRayAppearance(thingAsset, m_color, m_width, m_durationSec, m_texture);
		for (int k = 0; k < 3; ++k)
		{
			m_primaryOffset[k] = RA3FXBinary::f32(a, sub + 4 + 4 * k);
			m_secondaryOffset[k] = RA3FXBinary::f32(a, sub + 16 + 4 * k);
		}
	}
};

class CC3LightPulseFXNugget : public CC3FXNuggetAdapter<RA3LightPulseFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		const uint32_t sub = offset + kCC3FXNuggetBaseSize;
		m_radius = RA3FXBinary::f32(a, sub);
		m_radiusPctOfObjectSize = RA3FXBinary::f32(a, sub + 4);
		m_increaseMs = RA3FXBinary::u32(a, sub + 8);
		m_decreaseMs = RA3FXBinary::u32(a, sub + 12);
		m_color.red = RA3FXBinary::f32(a, sub + 16);
		m_color.green = RA3FXBinary::f32(a, sub + 20);
		m_color.blue = RA3FXBinary::f32(a, sub + 24);
		if (m_color.red > 1.0f || m_color.green > 1.0f || m_color.blue > 1.0f)
		{
			m_color.red /= 255.0f;
			m_color.green /= 255.0f;
			m_color.blue /= 255.0f;
		}
	}
};

class CC3LaserFXNugget : public CC3FXNuggetAdapter<RA3LaserFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		const uint32_t sub = offset + kCC3FXNuggetBaseSize;
		const Sage::Asset *laserAsset = RA3FXBinary::referenced(a, sub, "GameObject");
		RA3FXUtil::resolveLaserOrRayAppearance(laserAsset, m_color, m_width, m_durationSec, m_texture);
		for (int k = 0; k < 3; ++k)
			m_offset[k] = RA3FXBinary::f32(a, sub + 4 + 4 * k);
		m_laserBackwards = sub + 17 <= a.size && a.data[sub + 16] != 0;
	}
};

class CC3TintDrawableFXNugget : public CC3FXNuggetAdapter<RA3TintDrawableFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		const uint32_t sub = offset + kCC3FXNuggetBaseSize;
		m_preColorTimeSec = std::max(0.0f, RA3FXBinary::f32(a, sub));
		m_postColorTimeSec = std::max(0.0f, RA3FXBinary::f32(a, sub + 4));
		m_sustainedColorTimeSec = std::max(0.0f, RA3FXBinary::f32(a, sub + 8));
		m_frequency = RA3FXBinary::f32(a, sub + 12);
		m_amplitude = RA3FXBinary::f32(a, sub + 16);
		m_color.red = RA3FXBinary::f32(a, sub + 20);
		m_color.green = RA3FXBinary::f32(a, sub + 24);
		m_color.blue = RA3FXBinary::f32(a, sub + 28);
		if (RA3DrawableExtension::tintLadderOn())
			return;
		if (m_color.red > 1.0f || m_color.green > 1.0f || m_color.blue > 1.0f)
		{
			m_color.red /= 255.0f;
			m_color.green /= 255.0f;
			m_color.blue /= 255.0f;
		}
	}
};

class CC3FXListAtBonePosFXNugget : public CC3FXNuggetAdapter<RA3FXListAtBonePosFXNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		const uint32_t sub = offset + kCC3FXNuggetBaseSize;
		if (const Sage::Asset *fx = RA3FXBinary::referenced(a, sub, "FXList"))
			m_childFxListId = fx->instanceId;
		else
			m_childFxListId = RA3FXBinary::u32(a, sub);
		m_boneName = RA3FXBinary::stringAt(a, sub + 4);
	}
};

class CC3FXParticleSysBoneNugget : public CC3FXNuggetAdapter<RA3FXParticleSysBoneNugget>
{
public:
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
		if (tok && tok->valid())
		{
			m_boneName = tok->getString("Bone");
			m_triggerType = (int)tok->getInt("TriggerType", 0);
			m_holdBetweenStateId = (int)tok->getInt("HoldBetweenStateID", 0);
			m_actionType = (int)tok->getInt("ActionType", 0);
			m_requireFrequentUpdate = tok->getBool("RequireFrequentUpdate", false);
			if (const Sage::Asset *pa = tok->getRef("Particle"))
				m_particleTemplateId = pa->instanceId;
			else
				m_particleTemplateId = tok->getU32("Particle");
			const Sage::TokenObject off = tok->object("Offset");
			if (off.valid())
			{
				m_offset[0] = off.getFloat("x", 0.0f);
				m_offset[1] = off.getFloat("y", 0.0f);
				m_offset[2] = off.getFloat("z", 0.0f);
			}
		}
	}
};

// CC3 1.9 IDA 0x004748BA: BuffNugget (TypeId 0xF537B8C5, 404B) inside FXList
class CC3BuffFXNugget : public CC3FXNuggetAdapter<RA3FXNugget>
{
public:
	static constexpr uint32_t kTypeId = 0xF537B8C5u;
	uint32_t getTypeId() const override { return kTypeId; }
	void initCC3(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
	{
		initCC3BaseFromAsset(a, offset, tok);
	}
	void doFX(const RA3FXPlayContext & /*ctx*/) const override {}
};

std::unique_ptr<RA3FXNugget> createPolymorphicCC3FXNugget(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	const uint32_t type = RA3FXBinary::u32(a, offset);
	auto make = [&](auto *ptr) -> std::unique_ptr<RA3FXNugget> {
		std::unique_ptr<typename std::remove_pointer<decltype(ptr)>::type> n(ptr);
		n->initCC3(a, offset, tok);
		return std::move(n);
	};
	if (type == Sage::hash("ParticleSystemFXNugget"))
		return make(new CC3ParticleSystemFXNugget());
	if (type == Sage::hash("SoundFXNugget"))
		return make(new CC3SoundFXNugget());
	if (type == Sage::hash("TerrainScorchFXNugget"))
		return make(new CC3TerrainScorchFXNugget());
	if (type == Sage::hash("DynamicDecalFXNugget"))
		return make(new CC3DynamicDecalFXNugget());
	if (type == Sage::hash("ForceFeedbackFXNugget"))
		return make(new CC3ForceFeedbackFXNugget());
	if (type == Sage::hash("CameraShakerVolumeFXNugget"))
		return make(new CC3CameraShakerVolumeFXNugget());
	if (type == Sage::hash("ViewShakeFXNugget"))
		return make(new CC3ViewShakeFXNugget());
	if (type == Sage::hash("AttachedModelFXNugget"))
		return make(new CC3AttachedModelFXNugget());
	if (type == Sage::hash("EvaEventFXNugget"))
		return make(new CC3EvaEventFXNugget());
	if (type == Sage::hash("RayEffectFXNugget"))
		return make(new CC3RayEffectFXNugget());
	if (type == Sage::hash("LightPulseFXNugget"))
		return make(new CC3LightPulseFXNugget());
	if (type == Sage::hash("LaserFXNugget"))
		return make(new CC3LaserFXNugget());
	if (type == Sage::hash("TintDrawableFXNugget"))
		return make(new CC3TintDrawableFXNugget());
	if (type == Sage::hash("FXListAtBonePosFXNugget"))
		return make(new CC3FXListAtBonePosFXNugget());
	if (type == Sage::hash("FXParticleSysBoneNugget"))
		return make(new CC3FXParticleSysBoneNugget());
	if (type == Sage::hash("BuffNugget"))
		return make(new CC3BuffFXNugget());

	if (s_cc3UnknownNuggets[type]++ == 0)
	{
		fprintf(stderr, "[cc3fx] %s: nugget %08X not registered\n", a.instanceName(), type);
		fflush(stderr);
	}
	return nullptr;
}

} // namespace

bool CC3FXList::isCC3Asset(const Sage::Asset &a)
{
	static const bool old = getenv("CSE_CC3_FX_PARTICLES_OLD") && getenv("CSE_CC3_FX_PARTICLES_OLD")[0] == '1';
	if (old)
		return false;
	if (a.stream && a.stream->getVersion() == 5)
		return true;
	if (SageAssetManager *owner = SageAssetManager::ownerOf(&a))
		return Sage::structuredGame(owner->game());
	return Sage::tiberiumGame();
}

void CC3FXList::initFromAsset(const Sage::Asset &a)
{
	m_asset = &a;
	m_instanceId = a.instanceId;
	m_name = a.instanceName();
	m_nuggets.clear();
	if (!a.data || a.size < 26)
		return;

	SageAssetManager *ownerMgr = SageAssetManager::ownerOf(&a);
	Sage::ScopedGame sg(ownerMgr ? ownerMgr->game() : Sage::currentGame());

	m_cullTrackingSec = RA3FXBinary::f32(a, 4);
	m_cullTrackingMin = (int)RA3FXBinary::u32(a, 8);
	m_cullTrackingMax = (int)RA3FXBinary::u32(a, 12);
	m_playEvenIfShrouded = a.data[24] != 0;
	m_tailorable = a.data[25] != 0;

	const uint32_t count = RA3FXBinary::u32(a, 16);
	const uint32_t list = RA3FXBinary::follow(a, 20);
	if (!list || !count)
		return;

	const std::vector<Sage::TokenObject> items = Sage::TokenObject::root(a).list("NuggetList");
	m_nuggets.reserve(std::min<uint32_t>(count, 64u));
	for (uint32_t i = 0; i < count && i < 64u; ++i)
	{
		const uint32_t nOff = RA3FXBinary::follow(a, list + 4 * i);
		if (!nOff)
			continue;
		const Sage::TokenObject *tok = i < items.size() ? &items[i] : nullptr;
		if (std::unique_ptr<RA3FXNugget> nug = createPolymorphicCC3FXNugget(a, nOff, tok))
			m_nuggets.push_back(std::move(nug));
	}
}
