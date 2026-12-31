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

// -------------------------------------------------------------------------------------------------
// CC3TiberiumFieldModBehavior.h -- Kane's Wrath 1.02 TiberiumFieldModBehavior (AlienTibHive).
//
// IDA Contract (kw_agent3.i64, E1/E2 verified):
//   - TypeDescriptor: 0x00B795D0, ModuleHandler: 0x006A129A (sizeof = 0x20), ctor: 0x005EBA0E..0x005EBA47
//   - VTABLE(this+0x00 ObjectModule)         = 0x00A6091C ([0]=0x005FC3BB dtor, [2]=0x005EBA4A name,
//                                                          [3]=0x005FC3D7 xfer, [4]=0x005EBA50 nameKey)
//   - VTABLE(this+0x10 BehaviorModule)       = 0x00A60834 ([3]=0x005EA43D getCreate -> this+0x18,
//                                                          [7]=0x004B7EA8 getDie    -> this+0x14)
//   - VTABLE(this+0x14 DieModuleInterface)   = 0x00A60828 ([0]=0x00650FDD onDie)
//   - VTABLE(this+0x18 CreateModuleInterface)= 0x00A60810 ([0]=0x0086BF70 onCreate nullsub,
//                                                          [2]=0x00650F7E onBuildComplete,
//                                                          [4]=0x0045439A shouldDoOnBuildComplete -> 1)
//   - ModuleData layout (SageXmlLayout_KW.inl 0x6045DA6Au, 192 bytes):
//       +0x08 DieMuxData (76 bytes), +0x54 ObjectStatus (ObjectStatusBitFlags, 24 bytes),
//       +0x6C ModelCondition (ModelConditionBitFlags, 84 bytes). Zero numeric growth/harvest fields.
//   - Field lookup (0x00623EF0..0x00623FE8, E2):
//       When fieldID == 0, searches radius = templateGeometry.boundingCircleRadius + 2.0f (0x00A116EC)
//       with PartitionFilterDisallowSelf + PartitionFilterAlive + KindOf(TIBERIUM_FIELD, bit 115)
//       using 2D bounding-sphere distance (FROM_BOUNDINGSPHERE_2D), requiring a TiberiumField behavior.
//   - Apply / Grow / Remove (0x00650F7E -> 0x00650EBA, 0x00650BF0 @ 0x00650D11, 0x00650FDD -> 0x00650F1C):
//       ORs ObjectStatus and ModelCondition into the target field's active crystal masks (non-refcounted),
//       applies them to every active crystal of that field and to the field object itself, applies them
//       to any new crystal spawned while active, and bit-clears them on onDie (note: retail 0x00650FDD
//       does NOT call DieMuxData::isDieApplicable).
//   - Logic switch: CSE_KW_TIB_FIELD_MOD_OLD=1 disables all runtime behavior (HEAD parity).
// -------------------------------------------------------------------------------------------------

#pragma once

#include "Common/DisabledTypes.h"
#include "Common/ModelState.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class CC3TiberiumFieldModBehaviorModuleData : public UpdateModuleData
{
public:
	DieMuxData m_dieMuxData;
	std::vector<AsciiString> m_ra3ExemptStatus;
	std::vector<AsciiString> m_ra3RequiredStatus;
	std::vector<AsciiString> m_objectStatus;
	ModelConditionFlags m_modelCondition;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3TiberiumFieldModBehavior : public UpdateModule, public CreateModuleInterface, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TiberiumFieldModBehavior, "CC3TiberiumFieldModBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3TiberiumFieldModBehavior, CC3TiberiumFieldModBehaviorModuleData )

public:
	CC3TiberiumFieldModBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_CREATE | MODULEINTERFACE_DIE; }

	// BehaviorModule
	virtual CreateModuleInterface *getCreate() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }

	// UpdateModuleInterface -- runs even when OCL spawns AlienTibHive with DisabledWhileBusy="true"
	// so OCL-summoned instances fire onBuildComplete() on their spawn frame (KW 0x0054BC78 -> 0x0060A568),
	// while built instances under construction / unpacking wait for RA3StructureUnpackUpdate::complete().
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

	// CreateModuleInterface (KW 0x00A60810)
	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return m_needToRunOnBuildComplete; }

	// DieModuleInterface (KW 0x00A60828)
	virtual void onDie( const DamageInfo *damageInfo ) override;

	/// Hook for CC3TiberiumFieldBehavior::spawn / CC3TiberiumField::spawn (KW 0x00650BF0 @ 0x00650D11..0x00650D2A):
	/// applies any active per-field ObjectStatus and ModelCondition masks to a newly grown crystal.
	static void onCrystalSpawned( const Object *fieldObj, Object *crystal );

	ObjectID getFieldID() const { return m_fieldID; }

private:
	static Bool isEnabled();
	Object *resolveTargetField( ObjectID explicitFieldID ) const;
	void applyFieldModifiers( Object *fieldObj );
	void removeFieldModifiers( Object *fieldObj );

	ObjectID m_fieldID;					///< KW this+0x1C: target TiberiumField ObjectID (INVALID_ID if none)
	Bool m_needToRunOnBuildComplete;	///< prevents duplicate execution across OCL spawn vs build/unpack
};
