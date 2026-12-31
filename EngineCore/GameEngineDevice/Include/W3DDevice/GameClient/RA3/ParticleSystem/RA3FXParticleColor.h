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
// RA3FXParticleColor.h -- Standalone 1:1 Red Alert 3 / Uprising FXParticleColor
// subcomponent (AssetTypeFXParticleSystem.xsd, TypeId = 0x534597E0, builder =
// 0x006B8130 / 0x006B8760, vtable = 0x00C19148, sizeof = 132B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleAlpha.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleColor
{
public:
	struct Keyframe
	{
		float time = 0.0f;
		float rgb[3] = {0.0f, 0.0f, 0.0f};
	};

	RA3FXParticleColor();
	virtual ~RA3FXParticleColor() = default;

	virtual void initFromAsset(const Sage::Asset &a, uint32_t offset);

	/// Merge color and alpha curves into GpuParticle.fx's 3 linear RGBA segments (Particle_ComputeColor)
	void compileGpuSegments(const RA3FXParticleAlpha &alpha, float outColorFunctions[6][4], float outTimeKeys[4]) const;

	virtual void evaluateRgbAt(float relativeAge, float outRgb[3], float fallback = 1.0f) const;

	bool isUseHouseColor() const { return m_useHouseColor; }
	float getHouseColorSaturation() const { return m_houseSaturation; }
	const RA3FXParticleRandomValue &getColorScale() const { return m_colorScale; }

protected:
	std::vector<Keyframe> m_keyframes;
	RA3FXParticleRandomValue m_colorScale;
	bool m_useHouseColor = false;
	float m_houseSaturation = 1.0f;
};
