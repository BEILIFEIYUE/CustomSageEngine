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

// RA3BuildAssistant.h -- Red Alert 3's part of building and selling (BuildAssistant).

#pragma once

#include "Common/BuildAssistant.h"

class RA3BuildAssistant : public BuildAssistant
{
public:
	virtual Bool isPossibleToMakeUnit( Object *builder, const ThingTemplate *whatToBuild ) const override;
	virtual Bool isSellable( const Object *obj ) const override;
	virtual Bool judgesGround( const ThingTemplate *build, const Coord3D &at, Int cellType, Real &z, Bool &allows ) const override;

protected:
	virtual void onBuilt( Object *obj, Player *owner ) const override;
	virtual void fitFootprint( GeometryInfo &geom ) const override;
	virtual void placeOnSurface( Coord3D &pos ) const override;
	virtual Bool testsGround( const ThingTemplate *build, const Coord3D &pos, Real angle, LegalBuildCode &result ) const override;
	virtual Bool standsOnWater( const ThingTemplate *build ) const override;
	virtual Bool judgesFlatness( const ThingTemplate *build, const Coord3D &pos, Real angle, Bool &flat ) const override;
	virtual Bool isFactoryBusy( const Object *factory ) const override;
	virtual Bool paysAsBuilt( const Object *factory, const ThingTemplate *what ) const override;
	virtual Bool sellsItself( Object *obj, Bool &begun ) const override;
};
