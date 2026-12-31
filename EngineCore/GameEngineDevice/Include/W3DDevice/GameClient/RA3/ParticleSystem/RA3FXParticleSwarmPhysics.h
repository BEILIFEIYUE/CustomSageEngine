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
// RA3FXParticleSwarmPhysics.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleSwarmPhysics module (AssetTypeFXParticleSystem.xsd, TypeId =
// 0x75CD18B3, builder = 0x006B7900, vtable = 0x00C197D4, sizeof = 8B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleSwarmPhysics : public RA3FXParticlePhysicsModule
{
public:
	static constexpr uint32_t kTypeId = 0x75CD18B3u;

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	virtual uint32_t getTypeId() const override { return kTypeId; }
	virtual bool isSwarmPhysics() const override { return true; }
	virtual float getSwarmAttract() const override { return m_attractStrength; }

	virtual void stepSystem(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const override;

private:
	float m_attractStrength = 0.0f;
};
