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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVolumeTerrainFire.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"

void RA3FXParticleVolumeTerrainFire::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	m_hollow = offset + 5 <= a.size && a.data[offset + 4] != 0;
	m_cellEmissionChance = RA3FXBinary::f32(a, offset + 8);
	for (int k = 0; k < 3; ++k)
		m_offset[k] = RA3FXBinary::randomAt(a, offset + 12 + 12 * k);
}

bool RA3FXParticleVolumeTerrainFire::samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const
{
	if (m_cellEmissionChance > 0.0f && m_cellEmissionChance < 1.0f && sys.rand01() > m_cellEmissionChance)
		return false;
	for (int k = 0; k < 3; ++k)
		outLocalPos[k] = sys.sample(m_offset[k]);
	return true;
}
