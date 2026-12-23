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
// RA3FXParticleVelocityOutward.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleEmissionVelocityOutward module (VelocityModules.xsd,
// TypeId = 0xCF2FD6DF, retail runtime = 0x006B74E0 / 0x006BCAD0).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleVelocityOutward : public RA3FXParticleVelocityModule
{
public:
	static constexpr uint32_t kTypeId = 0xCF2FD6DFu;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleVelocityKind getVelocityKind() const override { return RA3_FXVEL_OUTWARD; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);
	const RA3FXParticleRandomValue &getSpeed() const { return m_speed; }
	const RA3FXParticleRandomValue &getOtherSpeed() const { return m_otherSpeed; }

	void sampleVelocity(RA3FXParticleSystem &sys, const RA3FXParticleVolumeModule *volume,
	                    const float localPos[3], float outLocalVel[3]) const override;

private:
	RA3FXParticleRandomValue m_speed;
	RA3FXParticleRandomValue m_otherSpeed;
};
