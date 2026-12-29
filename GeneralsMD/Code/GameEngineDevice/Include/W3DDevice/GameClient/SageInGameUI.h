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

// FILE: SageInGameUI.h ///////////////////////////////////////////////////////
//
// SAGE 2.0 device-side InGameUI implementation decoupled from legacy
// Generals WW3DAssetManager / W3DAssetManager and RenderObjClass move hints.
// Instantiated directly by W3DGameClient::createInGameUI() in -ra3only mode.
//
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/SageGame.h"
#include "GameClient/InGameUI.h"
#include "GameClient/View.h"
#include "W3DDevice/GameClient/CC3View.h"
#include "W3DDevice/GameClient/RA3View.h"

class SageInGameUI : public InGameUI
{
public:
	SageInGameUI();
	virtual ~SageInGameUI() override;

	virtual void init() override;
	virtual void update() override;
	virtual void reset() override;
	virtual void draw() override;
	virtual Bool isModernDeviceInGameUI() const override { return TRUE; }

	static bool isActive();

protected:
	virtual View *createView(bool dummy) override
	{
		if (dummy)
			return NEW ViewDummy;
		if (Sage::tiberiumGame())
			return NEW CC3View;
		return NEW RA3View;
	}

	void drawSelectionRegion();
};
