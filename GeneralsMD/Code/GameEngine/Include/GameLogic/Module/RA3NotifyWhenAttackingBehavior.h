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
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3NotifyWhenAttackingBehavior -- 1:1 module for NotifyWhenAttackingBehavior.xsd (0x007C4400)
//-------------------------------------------------------------------------------------------------
class RA3NotifyWhenAttackingBehaviorModuleData : public UpdateModuleData
{
public:
	Real m_notifyRadius = 0.0f;
	Int m_notifyMax = 100;
	Int m_notifySlotType = 0;
	Bool m_notifyMobile = FALSE;
	Bool m_notifyIgnoreDisabled = FALSE;
	std::vector<AsciiString> m_notifyFriends;
	WeaponObjectFilter m_notifyFilter;
	AsciiString m_assistModuleId;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3NotifyWhenAttackingBehavior : public UpdateModule, public CreateModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3NotifyWhenAttackingBehavior, "RA3NotifyWhenAttackingBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3NotifyWhenAttackingBehavior, RA3NotifyWhenAttackingBehaviorModuleData )

public:
	RA3NotifyWhenAttackingBehavior( Thing *thing, const ModuleData *moduleData );

	/// (76E690 -> 72CD70) its object is ordered to attack: its friends told as it stands (m_notifyOn), at once
	static void onAttackOrder( Object *obj );

	static Int getInterfaceMask() { return MODULEINTERFACE_UPDATE | MODULEINTERFACE_CREATE; }
	virtual CreateModuleInterface *getCreate() override { return this; }

	virtual void onObjectCreated() override;
	virtual void onCreate() override {}
	virtual void onBuildComplete() override;		///< (77C540)
	virtual Bool shouldDoOnBuildComplete() const override { return !m_built; }
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

private:
	Bool notifies() const;
	void notifyStep();
	void notifyFriends(Bool on);
	std::vector<Object *> linkedBuildings();
	std::vector<Object *> buildingsNear() const;
	void makeLinks();
	Bool takeLink( ObjectID other );		///< (762250) FALSE: it has it
	void linkBuildings(Bool on);
	void notifyBuildings();

	Bool m_notifyOn = FALSE;
	Int m_notifyCount = 0;
	Bool m_built = FALSE;
	Bool m_linksMade = FALSE;
	UnsignedInt m_builtOn = 0;		///< (not saved: a save's links are looked for once more, if they were not done)
	std::vector<ObjectID> m_links;		///< (+48) the buildings linked to it, in the order they were
};
