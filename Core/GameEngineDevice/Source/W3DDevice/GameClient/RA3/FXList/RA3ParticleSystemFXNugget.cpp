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

#include "GameClient/RA3FXList/RA3ParticleSystemFXNugget.h"

#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/SageGame.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

void RA3ParticleSystemFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	if (offset + 145 > a.size)
		return;

	if (const Sage::Asset *ta = RA3FXBinary::referenced(a, offset + 44, "FXParticleSystemTemplate"))
		m_particleTemplateId = ta->instanceId;
	else
		m_particleTemplateId = RA3FXBinary::u32(a, offset + 44);

	const int count = (int)RA3FXBinary::u32(a, offset + 48);
	m_count = count < 1 ? 1 : (count > 16 ? 16 : count);
	m_createBone = RA3FXBinary::stringAt(a, offset + 52);
	m_targetBone = RA3FXBinary::stringAt(a, offset + 60);
	m_targetCoeff = RA3FXBinary::f32(a, offset + 68);
	m_systemLifeFrames = RA3FXBinary::f32(a, offset + 72) * RA3FXBinary::kParticleFramesPerSecond;
	for (int k = 0; k < 3; ++k)
	{
		m_rotAngles[k] = RA3FXBinary::f32(a, offset + 76 + 4 * k);
		m_offset[k] = RA3FXBinary::f32(a, offset + 88 + 4 * k);
	}
	const uint32_t targetOffsetPtr = RA3FXBinary::follow(a, offset + 100);
	if (targetOffsetPtr && targetOffsetPtr + 12 <= a.size)
	{
		m_hasTargetOffset = true;
		for (int k = 0; k < 3; ++k)
			m_targetOffset[k] = RA3FXBinary::f32(a, targetOffsetPtr + 4 * k);
	}

	auto readRv = [&](uint32_t off) -> RandVar {
		RandVar rv;
		rv.type = (int)RA3FXBinary::u32(a, off);
		rv.low = RA3FXBinary::f32(a, off + 4);
		rv.high = RA3FXBinary::f32(a, off + 8);
		return rv;
	};
	m_radius = readRv(offset + 104);
	m_height = readRv(offset + 116);
	m_delay = readRv(offset + 128);

	m_orientToObject = a.data[offset + 140] != 0;
	m_ricochet = a.data[offset + 141] != 0;
	m_createAtGroundHeight = a.data[offset + 142] != 0;
	m_useTarget = a.data[offset + 143] != 0;
	m_setTargetMatrix = a.data[offset + 144] != 0;
	m_onlyIfOnWater = (offset + 146 <= a.size) && (a.data[offset + 145] != 0);
}

/// GGC_RA3_FX_PLACE_OLD=1 (drawing only): the particle systems and attached models of the effect lists as before 533400, 5364A0 and 521060 were read
static bool placesOwn()
{
	static const bool old = getenv("GGC_RA3_FX_PLACE_OLD") != nullptr && getenv("GGC_RA3_FX_PLACE_OLD")[0] == '1';
	return !old && Sage::isRedAlert3Family();
}

/// FX_LAND_BRIDGE (520BA0, 533400; E1 + E2): what every effect is asked first has no word of land or water; each particle system asks where it is, and on a bridge
/// it is on land. GGC_RA3_FX_LAND_BRIDGE_OLD=1: OnlyIfOnLand asked of the ground under the effect first, so none over a bridge's water
bool RA3ParticleSystemFXNugget::asksLandItself() const
{
	static const bool old = getenv("GGC_RA3_FX_LAND_BRIDGE_OLD") != nullptr && getenv("GGC_RA3_FX_LAND_BRIDGE_OLD")[0] == '1';
	return !old && placesOwn();
}

bool RA3ParticleSystemFXNugget::passesFilter(const RA3FXPlayContext &ctx) const
{
	static const bool waterLandOff = getenv("GGC_RA3_FX_WATERLAND") && getenv("GGC_RA3_FX_WATERLAND")[0] == '0';
	if (!placesOwn() && !waterLandOff && m_onlyIfOnWater && !ctx.isOnWater())	// (533400: each system by its own place)
		return false;
	return RA3FXNugget::passesFilter(ctx);
}

/** 536480 (at a place), 5364A0 (on an object), 533400 (E1): each of Count systems. At CreateOverrideBone of the object (UseTarget: of the other
	* one), just there; without one, or at a place, at the place and Offset, turned as the effect is, Radius off it to any side and Height up,
	* or on the ground (CreateAtGroundHeight: neither Offset's z nor Height then). Its axes are the effect's only with OrientToObject; Ricochet
	* on an object turns the effect away from the other one. Then Rotate, about x, y and z. OnlyIfOnLand and OnlyIfOnWater ask where this
	* system is. It aims at TargetBone of the other one (or at that one), at the place an effect at a place was given, at TargetOffset from
	* itself: the last of them. (An object without the bone: the original makes it at the map's corner, so it is not seen) */
