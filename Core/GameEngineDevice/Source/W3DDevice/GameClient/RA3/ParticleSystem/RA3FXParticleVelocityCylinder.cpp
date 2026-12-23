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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocityCylinder.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

void RA3FXParticleVelocityCylinder::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_radial = RA3FXBinary::randomAt(a, offset + 4);
	m_normal = RA3FXBinary::randomAt(a, offset + 16);
}

void RA3FXParticleVelocityCylinder::sampleVelocity(RA3FXParticleSystem &sys, const RA3FXParticleVolumeModule * /*volume*/,
                                                   const float /*localPos*/[3], float outLocalVel[3]) const
{
	const float a = 6.2831853f * sys.rand01();
	const float radial = sys.sample(m_radial);
	const float normal = sys.sample(m_normal);
	outLocalVel[0] = cosf(a) * radial;
	outLocalVel[1] = sinf(a) * radial;
	outLocalVel[2] = normal;
}
