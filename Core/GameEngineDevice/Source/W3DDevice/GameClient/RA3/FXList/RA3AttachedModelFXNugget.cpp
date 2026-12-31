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

#include "GameClient/RA3FXList/RA3AttachedModelFXNugget.h"
#include "GameClient/RA3FXList/SageFXList.h"

#include "GameClient/Drawable.h"
#include "Common/SageGame.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

void RA3AttachedModelFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	if (const Sage::Asset *mdlAsset = RA3FXBinary::referenced(a, offset + 44, "W3DContainer"))
		m_modelId = mdlAsset->instanceId;
	else
		m_modelId = RA3FXBinary::u32(a, offset + 44);
	m_expireSec = RA3FXBinary::f32(a, offset + 48);
	m_randomlyRotate = offset + 53 <= a.size && a.data[offset + 52] != 0;
}

void RA3AttachedModelFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!ctx.where || !m_modelId || m_expireSec <= 0.0f || !TheSageFXListStore)
		return;
	// (BEC910: at a place nothing; 521060: on an object's drawable). CSE_RA3_FX_PLACE_OLD=1: at a place too
	static const bool old = getenv("CSE_RA3_FX_PLACE_OLD") != nullptr && getenv("CSE_RA3_FX_PLACE_OLD")[0] == '1';
	if (!old && Sage::isRedAlert3Family() && (ctx.primary == nullptr || ctx.primary->getDrawable() == nullptr))
		return;
	const RA3Render::Model *mdl = RA3Render::model(m_modelId);
	if (!mdl)
		return;

	RA3Render::Xform w = *ctx.where;
	if (m_randomlyRotate)
	{
		float qz[4], qy[4], qx[4], tmp[4];
		RA3Render::qaxis(0.0f, 0.0f, 1.0f, 6.2831853f * RA3FXUtil::rand01(), qz);
		RA3Render::qaxis(0.0f, 1.0f, 0.0f, 6.2831853f * RA3FXUtil::rand01(), qy);
		RA3Render::qaxis(1.0f, 0.0f, 0.0f, 6.2831853f * RA3FXUtil::rand01(), qx);
		RA3Render::qmul(qz, qy, tmp);
		RA3Render::qmul(tmp, qx, w.q);
	}

	DrawableID drawId = INVALID_DRAWABLE_ID;
	float localPos[3] = {0.0f, 0.0f, 0.0f};
	float localQuat[4] = {0.0f, 0.0f, 0.0f, 1.0f};
	const unsigned teamRGB = ctx.primary ? ((unsigned)ctx.primary->getIndicatorColor() & 0xFFFFFFu) : 0u;

	if (ctx.primary && ctx.primary->getDrawable())
	{
		drawId = ctx.primary->getDrawable()->getID();
		RA3Render::Xform objXf;
		objXf.t[0] = ctx.primary->getPosition()->x;
		objXf.t[1] = ctx.primary->getPosition()->y;
		objXf.t[2] = ctx.primary->getPosition()->z;
		if (ctx.primary->getTransformMatrix())
			RA3FXUtil::matrixToQuat(*ctx.primary->getTransformMatrix(), objXf.q);
		const float invObjQ[4] = {-objXf.q[0], -objXf.q[1], -objXf.q[2], objXf.q[3]};
		const float diff[3] = {w.t[0] - objXf.t[0], w.t[1] - objXf.t[1], w.t[2] - objXf.t[2]};
		RA3Render::qrot(invObjQ, diff, localPos);
		RA3Render::qmul(invObjQ, w.q, localQuat);
	}

	TheSageFXListStore->addAttachedModel(drawId, mdl, localPos, localQuat, w, ctx.clockSec + (double)m_expireSec, teamRGB);
}
