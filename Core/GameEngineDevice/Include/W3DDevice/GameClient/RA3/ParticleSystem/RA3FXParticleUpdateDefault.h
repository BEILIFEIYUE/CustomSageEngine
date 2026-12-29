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
// RA3FXParticleUpdateDefault.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleUpdateDefault module (FXParticleSystem/UpdateModules.xsd,
// TypeId = 0xAEDEA298, retail builder = 0x006B7080, sizeof = 104B).
// Reads @Rotation at offset + 4 (previously skipped).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleUpdateDefault : public RA3FXParticleUpdateModule
{
public:
	static constexpr uint32_t kTypeId = 0xAEDEA298u;

	RA3FXParticleUpdateDefault();

	uint32_t getTypeId() const override { return kTypeId; }
	bool isRenderObjectUpdate() const override { return false; }

	virtual void initFromAsset(const Sage::Asset &a, uint32_t offset);

	const RA3FXParticleRandomValue &getSizeRate() const { return m_sizeRate; }
	const RA3FXParticleRandomValue &getSizeDamping() const { return m_sizeDamping; }
	const RA3FXParticleRandomValue &getAngleZ() const { return m_angleZ; }
	const RA3FXParticleRandomValue &getAngularRateZ() const { return m_angularRateZ; }
	const RA3FXParticleRandomValue &getAngularDamping() const { return m_angularDamping; }
	const RA3FXParticleRandomValue &getAngleXY() const { return m_angleXY; }
	const RA3FXParticleRandomValue &getAngularRateXY() const { return m_angularRateXY; }
	const RA3FXParticleRandomValue &getAngularDampingXY() const { return m_angularDampingXY; }

protected:
	RA3FXParticleRandomValue m_sizeRate;
	RA3FXParticleRandomValue m_sizeDamping;
	RA3FXParticleRandomValue m_angleZ;
	RA3FXParticleRandomValue m_angularRateZ;
	RA3FXParticleRandomValue m_angularDamping;
	RA3FXParticleRandomValue m_angleXY;
	RA3FXParticleRandomValue m_angularRateXY;
	RA3FXParticleRandomValue m_angularDampingXY;
};
