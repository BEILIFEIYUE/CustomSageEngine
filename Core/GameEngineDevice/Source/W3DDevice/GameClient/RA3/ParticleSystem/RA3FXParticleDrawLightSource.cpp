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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawLightSource.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

void RA3FXParticleDrawLightSource::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	const float ratio = RA3FXBinary::f32(a, offset + 4);
	m_lightRatio = (ratio >= 0.0f && ratio < 1.0f) ? ratio : 0.0f;
}

void RA3FXParticleDrawLightSource::collectLights(const RA3FXParticleSystem &sys, float clockFrame,
                                                 std::vector<RA3Render::PointLight> &out) const
{
	const RA3FXParticleSystemTemplate &t = *sys.t;
	const float scale = 0.5f * (t.colorScale.low + t.colorScale.high);
	for (const RA3FXParticle &p : sys.particles)
	{
		if (out.size() >= 512)
			return;
		const float age = clockFrame - p.created;
		if (age < 0.0f || p.life <= 0.0f)
			continue;
		const float rel = age / p.life;
		const int seg = rel < t.timeKeys[1] ? 0 : rel < t.timeKeys[2] ? 1 : 2;
		RA3Render::PointLight l;
		float strongest = 0.0f;
		for (int c = 0; c < 3; ++c)
		{
			const float g = std::max(0.0f, t.colorFunctions[seg * 2][c] * rel + t.colorFunctions[seg * 2 + 1][c]);
			l.color[c] = powf(g, 2.2f) * scale;
			strongest = std::max(strongest, l.color[c]);
		}
		const float size = 0.5f * (t.size.low + t.size.high) +
		                   0.5f * (t.sizeRate.low + t.sizeRate.high) *
		                   RA3FXBinary::dampedIntegral(0.5f * (t.sizeDamping.low + t.sizeDamping.high), age);
		if (strongest < 0.01f || size < 1.0f)
			continue;
		const float moved = RA3FXBinary::dampedIntegral(0.5f * (t.damping.low + t.damping.high), age);
		for (int k = 0; k < 3; ++k)
			l.position[k] = p.position[k] + p.velocity[k] * moved + t.drift[k] * age;
		l.position[2] += 0.5f * t.gravity * age * age;
		l.outer = size;
		l.inner = size * m_lightRatio;
		out.push_back(l);
	}
}
