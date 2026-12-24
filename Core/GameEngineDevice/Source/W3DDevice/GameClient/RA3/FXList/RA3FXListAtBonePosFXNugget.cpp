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

#include "GameClient/RA3FXList/RA3FXListAtBonePosFXNugget.h"
#include "GameClient/RA3FXList/SageFXList.h"

#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

void RA3FXListAtBonePosFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	if (const Sage::Asset *fx = RA3FXBinary::referenced(a, offset + 44, "FXList"))
		m_childFxListId = fx->instanceId;
	else
		m_childFxListId = RA3FXBinary::u32(a, offset + 44);
	m_boneName = RA3FXBinary::stringAt(a, offset + 48);
}

void RA3FXListAtBonePosFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where || !m_childFxListId)
		return;

	bool playedAtBone = false;
	if (ctx.primary && ctx.primary->getDrawable() && !m_boneName.empty())
	{
		Drawable *draw = ctx.primary->getDrawable();
		Coord3D bonePos[40];
		Matrix3D boneMtx[40];
		for (Int startIdx = 0; startIdx <= 1; ++startIdx)
		{
			const Int found = draw->getCurrentClientBonePositions(m_boneName.c_str(), startIdx, bonePos, boneMtx, 40);
			for (Int bi = 0; bi < found; ++bi)
			{
				Coord3D wp;
				Matrix3D wm;
				ctx.primary->convertBonePosToWorldPos(&bonePos[bi], &boneMtx[bi], &wp, &wm);
				RA3Render::Xform bw;
				bw.t[0] = wp.x;
				bw.t[1] = wp.y;
				bw.t[2] = wp.z;
				RA3FXUtil::matrixToQuat(wm, bw.q);
				SageFXListStore::playFXListAtXform(m_childFxListId, bw, ctx.depth + 1, ctx.target, ctx.primary, ctx.secondaryObj);
				playedAtBone = true;
			}
		}
	}
	if (!playedAtBone)
		SageFXListStore::playFXListAtXform(m_childFxListId, *ctx.where, ctx.depth + 1, ctx.target, ctx.primary, ctx.secondaryObj);
}
