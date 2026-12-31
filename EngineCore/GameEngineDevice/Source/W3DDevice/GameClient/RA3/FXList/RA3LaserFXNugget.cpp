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

#include "GameClient/RA3FXList/RA3LaserFXNugget.h"
#include "GameClient/RA3FXList/SageFXList.h"

#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

#include <utility>

void RA3LaserFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	const Sage::Asset *laserAsset = RA3FXBinary::referenced(a, offset + 44, "GameObject");
	RA3FXUtil::resolveLaserOrRayAppearance(laserAsset, m_color, m_width, m_durationSec, m_texture);
	for (int k = 0; k < 3; ++k)
		m_offset[k] = RA3FXBinary::f32(a, offset + 48 + 4 * k);
	m_laserBackwards = offset + 61 <= a.size && a.data[offset + 60] != 0;
}

void RA3LaserFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where || !TheSageFXListStore)
		return;

	float sPos[3] = {ctx.where->t[0], ctx.where->t[1], ctx.where->t[2]};
	float ePos[3] = {0.0f, 0.0f, 0.0f};

	if (ctx.target || ctx.secondaryObj)
	{
		ePos[0] = ctx.target ? ctx.target[0] : ctx.secondaryObj->getPosition()->x;
		ePos[1] = ctx.target ? ctx.target[1] : ctx.secondaryObj->getPosition()->y;
		ePos[2] = ctx.target ? ctx.target[2] : ctx.secondaryObj->getPosition()->z;
	}
	else
	{
		for (int k = 0; k < 3; ++k)
			ePos[k] = sPos[k] + m_offset[k];
	}

	if (m_laserBackwards)
	{
		for (int k = 0; k < 3; ++k)
			std::swap(sPos[k], ePos[k]);
	}

	TheSageFXListStore->addClientBeam(sPos, ePos, ctx.clockSec, ctx.clockSec + m_durationSec, m_width, m_color, m_texture);
}
