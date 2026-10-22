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
// RA3UIData.h -- OpenCNC (Red Alert 3, R7.6): what Red Alert 3's interface data says about its buttons: the pictures
// and texts of the player powers' and the protocols' buttons, the protocol store's layout. Read from the game's assets
// (TheSageAssetManager) when first asked; only the interface uses it, the logic never does.
//
// The "Xml" types (tools/sage/layout.py; references: a 1-based index into the asset's references, or the instance's
// hash for a weak one; strings: length, offset):
//   ButtonSingleStateData              +4 State: ButtonState (+0 Image, a PackedTextureImage; +4 Title, +12
//                                      Description, +20 TypeDescription: string keys such as "NAME:...")
//   PlayerPowerButtonTemplate          +4 SpecialPower, +8 Data (offset of a block: +0 its type's hash, +4 StateData;
//                                      the targeted kinds +36 TargetCount (MultipleTargetsTargeted...))
//   PurchasePlayerTechButtonTemplate   +4 PlayerTech, +8 StateData
//   PlayerTechStoreTemplate            +4 Faction (FactionType: Allies 0, Soviet 1, Japan 2), +8 Row (a list: count,
//                                      offset; each row 8 bytes, Button: a list of PurchasePlayerTechButtonTemplates)
// ---------------------------------------------------------------------------

#pragma once

#include <string>
#include <vector>

namespace RA3UIData
{

/// what a button shows
struct Button
{
	std::string image;			///< the picture (a PackedTextureImage)
	std::string title;			///< string keys ("NAME:...", "DESC:...", "TYPE:...")
	std::string description;
	std::string typeDescription;
};

/// a player power's button (the protocol bar): power is the engine's special power ("RA3_<SpecialPowerTemplate>") or
/// the template's own name; targets: how many places the player picks for it (0: none, it goes off at once). False
/// if it has no button.
bool powerButton(const char *power, Button &out, int *targets = nullptr);

/// a protocol's button in the store (playerTech: "PlayerTech_Allied_SatelliteSweep"); false if it has none
bool protocolButton(const char *playerTech, Button &out);

/// the protocol store of a faction ("Allies", "Soviet", "Japan"): its rows, each of protocols (PlayerTech names);
/// empty if none
std::vector<std::vector<std::string> > protocolStore(const char *faction);

}
