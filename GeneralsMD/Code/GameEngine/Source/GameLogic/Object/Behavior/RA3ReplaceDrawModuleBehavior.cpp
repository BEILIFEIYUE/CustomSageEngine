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
// RA3ReplaceDrawModuleBehavior.cpp -- 1:1 module for ReplaceDrawModuleBehavior.xsd
// (retail ReplaceDrawModuleBehavior ctor 0x006E4810, hash 0xB4C271D2).
// ---------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3ReplaceDrawModuleBehavior.h"
#include "GameLogic/Module/RA3StoreTemplateIDBehavior.h"
#include "GameLogic/Object.h"
#include "GameClient/RA3DrawableExtension.h"

#include <cstdio>
#include <cstdlib>

namespace
{
Bool ra3PlayerStoreOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_BOMBARD_PLAYER_STORE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Bool ra3StoreConsumeOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_STORE_CONSUME_OLD");
	return !(v != nullptr && v[0] == '1');
}

Player *ra3StoreOwner(const Object *obj)
{
	Player *p = obj->getControllingPlayer();
	const Object *book = (p != nullptr && RA3Player::of(p)->getRA3SpellBook() != INVALID_ID)
		? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook())
		: nullptr;
	return (book != nullptr && RA3StoreTemplateIDBehavior::of(book) != nullptr) ? p : nullptr;
}
}

//-------------------------------------------------------------------------------------------------
void RA3ReplaceDrawModuleBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ConsumeItem", INI::parseBool, nullptr, offsetof(RA3ReplaceDrawModuleBehaviorModuleData, m_consumeItem) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ReplaceDrawModuleBehavior::RA3ReplaceDrawModuleBehavior( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3ReplaceDrawModuleBehavior::~RA3ReplaceDrawModuleBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3ReplaceDrawModuleBehavior *RA3ReplaceDrawModuleBehavior::of( const Object *obj )
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3ReplaceDrawModuleBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3ReplaceDrawModuleBehavior *>(*m);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3ReplaceDrawModuleBehaviorModuleData *RA3ReplaceDrawModuleBehavior::dataOf( const ThingTemplate *t )
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3ReplaceDrawModuleBehavior") == 0)
			return static_cast<const RA3ReplaceDrawModuleBehaviorModuleData *>(mi.getNthData(i));
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3ReplaceDrawModuleBehavior::applyOnBirth( Object *obj )
{
	if (obj == nullptr || !ra3PlayerStoreOn() || !ra3StoreConsumeOn() ||
		(TheGameState != nullptr && TheGameState->isInLoadGame()))
		return;
	RA3ReplaceDrawModuleBehavior *mod = of(obj);
	if (mod == nullptr || !mod->getRA3ReplaceDrawModuleBehaviorModuleData()->m_consumeItem)
		return;
	Player *p = ra3StoreOwner(obj);
	if (p == nullptr || RA3Player::of(p)->ra3StoreCount() == 0)
		return;
	const AsciiString name = RA3Player::of(p)->ra3StorePop();
	const char *orbOld = CSE_LOGIC_ENV("CSE_RA3_ORBITAL_STORE_MODEL_OLD");
	if (name.isNotEmpty() && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(orbOld != nullptr && orbOld[0] == '1'))
	{
		if (Drawable *dr = obj->getDrawable())
			RA3DrawableExtension::setStoreReplacementTemplate(dr, name);
	}
	if (getenv("CSE_RA3_DRAW_ENTER_LOG") != nullptr && getenv("CSE_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: born, store of player %d gives %s (%u left)\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
			(int)p->getPlayerIndex(), name.str(), RA3Player::of(p)->ra3StoreCount());
}

//-------------------------------------------------------------------------------------------------
void RA3ReplaceDrawModuleBehavior::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ReplaceDrawModuleBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	BehaviorModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ReplaceDrawModuleBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
