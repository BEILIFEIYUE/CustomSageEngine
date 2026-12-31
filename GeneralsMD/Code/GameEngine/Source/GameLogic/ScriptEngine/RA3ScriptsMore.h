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
// RA3ScriptsMore.h -- between RA3Scripts.cpp and RA3ScriptsMore.cpp, and for nobody else: what the second asks of the
// first (Lent: the names in the scripts, the counters, the end of a mission; made in RA3ScriptsMoreLinks.inl), and the
// second's two entries.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/RA3ScriptData.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

class Object;
class Player;
class PolygonTrigger;
class RA3PlayerTech;
class RA3SpecialPowerTemplate;
class Team;
class ThingTemplate;

namespace RA3Scripts
{

namespace Lent
{
/// the players a parameter stands for (0x57FA80), in the order of their numbers
std::vector<Player *> players(const AsciiString &name);
/// the one player it stands for; a name for several is nobody (0x8390E0)
Player *player(const AsciiString &name);
Team *team(const AsciiString &name);							///< 0x573F90
Object *unit(const AsciiString &name);							///< 0x57F8E0
Object *unitOrRemains(const AsciiString &name);					///< 0x58BA30
PolygonTrigger *area(const AsciiString &name);					///< 0x57FD70
const ThingTemplate *type(const AsciiString &name);
const RA3PlayerTech *tech(const AsciiString &name);
const RA3SpecialPowerTemplate *power(const AsciiString &name);
/// 0x58A820: the counter of that name, made if there was none
void setCounter(const AsciiString &name, Int value);
/// how many of a type, or of the types of a list, the player has killed (0x56D700, 0x83F8F0)
Int kills(const Player *killer, const AsciiString &typeOrList);
/// the script events of a player since the last pass, one bit each (0x598E80)
UnsignedInt events(const Player *player);
/// 0x6D92D0, 0x6DDED0: before an order of its own a unit forgets the rest of its way and leaves its group
void leaveForOrder(Object *unit);
/// 0x584540: nothing stays selected, the computers hold their powers back, the player's input is off
void disableInput();
/// the scripts say the mission is won; the scripts stand still and the game ends after so many frames, 0: they go on
void missionWon(Int framesToEnd);
void lockCameraScroll(Bool locked);
void lockCamera(Bool locked);
void teamNeedsGate(const Team *team, const Object *gate, Bool needed);	///< 0x84BD30
/// the original's kinds of event on the radar (0xB188F0)
void markRadar(const Coord3D &at, Int kind);
void noteBeacon(const Player *player);
Bool checked();													///< CSE_RA3_SCRIPT_OPS_OLD is not set
}

/// whether the action, the condition, is one of RA3ScriptsMore.cpp's; then it is done, answered
Bool runMoreAction(const RA3ScriptAction *a);
Bool askMoreCondition(const RA3ScriptCondition *c, Bool &answer);

/// 0x539600, 0xB189F0: the local player has put an order's beacon there (RA3AIPlayer::BeaconKind)
void tellOfBeacon(Int kind, const Coord3D &at);

/// The library maps of the map being loaded, each read once (0x867B40).
class MapLibraries
{
public:
	/// 0x868480: the scripts of the libraries of one of the map's players go under his own
	void putUnder(RA3ScriptList &own, const std::vector<AsciiString> &paths);
	/// 0x849AA0, 0x5AEC90: the scripts of the skirmish side he plays go under those of the map's side with his own name
	void putSideUnder(RA3ScriptList &own, RA3ScriptList &side);
	/// 0x5806D0, 0x580550: a script, a group, of a name a player has already is "name 1", or the first number that is free
	static void numberTwins(RA3ScriptList &list);

	unsigned m_merged = 0;			///< how many libraries, scripts, and scripts that were not taken
	unsigned m_scripts = 0;
	unsigned m_overridden = 0;

private:
	struct Library
	{
		std::vector<AsciiString> libraries;
		std::unique_ptr<RA3ScriptList> scripts;		///< nullptr: there is no such map
	};
	const Library &read(const AsciiString &path);
	void gather(const std::vector<AsciiString> &paths, std::vector<std::string> &seen, RA3ScriptList &under, std::vector<std::string> &order);
	void layOver(RA3ScriptList &top, RA3ScriptList &under, std::vector<std::string> &order);

	std::map<std::string, Library> m_read;
};

}
