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

#include "GameClient/RA3FXList/RA3CameraShakerVolumeFXNugget.h"

#include "W3DDevice/GameClient/CameraShakeSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

void RA3CameraShakerVolumeFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	m_radius = RA3FXBinary::f32(a, offset + 44);
	m_duration = RA3FXBinary::f32(a, offset + 48);
	m_amplitude = RA3FXBinary::f32(a, offset + 52);
}

void RA3CameraShakerVolumeFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where)
		return;
	if (m_radius > 0.0f && m_duration > 0.0f && m_amplitude > 0.0f)
		CameraShakerSystem.Add_Camera_Shake(Vector3(ctx.where->t[0], ctx.where->t[1], ctx.where->t[2]),
		                                    m_radius, m_duration, m_amplitude);
}
