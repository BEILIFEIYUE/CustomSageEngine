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

// RA3Game.cpp -- see RA3Game.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/RA3Game.h"

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/INIException.h"
#include "Common/KindOf.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAudio.h"
#include "Common/SageGameData.h"
#include "Common/GameAudio.h"
#include "Common/AudioEventRTS.h"
#include "Common/SageObjectImport.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MapUtil.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "Common/GameEngine.h"
#include "GameNetwork/GameInfo.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{

void say(const char *fmt, ...)
{
	char buf[2048];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("[ra3game] %s", buf));
	fprintf(stderr, "[ra3game] %s\n", buf);
	fflush(stderr);
}

std::vector<std::string> spawnList()
{
	std::vector<std::string> out;
	const char *s = TheGlobalData ? TheGlobalData->m_ra3Spawn.str() : "";
	std::string cur;
	for (; ; ++s)
	{
		if (*s == ',' || *s == 0)
		{
			if (!cur.empty())
				out.push_back(cur);
			cur.clear();
			if (*s == 0)
				break;
		}
		else if (*s != ' ')
			cur += *s;
	}
	return out;
}

std::vector<std::string> g_imported;      // engine template names that were made
bool g_spawned = false;
std::vector<ObjectID> g_units;
ObjectID g_target = INVALID_ID;
UnsignedInt g_startFrame = 0;

/// the generated text with line numbers (INI errors give a line number per block)
void dump(const Sage::ImportResult &r)
{
	for (const std::string *t : {&r.armorIni, &r.locomotorIni, &r.weaponIni, &r.projectileIni, &r.objectIni})
	{
		unsigned n = 0;
		size_t p = 0;
		while (p < t->size())
		{
			size_t e = t->find('\n', p);
			if (e == std::string::npos)
				e = t->size();
			fprintf(stderr, "%4u  %s\n", ++n, t->substr(p, e - p).c_str());
			p = e + 1;
		}
	}
	fflush(stderr);
}

void loadIni(const std::string &name, const std::string &text)
{
	if (text.empty())
		return;
	INI ini;
	ini.loadFromMemory(AsciiString(name.c_str()), text.c_str(), text.size(), INI_LOAD_OVERWRITE, nullptr);
}

Player *enemyOf(Player *me)
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && p != me && p->isPlayableSide() && me->getRelationship(p->getDefaultTeam()) == ENEMIES)
			return p;
	}
	return nullptr;
}

Object *create(const char *templateName, Player *owner, const Coord3D &where, Real angle)
{
	const ThingTemplate *tt = TheThingFactory->findTemplate(templateName, FALSE);
	if (!tt || !owner)
		return nullptr;
	Object *obj = TheThingFactory->newObject(tt, owner->getDefaultTeam());
	if (!obj)
		return nullptr;
	Coord3D pos = where;
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setOrientation(angle);
	obj->setPosition(&pos);
	return obj;
}

void spawn()
{
	g_spawned = true;
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || g_imported.empty())
		return;
	// next to the local player's first unit (the command centre or dozer at the start position)
	Coord3D base = {0, 0, 0};
	Bool found = FALSE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == me)
		{
			base = *o->getPosition();
			found = TRUE;
			break;
		}
	if (!found)
	{
		say("the local player has no unit to spawn next to");
		return;
	}
	// towards the middle of the map
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	const Real cx = (extent.lo.x + extent.hi.x) / 2, cy = (extent.lo.y + extent.hi.y) / 2;
	Real dx = cx - base.x, dy = cy - base.y;
	const Real len = sqrtf(dx * dx + dy * dy);
	dx = len > 1 ? dx / len : 1;
	dy = len > 1 ? dy / len : 0;
	const Real angle = atan2f(dy, dx);
	Int k = 0;
	for (const std::string &name : g_imported)
	{
		Coord3D pos = base;
		pos.x += dx * 120 - dy * 40 * k;
		pos.y += dy * 120 + dx * 40 * k;
		say("creating %s at %.0f %.0f", name.c_str(), pos.x, pos.y);
		Object *obj = create(name.c_str(), me, pos, angle);
		if (!obj)
		{
			say("%s: could not create the object", name.c_str());
			continue;
		}
		++k;
		g_units.push_back(obj->getID());
		say("spawned %s (id %u) for %ls at %.0f %.0f %.0f", name.c_str(), (unsigned)obj->getID(),
		    me->getPlayerDisplayName().str(), obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);
	}
	if (g_units.empty())
		return;
	Object *first = TheGameLogic->findObjectByID(g_units[0]);
	if (TheTacticalView && first)
		TheTacticalView->lookAt(first->getPosition());

	if (TheGlobalData->m_ra3Test && first)
	{
		// an enemy tank, out of range, further towards the middle of the map
		Player *enemy = enemyOf(me);
		Coord3D pos = *first->getPosition();
		pos.x += dx * 330;
		pos.y += dy * 330;
		Object *t = enemy ? create("AmericaTankCrusader", enemy, pos, angle + PI) : nullptr;
		if (!t)
			t = enemy ? create("ChinaTankBattleMaster", enemy, pos, angle + PI) : nullptr;
		if (t)
		{
			g_target = t->getID();
			// keep it from wandering off: it only defends itself
			if (t->getAI())
				t->getAI()->aiIdle(CMD_FROM_SCRIPT);
			say("test target %s (id %u) for %ls at %.0f %.0f", t->getTemplate()->getName().str(), (unsigned)t->getID(),
			    enemy->getPlayerDisplayName().str(), pos.x, pos.y);
		}
		else
			say("test: no enemy player, no target");
	}
}

