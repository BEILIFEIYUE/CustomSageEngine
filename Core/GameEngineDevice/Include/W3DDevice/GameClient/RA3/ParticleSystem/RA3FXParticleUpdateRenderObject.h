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
// RA3FXParticleUpdateRenderObject.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleUpdateRenderObject module (FXParticleSystem/UpdateModules.xsd,
// TypeId = 0x0DFB6E4A, retail builder = 0x006B8BB0, sizeof = 200B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleUpdateRenderObject : public RA3FXParticleUpdateModule
{
public:
	static constexpr uint32_t kTypeId = 0x0DFB6E4Au;

	uint32_t getTypeId() const override { return kTypeId; }
	bool isRenderObjectUpdate() const override { return true; }

	virtual void initFromAsset(const Sage::Asset &a, uint32_t offset);

	const RA3FXParticleRandomValue *getAngle3() const { return m_angle3; }
	const RA3FXParticleRandomValue *getAngularRate3() const { return m_angularRate3; }
	const RA3FXParticleRandomValue &getAngularDamping() const { return m_angularDamping; }
	const RA3FXParticleRandomValue *getStartSize3() const { return m_startSize3; }
	const RA3FXParticleRandomValue *getSizeRate3() const { return m_sizeRate3; }
	const RA3FXParticleRandomValue *getSizeDamping3() const { return m_sizeDamping3; }

protected:
	RA3FXParticleRandomValue m_angle3[3];
	RA3FXParticleRandomValue m_angularRate3[3];
	RA3FXParticleRandomValue m_angularDamping;
	RA3FXParticleRandomValue m_startSize3[3];
	RA3FXParticleRandomValue m_sizeRate3[3];
	RA3FXParticleRandomValue m_sizeDamping3[3];
};
