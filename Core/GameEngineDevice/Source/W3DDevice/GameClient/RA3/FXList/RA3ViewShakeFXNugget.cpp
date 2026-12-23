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

#include "GameClient/RA3FXList/RA3ViewShakeFXNugget.h"

#include "GameClient/View.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

void RA3ViewShakeFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	m_shakeType = (int)RA3FXBinary::u32(a, offset + 44);
}

void RA3ViewShakeFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where || !TheTacticalView)
		return;
	if (m_shakeType >= View::SHAKE_SUBTLE && m_shakeType < View::SHAKE_COUNT)
	{
		const Coord3D pos = {ctx.where->t[0], ctx.where->t[1], ctx.where->t[2]};
		TheTacticalView->shake(&pos, (View::CameraShakeType)m_shakeType);
	}
}
