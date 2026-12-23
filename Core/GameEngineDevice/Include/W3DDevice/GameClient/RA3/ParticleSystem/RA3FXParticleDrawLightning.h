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
// RA3FXParticleDrawLightning.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleDrawLightning module (FXParticleSystem/DrawModules.xsd,
// TypeId = 0xB503BC4C, retail builder = 0x006B87F0, runtime = 0x006C1BB0,
// sizeof = 220B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleDrawLightning : public RA3FXParticleDrawModule
{
public:
	static constexpr uint32_t kTypeId = 0xB503BC4Cu;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleDrawKind getDrawKind() const override { return RA3_FXDRAW_LIGHTNING; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	const float *getStartPoint() const { return m_startPoint; }
	const float *getEndPoint() const { return m_endPoint; }

	void onSystemCreated(RA3FXParticleSystem &sys) const override;

	void drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
	               const RA3Render::View &view, const RA3Render::Mat &viewMat,
	               const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
	               float clockFrame, unsigned long long softDepth) const override;

private:
	float m_startPoint[3] = {0.0f, 0.0f, 0.0f};
	float m_endPoint[3] = {0.0f, 0.0f, 0.0f};
	RA3FXParticleRandomValue m_randomSets[2][6];
};
