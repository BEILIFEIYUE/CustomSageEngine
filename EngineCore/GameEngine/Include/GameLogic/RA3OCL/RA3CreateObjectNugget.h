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
// RA3CreateObjectNugget.h -- Standalone 1:1 CreateObjectNugget for Red Alert 3
// & Uprising (AssetTypeObjectCreationList.xsd, TypeId=0xC01AF78E,
// exec=0x007C0650 / EP1 0x007E0D40).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/INI.h"
#include "GameLogic/RA3OCL/RA3OCNugget.h"

#include <vector>

class Matrix3D;
class SageFXList;
namespace Sage { struct BinaryOCLCreateObjectNugget; }

//-------------------------------------------------------------------------------------------------
enum RA3DebrisDisposition
{
	RA3_DISP_LIKE_EXISTING     = 0x00000001,
	RA3_DISP_ON_GROUND_ALIGNED = 0x00000002,
	RA3_DISP_SEND_IT_FLYING    = 0x00000004,
	RA3_DISP_SEND_IT_UP        = 0x00000008,
	RA3_DISP_SEND_IT_OUT       = 0x00000010,
	RA3_DISP_RANDOM_FORCE      = 0x00000020,
	RA3_DISP_FLOATING          = 0x00000040,
	RA3_DISP_INHERIT_VELOCITY  = 0x00000080,
	RA3_DISP_WHIRLING          = 0x00000100,
	RA3_DISP_BUILDING_CHUNKS   = 0x00000200
};

enum RA3OclAngleMode
{
	RA3_OCL_ANGLE_UNSET    = 0,
	RA3_OCL_ANGLE_ABSOLUTE = 1,
	RA3_OCL_ANGLE_RELATIVE = 2,
	RA3_OCL_ANGLE_NONE     = 3
};

//-------------------------------------------------------------------------------------------------
class RA3CreateObjectNugget : public RA3OCNugget
{
public:
	RA3CreateObjectNugget();
	/// (7CFC7F - 7CFD5D, E2) a part of a bridge: what is made at it shoots at it
	static Bool isShotAt( const Object *target );
	virtual ~RA3CreateObjectNugget() override = default;

	virtual Int orderKind() const override { return RA3_OCNUGGET_CREATE_OBJECT; }

	virtual Object *create(const Object *primary, const Object *secondary, UnsignedInt lifetimeFrames = 0) const override;
	virtual Object *create(const Object *primaryObj, const Coord3D *primary, const Coord3D *secondary, Real angle, UnsignedInt lifetimeFrames = 0) const override;

	virtual void collectLaterObjects(std::vector<AsciiString> &out) const override;

	static void parse(INI *ini, void *instance, void *store, const void *userData);
	void bindFromSageBinary(const Sage::BinaryOCLCreateObjectNugget &cn);

private:
	Bool upgradesAllow(const Object *sourceObj) const;
	void sendCreated(Object *obj, const Coord3D &from, const Coord3D &to) const;
	/// (610779) how far from the place the one of that number is, and which way; FALSE: no angle or no distance
	Bool aroundOffset(Int number, Coord3D &offset, Real &angle) const;
	void giveOrders(const std::vector<Object *> &made, const Object *primaryObj, const Coord3D &from, const Coord3D &target) const;
	void configureCreatedObject(Object *obj, const Coord3D *pos, const Matrix3D *mtx, Real orientation, const Object *sourceObj, UnsignedInt lifetimeFrames) const;
	Object *reallyCreate(const Coord3D *pos, const Matrix3D *mtx, Real orientation, const Object *sourceObj, UnsignedInt lifetimeFrames, std::vector<Object *> *madeOut = nullptr) const;
	static void parseObjectNames(INI *ini, void *instance, void *store, const void *userData);
	static void parseFrictionPerSec(INI *ini, void *instance, void *store, const void *userData);

