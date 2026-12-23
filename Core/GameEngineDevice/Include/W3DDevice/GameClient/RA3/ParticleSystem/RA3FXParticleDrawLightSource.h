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
// RA3FXParticleDrawLightSource.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleDrawLightSource module (FXParticleSystem/DrawModules.xsd,
// TypeId = 0x51DAE8C4, retail builder = 0x006B6880, sizeof = 8B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleDrawLightSource : public RA3FXParticleDrawModule
{
public:
	static constexpr uint32_t kTypeId = 0x51DAE8C4u;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleDrawKind getDrawKind() const override { return RA3_FXDRAW_LIGHT_SOURCE; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	float getMaximumIntensityRadiusRatio() const { return m_lightRatio; }

	void collectLights(const RA3FXParticleSystem &sys, float clockFrame,
	                   std::vector<RA3Render::PointLight> &out) const override;

private:
	float m_lightRatio = 0.0f;
};
