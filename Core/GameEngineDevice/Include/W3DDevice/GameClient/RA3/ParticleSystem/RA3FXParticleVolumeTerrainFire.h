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
// RA3FXParticleVolumeTerrainFire.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleEmissionVolumeTerrainFire module (FXParticleSystem/VolumeModules.xsd,
// TypeId = 0xE0E03E35).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleVolumeTerrainFire : public RA3FXParticleVolumeModule
{
public:
	static constexpr uint32_t kTypeId = 0xE0E03E35u;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleVolumeKind getVolumeKind() const override { return RA3_FXVOL_TERRAIN_FIRE; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);
	float getCellEmissionChance() const { return m_cellEmissionChance; }
	const RA3FXParticleRandomValue *getOffset() const { return m_offset; }

	bool samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const override;

private:
	float m_cellEmissionChance = 1.0f;
	RA3FXParticleRandomValue m_offset[3];
};