void report(UnsignedInt frame)
{
	for (ObjectID id : g_units)
	{
		Object *o = TheGameLogic->findObjectByID(id);
		if (!o)
		{
			say("t=%.1fs unit %u is gone", (frame - g_startFrame) / 30.0f, (unsigned)id);
			continue;
		}
		Real turret = 0, pitch = 0;
		if (o->getAI())
			o->getAI()->getTurretRotAndPitch(TURRET_MAIN, &turret, &pitch);
		const Drawable *d = o->getDrawable();
		const Bool moving = d && d->getModelConditionFlags().test(MODELCONDITION_MOVING);
		const Bool firing = d && (d->getModelConditionFlags().test(MODELCONDITION_FIRING_A) ||
		                          d->getModelConditionFlags().test(MODELCONDITION_RELOADING_A) ||
		                          d->getModelConditionFlags().test(MODELCONDITION_BETWEEN_FIRING_SHOTS_A));
		Object *t = g_target != INVALID_ID ? TheGameLogic->findObjectByID(g_target) : nullptr;
		say("t=%.1fs %s at %.0f %.0f facing %.0f turret %.0f pitch %.0f%s%s health %.0f | target %s",
		    (frame - g_startFrame) / 30.0f, o->getTemplate()->getName().str(), o->getPosition()->x, o->getPosition()->y,
		    o->getOrientation() * 180 / PI, turret * 180 / PI, pitch * 180 / PI, moving ? " MOVING" : "", firing ? " FIRING" : "",
		    o->getBodyModule() ? o->getBodyModule()->getHealth() : -1.0f,
		    t ? (t->isEffectivelyDead() ? "dead" : "alive") : (g_target != INVALID_ID ? "destroyed" : "none"));
		if (t && t->getBodyModule())
			say("        target health %.0f / %.0f", t->getBodyModule()->getHealth(), t->getBodyModule()->getMaxHealth());
	}
}


// --- test scenarios (-ra3scenario) -------------------------------------------------------
// A text file, one command per line ('#' starts a comment):
//   <frame>: <command>        at that logic frame (counted from the scenario's start, frame 0)
//   every <n>: <command>      every n frames
// Commands:
//   spawn <unit> me|enemy <GameObject or engine template> <where> [facing <degrees>]
//   <unit> move <where>                 <unit> attack <unit2>
//   <unit> attackmove <where>           <unit> stop
//   <unit> heal                         (back to full health)
//   <unit> voice select|move|attack     (plays the unit's response)
//   play <audio event>                  (not tied to a unit)
//   movie <name>                        (a Red Alert 3 movie over the game)
//   select <unit>     camera <unit>     report <unit> [<unit> ...]
//   expect <unit> health <|<=|=|>=|> <value>
//   expect <unit> dead | alive | moving | still
//   expect <unit> distance <unit2> <|<=|=|>=|> <value>
//   quit
// <where> is "at <x> <y>" or "near <unit>|start <dx> <dy>" (start: the local player's first unit).
// <unit> is a name given by spawn, or "all" (every unit the scenario spawned for the local player).
// The GameObjects named by spawn are imported at start-up (engine templates are used as they are).
// Results go to stderr as "[ra3scenario]" lines; the last one sums up the expectations.
struct ScnCommand
{
	UnsignedInt frame = 0;
	UnsignedInt every = 0;      // > 0: repeated
	std::vector<std::string> words;
	int line = 0;
};

