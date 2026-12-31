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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleEventCollision.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

#include "GameLogic/TerrainLogic.h"

void RA3FXParticleEventCollision::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	initBaseFromAsset(a, offset);
	m_orientToTerrain = offset + 25 <= a.size && a.data[offset + 24] != 0;
}

void RA3FXParticleEventCollision::evaluateSystem(RA3FXParticleSystem &sys, size_t eventIndex, float clockFrame,
                                                 int houseRGB, std::vector<RA3FXPendingEventFX> &outPending) const
{
	if (eventIndex >= 8 || !TheTerrainLogic)
		return;
	const uint8_t bit = (uint8_t)(1u << eventIndex);
	if (!m_perParticle && (sys.sysEventFiredMask & bit))
		return;

	const RA3FXParticleSystemTemplate &t = *sys.t;
	const float dampMean = 0.5f * (t.damping.low + t.damping.high);

	for (RA3FXParticle &p : sys.particles)
	{
		if (m_perParticle ? (p.eventFiredMask & bit) != 0 : (sys.sysEventFiredMask & bit) != 0)
			continue;

		const float age = std::max(0.0f, clockFrame - p.created);
		uint32_t pr = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + (uint32_t)eventIndex * 97u + 13u;
		pr = pr * 1664525u + 1013904223u;
		const float val = m_param.type == RA3_FXDIST_CONSTANT
			? m_param.low
			: m_param.low + (m_param.high - m_param.low) * ((pr >> 8) / 16777216.0f);

		const float moved = RA3FXBinary::dampedIntegral(dampMean, age);
		const float cx = p.position[0] + p.velocity[0] * moved + t.drift[0] * age;
		const float cy = p.position[1] + p.velocity[1] * moved + t.drift[1] * age;
		const float cz = p.position[2] + p.velocity[2] * moved + t.drift[2] * age + 0.5f * t.gravity * age * age;

		Coord3D normal = {0.0f, 0.0f, 1.0f};
		const float gz = TheTerrainLogic->getGroundHeight(cx, cy, m_orientToTerrain ? &normal : nullptr);
		if (cz > gz + val)
			continue;

		RA3Render::Xform fxWhere;
		fxWhere.t[0] = cx;
		fxWhere.t[1] = cy;
		fxWhere.t[2] = gz + val;
		if (m_orientToTerrain && normal.z < 0.9999f)
		{
			const float axisLen = sqrtf(normal.y * normal.y + normal.x * normal.x);
			if (axisLen > 1e-5f)
			{
				RA3Render::qaxis(-normal.y / axisLen, normal.x / axisLen, 0.0f,
				                 acosf(std::max(-1.0f, std::min(1.0f, normal.z))), fxWhere.q);
			}
		}

		if (m_perParticle)
			p.eventFiredMask |= bit;
		else
			sys.sysEventFiredMask |= bit;

		if (m_fxListId && outPending.size() < 32)
		{
			RA3FXPendingEventFX pfx;
			pfx.fxListId = m_fxListId;
			pfx.where = fxWhere;
			pfx.houseRGB = houseRGB;
			outPending.push_back(pfx);
		}
		if (m_killAfter)
		{
			if (m_perParticle)
				p.life = 0.0f;
			else
				sys.stopped = true;
		}
		if (!m_perParticle)
			break;
	}
}
