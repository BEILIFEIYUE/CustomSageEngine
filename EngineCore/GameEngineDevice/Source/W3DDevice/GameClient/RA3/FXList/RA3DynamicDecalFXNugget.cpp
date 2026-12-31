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

#include "GameClient/RA3FXList/RA3DynamicDecalFXNugget.h"

#include "Common/SageTokenized.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"

#include <cmath>

void RA3DynamicDecalFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	if (!tok || !tok->valid())
		return;

	m_texture = tok->getString("Decal");
	m_additive = tok->getInt("Shader", 0) == 1;
	m_size = tok->getFloat("Size", 10.0f);
	m_orientToObject = tok->getBool("OrientToObject", true);
	m_allowOnObjects = tok->getBool("AllowOnObjects", true);
	m_opacityStart = tok->getFloat("OpacityStart", 0.0f);
	m_opacityPeak = tok->getFloat("OpacityPeak", 1.0f);
	m_opacityEnd = tok->getFloat("OpacityEnd", 0.0f);
	m_fadeOne = tok->getFloat("OpacityFadeTimeOne", 0.0f);
	m_fadeTwo = tok->getFloat("OpacityFadeTimeTwo", 0.0f);
	m_peakTime = tok->getFloat("OpacityPeakTime", 0.0f);
	m_delay = tok->getFloat("StartingDelay", 0.0f);
	m_lifetime = tok->getFloat("Lifetime", 1.0f);

	const Sage::TokenObject color = tok->object("Color");
	if (color.valid())
	{
		m_color[0] = color.getFloat("R", 255.0f) / 255.0f;
		m_color[1] = color.getFloat("G", 255.0f) / 255.0f;
		m_color[2] = color.getFloat("B", 255.0f) / 255.0f;
	}
	const Sage::TokenObject off = tok->object("Offset");
	if (off.valid())
	{
		m_offset[0] = off.getFloat("x", 0.0f);
		m_offset[1] = off.getFloat("y", 0.0f);
	}
}

void RA3DynamicDecalFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where || m_texture.empty())
		return;

	const float *q = ctx.where->q;
	const float yaw = m_orientToObject
		? atan2f(2.0f * (q[3] * q[2] + q[0] * q[1]), 1.0f - 2.0f * (q[1] * q[1] + q[2] * q[2]))
		: 0.0f;

	float x = ctx.where->t[0];
	float y = ctx.where->t[1];
	if (m_offset[0] != 0.0f || m_offset[1] != 0.0f)
	{
		x += m_offset[0] * cosf(yaw) - m_offset[1] * sinf(yaw);
		y += m_offset[0] * sinf(yaw) + m_offset[1] * cosf(yaw);
	}

	Real seaZ = 0.0f;
	if (m_onlyIfOnLand && TheTerrainLogic && TheTerrainLogic->isUnderwater(x, y, &seaZ))
		return;

	RA3TerrainRender::DecalSpec d;
	d.texture = m_texture.c_str();
	d.additive = m_additive;
	d.size = m_size;
	d.opacityStart = m_opacityStart;
	d.opacityPeak = m_opacityPeak;
	d.opacityEnd = m_opacityEnd;
	d.fadeOne = m_fadeOne;
	d.fadeTwo = m_fadeTwo;
	d.peakTime = m_peakTime;
	d.delay = m_delay;
	d.lifetime = m_lifetime;
	d.color[0] = m_color[0];
	d.color[1] = m_color[1];
	d.color[2] = m_color[2];
	d.angle = yaw;
	RA3TerrainRender::addDecal(x, y, d);
}