void RA3ParticleSystemFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!placesOwn())
	{
		doFXOld(ctx);
		return;
	}
	if (!ctx.where || !m_particleTemplateId)
		return;
	const RA3Particles::Template *t = RA3Particles::findTemplate(m_particleTemplateId);
	if (!t || !t->drawn)
		return;

	const RA3Render::Xform &where = *ctx.where;
	const Object *on = ctx.isOnObject() ? ctx.primary : nullptr, *other = on != nullptr ? ctx.secondaryObj : nullptr;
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
		if (on != nullptr && !m_createBone.empty())
		{
			if (!RA3FXUtil::lookupObjectBoneWorld(m_useTarget && other != nullptr ? other : on, m_createBone, x))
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

void RA3ParticleSystemFXNugget::doFXOld(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where || !m_particleTemplateId)
		return;
	const RA3Particles::Template *t = RA3Particles::findTemplate(m_particleTemplateId);
	if (!t || !t->drawn)
		return;

	RA3Render::Xform baseWhere = *ctx.where;
	if (!m_createBone.empty())
	{
		const Object *boneOwner = (m_useTarget && ctx.secondaryObj) ? ctx.secondaryObj : ctx.primary;
		RA3FXUtil::lookupObjectBoneWorld(boneOwner, m_createBone, baseWhere);
	}

	float targetPos[3] = {0.0f, 0.0f, 0.0f};
	bool hasTarget = false;
	if (ctx.target)
	{
		memcpy(targetPos, ctx.target, sizeof(targetPos));
		hasTarget = true;
	}
	else if (ctx.secondaryObj)
	{
		targetPos[0] = ctx.secondaryObj->getPosition()->x;
		targetPos[1] = ctx.secondaryObj->getPosition()->y;
		targetPos[2] = ctx.secondaryObj->getPosition()->z;
		hasTarget = true;
	}
	if (!m_targetBone.empty() && ctx.secondaryObj)
	{
		RA3Render::Xform tbWhere;
		if (RA3FXUtil::lookupObjectBoneWorld(ctx.secondaryObj, m_targetBone, tbWhere))
		{
			memcpy(targetPos, tbWhere.t, sizeof(targetPos));
			hasTarget = true;
		}
	}
	if (hasTarget && m_hasTargetOffset)
	{
		for (int k = 0; k < 3; ++k)
			targetPos[k] += m_targetOffset[k];
	}

	bool orient = m_orientToObject;
	if (m_ricochet && hasTarget)
	{
		static const bool hammerMgOld = getenv("GGC_RA3_HAMMER_MG_HITFX_OLD") && getenv("GGC_RA3_HAMMER_MG_HITFX_OLD")[0] == '1';
		const float dx = hammerMgOld ? (baseWhere.t[0] - targetPos[0]) : (targetPos[0] - baseWhere.t[0]);
		const float dy = hammerMgOld ? (baseWhere.t[1] - targetPos[1]) : (targetPos[1] - baseWhere.t[1]);
		if (dx * dx + dy * dy > 1e-6f)
		{
			RA3Render::qaxis(0.0f, 0.0f, 1.0f, atan2f(dy, dx), baseWhere.q);
			orient = true;
		}
	}

	const bool useTarget = m_useTarget && hasTarget;
	static const bool manCannonOld = getenv("GGC_RA3_MANCANNON_FX_BONE_OLD") && getenv("GGC_RA3_MANCANNON_FX_BONE_OLD")[0] == '1';
	auto sample = [](const RandVar &v) -> float {
		if (v.type == RA3_FXDIST_CONSTANT)
			return v.low;
		if (!manCannonOld && v.low >= v.high)
			return v.high;
		return v.low + (v.high - v.low) * RA3FXUtil::rand01();
	};

	for (int i = 0; i < m_count; ++i)
	{
		RA3Render::Xform x = baseWhere;
		if (!orient)
		{
			x.q[0] = x.q[1] = x.q[2] = 0.0f;
			x.q[3] = 1.0f;
		}
		if (m_setTargetMatrix && hasTarget)
		{
			const float dx = targetPos[0] - x.t[0];
			const float dy = targetPos[1] - x.t[1];
			const float dz = targetPos[2] - x.t[2];
			const float flat = sqrtf(dx * dx + dy * dy);
			if (flat > 1e-5f || fabsf(dz) > 1e-5f)
			{
				float qYaw[4], qPitch[4];
				RA3Render::qaxis(0.0f, 0.0f, 1.0f, atan2f(dy, dx), qYaw);
				RA3Render::qaxis(0.0f, 1.0f, 0.0f, -atan2f(dz, flat), qPitch);
				RA3Render::qmul(qYaw, qPitch, x.q);
			}
		}
		if (m_rotAngles[0] != 0.0f || m_rotAngles[1] != 0.0f || m_rotAngles[2] != 0.0f)
		{
			static const float AXES[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
			for (int axis = 0; axis < 3; ++axis)
			{
				if (m_rotAngles[axis] != 0.0f)
				{
					float qr[4], tmp[4];
					RA3Render::qaxis(AXES[axis][0], AXES[axis][1], AXES[axis][2], m_rotAngles[axis], qr);
					RA3Render::qmul(x.q, qr, tmp);
					memcpy(x.q, tmp, sizeof(x.q));
				}
			}
		}

		float off[3] = {m_offset[0], m_offset[1], m_offset[2]};
		const float r = sample(m_radius);
		if (r != 0.0f)
		{
			const float angle = 6.2831853f * RA3FXUtil::rand01();
			off[0] += r * cosf(angle);
			off[1] += r * sinf(angle);
		}
		off[2] += sample(m_height);
		float turned[3];
		RA3Render::qrot(x.q, off, turned);
		for (int k = 0; k < 3; ++k)
			x.t[k] += turned[k];
		if (m_createAtGroundHeight && TheTerrainRenderObject)
			x.t[2] = TheTerrainRenderObject->getHeightMapHeight(x.t[0], x.t[1], nullptr) + off[2];

		const RA3Particles::SystemId id = RA3Particles::create(t, x, std::max(0.0f, sample(m_delay)), m_systemLifeFrames);
		if (useTarget && id)
		{
			float targetAt[3];
			for (int k = 0; k < 3; ++k)
				targetAt[k] = x.t[k] + m_targetCoeff * (targetPos[k] - x.t[k]);
			RA3FXParticleSystemManager::instance().setSystemTarget(id, targetAt);
		}
	}
}
