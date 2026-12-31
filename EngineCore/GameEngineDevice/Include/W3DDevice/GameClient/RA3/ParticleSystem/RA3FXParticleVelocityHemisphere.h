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
// RA3FXParticleVelocityHemisphere.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleEmissionVelocityHemisphere module (VelocityModules.xsd,
// TypeId = 0x8BB38534).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleVelocitySphere.h"

class RA3FXParticleVelocityHemisphere : public RA3FXParticleVelocitySphere
{
public:
	static constexpr uint32_t kTypeId = 0x8BB38534u;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleVelocityKind getVelocityKind() const override { return RA3_FXVEL_HEMISPHERE; }

	void sampleVelocity(RA3FXParticleSystem &sys, const RA3FXParticleVolumeModule *volume,
	                    const float localPos[3], float outLocalVel[3]) const override;
};
