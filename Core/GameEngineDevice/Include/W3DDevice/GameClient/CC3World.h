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

// CC3World.h -- Command & Conquer 3 / Kane's Wrath world rendering extension (W3DWorldExtension).

#pragma once

#include "W3DDevice/GameClient/RA3World.h"

class CC3World : public RA3World
{
public:
	static Bool isActive();
	static Bool renderParityOn();
	static Bool isRenderingOverbright();
	static const float *noCloudMultiplier();
	static CC3World &instance();

	virtual void beginLoad(DataChunkInput &file) const override;
	virtual Bool usesFloatScene() const override;
	virtual Bool drawsPlacementGrid() const override;
	virtual void drawBlended(CameraClass &camera, Bool wholeScene) const override;
	virtual void drawOutlines(CameraClass &camera) const override;
	virtual void styleDragBox(Real &width, UnsignedInt &color) const override;
	virtual void buildEnvironmentLights(void *outEnv) const override;
	virtual void applyPostEffectsGrade(const void *lookupAsset, const void *mapPostFx, UnsignedInt defaultCurve, Real exposure) const override;
	virtual Real decalChannelToScene(Real srgb01) const override;
	virtual Bool usesObjectLightsForTrackMarks() const override;
	virtual Bool usesTerrainGammaLightsForEffect(const void *effect) const override;
	virtual Bool overridesPassGammaOutput(const void *effect, Bool gammaOut, Bool &outConvertToGamma) const override;
	virtual const float *getTerrainNoCloudMultiplier() const override;
};
