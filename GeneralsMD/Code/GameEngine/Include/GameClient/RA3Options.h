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
// RA3Options.h -- CustomSageEngine (Red Alert 3, R7.7): Red Alert 3's settings (its options screen, feg_m_optionsSettings) on
// the engine's.
//
// Each setting has Red Alert 3's name (what its screen asked the game for: GFX_SETTING?Setting=GFX_RESOLUTION, ...;
// (R11.3) the network's NETWORK_SETTING_IPS, _PORT, _SENDDELAY, _TELEMETRY) and is one of the engine's: Options.ini (OptionPreferences, the file Zero Hour's options menu writes) and what that
// changes (the display mode, anti-aliasing, the static detail level and its details, the volumes, the mouse). What
// the engine has nothing for (terrain and model detail, the ambient and movie volumes, high quality audio, voice over
// IP; the network's send delay and telemetry) is shown but cannot be changed. (R11.3) The network: the address the
// local network games use (Options.ini's IPAddress, OnlineIPAddress too), the port (FirewallPortOverride; 0: the
// engine's own). Red Alert 3's own (the tooltip delay, subtitles) are kept in Options.ini too, for
// the interface's scripts.
//
// The screen begins (begin: the settings as saved), changes them (set: the volumes heard at once; a graphics preset
// sets the details, a detail changed makes it Custom), then saves them (save: Options.ini, put in effect; the display
// mode last) or gives the changes up (cancel). defaults puts a group's settings to the engine's defaults.
// ---------------------------------------------------------------------------

#pragma once

#include <string>
#include <vector>

namespace RA3Options
{
enum Kind
{
	KIND_LIST,		///< a drop-down menu: one of labels
	KIND_SLIDER,	///< min .. max
	KIND_CHECK,		///< 0 / 1
	KIND_TEXT,		///< (R11.3) a text field's text (the network's port)
};

struct Setting
{
	std::string id;							///< Red Alert 3's name ("GFX_RESOLUTION")
	std::string group;						///< "graphics", "audio", "general"
	Kind kind = KIND_LIST;
	std::vector<std::string> labels;		///< a list's entries: string keys ("APT:LOW") or texts ("1280x720")
	std::vector<std::string> values;		///< ... what each stands for (Options.ini's value)
	int value = 0;							///< the entry (0..), the slider's value, the check box's 0 / 1
	int saved = 0;							///< ... as it is saved
	int min = 0, max = 100, step = 5;		///< a slider's
	bool enabled = true;					///< false: the engine has nothing it changes (shown only)
	bool afterRestart = false;				///< it takes effect when the game starts again (vertical sync)
	std::string text, savedText;			///< (R11.3) a text field's
};

/// the settings as saved (and in effect): the options screen opens
void begin();
/// the settings (begin first)
const std::vector<Setting> &settings();
/// a setting changed, not saved yet: a list's entry, a slider's value, a check box's 0 / 1. The volumes are heard
/// at once; a graphics preset sets the details, a detail changed makes the preset Custom. False: no such setting, one
/// that cannot be changed, or a value out of its range
bool set(const std::string &id, int value);
/// (R11.3) a text field's text, not saved yet. False: no such setting, one that cannot be changed, or a text it does not
/// take (the port: a number 0 .. 65535, 0 the engine's own)
bool setText(const std::string &id, const std::string &text);
/// the settings saved to Options.ini and put in effect (the display mode last)
void save();
/// the changes given up (the volumes heard as saved again)
void cancel();
/// a group's settings to the engine's defaults ("graphics": the recommended detail level), not saved yet
void defaults(const std::string &group);
/// the game's version, as the options screen shows it
std::string version();
/// whether dialog subtitles are enabled (GAME_SHOW_SUBTITLES / Options.ini ShowSubtitles, default true)
bool showSubtitles();
}
