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

// FILE: SageInGameUI.cpp /////////////////////////////////////////////////////
//
// SAGE 2.0 device-side InGameUI implementation decoupled from legacy
// Generals WW3DAssetManager / W3DAssetManager.
//
///////////////////////////////////////////////////////////////////////////////

#include "Common/GlobalData.h"
#include "Common/UnitTimings.h"
#include "GameClient/DebugMode.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindowManager.h"
#include "W3DDevice/GameClient/SageInGameUI.h"
#include "W3DDevice/GameClient/W3DWorldExtension.h"
#ifdef EXTENDED_STATS
#include "WW3D2/gfxwrapper.h"
#endif

namespace
{
const SageInGameUI *s_activeSageInGameUI = nullptr;
}

SageInGameUI::SageInGameUI()
{
	s_activeSageInGameUI = this;
}

SageInGameUI::~SageInGameUI()
{
	if (s_activeSageInGameUI == this)
		s_activeSageInGameUI = nullptr;
}

bool SageInGameUI::isActive()
{
	return s_activeSageInGameUI != nullptr && TheInGameUI == s_activeSageInGameUI;
}

void SageInGameUI::init()
{
	InGameUI::init();
}

void SageInGameUI::update()
{
	InGameUI::update();
}

void SageInGameUI::reset()
{
	InGameUI::reset();
}

void SageInGameUI::draw()
{
	TheDisplay->beginBatch();
	preDraw();

	if (m_isDragSelecting)
		drawSelectionRegion();

	DebugMode::drawOverlay();

#ifdef EXTENDED_STATS
	if (!GfxWrapper::stats.m_disableConsole) {
#endif

#ifdef DO_UNIT_TIMINGS
	extern Bool g_UT_startTiming;
	if (!g_UT_startTiming)
#endif
	postDraw();

	TheWindowManager->winRepaint();

	postWindowDraw();

#ifdef EXTENDED_STATS
	}
#endif

	TheDisplay->endBatch();
}

void SageInGameUI::drawSelectionRegion()
{
	Real width = 2.0f;
	UnsignedInt color = 0x9933FF33;
	W3DWorldExtension::get().styleDragBox(width, color);

	TheDisplay->drawOpenRect(m_dragSelectRegion.lo.x,
	                         m_dragSelectRegion.lo.y,
	                         m_dragSelectRegion.hi.x - m_dragSelectRegion.lo.x,
	                         m_dragSelectRegion.hi.y - m_dragSelectRegion.lo.y,
	                         width,
	                         color);
}
