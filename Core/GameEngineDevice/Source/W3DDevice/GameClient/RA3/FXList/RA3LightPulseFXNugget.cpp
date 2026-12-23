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

#include "GameClient/RA3FXList/RA3LightPulseFXNugget.h"

#include "GameClient/Display.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

void RA3LightPulseFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	m_radius = RA3FXBinary::f32(a, offset + 44);
	m_radiusPctOfObjectSize = RA3FXBinary::f32(a, offset + 48);
	m_increaseMs = RA3FXBinary::u32(a, offset + 52);
	m_decreaseMs = RA3FXBinary::u32(a, offset + 56);
	m_color.red = RA3FXBinary::f32(a, offset + 60);
	m_color.green = RA3FXBinary::f32(a, offset + 64);
	m_color.blue = RA3FXBinary::f32(a, offset + 68);
	if (m_color.red > 1.0f || m_color.green > 1.0f || m_color.blue > 1.0f)
	{
		m_color.red /= 255.0f;
		m_color.green /= 255.0f;
		m_color.blue /= 255.0f;
	}
}

void RA3LightPulseFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where || !TheDisplay)
		return;
	float radius = m_radius;
	if (m_radiusPctOfObjectSize > 0.0f && ctx.primary)
		radius = ctx.primary->getGeometryInfo().getBoundingCircleRadius() * m_radiusPctOfObjectSize;
	if (radius <= 0.0f)
		return;

	const UnsignedInt incFrames = std::max<UnsignedInt>(1u, (UnsignedInt)((m_increaseMs * LOGICFRAMES_PER_SECOND + 999u) / 1000u));
	const UnsignedInt decFrames = std::max<UnsignedInt>(1u, (UnsignedInt)((m_decreaseMs * LOGICFRAMES_PER_SECOND + 999u) / 1000u));
	const Coord3D pos = {ctx.where->t[0], ctx.where->t[1], ctx.where->t[2]};
	TheDisplay->createLightPulse(&pos, &m_color, 1.0f, radius, incFrames, decFrames);
}
