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
// SageBinaryBinder.h -- Direct SAGE 2.0 TokenObject binary binding layer.
//
// Populates engine template stores (UpgradeCenter, SpecialPowerStore,
// ArmorStore, LocomotorStore) directly from compiled SAGE 2.0 TokenObject
// binary records without intermediate INI string formatting or INI parsing.
// Generals / Zero Hour native .ini loading remains completely unchanged.
//
// Fallback switch: CSE_SAGE_INI_IMPORT_OLD=1 (or debug INI dump env vars
// CSE_RA3_INI_DUMP / RA3_DUMP_INI) reverts to the legacy INI text path.
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"
#include "Common/SageObjectImport.h"

class SageBinaryBinder
{
public:
	/// Returns TRUE when direct TokenObject binary template binding is enabled.
	static Bool directBinaryOn();

	/// Centralized SAGE 2.0 -> engine unit conversion helpers.
	static Real iniQuantizeNum(float v);
	static Real percentToReal(float fraction);
	static Real velocityToPerFrame(float unitsPerSec);
	static Real accelToPerFrameSq(float unitsPerSecSq);
	static Real degPerSecToRadPerFrame(float degPerSec);
	static Real degToRad(float deg);
	static UnsignedInt secondsToFramesDuration(float seconds);
	static UnsignedInt msToFramesDuration(UnsignedInt uMs);

	/// Direct binary template store binders (executed in the exact store order).
	static void bindUpgrades(const Sage::ImportResult &r);
	static void bindSpecialPowers(const Sage::ImportResult &r, const Sage::ImportOptions &opt);
	static void bindFXLists(const Sage::ImportResult &r);
	static void bindArmors(const Sage::ImportResult &r);
	static void bindLocomotors(const Sage::ImportResult &r, const Sage::ImportOptions &opt);
	static void bindWeapons(const Sage::ImportResult &r);
	static void bindProjectiles(const Sage::ImportResult &r);
	static void bindOCLs(const Sage::ImportResult &r);
	static void bindCreatedObjects(const Sage::ImportResult &r);
	static void bindObjects(const Sage::ImportResult &r);
	static void bindCommands(const std::vector<Sage::BinaryCommandButtonItem> &buttons,
	                         const std::vector<Sage::BinaryCommandSetItem> &sets);

private:
	static void bindObjectList(const std::vector<Sage::BinaryObjectItem> &items);
};
