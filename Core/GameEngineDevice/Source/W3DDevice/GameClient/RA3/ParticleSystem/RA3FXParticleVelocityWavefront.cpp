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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityWavefront.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

void RA3FXParticleVelocityWavefront::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	const int ws = (int)RA3FXBinary::u32(a, offset + 4);
	m_shape = (ws == RA3_FXWAVE_LINE) ? RA3_FXWAVE_LINE : RA3_FXWAVE_CIRCLE;
	m_velocity = RA3FXBinary::randomAt(a, offset + 8);
	m_amplitude = RA3FXBinary::randomAt(a, offset + 20);
	m_initialRadius = RA3FXBinary::randomAt(a, offset + 32);
	m_lineWidth = RA3FXBinary::randomAt(a, offset + 44);
	m_lineAngle = RA3FXBinary::randomAt(a, offset + 56);
}

void RA3FXParticleVelocityWavefront::sampleVelocity(RA3FXParticleSystem & /*sys*/, const RA3FXParticleVolumeModule * /*volume*/,
                                                    const float /*localPos*/[3], float outLocalVel[3]) const
{
	outLocalVel[0] = 0.0f;
	outLocalVel[1] = 0.0f;
	outLocalVel[2] = 0.0f;
}

void RA3FXParticleVelocityWavefront::emitWavefront(RA3FXParticleSystem &sys, const float worldPos[3]) const
{
	RA3FXParticleSystemManager &mgr = RA3FXParticleSystemManager::instance();
	static const bool rings = getenv("CSE_RA3_WAVE_RINGS") && getenv("CSE_RA3_WAVE_RINGS")[0] == '1';
	const float now = RA3FXParticleSystemManager::waveTime();

	if (rings)
	{
		const float radius0 = std::max(0.0f, sys.sample(m_initialRadius));
		const float speed = sys.sample(m_velocity);
		const float amplitude = sys.sample(m_amplitude);
		const float phase = sys.rand01();
		mgr.addLegacyWavefrontRing(worldPos, radius0, speed, amplitude, now, phase);
		return;
	}

	const float speed = sys.sample(m_velocity);
	const float amplitude = sys.sample(m_amplitude);
	if (m_shape == RA3_FXWAVE_LINE)
	{
		const float width = std::max(0.0f, sys.sample(m_lineWidth));
		const float lAngle = sys.sample(m_lineAngle);
		mgr.emitWaveLine(worldPos, sys.where.q, width, lAngle, amplitude, speed, now);
	}
	else
	{
		const float radius = std::max(0.0f, sys.sample(m_initialRadius));
		mgr.emitWaveCircle(worldPos, radius, amplitude, speed, now);
	}
}
