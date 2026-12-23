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
// RA3FXParticleDrawRenderObject.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleDrawRenderObject module (FXParticleSystem/DrawModules.xsd,
// TypeId = 0xCB25505B, retail builder = 0x006B8930, sizeof = 84B).
// Preserves ObjectSet.@Percent probability weighting.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleDrawRenderObject : public RA3FXParticleDrawModule
{
public:
	static constexpr uint32_t kTypeId = 0xCB25505Bu;

	struct WeightedDrawable
	{
		uint32_t drawableId = 0;
		float cumulativeWeight = 1.0f;
	};

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleDrawKind getDrawKind() const override { return RA3_FXDRAW_RENDER_OBJECT; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	float getSinkRate() const { return m_sinkRate; }
	bool isMultiRenderObjects() const { return m_multiRenderObjects; }
	bool isSinkOnTerrainCollision() const { return m_sinkOnTerrainCollision; }
	uint32_t getPrimaryDrawableId() const { return m_weightedDrawables.empty() ? 0 : m_weightedDrawables[0].drawableId; }
	uint32_t selectDrawableForSeed(float particleSeed, uint32_t fallbackId) const;

	unsigned drawSingleBudgeted(const RA3FXParticleSystem &sys, float clockFrame,
	                            const RA3Render::View &view, unsigned budget) const override;

private:
	float m_sinkRate = 0.0f;
	bool m_multiRenderObjects = false;
	bool m_sinkOnTerrainCollision = false;
	std::vector<WeightedDrawable> m_weightedDrawables;
};
