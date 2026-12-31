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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumePoint.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

void RA3FXParticleVolumeModule::getOutwardDirection(RA3FXParticleSystem &sys, const float localPos[3],
                                                    float speed, float /*otherSpeed*/, float outVel[3]) const
{
	float d[3] = {localPos[0], localPos[1], localPos[2]};
	float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	if (len < 1e-4f)
	{
		RA3FXBinary::sampleUnitVector(sys.random, d, false);
		len = 1.0f;
	}
	for (int k = 0; k < 3; ++k)
		outVel[k] = (d[k] / len) * speed;
}

void RA3FXParticleVolumePoint::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_hollow = offset + 5 <= a.size && a.data[offset + 4] != 0;
}

bool RA3FXParticleVolumePoint::samplePosition(RA3FXParticleSystem & /*sys*/, float outLocalPos[3]) const
{
	outLocalPos[0] = 0.0f;
	outLocalPos[1] = 0.0f;
	outLocalPos[2] = 0.0f;
	return true;
}

void RA3FXParticleVolumePoint::getOutwardDirection(RA3FXParticleSystem &sys, const float localPos[3],
                                                   float speed, float otherSpeed, float outVel[3]) const
{
	RA3FXParticleVolumeModule::getOutwardDirection(sys, localPos, speed, otherSpeed, outVel);
	outVel[2] += otherSpeed;
}
