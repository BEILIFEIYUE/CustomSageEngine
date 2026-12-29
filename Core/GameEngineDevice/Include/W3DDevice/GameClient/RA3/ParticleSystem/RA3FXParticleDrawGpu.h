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
// RA3FXParticleDrawGpu.h -- Standalone 1:1 Red Alert 3 / Uprising
// FXParticleDrawGpu module (FXParticleSystem/DrawModules.xsd,
// TypeId = 0x85FE07DF, retail builder = 0x006B8AC0, sizeof = 88B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleDrawGpu : public RA3FXParticleDrawModule
{
public:
	static constexpr uint32_t kTypeId = 0x85FE07DFu;

	uint32_t getTypeId() const override { return kTypeId; }
	RA3FXParticleDrawKind getDrawKind() const override { return RA3_FXDRAW_GPU; }

	virtual void initFromAsset(const Sage::Asset &a, uint32_t offset);

	const std::string &getEffect() const { return m_effect; }
	const std::string &getUnknownEffect() const { return m_unknownEffect; }
	const float *getVideoTexture() const { return m_videoTexture; }
	const Sage::Asset *getDetailTexture() const { return m_detailTexture; }
	float getSpeedMultiplier() const { return m_speedMultiplier; }
	int getGeometryType() const { return m_geometryType; }
	bool isSortParticles() const { return m_sortParticles; }
	bool isEnableSoftParticles() const { return m_softParticles; }
	const float *getMiscValues() const { return m_misc; }

	void drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
	               const RA3Render::View &view, const RA3Render::Mat &viewMat,
	               const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
	               float clockFrame, unsigned long long softDepth) const override;

	static void renderGpuQuadBatch(const RA3FXParticleSystem *const *systems, size_t count,
	                               const RA3Render::View &view, const RA3Render::Mat &viewMat,
	                               const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
	                               unsigned long long softDepth);

protected:
	std::string m_effect = "GpuParticle";
	std::string m_unknownEffect;
	float m_videoTexture[4] = {1.0f, 1.0f, 0.0f, 0.0f};
	const Sage::Asset *m_detailTexture = nullptr;
	float m_speedMultiplier = 1.0f;
	int m_geometryType = RA3_FXGEOM_SIMPLE_QUAD;
	bool m_sortParticles = false;
	bool m_softParticles = true;
	float m_misc[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};
