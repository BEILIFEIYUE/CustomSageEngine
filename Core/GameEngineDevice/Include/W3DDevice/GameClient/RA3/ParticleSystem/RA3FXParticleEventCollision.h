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
// RA3FXParticleEventCollision.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleEventCollision module (FXParticleSystem/EventModules.xsd,
// TypeId = 0x401E3B7F, retail builder = 0x006B6B70, runtime = 0x006C4A10).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleEventCollision : public RA3FXParticleEventModule
{
public:
	static constexpr uint32_t kTypeId = 0x401E3B7Fu;

	uint32_t getTypeId() const override { return kTypeId; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);
	bool isOrientFXToTerrain() const { return m_orientToTerrain; }

	void evaluateSystem(RA3FXParticleSystem &sys, size_t eventIndex, float clockFrame,
	                    int houseRGB, std::vector<RA3FXPendingEventFX> &outPending) const override;

private:
	bool m_orientToTerrain = false;
};
