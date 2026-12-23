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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityOutward.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

void RA3FXParticleVelocityOutward::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_speed = RA3FXBinary::randomAt(a, offset + 4);
	m_otherSpeed = RA3FXBinary::randomAt(a, offset + 16);
}

void RA3FXParticleVelocityOutward::sampleVelocity(RA3FXParticleSystem &sys, const RA3FXParticleVolumeModule *volume,
                                                  const float localPos[3], float outLocalVel[3]) const
{
	const float speed = sys.sample(m_speed);
	const float other = sys.sample(m_otherSpeed);
	if (volume)
	{
		volume->getOutwardDirection(sys, localPos, speed, other, outLocalVel);
	}
	else
	{
		float d[3] = {localPos[0], localPos[1], localPos[2]};
		float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		if (len < 1e-4f)
		{
			RA3FXBinary::sampleUnitVector(sys.random, d, false);
			len = 1.0f;
		}
		for (int k = 0; k < 3; ++k)
			outLocalVel[k] = (d[k] / len) * speed;
		outLocalVel[2] += other;
	}
}
