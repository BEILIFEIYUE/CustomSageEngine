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
// RA3Lan.h -- CustomSageEngine (Red Alert 3, R9.1): network games on the local network in Red Alert 3 mode: the lobby, a game's
// setup and its start, without Zero Hour's screens. Zero Hour's LAN protocol (Core's LANAPI, TheLAN) does the talking;
// what it tells its front end (LANFrontEnd) comes here, and what the front end does goes to it as Zero Hour's screens
// did. The interface's Lua (game.lan, GameClient/RA3GameAPI.h) and -lanTest (Common/TestSkirmish.h) use it.
//
// The lobby: open() (TheLAN on the local address, our name, everybody asked where they are); the players and games
// there (lobbyPlayers, games); host() makes a game, join(i) asks to join the i-th game listed; close() leaves.
// A game's setup (inSetup()): its slots (16; up to the map's number of players open), map, money. The host sets them
// (setMap, setMoney, setSlot: open, closed, a computer (Red Alert 3's difficulty and personality), and the faction,
// colour, team and start position of its own slot and the computers'); the others ask for their own faction,
// colour, team and start position (setMine) and accept the setup (accept; the host's changes unaccept it). The host
// starts the game once all have accepted (start: the countdown, then the game; open slots closed). leave() goes back
// to the lobby. The game, once started, is a network game as Zero Hour's (TheNetwork); after it the lobby again.
// What happened (for the front end to show): events(), taken once each.
// ---------------------------------------------------------------------------

#pragma once

#include <string>
#include <vector>

class AsciiString;

namespace RA3Lan
{
struct Player				///< someone in the lobby
{
	std::string name;		///< UTF-8
	unsigned ip = 0;
};

struct Game					///< a game announced in the lobby
{
	std::string name;		///< its host's name (UTF-8)
	std::string map;		///< its map's file
	unsigned ip = 0;		///< its host's address
	int players = 0;		///< humans and computers in it
	int open = 0;			///< open slots
	bool inProgress = false;
};

struct Slot					///< a slot of the game's setup
{
	std::string state;		///< "open", "closed", "player", or a computer's difficulty ("easy", "medium", "hard", "brutal")
	std::string name;		///< UTF-8 (a player's; a computer's as the game shows it)
	std::string personality;	///< a computer's (an AIPersonalityDefinition; "" its faction's own)
	int faction = -1;		///< a player template's index (-1 random, -2 an observer)
	int color = -1;			///< -1 random
	int team = -1;			///< -1 none
	int position = -1;		///< a start position, -1 random
	int handicap = 0;		///< 0, or -5 .. -100
	bool local = false;		///< ours
	bool accepted = false;	///< a human's: accepted the setup
	bool hasMap = false;	///< a human's: has the map
	unsigned ip = 0;
};

struct Setup				///< the game's setup we are in
{
	std::string name;		///< the game's name
	std::string map;		///< the map's file
	unsigned money = 0;		///< money to start with
	bool randomCrates = false;
	bool host = false;		///< we are its host
	int localSlot = -1;
	bool starting = false;	///< the host's countdown to the start runs (the host's own setup only)
	std::vector<Slot> slots;	///< all MAX_SLOTS
};

struct Event				///< what happened, for the front end to show
{
	std::string kind;		///< "lobby" (players or games changed), "created", "joined", "joinFailed", "changed" (the
							///< setup), "left" (back in the lobby), "hostLeft" (so, the host having left), "chat",
							///< "timer" (the game starts in `seconds`), "start" (the game starts), "error"
	std::string player;		///< "chat": who (UTF-8)
	std::string text;		///< "chat": what (UTF-8); "joinFailed", "error": why
	std::string chatType;	///< "chat": "normal", "emote", "system"
	int seconds = 0;
};

bool open(AsciiString &why);		///< into the lobby
void close();						///< out of the lobby (and a game's setup)
bool isOpen();						///< in the lobby or a game's setup
void update();						///< every frame of the front end (GameClient::update): TheLAN reads its messages

std::string localName();			///< UTF-8
bool setName(const char *name, AsciiString &why);	///< UTF-8, in the lobby
std::vector<Player> lobbyPlayers();
std::vector<Game> games();
bool host(AsciiString &why);
bool join(int index, AsciiString &why);	///< the index-th of games()
bool chat(const char *text, AsciiString &why);	///< UTF-8 ("/me ..." an emote)

bool inSetup();
bool setup(Setup &out);
bool leave(AsciiString &why);
// the host's
bool setMap(const char *map, AsciiString &why);	///< a map's file, its name ("map_mp_2_feasel1"), or a number n (the first
												///< multiplayer map with at least n start positions)
bool setMoney(unsigned money, AsciiString &why);
bool setRandomCrates(bool on, AsciiString &why);
bool setHandicap(int slot, int percent, AsciiString &why);
bool setSlot(int slot, const char *state, const char *personality, AsciiString &why);	///< "open", "closed", a difficulty
bool setSlotOptions(int slot, int faction, int color, int team, int position, AsciiString &why);	///< its own, computers'
bool setSeed(int seed, AsciiString &why);	///< (tests) the game's seed
bool start(AsciiString &why);
// anyone's
bool setMine(int faction, int color, int team, int position, AsciiString &why);	///< (the host: setSlotOptions)
bool accept(AsciiString &why);

std::vector<Event> events();		///< what happened since the last call
}
