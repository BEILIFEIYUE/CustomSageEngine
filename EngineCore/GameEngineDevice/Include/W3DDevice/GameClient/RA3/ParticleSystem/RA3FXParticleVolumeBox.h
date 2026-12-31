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
// RA3FXParticleVolumeBox.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleEmissionVolumeBox module (FXParticleSystem/VolumeModules.xsd,
// TypeId = 0x4A0B96F4).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleVolumeBox : public RA3FXParticleVolumeModule
{
public:
	static constexpr uint32_t kTypeId = 0x4A0B96F4u;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleVolumeKind getVolumeKind() const override { return RA3_FXVOL_BOX; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);
	const float *getHalfSize() const { return m_halfSize; }

	bool samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const override;

private:
	float m_halfSize[3] = {0.0f, 0.0f, 0.0f};
};
