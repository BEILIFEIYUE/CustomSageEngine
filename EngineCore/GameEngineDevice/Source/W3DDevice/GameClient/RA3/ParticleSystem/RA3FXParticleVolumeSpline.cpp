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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeSpline.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

void RA3FXParticleVolumeSpline::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_hollow = offset + 5 <= a.size && a.data[offset + 4] != 0;
	for (int k = 0; k < 3; ++k)
	{
		m_start[k] = RA3FXBinary::f32(a, offset + 8 + 4 * k);
		m_end[k] = RA3FXBinary::f32(a, offset + 20 + 4 * k);
	}
}

bool RA3FXParticleVolumeSpline::samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const
{
	// Smooth cubic Hermite parameterization across [StartPoint, EndPoint]
	const float u = sys.rand01();
	const float s = u * u * (3.0f - 2.0f * u);
	for (int k = 0; k < 3; ++k)
		outLocalPos[k] = m_start[k] + (m_end[k] - m_start[k]) * s;
	return true;
}

void RA3FXParticleVolumeSpline::getOutwardDirection(RA3FXParticleSystem & /*sys*/, const float /*localPos*/[3],
                                                    float speed, float otherSpeed, float outVel[3]) const
{
	const float dx = m_end[0] - m_start[0];
	const float dy = m_end[1] - m_start[1];
	const float len = sqrtf(dx * dx + dy * dy);
	if (len > 1e-4f)
	{
		outVel[0] = (dy / len) * speed;
		outVel[1] = (-dx / len) * speed;
	}
	else
	{
		outVel[0] = 0.0f;
		outVel[1] = 0.0f;
	}
	outVel[2] = otherSpeed;
}
