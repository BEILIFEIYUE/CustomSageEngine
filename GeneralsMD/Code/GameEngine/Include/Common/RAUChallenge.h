// RAUChallenge.h -- a Commander's Challenge of Uprising being played (ra3ep1_1.0.game; the scenario manager 0x4F8BA0).
//
// The front end starts one (start), it is a skirmish with the challenge's map, enemies and teams (0xAA1100). At its start the
// player's units that are still locked cannot be built (0x4E1510, its code at 0x2330000). A victory is written into the
// profile (0x57E5B0, 0x4E9700; RA3Profile::completeScenario). While one is played the emergency fund can be taken out once
// the threat is at its highest (0x84A9E0, 0x854F10, 0x4DAFD0): the time then counts as 5999 seconds and there is no reward.

#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"

#include <string>

class Player;

namespace RAUChallenge
{

struct Last
{
	bool was = false;			///< a challenge has just been left: the front end has not shown it yet
	bool won = false;
	std::string uiName;
	std::string faction;
};

/// starts one ("Scenario_08") with the player's faction ("Allies", "Soviet", "Japan"); false and why if it cannot
bool start(const char *uiName, const char *faction, AsciiString &why);
bool restart(AsciiString &why);
bool active();
const char *faction();
/// "victory", "defeat", nullptr: it goes on
const char *result();
/// the emergency fund was taken out in this game (0x4F8BA0 +16)
bool fundTaken();

/// (0x84A9E0) the player may call the red alert now
Bool redAlertReady(const Player *player);
/// (0x4DAFD0) what he gets; taken out of the profile
UnsignedInt takeFund();

void update();
void onGameReset();
const Last &last();
void clearReturn();

} // namespace RAUChallenge
