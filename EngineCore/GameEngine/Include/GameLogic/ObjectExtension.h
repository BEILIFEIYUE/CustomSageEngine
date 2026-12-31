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

// FILE: ObjectExtension.h /////////////////////////////////////////////////////////////////////////
// Desc:   what a later engine adds to an Object: its own state and its own steps in the object's
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>
#include "Common/ModelState.h"
#include "Common/Snapshot.h"
#include "Common/GameType.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/Damage.h"
#include "Common/DisabledTypes.h"
#include "GameLogic/WeaponSetFlags.h"

enum AbleToAttackType CPP_11(: Int);
enum CanAttackResult CPP_11(: Int);
enum CommandSourceType CPP_11(: Int);
enum WeaponSlotType CPP_11(: Int);

class AIUpdateInterface;
class AudioEventRTS;
class BehaviorModule;
class ContainModuleInterface;
class Dict;
class DamageInfo;
class Module;
class ModuleData;
class Object;
class Player;
class Team;
class ThingTemplate;
class UpgradeTemplate;
class Weapon;

//-------------------------------------------------------------------------------------------------
/** Zero Hour's objects have none (Object::getExtension nullptr): every step below is then Object's own alone.
	* A step answers FALSE / nullptr when Object goes on as it is */
//-------------------------------------------------------------------------------------------------
class ObjectExtension : public Snapshot
{
public:

	/// makes an object's when it has one; always: whatever the object (a saved one's)
	typedef ObjectExtension *(*Creator)(Object *obj, const ThingTemplate *tt, Bool always);
	static ObjectExtension *create(Object *obj, const ThingTemplate *tt, Bool always = FALSE) { return s_creator ? s_creator(obj, tt, always) : nullptr; }
	static void setCreator(Creator creator) { s_creator = creator; }
	/// the object's, made now when it has none
	static ObjectExtension *attach(Object *obj);

	virtual ~ObjectExtension() {}

	// Object's own are not run when there is an extension -------------------------------------------
	virtual void makeModules(const ThingTemplate *tt, Team *team) = 0;	///< the rest of the constructor: its fields are set
	virtual void initialize() = 0;
	virtual void destroyed() = 0;
	virtual void unmake() = 0;			///< the start of the destructor; the extension itself goes then
	virtual void contained(Object *container) = 0;
	virtual void uncontained(Object *container) = 0;
	virtual void joinTeam(Team *team) = 0;
	virtual Relationship relationshipTo(const Object *other, const Team *ownTeam, const Team *otherTeam) const = 0;
	virtual void setScriptFlag(ObjectScriptStatusBit flag, Bool on) = 0;
	virtual void killNow(DamageType type, DeathType death) = 0;
	virtual void heal(Real amount, const Object *source) = 0;
	virtual void changeLayer(PathfindLayerEnum layer) = 0;
	virtual Bool changeHeight(Real height) = 0;		///< of its geometry; FALSE: Object's own way
	virtual RadarPriorityType radarPriority() const = 0;
	virtual Bool isMobile() const = 0;
	virtual void setDead(Bool dead) = 0;
	virtual void pauseAllPowers(Bool pause) = 0;
	virtual void collide(Object *other, const Coord3D *at, const Coord3D *normal) = 0;
	virtual Real heightAboveSurface() const = 0;
	virtual void noteTriggerAreas() = 0;
	virtual void fireInHand(Object *target, const Coord3D *at, Bool noRange) = 0;		///< at a target, or at a place

	// whole steps: TRUE, it is done and Object's own is not run ------------------------------------
	virtual void capture(Player *oldOwner, Player *newOwner) = 0;
	virtual void defect(Team *newTeam, UnsignedInt detectionTime) = 0;
	virtual void die(DamageInfo *damageInfo) = 0;
	virtual void attemptDamage(DamageInfo *damageInfo) = 0;
	virtual void scoreTheKill(const Object *victim) = 0;
	virtual Bool isAbleToAttack(Bool &able) const = 0;
	virtual void disabledEdge(Bool becomingDisabled) = 0;
	virtual Bool changeTeam(Team *team, Bool restoring) = 0;		///< (another one than it has)
	virtual void disable(DisabledType type, UnsignedInt frame) = 0;
	virtual void enable(DisabledType type) = 0;		///< (one it has)
	virtual void lookAgain() = 0;		///< what it saw is taken back, and it looks from where it is now
	virtual Bool bound(Drawable *draw) = 0;
	virtual Bool canCrush(const Object *other, Bool &can) const = 0;
	virtual Bool canBeSelected(Bool &can) const = 0;
	virtual Bool canBeSelectedWithOthers(Bool &can) const = 0;
	virtual Bool turretMovesNobody() const = 0;		///< who is in it stays as he is while a turret turns
	virtual Bool setSight(Real range) = 0;			///< how far it clears the shroud
	virtual void moved(const Coord3D &from, Real fromAngle) = 0;
	virtual void changeStatus(const ObjectStatusMaskType &which, Bool on) = 0;
	virtual Bool levelChanged(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback) = 0;
	virtual Bool adjustPower(Bool incoming) = 0;		///< what it makes or uses of its player's power
	/// another answers for it (a squad's speaker)
	virtual Bool attacksThroughOther(AbleToAttackType t, const Object *target, CommandSourceType commandSource, WeaponSlotType specificSlot, CanAttackResult &result) const = 0;

