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
// RA3FXParticleDrawSwarm.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleDrawSwarm module (FXParticleSystem/DrawModules.xsd,
// TypeId = 0x8DF6B125, retail builder = 0x006B88C0, runtime = 0x006C2D50,
// sizeof = 36B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleDrawSwarm : public RA3FXParticleDrawModule
{
public:
	static constexpr uint32_t kTypeId = 0x8DF6B125u;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleDrawKind getDrawKind() const override { return RA3_FXDRAW_SWARM; }

	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	float getOpaqueSpeed() const { return m_opaqueSpeed; }
	float getTransparentSpeed() const { return m_transparentSpeed; }
	float getSpeedStretchAmount() const { return m_speedStretch; }
	float getAttractStrength() const { return m_attractStrength; }
	const Sage::Asset *getEnvironmentTexture() const { return m_environmentTexture; }

	void drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
	               const RA3Render::View &view, const RA3Render::Mat &viewMat,
	               const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
	               float clockFrame, unsigned long long softDepth) const override;

private:
	float m_opaqueSpeed = 0.0f;
	float m_transparentSpeed = 100.0f;
	float m_speedStretch = 1.0f;
	float m_attractStrength = 0.0f;
	const Sage::Asset *m_environmentTexture = nullptr;
};
