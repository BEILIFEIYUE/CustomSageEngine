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

#include "GameClient/RA3FXList/RA3TintDrawableFXNugget.h"

#include "GameClient/Drawable.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

void RA3TintDrawableFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	m_preColorTimeSec = std::max(0.0f, RA3FXBinary::f32(a, offset + 44));
	m_postColorTimeSec = std::max(0.0f, RA3FXBinary::f32(a, offset + 48));
	m_sustainedColorTimeSec = std::max(0.0f, RA3FXBinary::f32(a, offset + 52));
	m_frequency = RA3FXBinary::f32(a, offset + 56);
	m_amplitude = RA3FXBinary::f32(a, offset + 60);
	m_color.red = RA3FXBinary::f32(a, offset + 64);
	m_color.green = RA3FXBinary::f32(a, offset + 68);
	m_color.blue = RA3FXBinary::f32(a, offset + 72);
	if (RA3DrawableExtension::tintLadderOn())		// (521540: the colour as it is written)
		return;
	if (m_color.red > 1.0f || m_color.green > 1.0f || m_color.blue > 1.0f)
	{
		m_color.red /= 255.0f;
		m_color.green /= 255.0f;
		m_color.blue /= 255.0f;
	}
}

void RA3TintDrawableFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.primary || !ctx.primary->getDrawable())
		return;
	if (RA3DrawableExtension::tintLadderOn())
	{
		// (521540, E1: its seconds are taken as thousandths and then counted as client frames, the original's own mistake; no data has one)
		const Real colour[3] = {m_color.red, m_color.green, m_color.blue};
		RA3DrawableExtension::askTint(ctx.primary->getDrawable(), colour, (UnsignedInt)(m_preColorTimeSec * 1000.0f), (UnsignedInt)(m_postColorTimeSec * 1000.0f),
			(UnsignedInt)(m_sustainedColorTimeSec * 1000.0f), m_frequency, m_amplitude);
		return;
	}
	const UnsignedInt attackFrames = (UnsignedInt)ceilf(m_preColorTimeSec * LOGICFRAMES_PER_SECOND);
	const UnsignedInt decayFrames = std::max<UnsignedInt>(1u, (UnsignedInt)ceilf(m_postColorTimeSec * LOGICFRAMES_PER_SECOND));
	const UnsignedInt sustainFrames = (UnsignedInt)ceilf(m_sustainedColorTimeSec * LOGICFRAMES_PER_SECOND);
	ctx.primary->getDrawable()->colorFlash(&m_color, decayFrames, attackFrames, sustainFrames);
}
