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

// RA3ViewControls.cpp -- see the header. The speeds and steps are those of ra3_1.12.game, by the addresses given.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/RA3ViewControls.h"

#include <algorithm>
#include <cmath>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/SageAssetManager.h"
#include "Common/SageSettings/SageCameraSettings.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/View.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace RA3ViewControls
{

//-------------------------------------------------------------------------------------------------
Bool scrollOn()
{
	if (CC3CameraEngine::shouldUseDecoupledCamera())
		return TRUE;
	return RA3ObjectExtension::isNew( getenv( "CSE_RA3_SCROLL_SPEED_OLD" ) );
}

/// how much of its speed a scroll at the edge has, on the average, since it began (AC0070, E2: it grows for a quarter of a second;
/// CC3 1.9 0x7BD138 +0xB08 ScreenEdgeScrollRampTime = 0.25s)
static Real edgeAverageSpan( Real from, Real to, Real rampSeconds )
{
	const Real grows = std::max( 0.001f, rampSeconds * 30.0f );
	if (to <= from)
		return std::min( to / grows, 1.0f );
	// the area under the slope and what is level after it
	auto area = [grows]( Real at ) { return at < grows ? at * at / (2.0f * grows) : at - grows / 2.0f; };
	return (area( to ) - area( from )) / (to - from);
}

/// ABC640, ABC690 (the keys), ABFF40 (the drag), ABC9C0 (the edge), 613EA0 (the player's factor: 50 of 100 is 1): E1, E2.
/// CC3 1.9: 0x7BCF3B (keys), 0x7BD138 (screen edge), 0x7BD66E (RMB drag) using gamedata.ini factors (+0xAFC..+0xB08, +0xBF8).
Bool scroll( CommandXlatExtension::ScrollWay way, const Coord2D &toward, Real held, Real frames, Coord2D &offset )
{
	if (CC3CameraEngine::shouldUseDecoupledCamera())
	{
		const SageCameraSettings &cam = SageCameraSettings::get();
		const Real userFactor = TheGlobalData ? (2.0f * TheGlobalData->m_keyboardScrollFactor) : 1.0f;
		const Real kbdFactor = cam.m_keyboardScrollSpeedFactor * userFactor;
		const Real horizFactor = cam.m_horizontalScrollSpeedFactor;
		const Real vertFactor = cam.m_verticalScrollSpeedFactor;
		switch (way)
		{
			case CommandXlatExtension::SCROLLS_BY_KEYS:
			{
				// CC3 1.9 0x7BCF3B: kbdFactor * (horiz|vert)Factor * frames * 100.0f
				offset.x = toward.x * kbdFactor * horizFactor * frames * 100.0f;
				offset.y = toward.y * kbdFactor * vertFactor * frames * 100.0f;
				return TRUE;
			}
			case CommandXlatExtension::SCROLLS_AT_EDGE:
			{
				// CC3 1.9 0x7BD138: toward * (horiz|vert)Factor * frames * edgeFactor * kbdFactor * ramp * 100.0f
				const Real ramp = edgeAverageSpan( held - frames, held, cam.m_screenEdgeScrollRampTime );
				const Real common = frames * cam.m_screenEdgeScrollSpeedFactor * kbdFactor * ramp * 100.0f;
				offset.x = toward.x * horizFactor * common;
				offset.y = toward.y * vertFactor * common;
				return TRUE;
			}
			case CommandXlatExtension::SCROLLS_BY_DRAG:
			{
				// CC3 1.9 0x7BD66E: v = (toward.x * horiz, toward.y * vert); v += sqr(kbdFactor) * norm(v) * (horiz, vert)
				Real vx = toward.x * horizFactor;
				Real vy = toward.y * vertFactor;
				const Real len = std::sqrt( vx * vx + vy * vy );
				if (len > 1e-6f)
				{
					const Real nx = vx / len;
					const Real ny = vy / len;
					const Real k2 = kbdFactor * kbdFactor;
					vx += k2 * nx * horizFactor;
					vy += k2 * ny * vertFactor;
				}
				offset.x = vx * frames;
				offset.y = vy * frames;
				return TRUE;
			}
		}
		return FALSE;
	}

	if (!scrollOn())
		return FALSE;
	const RA3TacticalUIData::LookAtSpec &data = RA3TacticalUIData::lookAt();
	Real speed = 2.0f * TheGlobalData->m_keyboardScrollFactor * frames;
	switch (way)
	{
		case CommandXlatExtension::SCROLLS_BY_DRAG:	speed *= data.mouseDragScrollFactor; break;
		case CommandXlatExtension::SCROLLS_BY_KEYS:	speed *= 100.0f * data.keyScrollFactor; break;
		case CommandXlatExtension::SCROLLS_AT_EDGE:	speed *= 100.0f * data.mouseEdgeScrollFactor * edgeAverageSpan( held - frames, held, 0.25f ); break;
	}
	offset.x = toward.x * speed;
	offset.y = toward.y * speed;
	return TRUE;
}

/// ABFF40 (E1): where the map ends the drag begins anew; with the view turned to a side, the map's x is the screen's y
void dragStops( Bool &inX, Bool &inY )
{
	TheTacticalView->getScrollStops( inX, inY );
	const Real turned = std::fabs( TheTacticalView->getAngle() );
	if (turned > PI / 4.0f && turned < PI * 3.0f / 4.0f)
		std::swap( inX, inY );
}

//-------------------------------------------------------------------------------------------------
/// AB57E0 (E1)
Real turnOfPixel()
{
	return RA3ObjectExtension::isNew( getenv( "CSE_RA3_VIEW_TURN_OLD" ) ) ? 0.005f : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/// 51C9B0, 51C9E0 (RA3 1.12 E1) / 46FCE7, 46FD0E (CC3 1.9 E1): a notch, or a frame of the key, takes off a part of the height, or adds one.
/// What is less than a whole step (another frame rate, a touchpad) goes so much of the way
Bool zoom( Real steps )
{
	if (!CC3CameraEngine::shouldUseDecoupledCamera() &&
	    !RA3ObjectExtension::isNew( getenv( "CSE_RA3_VIEW_ZOOM_OLD" ) ))
		return FALSE;
	const Real was = TheTacticalView->getHeightAboveGround();
	Real height = was;
	for (Real left = std::min( std::fabs( steps ), 100.0f ); left > 0.0f; left -= 1.0f)
	{
		const Real next = steps > 0.0f ? height * 0.96f - 1.0f : height * 1.05f + 1.0f;
		height += (next - height) * std::min( left, 1.0f );
	}
	if (height != was)
		TheTacticalView->userZoom( height - was );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool savesHeight()
{
	return RA3ObjectExtension::isNew( getenv( "CSE_RA3_VIEW_SAVED_OLD" ) );
}

/// ABCBC0 (E1): the MiscAudio's CameraBookmarkPlacedSound
void saved()
{
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!savesHeight() || TheAudio == nullptr || TheSageAssetManager == nullptr || layout == nullptr)
		return;
	for (const Sage::Asset *listed : TheSageAssetManager->database().all( Sage::hash( "MiscAudio" ) ))
	{
		const Sage::Asset *asset = TheSageAssetManager->database().find( listed->typeId, listed->instanceId );
		if (asset == nullptr || !TheSageAssetManager->database().ensureData( asset ))
			continue;
		const Sage::XmlView data = Sage::XmlView::of( asset, *layout );
		if (const Sage::Asset *sound = data.valid() ? data.ref( "CameraBookmarkPlacedSound" ) : nullptr)
		{
			AudioEventRTS event( AsciiString( sound->instanceName() ) );
			TheAudio->addAudioEvent( &event );
			return;
		}
	}
}

}
