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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeCylinder.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

void RA3FXParticleVolumeCylinder::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_hollow = offset + 5 <= a.size && a.data[offset + 4] != 0;
	m_radius = RA3FXBinary::f32(a, offset + 8);
	m_radiusRate = RA3FXBinary::f32(a, offset + 12);
	m_length = RA3FXBinary::f32(a, offset + 16);
	for (int k = 0; k < 3; ++k)
		m_offset[k] = RA3FXBinary::f32(a, offset + 20 + 4 * k);
}

void RA3FXParticleVolumeCylinder::updateVolume(RA3FXParticleSystem &sys, float activeDt) const
{
	if (m_radiusRate != 0.0f && activeDt > 0.0f)
		sys.cylinderRadius = std::max(0.1f, sys.cylinderRadius + m_radiusRate * activeDt);
}

bool RA3FXParticleVolumeCylinder::samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const
{
	const float baseR = sys.cylinderRadius > 0.0f ? sys.cylinderRadius : m_radius;
	const float a = 6.2831853f * sys.rand01();
	const float r = baseR * (m_hollow ? 1.0f : sqrtf(sys.rand01()));
	outLocalPos[0] = r * cosf(a) + m_offset[0];
	outLocalPos[1] = r * sinf(a) + m_offset[1];
	outLocalPos[2] = m_length * sys.rand01() + m_offset[2];
	return true;
}

void RA3FXParticleVolumeCylinder::getOutwardDirection(RA3FXParticleSystem &sys, const float localPos[3],
                                                      float speed, float otherSpeed, float outVel[3]) const
{
	float dx = localPos[0] - m_offset[0];
	float dy = localPos[1] - m_offset[1];
	float len = sqrtf(dx * dx + dy * dy);
	if (len < 1e-4f)
	{
		const float a = 6.2831853f * sys.rand01();
		dx = cosf(a);
		dy = sinf(a);
		len = 1.0f;
	}
	outVel[0] = (dx / len) * speed;
	outVel[1] = (dy / len) * speed;
	outVel[2] = otherSpeed;
}
