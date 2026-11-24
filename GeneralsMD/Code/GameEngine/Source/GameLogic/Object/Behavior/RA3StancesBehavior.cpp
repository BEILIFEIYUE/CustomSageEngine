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

// RA3StancesBehavior.cpp -- Red Alert 3's StancesBehavior (RA3StancesBehavior.h, R5.7)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Object.h"
#include "Common/LogicSwitch.h"	// (rules 4, E47: initialStance)
#include "GameLogic/AIPathfind.h"

//-------------------------------------------------------------------------------------------------
void RA3StancesBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Stances", INI::parseAsciiStringVector, nullptr, offsetof(RA3StancesBehaviorModuleData, m_stances) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3StancesBehavior::RA3StancesBehavior( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	// OpenCNC (rules 4, E47 11-24, STRUCT_STANCE: ra3PlacedFrame) a structure's first update in the frame it is made (77D260)
	setWakeFrame(getObject(), ra3PlacedFrame(getObject()) ? (UpdateSleepTime)0 : UPDATE_SLEEP_FOREVER);
	m_stance = initialStance();
}

//-------------------------------------------------------------------------------------------------
RA3StancesBehavior::~RA3StancesBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3StancesBehavior *RA3StancesBehavior::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StancesBehavior");
	return obj ? static_cast<RA3StancesBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3StancesBehavior::allows(Int stance) const
{
	for (const AsciiString &s : getRA3StancesBehaviorModuleData()->m_stances)
		if (AIUpdateInterface::ra3StanceByName(s.str()) == stance)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** GUARD when it has all four (Red Alert 3's Generic), else the first one listed */
Int RA3StancesBehavior::initialStance() const
{
	const std::vector<AsciiString> &list = getRA3StancesBehaviorModuleData()->m_stances;
	// OpenCNC (rules 4, E47 11-24; the user's data 11-24 14:30, E2, and t38t, E3: 77D260 puts the airfield and the naval yard
	// (Generic) on GUARD, the defences (OffensiveStructures) on HOLD_POSITION) GUARD when its template allows it, else its
	// first one (Red Alert 3's three templates: as below). GGC_RA3_STRUCT_STANCE_OLD=1: as below
	const char *old = GGC_LOGIC_ENV("GGC_RA3_STRUCT_STANCE_OLD");
	if (Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') && !list.empty())
	{
		const Int first = AIUpdateInterface::ra3StanceByName(list.front().str());
		return allows(AIUpdateInterface::RA3_STANCE_GUARD) || first < 0 ? (Int)AIUpdateInterface::RA3_STANCE_GUARD : first;
	}
	if (list.empty() || list.size() >= AIUpdateInterface::RA3_STANCE_COUNT)
		return AIUpdateInterface::RA3_STANCE_GUARD;
	const Int s = AIUpdateInterface::ra3StanceByName(list.front().str());
	return s >= 0 ? s : AIUpdateInterface::RA3_STANCE_GUARD;
}

//-------------------------------------------------------------------------------------------------
Bool RA3StancesBehavior::setStance(const char *name)
{
	return setStance(AIUpdateInterface::ra3StanceByName(name));
}
Bool RA3StancesBehavior::setStance(Int s)
{
	if (s < 0 || s >= AIUpdateInterface::RA3_STANCE_COUNT || !allows(s))
		return FALSE;
	m_stance = s;
	if (AIUpdateInterface *ai = getObject()->getAI())
		ai->ra3OrderStance(s);	// (S3-4) the player's or a script's: may reset the unit
	return TRUE;
}
Int RA3StancesBehavior::currentStance() const
{
	const AIUpdateInterface *ai = getObject()->getAI();
	return ai ? ai->getRA3Stance() : m_stance;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E47 11-24, T22A-1; t38t, E3: the multigunner turret 982 and the spectrum tower 990 put down: in that
	frame, the place command's, StancesBehavior's first update 77D260 (the module loop 4F87E4) sets HOLD_POSITION, 7640F0(2),
	and the root goes 0 -> 94 (60168A) at once; ours took it at the AI's first update, a frame later (e47gb3c: a player's
	placement, [fsm] init f9, 94 f10). 7640F0 sends cmd 5 through 787500 (R35-02 (1), E1; ra3OrderStance's idle): a
	structure's StancesBehavior wakes in the frame it is made (ra3PlacedFrame) and there, its root idle (0) on a stance whose
	root its machine has (ra3StanceRootNative: mode 5's 94 / 95; mode 6 none: the airfield, the naval yard stay in 0 as
	978 / 991), gives it that idle through the filter: 0 entered again, its stance condition (structStanceIs) holds, 94.
	Units: nothing (their 771F65 / the AI's first update, round 26). STAND-IN: the idle's root path (0 -> - -> 0 -> 94) for
	the original's 0 -> 94. GGC_RA3_STRUCT_STANCE_OLD=1 (or not rules 4): never woken, as before */
//-------------------------------------------------------------------------------------------------
Bool RA3StancesBehavior::ra3PlacedFrame(const Object *obj)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_STRUCT_STANCE_OLD");
	return obj != nullptr && obj->isKindOf(KINDOF_STRUCTURE) && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

UpdateSleepTime RA3StancesBehavior::update()
{
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr && ra3PlacedFrame(obj) && !obj->isEffectivelyDead() && ai->getAIStateType() == AI_IDLE && ai->ra3StanceRootNative())
	{
		AIUpdateInterface::Ra3DupOrderScope ra3Entry( AIUpdateInterface::ra3DupModuleOn( "GGC_RA3_DUPCMD_MOD_STANCE_OLD" ) );
		ai->aiIdle(CMD_FROM_AI);
	}
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3StancesBehavior::onObjectCreated()
{
	if (AIUpdateInterface *ai = getObject()->getAI())
		ai->setRA3Stance(initialStance());
}

//-------------------------------------------------------------------------------------------------
void RA3StancesBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the stance (AIUpdateInterface keeps it, unsaved) */
//-------------------------------------------------------------------------------------------------
void RA3StancesBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	AIUpdateInterface *ai = getObject()->getAI();
	Int stance = currentStance();
	xfer->xferInt( &stance );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_stance = stance;
		if (ai)
			ai->setRA3Stance(stance);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3StancesBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