struct Scenario
{
	bool loaded = false;
	bool started = false;
	bool finished = false;
	UnsignedInt start = 0;
	std::vector<ScnCommand> commands;
	std::map<std::string, ObjectID> units;
	std::map<std::string, bool> mine;
	unsigned passed = 0, failed = 0;
};
Scenario g_scn;

void scn(const char *fmt, ...)
{
	char buf[2048];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("[ra3scenario] %s", buf));
	fprintf(stderr, "[ra3scenario] %s\n", buf);
	fflush(stderr);
}

std::vector<std::string> splitWords(const std::string &s)
{
	std::vector<std::string> out;
	std::string cur;
	for (char c : s)
	{
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
		{
			if (!cur.empty())
				out.push_back(cur);
			cur.clear();
		}
		else
			cur += c;
	}
	if (!cur.empty())
		out.push_back(cur);
	return out;
}

bool loadScenario(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f)
	{
		scn("cannot open %s", path);
		return false;
	}
	char line[1024];
	int n = 0;
	while (fgets(line, sizeof(line), f))
	{
		++n;
		std::string s = line;
		const size_t hash = s.find('#');
		if (hash != std::string::npos)
			s.erase(hash);
		const size_t colon = s.find(':');
		if (colon == std::string::npos)
		{
			if (!splitWords(s).empty())
				scn("line %d: no '<frame>:' in front", n);
			continue;
		}
		ScnCommand c;
		c.line = n;
		std::vector<std::string> head = splitWords(s.substr(0, colon));
		if (head.size() == 2 && head[0] == "every")
			c.every = (UnsignedInt)atoi(head[1].c_str());
		else if (head.size() == 1)
			c.frame = (UnsignedInt)atoi(head[0].c_str());
		else
		{
			scn("line %d: '%s' is not a frame", n, s.substr(0, colon).c_str());
			continue;
		}
		c.words = splitWords(s.substr(colon + 1));
		if (!c.words.empty())
			g_scn.commands.push_back(c);
	}
	fclose(f);
	scn("%s: %u commands", path, (unsigned)g_scn.commands.size());
	return true;
}

/// GameObject names the scenario spawns
std::vector<std::string> scenarioObjects()
{
	std::vector<std::string> out;
	for (const ScnCommand &c : g_scn.commands)
		if (c.words.size() >= 4 && c.words[0] == "spawn")
			out.push_back(c.words[3]);
	return out;
}

Object *unitByName(const std::string &name)
{
	std::map<std::string, ObjectID>::const_iterator it = g_scn.units.find(name);
	return it == g_scn.units.end() ? nullptr : TheGameLogic->findObjectByID(it->second);
}

/// "at x y" or "near <unit>|start dx dy" from words[i]; i moves past it
bool parseWhere(const std::vector<std::string> &w, size_t &i, Coord3D &out)
{
	if (i + 2 < w.size() && w[i] == "at")
	{
		out.x = (Real)atof(w[i + 1].c_str());
		out.y = (Real)atof(w[i + 2].c_str());
		out.z = 0;
		i += 3;
		return true;
	}
	if (i + 3 < w.size() && w[i] == "near")
	{
		Coord3D base = {0, 0, 0};
		if (w[i + 1] == "start")
		{
			Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
			bool found = false;
			for (Object *o = TheGameLogic->getFirstObject(); o && me; o = o->getNextObject())
				if (o->getControllingPlayer() == me)
				{
					std::map<std::string, ObjectID>::const_iterator it = g_scn.units.begin();
					bool ours = false;
					for (; it != g_scn.units.end(); ++it)
						if (it->second == o->getID())
							ours = true;
					if (ours)
						continue;
					base = *o->getPosition();
					found = true;
					break;
				}
			if (!found)
				return false;
		}
		else
		{
			Object *o = unitByName(w[i + 1]);
			if (!o)
				return false;
			base = *o->getPosition();
		}
		out.x = base.x + (Real)atof(w[i + 2].c_str());
		out.y = base.y + (Real)atof(w[i + 3].c_str());
		out.z = 0;
		i += 4;
		return true;
	}
	return false;
}

bool compare(Real value, const std::string &op, Real ref)
{
	if (op == "<") return value < ref;
	if (op == "<=") return value <= ref;
	if (op == "=" || op == "==") return fabs(value - ref) < 0.01f;
	if (op == ">=") return value >= ref;
	if (op == ">") return value > ref;
	return false;
}

