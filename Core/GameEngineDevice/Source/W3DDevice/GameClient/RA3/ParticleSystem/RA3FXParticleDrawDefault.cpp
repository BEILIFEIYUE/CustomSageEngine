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

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawDefault.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawGpu.h"

void RA3FXParticleDrawDefault::initFromAsset(const Sage::Asset & /*a*/, uint32_t /*offset*/)
{
	// FXParticleDrawBase has 0 extra fields beyond the 4-byte polymorphic TypeId.
}

void RA3FXParticleDrawDefault::drawBatch(const RA3FXParticleSystem *const *systems, size_t count,
                                         const RA3Render::View &view, const RA3Render::Mat &viewMat,
                                         const RA3Render::Mat &proj, const RA3Render::Mat &projInverse,
                                         float /*clockFrame*/, unsigned long long softDepth) const
{
	RA3FXParticleDrawGpu::renderGpuQuadBatch(systems, count, view, viewMat, proj, projInverse, softDepth);
}
