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
// RA3FXParticleVolumeSpline.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleEmissionVolumeSpline module (FXParticleSystem/VolumeModules.xsd,
// TypeId = 0x2F6F162A).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleVolumeSpline : public RA3FXParticleVolumeModule
{
public:
	static constexpr uint32_t kTypeId = 0x2F6F162Au;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleVolumeKind getVolumeKind() const override { return RA3_FXVOL_SPLINE; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);
	const float *getStartPoint() const { return m_start; }
	const float *getEndPoint() const { return m_end; }

	bool samplePosition(RA3FXParticleSystem &sys, float outLocalPos[3]) const override;
	void getOutwardDirection(RA3FXParticleSystem &sys, const float localPos[3],
	                         float speed, float otherSpeed, float outVel[3]) const override;

private:
	float m_start[3] = {0.0f, 0.0f, 0.0f};
	float m_end[3] = {0.0f, 0.0f, 0.0f};
};
