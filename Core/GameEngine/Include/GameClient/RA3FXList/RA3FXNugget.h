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
// RA3FXNugget.h -- Standalone 1:1 Red Alert 3 / Uprising polymorphic FXNugget
// base class (AssetTypeFXList.xsd, retail factory registrar = 0x0053C5E0).
// Pre-parses all ModelConditionBitFlags, RA3ObjectFilter, and DisabledType
// conditions at load time with zero Zero Hour FXNugget dependency.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/DisabledTypes.h"
#include "Common/ModelState.h"
#include "GameLogic/RA3ObjectFilter.h"

#include <cstdint>
#include <string>

class Matrix3D;
class Object;

namespace Sage
{
struct Asset;
class TokenObject;
}

namespace RA3Render
{
struct Xform;
struct View;
struct Model;
}

struct RA3FXPlayContext
{
	const RA3Render::Xform *where = nullptr;
	const float *target = nullptr;
	const Object *primary = nullptr;
	const Object *secondaryObj = nullptr;
	int depth = 0;
	mutable int onWater = -1; // -1: unqueried, 0: land, 1: water
	double clockSec = 0.0;

	bool isOnWater() const;
	/// it is played on an object (52A660), not at a place (52A5D0): where that is
	bool isOnObject() const;
};

namespace RA3FXUtil
{
uint32_t randNext();
float rand01();
void matrixToQuat(const Matrix3D &mtx, float outQ[4]);
bool lookupObjectBoneWorld(const Object *obj, const std::string &boneName, RA3Render::Xform &outWhere);
void resolveLaserOrRayAppearance(const Sage::Asset *gameObjAsset, float outColor[4], float &outWidth,
                                 double &outDurationSec, const Sage::Asset *&outTexture);
} // namespace RA3FXUtil

class RA3FXNugget
{
public:
	virtual ~RA3FXNugget() = default;
	virtual uint32_t getTypeId() const = 0;

	bool isStopIfPlayed() const { return m_stopIfPlayed; }
	bool isOnlyIfOnLand() const { return m_onlyIfOnLand; }
	bool isPlayIfSourceIsStealthed() const { return m_playIfSourceIsStealthed; }

	/// Evaluates base FXNugget filters (land/water, weather, stealth, ModelConditions, RA3ObjectFilter, DisabledTypes)
	virtual bool passesFilter(const RA3FXPlayContext &ctx) const;

	/// FX_LAND_BRIDGE: it asks OnlyIfOnLand itself, of the place it is made at
	virtual bool asksLandItself() const { return false; }

	/// Executes the concrete audio/visual effect
	virtual void doFX(const RA3FXPlayContext &ctx) const = 0;

protected:
	void initBaseFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok);

	int m_weather = 6; // 6 = INVALID (any weather)
	bool m_stopIfPlayed = false;
	bool m_onlyIfOnLand = false;
	bool m_playIfSourceIsStealthed = false;

	bool m_hasReqSecondaryMC = false;
	bool m_hasExclSecondaryMC = false;
	bool m_hasReqSourceMC = false;
	bool m_hasExclSourceMC = false;
	ModelConditionFlags m_reqSecondaryMC;
	ModelConditionFlags m_exclSecondaryMC;
	ModelConditionFlags m_reqSourceMC;
	ModelConditionFlags m_exclSourceMC;

	bool m_hasSecondaryFilter = false;
	bool m_hasSourceFilter = false;
	RA3ObjectFilter m_secondaryFilter;
	RA3ObjectFilter m_sourceFilter;

	bool m_hasForbiddenDisabled = false;
	DisabledMaskType m_forbiddenDisabledMask;
};
