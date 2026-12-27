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
// RA3AutoDepositUpdate.h -- 1:1 Red Alert 3 module for AutoDepositUpdate.xsd
// (completely decoupled from Zero Hour AutoDepositUpdate).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/AutoDepositUpdate.h"
#include "GameLogic/Module/UpdateModule.h"

class Player;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3AutoDepositUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_depositFrame;
	Int m_depositAmount;
	Int m_initialCaptureBonus;
	Bool m_isActualMoney;
	std::list<upgradePair> m_upgradeBoost;
	UnsignedInt m_depositFrameR4;
	Bool m_hasDepositFrameR4;
	Bool m_giveNoXP;
	Bool m_onlyWhenGarrisoned;
	Bool m_activeWhenRepairing;

	static void parseRA3DepositTimingR4(INI *ini, void *instance, void *store, const void *userData)
	{
		INI::parseDurationUnsignedInt(ini, instance, store, userData);
		static_cast<RA3AutoDepositUpdateModuleData *>(instance)->m_hasDepositFrameR4 = TRUE;
	}

	RA3AutoDepositUpdateModuleData()
	{
		m_depositFrame = 0;
		m_depositAmount = 0;
		m_initialCaptureBonus = 0;
		m_isActualMoney = TRUE;
		m_upgradeBoost.clear();
		m_depositFrameR4 = 0;
		m_hasDepositFrameR4 = FALSE;
		m_giveNoXP = FALSE;
		m_onlyWhenGarrisoned = FALSE;
		m_activeWhenRepairing = FALSE;
	}

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		UpdateModuleData::buildFieldParse(p);
		static const FieldParse dataFieldParse[] =
		{
			{ "DepositTiming", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_depositFrame) },
			{ "RA3DepositTimingR4", parseRA3DepositTimingR4, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_depositFrameR4) },
			{ "DepositAmount", INI::parseInt, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_depositAmount) },
			{ "InitialCaptureBonus", INI::parseInt, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_initialCaptureBonus) },
			{ "ActualMoney", INI::parseBool, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_isActualMoney) },
			{ "RA3GiveNoXP", INI::parseBool, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_giveNoXP) },
			{ "RA3OnlyWhenGarrisoned", INI::parseBool, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_onlyWhenGarrisoned) },
			{ "RA3ActiveWhenRepairing", INI::parseBool, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_activeWhenRepairing) },
			{ "UpgradedBoost", parseUpgradePair, nullptr, offsetof(RA3AutoDepositUpdateModuleData, m_upgradeBoost) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add(dataFieldParse);
	}
};

//-------------------------------------------------------------------------------------------------
class RA3AutoDepositUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AutoDepositUpdate, "RA3AutoDepositUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AutoDepositUpdate, RA3AutoDepositUpdateModuleData)

public:
	RA3AutoDepositUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3AutoDepositUpdate *of(Object *obj);

	void awardInitialCaptureBonus(Player *player);
	virtual UpdateSleepTime update() override;

protected:
	// RA3AutoDepositUpdateOld.inl
	void awardInitialCaptureBonusOld(Player *player);
	UpdateSleepTime updateOld();
	Int getUpgradedSupplyBoost() const;

	UnsignedInt m_depositOnFrame;
	Bool m_awardInitialCaptureBonus;
	Bool m_initialized;
};