	std::vector<AsciiString> m_names;
	AsciiString m_putInContainer;
	AsciiString m_particleSysName;
	Int m_count = 1;
	Real m_extraBounciness = 0.0f;
	Real m_extraFriction = 0.0f;
	Coord3D m_offset;
	Int m_disposition = RA3_DISP_ON_GROUND_ALIGNED;
	Real m_dispositionIntensity = 0.0f;
	Real m_spinRate = -1.0f;
	Real m_yawRate = -1.0f;
	Real m_rollRate = -1.0f;
	Real m_pitchRate = -1.0f;
	Real m_minMag = 0.0f;
	Real m_maxMag = 0.0f;
	Real m_minPitch = 0.0f;
	Real m_maxPitch = 0.0f;
	UnsignedInt m_minFrames = 0;
	UnsignedInt m_maxFrames = 0;
	UnsignedInt m_invulnerableTime = 0;
	Real m_minHealth = 1.0f;
	Real m_maxHealth = 1.0f;
	UnsignedInt m_fadeFrames = 0;
	AsciiString m_fadeSoundName;
	Real m_minDistanceAFormation = 0.0f;
	Real m_minDistanceBFormation = 0.0f;
	Real m_maxDistanceFormation = 0.0f;
	Int m_objectCount = 0;

	Bool m_strafeMove = FALSE;
	/// (Command & Conquer 3 1.9: 610779, 627ECA, 6461F6) SPAWN_AROUND: each DispositionIntensity from the place, DispositionAngle
	/// on from the one before, facing out; MOVE_TARGET_USES_DISPOSITION_OFFSET: sent as far beside the target too;
	/// MOVE_USES_EVACUATE_AND_EXIT: puts down what it carries there and goes
	Bool m_spawnAround = FALSE;
	Bool m_moveTargetUsesDisposition = FALSE;
	Bool m_evacuateAndExit = FALSE;
	Real m_fallSpeed = 0.0f;
	Bool m_useWaterSurface = FALSE;
	Bool m_issueMove = FALSE;
	Bool m_ordersR4Only = FALSE;
	Bool m_createAtTarget = FALSE;
	Bool m_moveToGround = FALSE;
	Bool m_orientToMoveDest = FALSE;
	UnsignedInt m_startBusyFrames = 0;
	Bool m_disabledWhileBusy = FALSE;
	AsciiString m_tempCondition;
	UnsignedInt m_tempConditionFrames = 0;
	Bool m_copyUpgrades = FALSE;
	AsciiString m_statusFromParent;
	Bool m_orientToPrimary = FALSE;
	Real m_orientOffset = 0.0f;
	Bool m_offsetLocal = FALSE;
	Int m_angleMode = RA3_OCL_ANGLE_UNSET;
	Real m_dispositionAngle = 0.0f;
	Real m_ra3DispositionIntensity = 0.0f;
	Bool m_ra3PreserveLayer = FALSE;
	Bool m_noProducer = FALSE;
	Real m_minForceYaw = 0.0f;
	Real m_maxForceYaw = 0.0f;
	const SageFXList *m_createFX = nullptr;
	Bool m_moveTargetUsesOffset = FALSE;
	Bool m_moveEvacuate = FALSE;
	AsciiString m_fireSpecialPower;
	Bool m_reflectToSource = FALSE;
	Bool m_orientToSecondary = FALSE;
	Bool m_inheritScriptingName = FALSE;
	Bool m_doNotTreatAsStructure = FALSE;
	Bool m_creatorsHealthAsBase = FALSE;
	Bool m_creatorsHealthPercent = FALSE;
	Bool m_doNotCopyScale = FALSE;
	std::vector<AsciiString> m_startingConditions;
	AsciiString m_destinationPlayer;
	AsciiString m_waypointSpawn;
	UnsignedInt m_justBuiltFrames = 0;
	Int m_veterancyLevel = 0;
	Bool m_useUpgradedLocomotor = FALSE;
	Real m_velocityScale = 1.0f;
	Real m_minHordeDensity = 1.0f;
	Real m_maxHordeDensity = 1.0f;
	Bool m_clampToGround = FALSE;
	std::vector<AsciiString> m_requiredUpgrades;
	std::vector<AsciiString> m_forbiddenUpgrades;

	AudioEventRTS m_bounceSound;
	Bool m_requiresLivePlayer = FALSE;
	Bool m_scaleTiberiumField = FALSE;	///< Command & Conquer 3's SCALE_TIBERIUM_FIELD
	Bool m_containInsideSourceObject = FALSE;
	Bool m_preserveLayer = TRUE;
	Bool m_okToChangeModelColor = FALSE;
	Bool m_orientInForceDirection = FALSE;
	Bool m_spreadFormation = FALSE;
	Bool m_fadeIn = FALSE;
	Bool m_fadeOut = FALSE;
	Bool m_ignorePrimaryObstacle = FALSE;
	Bool m_inheritsVeterancy = FALSE;
	Bool m_diesOnBadLand = FALSE;
	Bool m_skipIfSignificantlyAirborne = FALSE;
};
