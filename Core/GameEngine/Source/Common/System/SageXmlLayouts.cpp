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


// SageXmlLayouts.cpp -- OpenCNC: the compiled layouts of each game's "Xml"-group asset types, for Sage::XmlView:
// all the asset types of Command & Conquer 3 and Kane's Wrath, all but the Tokenized ones (GameObject, WeaponTemplate,
// ArmorTemplate) of Red Alert 3, Uprising and Tiberian Twilight. The tables are generated from each game's SDK schemas
// by tools/sage/gen_xml_layout.py (SageXmlLayout_RA3.inl, _UPRISING, _CC3, _KW, _CC4): only the format, no data of the game.

#include "Common/SageXmlView.h"

#include "SageXmlLayout_RA3.inl"
#include "SageXmlLayout_UPRISING.inl"
#include "SageXmlLayout_CC3.inl"
#include "SageXmlLayout_KW.inl"
#include "SageXmlLayout_CC4.inl"

namespace Sage
{

const XmlLayout *structLayout(Game game)
{
	switch (game)
	{
	case Game::RedAlert3:
		return &SageXmlLayout_RA3::s_layout;
	case Game::Uprising:
		return &SageXmlLayout_UPRISING::s_layout;
	case Game::TiberiumWars:
		return &SageXmlLayout_CC3::s_layout;
	case Game::KanesWrath:
		return &SageXmlLayout_KW::s_layout;
	case Game::TiberianTwilight:
		return &SageXmlLayout_CC4::s_layout;
	default:
		return nullptr;
	}
}

const XmlLayout *structLayout()
{
	return structLayout(currentGame());
}

} // namespace Sage
