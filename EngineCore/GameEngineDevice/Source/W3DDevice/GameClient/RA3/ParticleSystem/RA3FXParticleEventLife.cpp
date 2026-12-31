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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleEventLife.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

void RA3FXParticleEventLife::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	initBaseFromAsset(a, offset);
}

void RA3FXParticleEventLife::evaluateSystem(RA3FXParticleSystem &sys, size_t eventIndex, float clockFrame,
                                            int houseRGB, std::vector<RA3FXPendingEventFX> &outPending) const
{
	if (eventIndex >= 8)
		return;
	const uint8_t bit = (uint8_t)(1u << eventIndex);

	if (!m_perParticle)
	{
		if (sys.sysEventFiredMask & bit)
			return;
		uint32_t sr = 2654435761u * (sys.id + (uint32_t)eventIndex * 31u) + 17u;
		sr = sr * 1664525u + 1013904223u;
		const float evTime = m_param.type == RA3_FXDIST_CONSTANT
			? m_param.low
			: m_param.low + (m_param.high - m_param.low) * ((sr >> 8) / 16777216.0f);
		if (sys.age >= std::max(0.0f, evTime))
		{
			sys.sysEventFiredMask |= bit;
			if (m_fxListId && outPending.size() < 32)
			{
				RA3FXPendingEventFX pfx;
				pfx.fxListId = m_fxListId;
				pfx.where = sys.where;
				pfx.houseRGB = houseRGB;
				outPending.push_back(pfx);
			}
			if (m_killAfter)
				sys.stopped = true;
		}
		return;
	}

	const RA3FXParticleSystemTemplate &t = *sys.t;
	const float dampMean = 0.5f * (t.damping.low + t.damping.high);
	for (RA3FXParticle &p : sys.particles)
	{
		if ((p.eventFiredMask & bit) != 0)
			continue;
		const float age = std::max(0.0f, clockFrame - p.created);
		uint32_t pr = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + (uint32_t)eventIndex * 97u + 13u;
		pr = pr * 1664525u + 1013904223u;
		const float val = m_param.type == RA3_FXDIST_CONSTANT
			? m_param.low
			: m_param.low + (m_param.high - m_param.low) * ((pr >> 8) / 16777216.0f);
		if (age < std::max(0.0f, val))
			continue;

		const float moved = RA3FXBinary::dampedIntegral(dampMean, age);
		RA3Render::Xform fxWhere;
		fxWhere.t[0] = p.position[0] + p.velocity[0] * moved + t.drift[0] * age;
		fxWhere.t[1] = p.position[1] + p.velocity[1] * moved + t.drift[1] * age;
		fxWhere.t[2] = p.position[2] + p.velocity[2] * moved + t.drift[2] * age + 0.5f * t.gravity * age * age;

		p.eventFiredMask |= bit;
		if (m_fxListId && outPending.size() < 32)
		{
			RA3FXPendingEventFX pfx;
			pfx.fxListId = m_fxListId;
			pfx.where = fxWhere;
			pfx.houseRGB = houseRGB;
			outPending.push_back(pfx);
		}
		if (m_killAfter)
			p.life = 0.0f;
	}
}
