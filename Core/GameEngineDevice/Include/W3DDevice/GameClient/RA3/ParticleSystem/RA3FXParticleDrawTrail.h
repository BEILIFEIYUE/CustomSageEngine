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
// RA3FXParticleDrawTrail.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleDrawTrail module (FXParticleSystem/DrawModules.xsd,
// TypeId = 0xCB254E9B, retail builder = 0x006B6F70, sizeof = 64B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleDrawTrail : public RA3FXParticleDrawModule
{
public:
	static constexpr uint32_t kTypeId = 0xCB254E9Bu;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleDrawKind getDrawKind() const override { return RA3_FXDRAW_TRAIL; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	float getTrailLife() const { return m_trailLife; }
	const float *getTile() const { return m_tile; }
	const float *getScroll() const { return m_scroll; }

	void drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
	               const RA3Render::View &view, const RA3Render::Mat &viewMat,
	               const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
	               float clockFrame, unsigned long long softDepth) const override;

	static void renderRibbonBatch(const RA3FXParticleSystem *const *systems, size_t count,
	                              const RA3Render::View &view, float clockFrame,
	                              float trailLife, const float tile[2], const float scroll[2]);

private:
	float m_trailLife = 30.0f;
	float m_tile[2] = {1.0f, 1.0f};
	float m_scroll[2] = {0.0f, 0.0f};
};