void expectResult(const ScnCommand &c, bool ok, const char *what)
{
	if (ok)
		++g_scn.passed;
	else
		++g_scn.failed;
	scn("frame %u line %d: expect %s: %s", c.frame, c.line, what, ok ? "PASS" : "FAIL");
}

void reportUnit(const std::string &name, UnsignedInt t)
{
	Object *o = unitByName(name);
	if (!o)
	{
		scn("t=%u %s: gone", t, name.c_str());
		return;
	}
	Real turret = 0, pitch = 0;
	if (o->getAI())
		o->getAI()->getTurretRotAndPitch(TURRET_MAIN, &turret, &pitch);
	const Drawable *d = o->getDrawable();
	const Bool moving = d && d->getModelConditionFlags().test(MODELCONDITION_MOVING);
	const Bool firing = d && (d->getModelConditionFlags().test(MODELCONDITION_FIRING_A) ||
	                          d->getModelConditionFlags().test(MODELCONDITION_RELOADING_A) ||
	                          d->getModelConditionFlags().test(MODELCONDITION_BETWEEN_FIRING_SHOTS_A));
	const BodyModuleInterface *b = o->getBodyModule();
	// the display name, as UTF-8 (stderr)
	char shown[256] = {0};
	WideCharToMultiByte(CP_UTF8, 0, o->getTemplate()->getDisplayName().str(), -1, shown, sizeof(shown) - 1, nullptr, nullptr);
	scn("t=%u %s (%s \"%s\") at %.1f %.1f %.1f facing %.0f turret %.0f%s%s health %.1f / %.1f%s", t, name.c_str(),
	    o->getTemplate()->getName().str(), shown, o->getPosition()->x, o->getPosition()->y, o->getPosition()->z,
	    o->getOrientation() * 180 / PI, turret * 180 / PI, moving ? " MOVING" : "", firing ? " FIRING" : "",
	    b ? b->getHealth() : -1.0f, b ? b->getMaxHealth() : -1.0f, o->isEffectivelyDead() ? " DEAD" : "");
}

