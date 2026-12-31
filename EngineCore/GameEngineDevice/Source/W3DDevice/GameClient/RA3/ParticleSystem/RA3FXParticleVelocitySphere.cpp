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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocitySphere.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

void RA3FXParticleVelocitySphere::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_speed = RA3FXBinary::randomAt(a, offset + 4);
}

void RA3FXParticleVelocitySphere::sampleVelocity(RA3FXParticleSystem &sys, const RA3FXParticleVolumeModule * /*volume*/,
                                                 const float /*localPos*/[3], float outLocalVel[3]) const
{
	float d[3];
	RA3FXBinary::sampleUnitVector(sys.random, d, false);
	const float speed = sys.sample(m_speed);
	for (int k = 0; k < 3; ++k)
		outLocalVel[k] = d[k] * speed;
}
