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

	// whole steps: TRUE, it is done and Object's own is not run ------------------------------------
	virtual Bool capture(Player *oldOwner, Player *newOwner) = 0;
	virtual Bool defect(Team *newTeam, UnsignedInt detectionTime) = 0;
	virtual Bool die(DamageInfo *damageInfo) = 0;
	virtual Bool attemptDamage(DamageInfo *damageInfo) = 0;
	virtual Bool scoreTheKill(const Object *victim) = 0;
	virtual Bool isAbleToAttack(Bool &able) const = 0;
	virtual Bool disabledEdge(Bool becomingDisabled) = 0;
	virtual Bool changeTeam(Team *team, Bool restoring) = 0;		///< (another one than it has)
	virtual Bool disable(DisabledType type, UnsignedInt frame) = 0;
	virtual Bool enable(DisabledType type) = 0;		///< (one it has)
	virtual Bool lookAgain() = 0;		///< what it saw is taken back, and it looks from where it is now
	virtual Bool bound(Drawable *draw) = 0;
	virtual Bool entered(Object *container) = 0;
	virtual Bool left(Object *container) = 0;
	virtual Bool canCrush(const Object *other, Bool &can) const = 0;
	virtual Bool canBeSelected(Bool &can) const = 0;
	virtual Bool canBeSelectedWithOthers(Bool &can) const = 0;
	virtual Bool turretMovesNobody() const = 0;		///< who is in it stays as he is while a turret turns
	virtual Bool setSight(Real range) = 0;			///< how far it clears the shroud
	virtual Int getMostTriggerAreas() const = 0;		///< it can be in at once
	virtual Bool moved(const Coord3D &from, Real fromAngle) = 0;
	virtual Bool changeStatus(const ObjectStatusMaskType &which, Bool on) = 0;
	virtual Bool levelChanged(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback) = 0;
	virtual Bool constructionChanged() = 0;			///< its UNDER_CONSTRUCTION went on or off
	virtual Bool adjustPower(Bool incoming) = 0;		///< what it makes or uses of its player's power
	virtual Bool ignoresDisable(UnsignedInt frame) const = 0;	///< a disable till that frame does nothing
	virtual Bool lostPilot() = 0;
	/// another answers for it (a squad's speaker)
	virtual Bool attacksThroughOther(AbleToAttackType t, const Object *target, CommandSourceType commandSource, WeaponSlotType specificSlot, CanAttackResult &result) const = 0;

	// the object's making and end ------------------------------------------------------------------
	/// its own modules do what the engine's helpers do: none of those is made
	virtual Bool hasOwnHelpers() const = 0;
	/// it keeps its shots itself, and the frame looks at its weapons: no weapon status helper, no firing tracker
	virtual Bool hasOwnWeaponHelpers() const = 0;
	virtual void shotFired(const Weapon *weapon, ObjectID victim) = 0;
	virtual Int getShotsInRowAt(ObjectID victim) const = 0;
	virtual ObjectID getLastShotVictim() const = 0;
	virtual Bool seesWhileBuilt(Real &range) const = 0;	///< how far, while it is being built (range: once it is done)
	virtual void endSpecialConditionAt(UnsignedInt frame) = 0;
	virtual void startDefection(UnsignedInt frames, Bool show) = 0;
	virtual Bool isInactiveBody(const AsciiString &moduleName) const = 0;	///< a body that takes no damage
	virtual Bool skipsModule(const ModuleData *data) const = 0;
	virtual Bool replacesContain(const ContainModuleInterface *current, const ContainModuleInterface *made) const = 0;
	virtual Bool keepsAI(const AIUpdateInterface *current) const = 0;		///< its AI stays the object's when another AI module is made
	virtual Bool isPhysicsModule(const Module *made) const = 0;
	virtual Bool createExperienceTracker(const Player *controller) = 0;	///< TRUE: it has its own, the object none
	virtual void createdModule(BehaviorModule *module) = 0;						///< in place of the module's onObjectCreated
	virtual void createdModules() = 0;
	virtual void created() = 0;
	virtual void initStarted() = 0;
	virtual void initDone() = 0;
	virtual void removed() = 0;		///< it counts no longer among the living
	virtual void deadChanged() = 0;	///< effectively dead, or no more

	// owner and orders -----------------------------------------------------------------------------
	virtual void teamSet(const Team *oldTeam) = 0;
	virtual void teamChanged(Team *newTeam) = 0;	///< (from one to another, after onCapture)
	virtual void idleForNewOwner(AIUpdateInterface *ai) = 0;
	virtual Bool canMoveWhenDisabled() const = 0;
	virtual Bool seenThroughFog(Int playerIndex) const = 0;	///< that player sees it wherever it is
	virtual void applyMapStance(Dict *properties) = 0;
	virtual void applyMapRecruitable(Bool recruitable) = 0;
	virtual Bool applyMapUpgrade(const AsciiString &name) = 0;
	virtual void applyMapUpgrades(Dict *properties) = 0;

	// containers -----------------------------------------------------------------------------------
	virtual ContainModuleInterface *getContainFor(const Object *rider, Bool checkCapacity) const = 0;

	// upgrades, experience, powers -----------------------------------------------------------------
	virtual void statusChanged() = 0;
	virtual Bool updateUpgradeModules() = 0;
	virtual Bool refreshSubObjectUpgrades() = 0;
	virtual Bool hasWeaponForUpgrade(const AsciiString &upgradeName) const = 0;
	virtual Bool getVeterancyLevel(VeterancyLevel &level) const = 0;
	virtual Bool grantVeterancy(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback) = 0;
	virtual void veterancyGranted(VeterancyLevel newLevel) = 0;
	virtual Bool resetExperience() = 0;
	virtual Bool gainExperience(const Object *victim) = 0;	///< TRUE: its own tracker accepts experience: done with
	virtual void undoAutoHeal() = 0;
	virtual Bool isSquad() const = 0;					///< stands for its members
	virtual Bool isSquadMember() const = 0;
	virtual Bool pausePower(BehaviorModule *module, Bool pause) = 0;
	virtual Int getUpgradedEnergyBonus() const = 0;

	// crushing -------------------------------------------------------------------------------------
	virtual UnsignedByte getCrusherLevel(const Object *victim) const = 0;
	virtual UnsignedByte getCrushableLevel() const = 0;
	virtual void topple(const Coord3D *direction, Real speed, UnsignedInt options) = 0;

	// weapons --------------------------------------------------------------------------------------
	virtual Bool setFiringCondition() = 0;
	virtual Bool adjustModelConditionForWeaponStatus() = 0;
	virtual Object *redirectShot(Object *target) = 0;
	virtual Bool fireWeapon(Weapon *weapon, Object *target, Bool redirected, Bool noRange) = 0;
	virtual Bool fireWeapon(Weapon *weapon, const Coord3D *pos, Bool noRange) = 0;

	// damage and death -----------------------------------------------------------------------------
	virtual Bool takeDamage(DamageInfo *damageInfo) = 0;		///< TRUE: nothing left of it for the object
	virtual Bool holdsRadarEvent(const DamageInfo *damageInfo) const = 0;
	virtual void damaged(const DamageInfo *damageInfo) = 0;
	virtual void dying(const DamageInfo *damageInfo) = 0;
	virtual void diedModules(const DamageInfo *damageInfo) = 0;
	virtual void died(const DamageInfo *damageInfo) = 0;
	virtual void collided(const Object *other) const = 0;

	// disabling ------------------------------------------------------------------------------------
	virtual Bool subduedIsFreeze() const = 0;				///< DISABLED_SUBDUED holds a freeze: none of a subdual's sounds, tests
	virtual Bool pausesPowersLate() const = 0;			///< the powers paused at the disabling's end, HELD's too
	virtual void pausePowers() = 0;
	virtual void disabling(DisabledType type, UnsignedInt frame) = 0;
	virtual void disabledSet(DisabledType type, Bool was) = 0;
	virtual void disabledDone(DisabledType type) = 0;
	virtual void enabling(DisabledType type) = 0;
	virtual void enabled(DisabledType type) = 0;
	virtual Bool passDisabled(ContainModuleInterface *contain, DisabledType type, UnsignedInt frame, Bool on) = 0;
	virtual void getUntinted(DisabledMaskType &types) const = 0;	///< the disabled types that do not tint it
	virtual void tintDisabled(DisabledType type, Bool on) = 0;
	virtual Bool checkDisabledStatus(UnsignedInt now) = 0;				///< TRUE: done

	// place, sight, look ---------------------------------------------------------------------------
	virtual Real getSurfaceHeight(Real groundHeight) const = 0;
	virtual Real getRevealToAllRange(Real range) const = 0;
	virtual Bool revealsToAll() const = 0;					///< what it sees, everyone sees
	virtual void getHealthBoxTop(Coord3D &pos) const = 0;
	virtual void getHealthBoxSize(Real size, Real &height, Real &width) const = 0;
	virtual Bool getDisguise(const ThingTemplate *&as, Int &playerIndex) const = 0;	///< what it looks like; FALSE: itself
	/// whether it is hidden from the viewer; FALSE: as Generals has it
	virtual Bool getHidden(const Object *viewer, Bool &hidden) const = 0;

	// at their places in the object's own ----------------------------------------------------------
	virtual void crcUpgrades(Xfer *xfer) = 0;
	virtual Snapshot *getExperienceSnapshot() = 0;	///< nullptr: the object's own tracker
	virtual void xferUpgrades(Xfer *xfer) = 0;

protected:

	static DisabledMaskType &disabledMaskOf(Object *obj);
	static WeaponSetFlags &weaponSetFlagsOf(Object *obj);
	static std::vector<Byte> &lastWeaponConditionOf(Object *obj);

	static Creator s_creator;
};
