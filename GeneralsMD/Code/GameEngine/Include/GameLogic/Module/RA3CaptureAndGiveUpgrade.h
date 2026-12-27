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

#pragma once

#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/DieModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3CaptureAndGiveUpgradeModuleData : public CreateModuleData
{
public:
	struct Grant
	{
		Int count;
		AsciiString upgrade;
	};
	Bool m_allies = FALSE;          ///< Unification ALLIED_PLAYERS
	std::vector<Grant> m_grants;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseUnification(INI *ini, void *instance, void *store, const void *userData);
	static void parseGrant(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3CaptureAndGiveUpgrade : public CreateModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CaptureAndGiveUpgrade, "RA3CaptureAndGiveUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3CaptureAndGiveUpgrade, RA3CaptureAndGiveUpgradeModuleData )

public:
	RA3CaptureAndGiveUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return MODULEINTERFACE_CREATE | MODULEINTERFACE_DIE; }
	virtual DieModuleInterface *getDie() override { return this; }

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual void onDelete() override;
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;
	virtual void onDie( const DamageInfo *damageInfo ) override;

private:
	/// every player's upgrades from the buildings of this kind (`gone`: one that no longer counts)
	void recount(const Object *gone) const;	// RA3CaptureAndGiveUpgradeOld.inl
	void unify(Player *player, const Object *gone) const;
};
