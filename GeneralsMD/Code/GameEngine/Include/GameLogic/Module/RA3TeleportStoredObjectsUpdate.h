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

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class SageFXList;
class RA3SpecialPowerTemplate;
class RA3StoreObjectsSpecialPower;
class RA3TeleportStoredObjectsSpecialPower;

/// (R6.8 (3)) Red Alert 3's TelefragType
enum RA3ChronoTelefrag
{
	RA3_TELEFRAG_NONE,
	RA3_TELEFRAG_HEALTH_SUBTRACTION,
	RA3_TELEFRAG_INSTANT_DEATH_TELEPORTER_ONLY,
	RA3_TELEFRAG_SWAP,
};

//-------------------------------------------------------------------------------------------------
// RA3TeleportStoredObjectsUpdate -- 1:1 module for TeleportStoredObjectsUpdate.xsd
//-------------------------------------------------------------------------------------------------
class RA3TeleportStoredObjectsUpdateModuleData : public UpdateModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	Real m_ra3InitialDelay = -1.0f;
	Real m_ra3DelayTime = 0.0f;
	Real m_ra3FadeInTime = 0.0f;
	Real m_ra3FadeScale = 0.0f;
	Bool m_ra3GetObjectsAtStore = FALSE;
	Int m_telefrag = 0;               ///< RA3ChronoTelefrag
	WeaponObjectFilter m_instaKill;
	WeaponObjectFilter m_collidesWith;
	AsciiString m_ra3RiftShader;
	const SageFXList *m_ra3TriggerFX = nullptr;
	const SageFXList *m_ra3TargetFX = nullptr;

	RA3TeleportStoredObjectsUpdateModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TeleportStoredObjectsUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TeleportStoredObjectsUpdate, "RA3TeleportStoredObjectsUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TeleportStoredObjectsUpdate, RA3TeleportStoredObjectsUpdateModuleData )

public:
	RA3TeleportStoredObjectsUpdate( Thing *thing, const ModuleData *moduleData );

	static RA3TeleportStoredObjectsUpdate *findForPower( const Object *obj, const RA3SpecialPowerTemplate *sp );
	static RA3TeleportStoredObjectsUpdate *findByLink( const Object *obj, Int link );

	const RA3TeleportStoredObjectsUpdateModuleData *data() const { return getRA3TeleportStoredObjectsUpdateModuleData(); }
	Bool ra3HasTeleportData() const { return data()->m_ra3InitialDelay >= 0.0f; }

	void startRift(const std::vector<ObjectID> &ids, UnsignedInt delay, UnsignedInt duration, Int link);
	void startSwap(ObjectID a, ObjectID b, UnsignedInt delay, Int link);
	void startMove(ObjectID a, const Coord3D &to, UnsignedInt delay, Int link);
	void ra3StartTeleport(const Coord3D &a, const Coord3D &b, Int link, Bool fromStoreModule);
	void ra3WakeNow();

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	enum Kind { RIFT_LEAVE, RIFT_RETURN, SWAP, MOVE, RA3_TELEPORT };
	struct Job
	{
		Int kind = RIFT_LEAVE;
		UnsignedInt frame = 0;
		UnsignedInt duration = 0;
		std::vector<ObjectID> ids;
		std::vector<Bool> wasIndestructible;
		Coord3D to;
		Int link = 0;
		Bool fromStoreModule = FALSE;
		Coord3D from;
		Int stage = 0;
		ObjectID partner = INVALID_ID;
	};
	static void setOutOfTime(Object *o, Bool on);
	void arrived(const std::vector<ObjectID> &ids, Bool sent);
	std::vector<ObjectID> standingAt(const Coord3D &place, Real radius) const;
	void landOn(const std::vector<ObjectID> &arrivals, const std::vector<ObjectID> &there);
	Bool ra3FirstWake(Job &j, UnsignedInt now);
	void ra3SecondWake(Job &j);
	void ra3ComeBack(Job &j, RA3StoreObjectsSpecialPower *store, UnsignedInt frames);
	void ra3CrushedByGround(Object *o) const;
	static Bool arrivesInTurn();
	static void ra3Vanish(Job &j, Object *o);
	static void ra3Appear(Object *o, const Coord3D &to, UnsignedInt frames, Bool wasIndestructible);
	RA3StoreObjectsSpecialPower *linkedStoreForUpdate() const;
	RA3TeleportStoredObjectsSpecialPower *linkedTeleportForUpdate() const;

	Bool m_ra3InUpdate = FALSE;
	std::vector<Job> m_jobs;
};