void runCommand(const ScnCommand &c, UnsignedInt t)
{
	const std::vector<std::string> &w = c.words;
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (w[0] == "spawn" && w.size() >= 5)
	{
		Player *owner = w[2] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		size_t i = 4;
		Coord3D pos;
		if (!owner || !parseWhere(w, i, pos))
		{
			scn("line %d: spawn %s: no owner or position", c.line, w[1].c_str());
			return;
		}
		Real angle = 0;
		if (i + 1 < w.size() && w[i] == "facing")
			angle = (Real)atof(w[i + 1].c_str()) * PI / 180;
		Object *o = create(w[3].c_str(), owner, pos, angle);
		if (!o)
		{
			scn("line %d: spawn %s: %s could not be created", c.line, w[1].c_str(), w[3].c_str());
			return;
		}
		g_scn.units[w[1]] = o->getID();
		g_scn.mine[w[1]] = owner == me;
		if (owner != me && o->getAI())
			o->getAI()->aiIdle(CMD_FROM_SCRIPT);   // only defends itself unless ordered
		scn("t=%u spawned %s = %s (id %u) at %.1f %.1f", t, w[1].c_str(), w[3].c_str(), (unsigned)o->getID(),
		    o->getPosition()->x, o->getPosition()->y);
		return;
	}
	if (w[0] == "quit")
	{
		scn("t=%u quit", t);
		g_scn.finished = true;
		scn("expectations: %u passed, %u failed", g_scn.passed, g_scn.failed);
		TheGameEngine->setQuitting(TRUE);
		return;
	}
	if (w[0] == "movie" && w.size() >= 2)
	{
		// a Red Alert 3 movie (Data/Movies/<name>.vp6) over the game, like the in-game movies
		if (TheInGameUI)
			TheInGameUI->playMovie(AsciiString(w[1].c_str()));
		scn("t=%u movie %s", t, w[1].c_str());
		return;
	}
	if (w[0] == "play" && w.size() >= 2)
	{
		// an audio event, not tied to a unit (interface sounds, speech)
		AudioEventRTS ev(AsciiString(w[1].c_str()));
		const AudioHandle h = TheAudio ? TheAudio->addAudioEvent(&ev) : 0;
		scn("t=%u play %s (handle %u)", t, w[1].c_str(), (unsigned)h);
		return;
	}
	if (w[0] == "report")
	{
		for (size_t i = 1; i < w.size(); ++i)
			reportUnit(w[i], t);
		return;
	}
	if ((w[0] == "select" || w[0] == "camera") && w.size() >= 2)
	{
		Object *o = unitByName(w[1]);
		if (!o)
			return;
		if (w[0] == "camera" && TheTacticalView)
			TheTacticalView->lookAt(o->getPosition());
		if (w[0] == "select" && TheInGameUI && o->getDrawable())
		{
			TheInGameUI->deselectAllDrawables();
			TheInGameUI->selectDrawable(o->getDrawable());
		}
		return;
	}
	if (w[0] == "expect" && w.size() >= 3)
	{
		Object *o = unitByName(w[1]);
		const std::string what = w[2];
		char text[256];
		if (what == "dead" || what == "alive")
		{
			const bool dead = !o || o->isEffectivelyDead();
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "dead" ? dead : !dead, text);
			return;
		}
		if (!o)
		{
			snprintf(text, sizeof(text), "%s %s (the unit is gone)", w[1].c_str(), what.c_str());
			expectResult(c, false, text);
			return;
		}
		if (what == "moving" || what == "still")
		{
			const Drawable *d = o->getDrawable();
			const bool moving = d && d->getModelConditionFlags().test(MODELCONDITION_MOVING);
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "moving" ? moving : !moving, text);
			return;
		}
		if (what == "health" && w.size() >= 5 && o->getBodyModule())
		{
			const Real h = o->getBodyModule()->getHealth();
			snprintf(text, sizeof(text), "%s health %.1f %s %s", w[1].c_str(), h, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(h, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "distance" && w.size() >= 6)
		{
			Object *o2 = unitByName(w[3]);
			if (!o2)
			{
				snprintf(text, sizeof(text), "%s distance %s (the unit is gone)", w[1].c_str(), w[3].c_str());
				expectResult(c, false, text);
				return;
			}
			const Real dx = o->getPosition()->x - o2->getPosition()->x, dy = o->getPosition()->y - o2->getPosition()->y;
			const Real d = sqrtf(dx * dx + dy * dy);
			snprintf(text, sizeof(text), "%s distance %s %.1f %s %s", w[1].c_str(), w[3].c_str(), d, w[4].c_str(), w[5].c_str());
			expectResult(c, compare(d, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		scn("line %d: expect: unknown check", c.line);
		return;
	}
	// <unit> <order> ...
	if (w.size() >= 2)
	{
		std::vector<Object *> who;
		if (w[0] == "all")
		{
			for (std::map<std::string, ObjectID>::const_iterator it = g_scn.units.begin(); it != g_scn.units.end(); ++it)
				if (g_scn.mine[it->first])
					if (Object *o = TheGameLogic->findObjectByID(it->second))
						who.push_back(o);
		}
		else if (Object *o = unitByName(w[0]))
			who.push_back(o);
		if (who.empty())
		{
			scn("t=%u line %d: %s: no such unit", t, c.line, w[0].c_str());
			return;
		}
		size_t i = 2;
		Coord3D pos;
		for (Object *o : who)
		{
			AIUpdateInterface *ai = o->getAI();
			if (w[1] == "heal")
			{
				if (o->getBodyModule())
					o->attemptHealing(o->getBodyModule()->getMaxHealth(), o);
				continue;
			}
			if (w[1] == "voice" && w.size() >= 3)
			{
				// the unit's response, as when the player selects or orders it
				const ThingTemplate *tt = o->getTemplate();
				const AudioEventRTS *v = w[2] == "select" ? tt->getVoiceSelect() : w[2] == "move" ? tt->getVoiceMove()
				                         : w[2] == "attack" ? tt->getVoiceAttack() : nullptr;
				if (!v || v->getEventName().isEmpty())
				{
					scn("t=%u %s voice %s: none", t, w[0].c_str(), w[2].c_str());
					continue;
				}
				AudioEventRTS ev(*v);
				ev.setObjectID(o->getID());
				const AudioHandle h = TheAudio ? TheAudio->addAudioEvent(&ev) : 0;
				// the listener (the camera): positional sounds further away than their MaxRange are culled
				Coord3D l = {0, 0, 0};
				if (TheAudio && TheAudio->getListenerPosition())
					l = *TheAudio->getListenerPosition();
				Coord3D d = l;
				d.sub(*o->getPosition());
				scn("t=%u %s voice %s: %s (handle %u, listener at %.0f %.0f %.0f, %.0f away)", t, w[0].c_str(), w[2].c_str(),
				    ev.getEventName().str(), (unsigned)h, l.x, l.y, l.z, d.length());
				continue;
			}
			if (!ai)
				continue;
			if (w[1] == "stop")
				ai->aiIdle(CMD_FROM_SCRIPT);
			else if (w[1] == "attack" && w.size() >= 3)
			{
				Object *target = unitByName(w[2]);
				if (target)
					ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			}
			else if ((w[1] == "move" || w[1] == "attackmove") && (i = 2, parseWhere(w, i, pos)))
			{
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				if (w[1] == "move")
					ai->aiMoveToPosition(&pos, CMD_FROM_SCRIPT);
				else
					ai->aiAttackMoveToPosition(&pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			}
			else
				scn("line %d: unknown order %s", c.line, w[1].c_str());
		}
		scn("t=%u %s %s", t, w[0].c_str(), w[1].c_str());
	}
}

void updateScenario()
{
	if (!g_scn.loaded || g_scn.finished)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!g_scn.started)
	{
		if (frame < 2)
			return;
		g_scn.started = true;
		g_scn.start = frame;
	}
	const UnsignedInt t = frame - g_scn.start;
	for (const ScnCommand &c : g_scn.commands)
	{
		if (g_scn.finished)
			break;
		if (c.every ? (t % c.every == 0) : (t == c.frame))
		{
			try
			{
				runCommand(c, t);
			}
			catch (...)
			{
				scn("line %d: the command failed with an exception", c.line);
			}
		}
	}
}
} // namespace

static std::vector<std::string> g_startingBuildings;   // Red Alert 3 mode: imported with the scenario's objects

void RA3Game::importGameData()
{
	if (!TheSageAssetManager || !TheGlobalData->m_ra3Only)
		return;
	Sage::GameDataIni gd;
	Sage::writeGameDataIni(TheSageAssetManager->database(),
	                       [](const char *type, uint32_t id) { return TheSageAssetManager->find(Sage::hash(type), id); }, gd);
	for (const std::string &n : gd.notes)
		say("game data: %s", n.c_str());
	try
	{
		loadIni("RA3:multiplayer", gd.multiplayer);
		loadIni("RA3:playertemplates", gd.playerTemplates);
	}
	catch (...)
	{
		say("game data: the engine did not accept the definitions");
		fprintf(stderr, "%s%s", gd.multiplayer.c_str(), gd.playerTemplates.c_str());
		return;
	}
	g_startingBuildings = gd.startingBuildings;
	say("game data: factions, colours and multiplayer settings from Red Alert 3 (%u starting buildings)",
	    (unsigned)g_startingBuildings.size());
}

void RA3Game::importAudio()
{
	if (!TheSageAssetManager || !TheAudio)
		return;
	std::string ini;
	unsigned events = 0, kept = 0, empty = 0;
	for (const char *type : {"AudioEvent", "Multisound"})
		for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash(type)))
		{
			if (TheAudio->findAudioEventInfo(a->instanceName()))
			{
				++kept;
				continue;
			}
			const std::string block = Sage::audioEventIni(*a);
			if (block.empty())
			{
				++empty;
				continue;
			}
			ini += block;
			++events;
		}
	try
	{
		loadIni("RA3:audio", ini);
	}
	catch (...)
	{
		say("audio events: the engine did not accept the definitions");
		return;
	}
	say("audio events: %u imported, %u names the engine already has, %u without sounds", events, kept, empty);
}

