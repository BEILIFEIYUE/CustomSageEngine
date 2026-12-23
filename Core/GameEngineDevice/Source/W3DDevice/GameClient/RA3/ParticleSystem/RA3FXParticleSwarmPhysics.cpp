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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSwarmPhysics.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"

void RA3FXParticleSwarmPhysics::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_attractStrength = RA3FXBinary::f32(a, offset + 4);
}

void RA3FXParticleSwarmPhysics::stepSystem(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const
{
	const RA3FXParticleSystemTemplate &t = *sys.t;
	// If paired with FXParticleDrawSwarm, SwarmDraw's step runs from t.swarmAttract; otherwise pull trajectory toward emitter
	if (t.swarm || t.attachToBone || m_attractStrength == 0.0f)
		return;

	sys.swarmSteps += dtFrames;
	const float dampMean = 0.5f * (t.damping.low + t.damping.high);
	for (; sys.swarmSteps >= 1.0f; sys.swarmSteps -= 1.0f)
	{
		for (RA3FXParticle &p : sys.particles)
		{
			const float age = std::max(0.0f, clockFrame - p.created);
			const float moved = RA3FXBinary::dampedIntegral(dampMean, age);
			for (int k = 0; k < 3; ++k)
			{
				const float cur = p.position[k] + p.velocity[k] * moved + t.drift[k] * age +
				                  (k == 2 ? 0.5f * t.gravity * age * age : 0.0f);
				p.position[k] += m_attractStrength * (sys.where.t[k] - cur);
			}
		}
	}
}
