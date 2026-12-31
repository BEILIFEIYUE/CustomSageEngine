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
// CC3FXParticleSystem.h -- Command & Conquer 3 / Kane's Wrath Manifest v5
// FXParticleSystemTemplate & derived particle Color / DrawGpu / Update modules
// (CC3 1.9 IDA 0x005B1DEB, 0x005B3918, 0x00754980), derived from the
// RA3FXParticle* base classes.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleColor.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleDrawGpu.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleUpdateDefault.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleUpdateRenderObject.h"

class CC3FXParticleColor : public RA3FXParticleColor
{
public:
	virtual void initFromAsset(const Sage::Asset &a, uint32_t offset) override;
	virtual void evaluateRgbAt(float relativeAge, float outRgb[3], float fallback = 1.0f) const override;

private:
	RA3FXParticleRandomValue m_cc3Offset;
	bool m_hasCc3Offset = false;
};

class CC3FXParticleDrawGpu : public RA3FXParticleDrawGpu
{
public:
	virtual void initFromAsset(const Sage::Asset &a, uint32_t offset) override;
};

class CC3FXParticleUpdateRenderObject : public RA3FXParticleUpdateRenderObject
{
public:
	virtual void initFromAsset(const Sage::Asset &a, uint32_t offset) override;
};

class CC3FXParticleUpdateDefault : public RA3FXParticleUpdateDefault
{
public:
	virtual void initFromAsset(const Sage::Asset &a, uint32_t offset) override;
};

class CC3FXParticleSystemTemplate : public RA3Particles::Template
{
public:
	static bool isCC3Asset(const Sage::Asset &a);

	virtual void initFromAsset(const Sage::Asset &a) override;
};
