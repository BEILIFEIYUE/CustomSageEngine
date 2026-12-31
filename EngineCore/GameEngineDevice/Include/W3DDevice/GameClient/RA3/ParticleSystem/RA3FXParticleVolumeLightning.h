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
// RA3FXParticleVolumeLightning.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleEmissionVolumeLightning module (FXParticleSystem/VolumeModules.xsd,
// TypeId = 0x54D712BF, 5 uses in RA3/EP1).
// Emits uniformly along the active lightning bolt segment (aimed target or
// DrawLightning StartPoint..EndPoint).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleVolumeLightning : public RA3FXParticleVolumeModule
{
public:
	static constexpr uint32_t kTypeId = 0x54D712BFu;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleVolumeKind getVolumeKind() const override { return RA3_FXVOL_LIGHTNING; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	bool samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const override;
	void getOutwardDirection(RA3FXParticleSystem &sys, const float localPos[3],
	                         float speed, float otherSpeed, float outVel[3]) const override;
};
