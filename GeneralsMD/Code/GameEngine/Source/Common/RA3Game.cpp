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
#include "GameNetwork/GameInfo.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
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

} // namespace

void RA3Game::importObjects()
{
	const std::vector<std::string> names = spawnList();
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
	if (g_imported.empty() || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!g_spawned)
	{
		if (frame < 2)
			return;
		g_startFrame = frame;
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
	g_spawned = false;
	g_units.clear();
	g_target = INVALID_ID;
}
