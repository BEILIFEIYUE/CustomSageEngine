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

// CC3MultiplayerColor.h -- Command & Conquer 3 / Kane's Wrath MultiplayerColor
// manifest-order registration & AvailableInMetaGame filtering (CC3 1.9 IDA
// 0x0055D1B1 & 0x00547124), derived from SageMultiplayerColor.

#pragma once

#include "Common/SageSettings/SageMultiplayerColor.h"

class CC3MultiplayerColor : public SageMultiplayerColor
{
public:
	static Bool isActive(const SageAssetManager *mgr);

	virtual void loadColors(SageAssetManager *mgr) const override;
};
