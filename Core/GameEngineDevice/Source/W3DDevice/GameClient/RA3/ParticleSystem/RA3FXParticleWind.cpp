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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleWind.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

void RA3FXParticleWind::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_motion = RA3_FXWIND_NOT_USED;
	if (!offset || offset + 48 > a.size)
		return;

	const int wm = (int)RA3FXBinary::u32(a, offset);
	m_motion = (wm >= RA3_FXWIND_NOT_USED && wm <= RA3_FXWIND_CIRCULAR) ? wm : RA3_FXWIND_NOT_USED;
	m_strength = RA3FXBinary::f32(a, offset + 4);
	m_fullDist = RA3FXBinary::f32(a, offset + 8);
	m_zeroDist = RA3FXBinary::f32(a, offset + 12);
	m_changeMin = RA3FXBinary::f32(a, offset + 16);
	m_changeMax = RA3FXBinary::f32(a, offset + 20);
	m_startMin = RA3FXBinary::f32(a, offset + 24);
	m_startMax = RA3FXBinary::f32(a, offset + 28);
	m_endMin = RA3FXBinary::f32(a, offset + 32);
	m_endMax = RA3FXBinary::f32(a, offset + 36);
	m_turbAmp = RA3FXBinary::f32(a, offset + 40);
	m_turbFreq = RA3FXBinary::f32(a, offset + 44);
}

void RA3FXParticleWind::initSystemState(RA3FXParticleSystem &sys) const
{
	sys.windMotion = m_motion;
	if (m_motion == RA3_FXWIND_PING_PONG)
	{
		sys.windStart = m_startMin + (m_startMax - m_startMin) * sys.rand01();
		sys.windEnd = m_endMin + (m_endMax - m_endMin) * sys.rand01();
		sys.windRate = m_changeMin + (m_changeMax - m_changeMin) * sys.rand01();
		sys.windAngle = sys.windStart + (sys.windEnd - sys.windStart) * sys.rand01();
		sys.windForward = sys.rand01() >= 0.5f;
	}
	else if (m_motion == RA3_FXWIND_CIRCULAR)
	{
		sys.windRate = m_changeMin + (m_changeMax - m_changeMin) * sys.rand01();
		sys.windAngle = 6.2831853f * sys.rand01();
	}
}

void RA3FXParticleWind::stepSystem(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const
{
	const RA3FXParticleSystemTemplate &t = *sys.t;
	static const bool particleParityOld = getenv("GGC_RA3_PARTICLE_PARITY_OLD") && getenv("GGC_RA3_PARTICLE_PARITY_OLD")[0] == '1';
	if ((sys.windMotion != RA3_FXWIND_PING_PONG && sys.windMotion != RA3_FXWIND_CIRCULAR) ||
	    t.attachToBone || (m_strength == 0.0f && m_turbAmp <= 0.0f) ||
	    !(particleParityOld || (m_zeroDist > 0.0f && t.type != RA3_FXPARTICLE_GPU_PARTICLE)))
	{
		return;
	}

	sys.windSteps += dtFrames;
	const float dampMean = 0.5f * (t.damping.low + t.damping.high);
	for (; sys.windSteps >= 1.0f; sys.windSteps -= 1.0f)
	{
		if (sys.windMotion == RA3_FXWIND_PING_PONG)
		{
			const float halfSpan = 0.5f * (sys.windEnd - sys.windStart);
			const float absHalf = fabsf(halfSpan);
			const float mid = sys.windStart + halfSpan;
			const float step = absHalf > 1e-5f
				? std::max(0.005f, (1.0f - std::min(1.0f, fabsf(mid - sys.windAngle) / absHalf)) * sys.windRate)
				: std::max(0.005f, sys.windRate);
			if (sys.windForward)
			{
				sys.windAngle += step;
				if ((sys.windEnd >= sys.windStart && sys.windAngle >= sys.windEnd) ||
				    (sys.windEnd < sys.windStart && sys.windAngle <= sys.windEnd))
				{
					sys.windForward = false;
					sys.windRate = m_changeMin + (m_changeMax - m_changeMin) * sys.rand01();
					sys.windStart = m_startMin + (m_startMax - m_startMin) * sys.rand01();
				}
			}
			else
			{
				sys.windAngle -= step;
				if ((sys.windEnd >= sys.windStart && sys.windAngle <= sys.windStart) ||
				    (sys.windEnd < sys.windStart && sys.windAngle >= sys.windStart))
				{
					sys.windForward = true;
					sys.windRate = m_changeMin + (m_changeMax - m_changeMin) * sys.rand01();
					sys.windEnd = m_endMin + (m_endMax - m_endMin) * sys.rand01();
				}
			}
		}
		else
		{
			sys.windAngle = fmodf(sys.windAngle + sys.windRate, 6.2831853f);
		}

		const float wc = cosf(sys.windAngle), ws = sinf(sys.windAngle);
		for (RA3FXParticle &p : sys.particles)
		{
			const float age = std::max(0.0f, clockFrame - p.created);
			const float moved = RA3FXBinary::dampedIntegral(dampMean, age);
			const float cx = p.position[0] + p.velocity[0] * moved + t.drift[0] * age;
			const float cy = p.position[1] + p.velocity[1] * moved + t.drift[1] * age;
			const float cz = p.position[2] + p.velocity[2] * moved + t.drift[2] * age + 0.5f * t.gravity * age * age;
			const float dx = cx - sys.where.t[0], dy = cy - sys.where.t[1], dz = cz - sys.where.t[2];
			const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
			if (m_zeroDist > 0.0f && dist >= m_zeroDist)
				continue;
			float atten = 1.0f;
			if (m_zeroDist > m_fullDist && dist > m_fullDist)
				atten = 1.0f - (dist - m_fullDist) / (m_zeroDist - m_fullDist);
			const float pScale = 0.7f + 0.6f * (p.seed * 0.0625f);
			const float disp = pScale * m_strength * atten *
			                   (particleParityOld ? 1.0f : (1.0f / RA3FXBinary::kParticleFramesPerSecond));
			p.position[0] += wc * disp;
			p.position[1] += ws * disp;
			if (m_turbAmp > 0.0f)
			{
				const float ta = cz * m_turbFreq + p.seed;
				const float tb = (2.0f * sys.rand01() - 1.0f) * m_turbAmp * atten *
				                 (particleParityOld ? 1.0f : (1.0f / RA3FXBinary::kParticleFramesPerSecond));
				p.position[0] += cosf(ta) * tb;
				p.position[1] += sinf(ta) * tb;
			}
		}
	}
}