void RA3Game::importObjects()
{
	std::vector<std::string> names = spawnList();
	// Red Alert 3 mode: the factions' starting buildings
	for (const std::string &n : g_startingBuildings)
		if (std::find(names.begin(), names.end(), n) == names.end())
			names.push_back(n);
	// -ra3scenario: the GameObjects it spawns (engine templates are used as they are)
	if (TheGlobalData && TheGlobalData->m_ra3Scenario.isNotEmpty() && !g_scn.loaded)
	{
		g_scn.loaded = loadScenario(TheGlobalData->m_ra3Scenario.str());
		for (const std::string &n : scenarioObjects())
			if (!TheThingFactory->findTemplate(n.c_str(), FALSE) &&
			    std::find(names.begin(), names.end(), n) == names.end())
				names.push_back(n);
	}
	if (names.empty())
		return;
	if (!TheSageAssetManager)
	{
		say("-ra3spawn needs the RA3 data (-ra3game)");
		return;
	}
	Sage::ImportOptions opt;
	opt.find = [](const char *type, uint32_t id) { return TheSageAssetManager->find(Sage::hash(type), id); };
	opt.knowsKindOf = [](const char *n) { return KindOfMaskType::getSingleBitFromName(n) >= 0; };
	std::set<std::string> done;
	for (const std::string &name : names)
	{
		const Sage::Asset *a = TheSageAssetManager->find("GameObject", name.c_str());
		if (!a)
		{
			say("GameObject:%s not found", name.c_str());
			continue;
		}
		Sage::ImportResult r;
		if (!Sage::importGameObject(*a, opt, done, r))
		{
			for (const std::string &n : r.notes)
				say("%s", n.c_str());
			say("%s: not imported", name.c_str());
			continue;
		}
		try
		{
			loadIni("RA3:" + name + ".armor", r.armorIni);
			loadIni("RA3:" + name + ".locomotor", r.locomotorIni);
			loadIni("RA3:" + name + ".weapon", r.weaponIni);
			loadIni("RA3:" + name + ".projectile", r.projectileIni);
			loadIni("RA3:" + name + ".object", r.objectIni);
		}
		catch (INIException &e)
		{
			say("%s: the engine did not accept the imported definition: %s", name.c_str(),
			    e.mFailureMessage ? e.mFailureMessage : "?");
			dump(r);
			continue;
		}
		catch (...)
		{
			say("%s: the engine did not accept the imported definition", name.c_str());
			dump(r);
			continue;
		}
		g_imported.push_back(name);
		say("imported %s (%u modules and fields left out)", a->name, (unsigned)r.skipped.size());
		for (const std::string &n : r.notes)
			say("  note: %s", n.c_str());
		if (TheGlobalData->m_ra3Test)
		{
			say("definition:");
			dump(r);
			std::string skipped;
			for (const std::string &n : r.skipped)
				skipped += "  " + n + "\n";
			say("left out:\n%s", skipped.c_str());
		}
	}
}