	// the object's making and end ------------------------------------------------------------------
	virtual void shotFired(const Weapon *weapon, ObjectID victim) = 0;
	virtual Int getShotsInRowAt(ObjectID victim) const = 0;
	virtual ObjectID getLastShotVictim() const = 0;
	virtual Bool seesWhileBuilt(Real &range) const = 0;	///< how far, while it is being built (range: once it is done)
	virtual void endSpecialConditionAt(UnsignedInt frame) = 0;
	virtual void startDefection(UnsignedInt frames, Bool show) = 0;
	virtual Bool isInactiveBody(const AsciiString &moduleName) const = 0;	///< a body that takes no damage

	// owner and orders -----------------------------------------------------------------------------
	virtual Bool seenThroughFog(Int playerIndex) const = 0;	///< that player sees it wherever it is
	virtual void applyMapProperties(Dict *properties) = 0;	///< what the map says of it

	// containers -----------------------------------------------------------------------------------
	virtual ContainModuleInterface *getContainFor(const Object *rider, Bool checkCapacity) const = 0;

	// upgrades, experience, powers -----------------------------------------------------------------
	virtual void updateUpgradeModules() = 0;
	virtual void refreshSubObjectUpgrades() = 0;
	virtual Bool hasWeaponForUpgrade(const AsciiString &upgradeName) const = 0;
	virtual Bool getVeterancyLevel(VeterancyLevel &level) const = 0;
	virtual Bool grantVeterancy(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback) = 0;
	virtual void veterancyGranted(VeterancyLevel newLevel) = 0;
	virtual Bool resetExperience() = 0;
	virtual void undoAutoHeal() = 0;
	virtual Bool isSquad() const = 0;					///< stands for its members
	virtual Bool isSquadMember() const = 0;

	// crushing -------------------------------------------------------------------------------------
	virtual UnsignedByte getCrusherLevel(const Object *victim) const = 0;
	virtual UnsignedByte getCrushableLevel() const = 0;
	virtual void topple(const Coord3D *direction, Real speed, UnsignedInt options) = 0;

	// weapons --------------------------------------------------------------------------------------
	virtual Bool setFiringCondition() = 0;
	virtual Bool adjustModelConditionForWeaponStatus() = 0;

	// disabling ------------------------------------------------------------------------------------
	virtual Bool checkDisabledStatus(UnsignedInt now) = 0;				///< TRUE: done

	// place, sight, look ---------------------------------------------------------------------------
	virtual void getHealthBoxTop(Coord3D &pos) const = 0;
	virtual Bool getHealthBox(Real &height, Real &width) const = 0;	///< FALSE: none
	virtual Bool getDisguise(const ThingTemplate *&as, Int &playerIndex) const = 0;	///< what it looks like; FALSE: itself
	/// whether it is hidden from the viewer; FALSE: as Generals has it
	virtual Bool getHidden(const Object *viewer, Bool &hidden) const = 0;

	// at their places in the object's own ----------------------------------------------------------
	virtual void crcOfObject(Xfer *xfer) = 0;
	virtual void xferObject(Xfer *xfer, Int version) = 0;		///< all of it but the version

protected:

	static DisabledMaskType &disabledMaskOf(Object *obj);
	static WeaponSetFlags &weaponSetFlagsOf(Object *obj);
	static ObjectStatusMaskType &statusBitsOf(Object *obj);
	static std::vector<Byte> &lastWeaponConditionOf(Object *obj);

	static Creator s_creator;
};
