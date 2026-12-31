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
#include "GameLogic/WeaponEffect.h"

#include <vector>

class SageFXList;
//-------------------------------------------------------------------------------------------------
// RA3InfiltratorContain -- 1:1 module for InfiltratorContain.xsd (IDA 0x007DFDC0 / 0x006E86F0)
//-------------------------------------------------------------------------------------------------
class RA3InfiltratorContainModuleData : public RA3OpenContainModuleData
{
public:
	enum InfiltrateEffect { RADAR_FREEZE, DISABLE, STEAL_MONEY, VISION, ENERGY, RESET, VISION_UNITS, PARALYZE, KILL };

	Int m_effect = RADAR_FREEZE;
	UnsignedInt m_duration = 0;
	Bool m_forever = FALSE;
	UnsignedInt m_unitDuration = 0;
	Real m_amount = 0.0f;
	WeaponObjectFilter m_units;
	WeaponObjectFilter m_structures;
	WeaponObjectFilter m_infiltratorFilter;
	UnsignedInt m_infiltrateBlocked = 0;
	const SageFXList *m_infiltrateFX = nullptr;
	AsciiString m_evaInfiltrating;
	AsciiString m_evaInfiltrated;
	std::vector<AsciiString> m_infiltrateStatus;
	AsciiString m_leaves;			///< ObjectRef: what he leaves (an observer, what cuts the energy)
	AsciiString m_deathVoice;		///< NameOfVoiceToUseForInfiltrationDeath, as the importer names it

	RA3InfiltratorContainModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3InfiltratorContain : public RA3OpenContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3InfiltratorContain, "RA3InfiltratorContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3InfiltratorContain, RA3InfiltratorContainModuleData )

public:
	RA3InfiltratorContain( Thing *thing, const ModuleData *moduleData );

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	virtual void addToContain( Object *spy ) override;
	virtual Bool isInfiltratorContain() const override { return TRUE; }
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;
	virtual Bool isKickOutOnCapture() override { return FALSE; }
	virtual void onDelete() override;

	Int getInfiltratorEffectFor( const Object *obj ) const;
	static Bool ra3InfiltrateContainExactOn();
	static DisabledType stoppedBy();		///< what stops those a spy stops

private:
	static Bool atOnceOn();
	void take( Object *spy );
	Object *leave( Player *owner, UnsignedInt frames, Bool forever ) const;
	void watchBuilding( Player *thief );
	void watchUnits( Player *thief, const Player *victim );
	void cutEnergy( Player *victim );
	void stopAll( const Object *spy, const WeaponObjectFilter &filter );
	void killSpy( Object *spy );
	static void killBy( Object *who, const Object *killer );

	// as before CSE_RA3_SPY_OLD (RA3InfiltratorContainOld.inl)
	Bool isInfiltrator( const Object *obj ) const;
	Bool isValidContainerForOld( const Object *obj, Bool checkCapacity ) const;
	void updateOld();
	Bool infiltrate( Object *spy, Bool playSharedFeedback );
	Bool applySingleEffect( Object *spy, Bool &spyFlungKilled );
	void updateInfiltrations();
	UnsignedInt energyFrames() const;
	void endInfiltration( size_t i );

	struct Lasting
	{
		Int spy = -1;
		Int victim = -1;
		UnsignedInt end = 0;
		UnsignedInt unitEnd = 0;
		std::vector<ObjectID> spied;
	};
	std::vector<Lasting> m_lasting;
	UnsignedInt m_blockedUntil;
	UnsignedInt m_nextScan;
};
