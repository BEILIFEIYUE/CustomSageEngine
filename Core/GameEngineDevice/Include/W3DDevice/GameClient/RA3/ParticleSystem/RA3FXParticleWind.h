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
// RA3FXParticleWind.h -- Standalone 1:1 Red Alert 3 / Uprising FXParticleWind
// subcomponent (AssetTypeFXParticleSystem.xsd, TypeId = 0x72E4EA98, builder =
// 0x006B6AB0, runtime = 0x006C39E0 / 0x006C3C60 / 0x006C3D40, sizeof = 64B).
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"

class RA3FXParticleWind
{
public:
	void initFromAsset(const Sage::Asset &a, uint32_t offset);

	void initSystemState(RA3FXParticleSystem &sys) const;
	void stepSystem(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const;

	int getMotion() const { return m_motion; }
	float getStrength() const { return m_strength; }
	float getFullStrengthDist() const { return m_fullDist; }
	float getZeroStrengthDist() const { return m_zeroDist; }
	float getAngleChangeMin() const { return m_changeMin; }
	float getAngleChangeMax() const { return m_changeMax; }
	float getPingPongStartMin() const { return m_startMin; }
	float getPingPongStartMax() const { return m_startMax; }
	float getPingPongEndMin() const { return m_endMin; }
	float getPingPongEndMax() const { return m_endMax; }
	float getTurbulenceAmplitude() const { return m_turbAmp; }
	float getTurbulenceFrequency() const { return m_turbFreq; }

private:
	void turn(RA3FXParticleSystem &sys) const;		///< 6B6BA0
	void initSystemStateOld(RA3FXParticleSystem &sys) const;		// (RA3FXParticleWindOld.inl)
	void stepSystemOld(RA3FXParticleSystem &sys, float dtFrames, float clockFrame) const;

	int m_motion = RA3_FXWIND_NOT_USED;
	float m_strength = 0.0f;
	float m_fullDist = 0.0f;
	float m_zeroDist = 0.0f;
	float m_changeMin = 0.0f;
	float m_changeMax = 0.0f;
	float m_startMin = 0.0f;
	float m_startMax = 0.0f;
	float m_endMin = 0.0f;
	float m_endMax = 0.0f;
	float m_turbAmp = 0.0f;
	float m_turbFreq = 0.0f;
};
