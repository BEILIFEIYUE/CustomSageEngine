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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDefaultPhysics.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

RA3FXParticleDefaultPhysics::RA3FXParticleDefaultPhysics()
{
	m_damping.low = 1.0f;
	m_damping.high = 1.0f;
}

void RA3FXParticleDefaultPhysics::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_gravity = RA3FXBinary::f32(a, offset + 4);
	m_damping = RA3FXBinary::randomAt(a, offset + 8);
	for (int k = 0; k < 3; ++k)
		m_drift[k] = RA3FXBinary::f32(a, offset + 20 + 4 * k);
	m_swirly = offset + 33 <= a.size && a.data[offset + 32] != 0;
	m_attachToBone = offset + 34 <= a.size && a.data[offset + 33] != 0;
}

void RA3FXParticleDefaultPhysics::stepSystem(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const
{
	// FXParticleDefaultPhysics.@Swirly (0x006B9C90): helical curl around particle motion
	if (m_swirly && !m_attachToBone && dtFrames > 0.0f && !sys.particles.empty())
	{
		const float swirlStep = std::min(4.0f, dtFrames) * 0.15f;
		for (RA3FXParticle &p : sys.particles)
		{
			const float age = std::max(0.0f, clockFrame - p.created);
			const float phase = age * 0.25f + p.seed * 1.5707963f;
			p.position[0] += cosf(phase) * swirlStep;
			p.position[1] += sinf(phase) * swirlStep;
		}
	}
}