void RA3Game::startSkirmish()
{
	if (!TheGlobalData || TheGlobalData->m_ra3Skirmish.isEmpty())
		return;
	AsciiString map = TheGlobalData->m_ra3Skirmish;
	map.toLower();
	const MapMetaData *md = TheMapCache ? TheMapCache->findMap(map) : nullptr;
	if (!md)
	{
		say("-ra3skirmish: map %s not found", map.str());
		return;
	}
	if (!TheSkirmishGameInfo)
		TheSkirmishGameInfo = NEW SkirmishGameInfo;
	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	TheSkirmishGameInfo->setLocalIP(TheSkirmishGameInfo->getSlot(0)->getIP());
	TheSkirmishGameInfo->enterGame();

	GameSlot human;
	human.setName(UnicodeString(L"Player"));
	human.setState(SLOT_PLAYER, UnicodeString(L"Player"));
	human.setColor(0);
	human.setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
	human.setStartPos(0);
	TheSkirmishGameInfo->setSlot(0, human);

	GameSlot ai;
	ai.setState(SLOT_EASY_AI);
	ai.setColor(1);
	ai.setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
	ai.setStartPos(1);
	TheSkirmishGameInfo->setSlot(1, ai);

	for (Int i = 2; i < MAX_SLOTS; ++i)
	{
		GameSlot closed;
		closed.setState(SLOT_CLOSED);
		TheSkirmishGameInfo->setSlot(i, closed);
	}
	if (TheMultiplayerSettings)
		TheSkirmishGameInfo->setStartingCash(TheMultiplayerSettings->getDefaultStartingMoney());
	TheSkirmishGameInfo->setMap(map);
	TheSkirmishGameInfo->setMapCRC(md->m_CRC);
	TheSkirmishGameInfo->setMapSize(md->m_filesize);
	TheSkirmishGameInfo->setSeed(1234);
	TheSkirmishGameInfo->startGame(0);

	TheWritableGlobalData->m_mapName = map;
	TheWritableGlobalData->m_shellMapOn = FALSE;
	TheWritableGlobalData->m_playIntro = FALSE;
	InitRandom(TheSkirmishGameInfo->getSeed());
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SKIRMISH);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);
	msg->appendIntegerArgument(0);
	msg->appendIntegerArgument(30);
	say("starting a skirmish on %s", map.str());
}

