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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleUpdateDefault.h"

RA3FXParticleUpdateDefault::RA3FXParticleUpdateDefault()
{
	m_sizeDamping.low = 1.0f;
	m_sizeDamping.high = 1.0f;
	m_angularDamping.low = 1.0f;
	m_angularDamping.high = 1.0f;
	m_angularDampingXY.low = 1.0f;
	m_angularDampingXY.high = 1.0f;
}

void RA3FXParticleUpdateDefault::initFromAsset(const Sage::Asset &a, uint32_t offset)
{
	const int rot = (int)RA3FXBinary::u32(a, offset + 4);
	m_rotationType = rot > 0 ? rot : RA3_FXROT_OFF;
	m_sizeRate = RA3FXBinary::randomAt(a, offset + 8);
	m_sizeDamping = RA3FXBinary::randomAt(a, offset + 20);
	m_angleZ = RA3FXBinary::randomAt(a, offset + 32);
	m_angularRateZ = RA3FXBinary::randomAt(a, offset + 44);
	m_angularDamping = RA3FXBinary::randomAt(a, offset + 56);
	m_angleXY = RA3FXBinary::randomAt(a, offset + 68);
	m_angularRateXY = RA3FXBinary::randomAt(a, offset + 80);
	m_angularDampingXY = RA3FXBinary::randomAt(a, offset + 92);
}
