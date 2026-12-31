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
#include "Common/SageGame.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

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

// The wind of 1.12 (E1): 6C3900 begins it with the system, 6B6BA0 is a client frame of it, 6C39E0 what it does to one particle.
// CSE_RA3_WIND_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath: as before (RA3FXParticleWindOld.inl)
static bool ownStepsOn()
{
	static const bool old = getenv("CSE_RA3_WIND_STEPS_OLD") && getenv("CSE_RA3_WIND_STEPS_OLD")[0] == '1';
	return !old && Sage::isRedAlert3Family();
}

static float between(RA3FXParticleSystem &sys, float low, float high)
{
	return low >= high ? high : low + (high - low) * sys.rand01();
}

/// 6C3900: it blows from somewhere between the two angles, forward; how fast it turns is not said yet (so the first way of a PING_PONG
/// is the slowest there is, 0.005 a frame: the original's own)
void RA3FXParticleWind::initSystemState(RA3FXParticleSystem &sys) const
{
	if (!ownStepsOn())
	{
		initSystemStateOld(sys);
		return;
	}
	sys.windMotion = m_motion;
	sys.windForward = true;
	sys.windRate = 0.0f;
	sys.windStart = between(sys, m_startMin, m_startMax);
	sys.windEnd = between(sys, m_endMin, m_endMax);
	sys.windAngle = between(sys, sys.windStart, sys.windEnd);
}

/// 6B6BA0
void RA3FXParticleWind::turn(RA3FXParticleSystem &sys) const
{
	const float circle = 6.2831853f;
	if (sys.windMotion == RA3_FXWIND_PING_PONG)
	{
		const float half = (sys.windEnd - sys.windStart) * 0.5f;
		const float way = half != 0.0f ? (1.0f - fabsf(half - sys.windAngle + sys.windStart) / half) * sys.windRate : 0.0f;
		const float step = std::max(0.005f, way);
		if (sys.windForward)
		{
			sys.windAngle += step;
			if (sys.windAngle < sys.windEnd)
				return;
		}
		else
		{
			sys.windAngle -= step;
			if (sys.windStart < sys.windAngle)
				return;
		}
		sys.windForward = !sys.windForward;
		sys.windRate = between(sys, m_changeMin, m_changeMax);
		sys.windStart = between(sys, m_startMin, m_startMax);
		sys.windEnd = between(sys, m_endMin, m_endMax);
	}
	else if (sys.windMotion == RA3_FXWIND_CIRCULAR)
	{
		if (sys.windRate == 0.0f)
			sys.windRate = between(sys, m_changeMin, m_changeMax);
		sys.windAngle += sys.windRate;
		if (sys.windAngle > circle)
			sys.windAngle -= circle;
		else if (sys.windAngle < 0.0f)
			sys.windAngle += circle;
	}
}

/// 6C39E0, a client frame's: along the wind by its Strength, 0.7 to 1.3 of it, each particle its own; all of it as far as
/// ZeroStrengthDist (the original means to let it grow weaker from FullStrengthDist on, but reads ZeroStrengthDist there too), and the
/// turbulence by the particle's size. (The turbulence's angle starts at the particle's +124, not known: its seed here)
void RA3FXParticleWind::stepSystem(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const
{
	if (!ownStepsOn())
	{
		stepSystemOld(sys, dtFrames, clockFrame);
		return;
	}
	const RA3FXParticleSystemTemplate &t = *sys.t;
	if (sys.windMotion == RA3_FXWIND_NOT_USED || t.attachToBone || t.type == RA3_FXPARTICLE_GPU_PARTICLE)
		return;
	const float dampMean = 0.5f * (t.damping.low + t.damping.high);
	for (sys.windSteps += dtFrames; sys.windSteps >= 1.0f; sys.windSteps -= 1.0f)
	{
		turn(sys);
		const float along = cosf(sys.windAngle), across = sinf(sys.windAngle);
		for (RA3FXParticle &p : sys.particles)
		{
			const float age = std::max(0.0f, clockFrame - p.created);
			const float moved = RA3FXBinary::dampedIntegral(dampMean, age);
			const float at[3] = {p.position[0] + p.velocity[0] * moved + t.drift[0] * age, p.position[1] + p.velocity[1] * moved + t.drift[1] * age,
				p.position[2] + p.velocity[2] * moved + t.drift[2] * age + 0.5f * t.gravity * age * age};
			const float d[3] = {at[0] - sys.where.t[0], at[1] - sys.where.t[1], at[2] - sys.where.t[2]};
			if (m_zeroDist * m_zeroDist <= d[0] * d[0] + d[1] * d[1] + d[2] * d[2])
				continue;
			const float push = (0.7f + 0.6f * (p.seed * 0.0625f)) * m_strength;
			p.position[0] += along * push;
			p.position[1] += across * push;
			if (m_turbAmp > 0.0f)
			{
				uint32_t r = (uint32_t)(p.seed * 268435456.0f) * 2654435761u + 7u;
				auto rnd = [&r](const RA3FXParticleRandomValue &v) {
					r = r * 1664525u + 1013904223u;
					return v.low + (v.high - v.low) * ((r >> 8) / 16777216.0f);
				};
				rnd(t.damping);		// (the draws of the module that draws it)
				const float size0 = rnd(t.size) + p.sizeBonus, rate = rnd(t.sizeRate), damping = rnd(t.sizeDamping);
				const float size = size0 + rate * RA3FXBinary::dampedIntegral(damping, age);
				const float angle = at[2] * m_turbFreq + p.seed;
				p.position[0] += cosf(angle) * size * m_turbAmp;
				p.position[1] += sinf(angle) * size * m_turbAmp;
			}
		}
	}
}

#include "RA3FXParticleWindOld.inl"