void RA3Game::update()
{
	if (TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
		updateScenario();
	if (g_imported.empty() || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!g_spawned)
	{
		if (frame < 2)
			return;
		g_startFrame = frame;
		if (spawnList().empty())   // (only scenario objects)
		{
			g_spawned = true;
			return;
		}
		try
		{
			spawn();
		}
		catch (INIException &e)
		{
			say("spawning failed: %s", e.mFailureMessage ? e.mFailureMessage : "INI exception");
			g_units.clear();
		}
		catch (ErrorCode ec)
		{
			say("spawning failed with error code 0x%08X", (unsigned)ec);
			g_units.clear();
		}
		catch (int code)
		{
			say("spawning failed with code %d", code);
			g_units.clear();
		}
		catch (...)
		{
			say("spawning failed with an exception");
			g_units.clear();
		}
		return;
	}
	if (!TheGlobalData->m_ra3Test || g_units.empty())
		return;
	const UnsignedInt t = frame - g_startFrame;
	Object *t0 = g_target != INVALID_ID ? TheGameLogic->findObjectByID(g_target) : nullptr;
	if (t == 60 && t0)   // 2 s: drive towards the target, stopping short of it
	{
		for (ObjectID id : g_units)
			if (Object *o = TheGameLogic->findObjectByID(id))
				if (o->getAI())
				{
					Coord3D p = *o->getPosition();
					const Coord3D &q = *t0->getPosition();
					p.x += (q.x - p.x) * 0.45f;
					p.y += (q.y - p.y) * 0.45f;
					o->getAI()->aiMoveToPosition(&p, CMD_FROM_SCRIPT);
					say("order: move to %.0f %.0f", p.x, p.y);
				}
	}
	if (t == 270 && t0)  // 9 s: attack
	{
		for (ObjectID id : g_units)
			if (Object *o = TheGameLogic->findObjectByID(id))
				if (o->getAI())
				{
					o->getAI()->aiAttackObject(t0, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
					say("order: attack the target");
				}
	}
	if (t == 150)   // 5 s: click on the first unit where it is drawn, as the mouse would
	{
		Object *o = TheGameLogic->findObjectByID(g_units[0]);
		ICoord2D screen;
		if (o && TheTacticalView)
		{
			Coord3D c = *o->getPosition();
			c.z += o->getGeometryInfo().getMaxHeightAbovePosition() / 2;
			if (TheTacticalView->worldToScreen(&c, &screen))
			{
				Drawable *picked = TheTacticalView->pickDrawable(&screen, FALSE, PICK_TYPE_SELECTABLE);
				say("pick at screen %d %d: %s", screen.x, screen.y,
				    picked ? picked->getTemplate()->getName().str() : "nothing");
				if (picked && picked == o->getDrawable() && TheInGameUI)
				{
					TheInGameUI->deselectAllDrawables();
					TheInGameUI->selectDrawable(picked);
					say("selected it");
				}
			}
			else
				say("pick: the unit is not on screen");
		}
	}
	if (t == 600)   // 20 s: an enemy tank right behind the first unit (RA3 rear armor)
	{
		Object *o = TheGameLogic->findObjectByID(g_units[0]);
		Player *me = ThePlayerList->getLocalPlayer();
		Player *enemy = me ? enemyOf(me) : nullptr;
		if (o && enemy)
		{
			const Real a = o->getOrientation();
			Coord3D p = *o->getPosition();
			p.x -= Cos(a) * 110;
			p.y -= Sin(a) * 110;
			o->attemptHealing(1000.0f, o);   // back to full health, so the rear hits can be counted
			Object *t2 = create("AmericaTankCrusader", enemy, p, a);
			if (t2)
			{
				g_target = t2->getID();
				if (t2->getAI())
					t2->getAI()->aiAttackObject(o, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
				say("test: second target behind the unit, attacking it (rear hits should do 110%%)");
			}
		}
	}
	if (t % 30 == 0)
	{
		report(frame);
		if (TheTacticalView && !g_units.empty())
			if (Object *o = TheGameLogic->findObjectByID(g_units[0]))
				TheTacticalView->lookAt(o->getPosition());
	}
}

void RA3Game::reset()
{
	if (g_scn.started && !g_scn.finished)
		scn("game ended: expectations %u passed, %u failed", g_scn.passed, g_scn.failed);
	g_scn.started = false;
	g_scn.finished = false;
	g_scn.units.clear();
	g_scn.mine.clear();
	g_spawned = false;
	g_units.clear();
	g_target = INVALID_ID;
}
