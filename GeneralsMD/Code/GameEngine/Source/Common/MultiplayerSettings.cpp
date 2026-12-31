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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: MultiplayerSettings.cpp ///////////////////////////////////////////////////////////////////////////
// The MultiplayerSettings object
// Author: Matthew D. Campbell, January 2002
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_TERRAIN_LOD_NAMES
#define DEFINE_TIME_OF_DAY_NAMES

#include "Common/MultiplayerSettings.h"
#include "Common/INI.h"
#include "Common/Registry.h"
#include "GameClient/GameText.h"
#include "GameNetwork/GameInfo.h" // for PLAYERTEMPLATE_*

// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
MultiplayerSettings *TheMultiplayerSettings = nullptr;				///< The MultiplayerSettings singleton

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
const FieldParse MultiplayerColorDefinition::m_colorFieldParseTable[] =
{

	{ "TooltipName",	INI::parseAsciiString,	nullptr,	offsetof( MultiplayerColorDefinition, m_tooltipName ) },
	{ "RGBColor",			INI::parseRGBColor,			nullptr,	offsetof( MultiplayerColorDefinition, m_rgbValue ) },
	{ "RGBNightColor",			INI::parseRGBColor,		nullptr,	offsetof( MultiplayerColorDefinition, m_rgbValueNight ) },
	{ nullptr,					nullptr,						nullptr,						0 }

};

