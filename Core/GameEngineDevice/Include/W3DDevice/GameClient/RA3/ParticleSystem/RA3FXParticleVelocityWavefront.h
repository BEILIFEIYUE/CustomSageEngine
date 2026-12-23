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
// RA3FXParticleVelocityWavefront.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleEmissionVelocityWavefront module (VelocityModules.xsd,
// TypeId = 0xECF79BC7, WAVE_PARTICLE ocean displacement wavefronts).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleVelocityWavefront : public RA3FXParticleVelocityModule
{
public:
	static constexpr uint32_t kTypeId = 0xECF79BC7u;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleVelocityKind getVelocityKind() const override { return RA3_FXVEL_WAVEFRONT; }
	bool isWavefront() const override { return true; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	int getShape() const { return m_shape; }
	const RA3FXParticleRandomValue &getVelocity() const { return m_velocity; }
	const RA3FXParticleRandomValue &getAmplitude() const { return m_amplitude; }
	const RA3FXParticleRandomValue &getInitialRadius() const { return m_initialRadius; }
	const RA3FXParticleRandomValue &getLineWidth() const { return m_lineWidth; }
	const RA3FXParticleRandomValue &getLineAngle() const { return m_lineAngle; }

	void sampleVelocity(RA3FXParticleSystem &sys, const RA3FXParticleVolumeModule *volume,
	                    const float localPos[3], float outLocalVel[3]) const override;

	void emitWavefront(RA3FXParticleSystem &sys, const float worldPos[3]) const;

private:
	int m_shape = RA3_FXWAVE_CIRCLE;
	RA3FXParticleRandomValue m_velocity;
	RA3FXParticleRandomValue m_amplitude;
	RA3FXParticleRandomValue m_initialRadius;
	RA3FXParticleRandomValue m_lineWidth;
	RA3FXParticleRandomValue m_lineAngle;
};
