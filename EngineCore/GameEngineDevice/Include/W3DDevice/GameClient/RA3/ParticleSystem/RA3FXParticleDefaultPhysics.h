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

// ---------------------------------------------------------------------------
// RA3FXParticleDefaultPhysics.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleDefaultPhysics module (AssetTypeFXParticleSystem.xsd, TypeId =
// 0xB96643FF, builder = 0x006B8910, vtable = 0x00C19C50, sizeof = 36B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleDefaultPhysics : public RA3FXParticlePhysicsModule
{
public:
	static constexpr uint32_t kTypeId = 0xB96643FFu;

	RA3FXParticleDefaultPhysics();
	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	virtual uint32_t getTypeId() const override { return kTypeId; }
	virtual float getGravity() const override { return m_gravity; }
	virtual RA3FXParticleRandomValue getDamping() const override { return m_damping; }
	virtual const float *getDrift() const override { return m_drift; }
	virtual bool isSwirly() const override { return m_swirly; }
	virtual bool isAttachToBone() const override { return m_attachToBone; }

	virtual void stepSystem(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const override;

private:
	float m_gravity = 0.0f;
	RA3FXParticleRandomValue m_damping;
	float m_drift[3] = {0.0f, 0.0f, 0.0f};
	bool m_swirly = false;
	bool m_attachToBone = false;
};
