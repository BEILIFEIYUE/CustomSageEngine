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
// RA3AptRender.h -- CustomSageEngine (Red Alert 3, R7.3, R7.4): draws Red Alert 3's interface movies (GameClient/RA3Apt.h) with the
// Vulkan backend's fixed-function draws, in the window's pixels over the scene: triangles with the colour of their
// vertices times the screen's atlas, masks in the stencil buffer, text with the engine's fonts.
// ---------------------------------------------------------------------------

#pragma once

class RA3AptRender
{
public:
	/// a frame of the interface (GameClient/RA3UI.h: its time, its scripts), then its screens; call after the scene,
	/// before the mouse
	static void draw(unsigned screenWidth, unsigned screenHeight);
};
