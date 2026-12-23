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

bool RA3ParticleSystemFXNugget::passesFilter(const RA3FXPlayContext &ctx) const
{
	static const bool waterLandOff = getenv("GGC_RA3_FX_WATERLAND") && getenv("GGC_RA3_FX_WATERLAND")[0] == '0';
	if (!waterLandOff && m_onlyIfOnWater && !ctx.isOnWater())
		return false;
	return RA3FXNugget::passesFilter(ctx);
}

void RA3ParticleSystemFXNugget::doFX(const RA3FXPlayContext &ctx) const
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
