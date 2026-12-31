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

#include "GameLogic/Module/RA3OpenContain.h"

#include <vector>

class SageFXList;
//-------------------------------------------------------------------------------------------------
// RA3EngineerContain -- 1:1 module for EngineerContain.xsd (IDA 0x007DFDA0 / 0x00707850)
//-------------------------------------------------------------------------------------------------
class RA3EngineerContainModuleData : public RA3OpenContainModuleData
{
public:
	const SageFXList *m_fxForCapture;
	const SageFXList *m_fxForRepair;
	AsciiString m_evaForCapture;
	AsciiString m_evaForRepair;
	std::vector<AsciiString> m_captureStatus;

	RA3EngineerContainModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EngineerContain : public RA3OpenContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3EngineerContain, "RA3EngineerContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3EngineerContain, RA3EngineerContainModuleData )

public:
	RA3EngineerContain( Thing *thing, const ModuleData *moduleData );

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	virtual void addToContain( Object *engineer ) override;
	virtual Bool isEngineerContain() const override { return TRUE; }
	virtual Bool isKickOutOnCapture() override { return FALSE; }

	static Bool ra3EngineerContainExactOn();

private:
	enum Work { NOTHING, REPAIR, CAPTURE };

	Bool isFriendly( const Object *engineer ) const;
	Work workFor( const Object *engineer ) const;
	void repair( Object *engineer );
	void tellOfCapture( const Player *now, const Player *was );
	static Bool atOnceOn();

	// as before CSE_RA3_ENGINEER_OLD
	Bool isValidContainerForOld( const Object *obj, Bool checkCapacity ) const;
	void updateOld();
};