const FieldParse MultiplayerSettings::m_multiplayerSettingsFieldParseTable[] =
{

	{ "StartCountdownTimer",			INI::parseInt,	nullptr,	offsetof( MultiplayerSettings, m_startCountdownTimerSeconds ) },
	{ "MaxBeaconsPerPlayer",			INI::parseInt,	nullptr,	offsetof( MultiplayerSettings, m_maxBeaconsPerPlayer ) },
	{ "UseShroud",								INI::parseBool,	nullptr,	offsetof( MultiplayerSettings, m_isShroudInMultiplayer ) },
	{ "ShowRandomPlayerTemplate",	INI::parseBool,	nullptr,	offsetof( MultiplayerSettings, m_showRandomPlayerTemplate ) },
	{ "ShowRandomStartPos",				INI::parseBool,	nullptr,	offsetof( MultiplayerSettings, m_showRandomStartPos ) },
	{ "ShowRandomColor",					INI::parseBool,	nullptr,	offsetof( MultiplayerSettings, m_showRandomColor ) },

	{ nullptr,					nullptr,						nullptr,						0 }

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
MultiplayerSettings::MultiplayerSettings()
{
	m_maxBeaconsPerPlayer = 3;
	//

	m_startCountdownTimerSeconds = 0;
	m_numColors = 0;
	m_numDataColors = 0;
	m_isShroudInMultiplayer = TRUE;
	m_showRandomPlayerTemplate = TRUE;
	m_showRandomStartPos = TRUE;
	m_showRandomColor = TRUE;
	m_observerColor;
	m_randomColor;

  m_gotDefaultStartingMoney = false;
}

MultiplayerColorDefinition::MultiplayerColorDefinition()
{
	m_tooltipName.clear();
	m_rgbValue.setFromInt(0xFFFFFFFF);
	m_rgbValueNight=m_rgbValue;
	m_color = 0xFFFFFFFF;
	m_colorNight = m_color;
}

MultiplayerColorDefinition * MultiplayerSettings::getColor(Int which)
{
	if (which == PLAYERTEMPLATE_RANDOM)
	{
		return &m_randomColor;
	}
	else if (which == PLAYERTEMPLATE_OBSERVER)
	{
		return &m_observerColor;
	}
	else if (which < 0 || which >= getNumColors())
	{
		return nullptr;
	}

	return &m_colorList[which];
}

void MultiplayerSettings::addExtraPlayerColors()
{
	if (m_numDataColors > 0)
		return;
	m_numDataColors = getNumColors();

	// Clearly different from the original eight (gold, red, blue, green, orange, cyan, purple, pink).
	// The names are used while the game's texts have none for these colours (the original data
	// doesn't); the game's Chinese data is in traditional characters.
	static const struct { const char *tooltipName; const WideChar *name; const WideChar *chineseName; Int rgb; } kExtraColors[] =
	{
		{ "Color:CustomSageEngineWhite", L"White", L"\u767D\u8272", 0xE6E6E6 },	// bai se
		{ "Color:CustomSageEngineBrown", L"Brown", L"\u68D5\u8272", 0x8C5528 },	// zong se
		{ "Color:CustomSageEngineOlive", L"Olive", L"\u6A44\u6B16\u7DA0", 0x828C1E },	// gan lan lv
		{ "Color:CustomSageEngineSlate", L"Slate", L"\u7070\u8272", 0x8A8A96 },	// hui se (darker greys are hard to read as text)
		// (R7.7) Red Alert 3 has seven colours of its own: one more for 12 players
		{ "Color:CustomSageEnginePink", L"Pink", L"\u7C89\u7D05\u8272", 0xF06EB4 },	// fen hong se
	};
	const Bool chinese = GetRegistryLanguage().compareNoCase("chinese") == 0;
	for (Int i = 0; i < (Int)ARRAY_SIZE(kExtraColors) && getNumColors() < MAX_PLAYING_SLOTS; ++i)
	{
		MultiplayerColorDefinition *def = newMultiplayerColorDefinition(kExtraColors[i].tooltipName);
		RGBColor rgb;
		rgb.setFromInt(kExtraColors[i].rgb);
		def->setTooltipName(kExtraColors[i].tooltipName);
		def->setFallbackName(UnicodeString(chinese ? kExtraColors[i].chineseName : kExtraColors[i].name));
		def->setColor(rgb);
		def->setNightColor(rgb);
	}
}

UnicodeString MultiplayerColorDefinition::getDisplayName() const
{
	if (m_fallbackName.isEmpty())
		return TheGameText->fetch(m_tooltipName.str());
	return TheGameText->fetchOrSubstitute(m_tooltipName.str(), m_fallbackName.str());
}

MultiplayerColorDefinition * MultiplayerSettings::findMultiplayerColorDefinitionByName(AsciiString name)
{
	MultiplayerColorIter iter = m_colorList.begin();

	while (iter != m_colorList.end())
	{
		if (iter->second.getTooltipName() == name)
			return &(iter->second);

		++iter;
	}

	return nullptr;
}

MultiplayerColorDefinition * MultiplayerSettings::newMultiplayerColorDefinition(AsciiString name)
{
 	MultiplayerColorDefinition tmp;
	Int numColors = getNumColors();

	m_colorList[numColors] = tmp;
	m_numColors = m_colorList.size();

	return &m_colorList[numColors];
}

void MultiplayerSettings::addStartingMoneyChoice( const Money & money, Bool isDefault )
{
  m_startingMoneyList.push_back( money );
  if ( isDefault )
  {
    DEBUG_ASSERTCRASH( !m_gotDefaultStartingMoney, ("Cannot have more than one default MultiplayerStartingMoneyChoice") );
    m_defaultStartingMoney = money;
    m_gotDefaultStartingMoney = true;
  }
}

MultiplayerColorDefinition * MultiplayerColorDefinition::operator =(const MultiplayerColorDefinition& other)
{
	m_tooltipName = other.getTooltipName();
	m_rgbValue = other.getRGBValue();
	m_color = other.getColor();
	m_rgbValueNight = other.getRGBNightValue();
	m_colorNight = other.getNightColor();
	m_fallbackName = other.m_fallbackName;

	return this;
}

void MultiplayerColorDefinition::setColor( RGBColor rgb )
{
	m_color = rgb.getAsInt() | 0xFF << 24;
}

void MultiplayerColorDefinition::setNightColor( RGBColor rgb )
{
	m_colorNight = rgb.getAsInt() | 0xFF << 24;
}

void MultiplayerColorDefinition::setRGBValues( const RGBColor& day, const RGBColor& night )
{
	m_rgbValue = day;
	m_rgbValueNight = night;
	setColor( day );
	setNightColor( night );
}

void MultiplayerSettings::setRules( Int startCountdownTimerSeconds, Int maxBeaconsPerPlayer, Bool useShroud,
	Bool showRandomPlayerTemplate, Bool showRandomStartPos, Bool showRandomColor )
{
	m_startCountdownTimerSeconds = startCountdownTimerSeconds;
	m_maxBeaconsPerPlayer = maxBeaconsPerPlayer;
	m_isShroudInMultiplayer = useShroud;
	m_showRandomPlayerTemplate = showRandomPlayerTemplate;
	m_showRandomStartPos = showRandomStartPos;
	m_showRandomColor = showRandomColor;
}
