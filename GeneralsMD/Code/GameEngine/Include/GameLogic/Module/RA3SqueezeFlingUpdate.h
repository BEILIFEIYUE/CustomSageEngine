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

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class WeaponTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3SqueezeFlingUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_delayBetweenVictims = 9;   ///< frames
	Real m_effectDistance = 125.0f;
	Real m_gatherAcceleration = 0.01f;
	Real m_heightOffGround = 50.0f;
	WeaponObjectFilter m_filter;
	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08; 4716C0's fields, r49_result_A-cont 7-3) read under rules 4 only
	// (RA3SqueezeFlingUpdate::ra3SqueezeOn)
	Real m_ra3ScanTime = 0.2f;              ///< RA3ScanTime: ScanTime, seconds (+8; the scan every trunc(trunc(it) x 15) frames, 7DAA10: E238 SQUEEZE_SCAN; =1 trunc(15 x it))
	Real m_ra3DelayTime = 0.3f;             ///< RA3DelayTime: DelayBetweenVictimsTime, seconds (+0xC; Rand(1, trunc(15 x it)), 7DE8E0)
	WeaponObjectFilter m_ra3KillFilter;     ///< RA3KillFilter: KillFilter (+0x98; none: nothing killed, 7CF1B0)
	AsciiString m_ra3ArmTemplate;           ///< RA3ArmTemplate: ArmTemplate (+0x1C; an object made for each record, 7DDB60)
	Real m_ra3ModelLength = 100.0f;         ///< RA3ModelLength: ModelLength (+0x24; arm drawn scale = dist / ModelLength, 0x7BC230)
	AsciiString m_ra3VictimShader;          ///< RA3VictimShader: VictimShader
	struct RA3ParticleBonePair { AsciiString srcBone; AsciiString dstBone; AsciiString particleSys; };
	std::vector<RA3ParticleBonePair> m_ra3Particles; ///< ParticleData entries

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SqueezeFlingUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SqueezeFlingUpdate, "RA3SqueezeFlingUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SqueezeFlingUpdate, RA3SqueezeFlingUpdateModuleData )

public:
	RA3SqueezeFlingUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

	/// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL) the arm objects its modules name (RA3ArmTemplate): RA3Game::prepareMap imports
	/// those the engine has not got, last (the others' template numbers stay), in a rules-4 game with the switch unset only
	static std::vector<AsciiString> armObjectsOf(const ThingTemplate *t);
	/// a Red Alert 3 game of rules 4 (RA3Pathfinder::ra3Rules4Game) and CSE_RA3_SQUEEZE_KILL_OLD not 1: the original's way (ra3Update)
	static Bool ra3SqueezeOn();

private:
	struct Victim
	{
		ObjectID id = INVALID_ID;
		Real speed = 0;
	};
	std::vector<Victim> m_victims;
	UnsignedInt m_nextVictim;

	// CustomSageEngine (rules 4, E224 12-11, L1 SQUEEZE_KILL: R49-08; the original's record 7DDB60, 68 bytes, E1) one victim
	struct Ra3Record
	{
		ObjectID victim = INVALID_ID;   ///< +44 (cleared when it is killed: "not found" from the next frame, mode 1)
		ObjectID arm = INVALID_ID;      ///< +48 its arm object
		Int mode = 0;                   ///< +52: 0 squeezed, 1 its victim gone (the arm's count), 2 done (EMPed, drawn in)
		Int count = 15;                 ///< +60 (CB1580 = 15, read only, E2)
		Real speed = 0;                 ///< +64 the pull's speed
		Coord3D pos;                    ///< +32..+40 its victim's place, each frame (the arm faces it)
	};
	UpdateSleepTime ra3Update();
	void ra3Scan(const RA3SqueezeFlingUpdateModuleData *d, UnsignedInt now);
	void ra3MakeRecord(const RA3SqueezeFlingUpdateModuleData *d, Object *victim);
	void ra3Dispatch(const RA3SqueezeFlingUpdateModuleData *d, size_t i);
	void ra3Pull(const RA3SqueezeFlingUpdateModuleData *d, Ra3Record &r, Object *victim);
	void ra3ArmStep(size_t i);
	void ra3Release(const Ra3Record &r);
	void ra3ReleaseAll();
	std::vector<Ra3Record> m_ra3Records;    ///< +52..+56
	std::vector<ObjectID> m_ra3Pending;     ///< +36..+40 the ones waiting, nearest first
	Int m_ra3Interval = 0;                  ///< +68 (0 at the start: a record at its first update, 799A70, E2)
	UnsignedInt m_ra3NextScan = 0;          ///< +72 (0 at the start: a scan at its first update, 799A70, E2)
};

