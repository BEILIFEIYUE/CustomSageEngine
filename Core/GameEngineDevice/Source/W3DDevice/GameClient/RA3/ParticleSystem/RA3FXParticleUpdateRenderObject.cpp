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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleUpdateRenderObject.h"

void RA3FXParticleUpdateRenderObject::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	const int rot = (int)RA3FXBinary::u32(a, offset + 4);
	m_rotationType = rot > 0 ? rot : RA3_FXROT_OFF;
	for (int k = 0; k < 3; ++k)
	{
		m_angle3[k] = RA3FXBinary::randomAt(a, offset + 8 + 24 * k);
		m_angularRate3[k] = RA3FXBinary::randomAt(a, offset + 20 + 24 * k);
	}
	m_angularDamping = RA3FXBinary::randomAt(a, offset + 80);
	RA3FXParticleRandomValue *const sizes[3] = {m_startSize3, m_sizeRate3, m_sizeDamping3};
	for (int v = 0; v < 3; ++v)
		for (int k = 0; k < 3; ++k)
			sizes[v][k] = RA3FXBinary::randomAt(a, offset + 92 + 36 * v + 12 * k);
}
