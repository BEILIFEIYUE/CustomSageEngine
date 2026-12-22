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

#include "GameLogic/Module/RA3AttachUpdate.h"

//-------------------------------------------------------------------------------------------------
// RA3MoneyGainAttachUpdate -- 1:1 module for MoneyGainAttachUpdate.xsd
//-------------------------------------------------------------------------------------------------
class RA3MoneyGainAttachUpdateModuleData : public RA3AttachUpdateModuleData
{
public:
	Real m_moneyOnParentDeath = 0.0f;   ///< PurchasePricePercent
	std::vector<AsciiString> m_moneyRequiredStatus;
	std::vector<AsciiString> m_moneyForbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3MoneyGainAttachUpdate : public RA3AttachUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MoneyGainAttachUpdate, "RA3MoneyGainAttachUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MoneyGainAttachUpdate, RA3MoneyGainAttachUpdateModuleData )

public:
	RA3MoneyGainAttachUpdate( Thing *thing, const ModuleData *moduleData );

protected:
	virtual void onParentDiedPayout( Object *parent ) override;
};
