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

// FILE: RA3ObjectExtension.h //////////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 object has over a Zero Hour one: its state, its steps in Object's
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>
#include "GameLogic/Damage.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectExtension.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"

class SageAttributeModifierPool;
class RA3ExperienceTracker;
class RA3OreMinerBehavior;
class RA3QueueDockBehavior;
class RA3SpecialPowerModule;
class RA3SpecialPowerTemplate;
class RA3WeaponStatuses;

//-------------------------------------------------------------------------------------------------
/** Every object of a SAGE 2 game has one (and in Zero Hour those with a RA3GameObjectTemplate); an object without one that
	* is given such a state gets it then. The functions with an object answer for one without too */
//-------------------------------------------------------------------------------------------------
class RA3ObjectExtension : public ObjectExtension
{
public:

	/// (79D530) modules the object keeps as they are made: +916, +924. The module sets it and clears it
	RA3QueueDockBehavior *m_queueDock = nullptr;
	RA3OreMinerBehavior *m_oreMiner = nullptr;

	/// nullptr: it has none
	static RA3ObjectExtension *get(const Object *obj) { return obj ? static_cast<RA3ObjectExtension *>(obj->getExtension()) : nullptr; }
	static RA3ObjectExtension &make(Object *obj);

	// experience, upgrades, powers -----------------------------------------------------------------
	static RA3ExperienceTracker *experienceTracker(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_experienceTracker : nullptr; }
	static const RA3UpgradeMaskType &completedUpgrades(const Object *obj);	///< its own (OBJECT upgrades)
	static Bool hasUpgrade(const Object *obj, const RA3UpgradeTemplate *upgradeT);
	/// (Command & Conquer 3 49D80B, 60FDBD) the object upgrades another one has, added to its own
	static void giveUpgradesOf(Object *obj, const Object *from);
	static Bool affectedByUpgrade(const Object *obj, const RA3UpgradeTemplate *upgradeT);
	static void giveUpgrade(Object *obj, const RA3UpgradeTemplate *upgradeT);
	static void removeUpgrade(Object *obj, const RA3UpgradeTemplate *upgradeT);
	static Bool canProduceUpgrade(const Object *obj, const RA3UpgradeTemplate *upgradeT);
	static RA3SpecialPowerModule *specialPowerModule(const Object *obj, const RA3SpecialPowerTemplate *specialPowerTemplate);

	// weapons --------------------------------------------------------------------------------------
	static void clearWeaponFiringConditions(Object *obj);	///< no weapon's firing pose on the model (its attack has ended)
	/// (rules 4, E233 12-12, L7 FIELD_FIRESTATUS) the weapons' states as at this frame's start (the original's stealth test reads the
	/// weapon model conditions there, R49A-1): the slot's (0 Ready, 1 PreFire, 2 Fire, 3 CoolDown, 5 Reload; -1 not known: no drawable, or
	/// not the weapon model conditions' way); any not Ready (1 / 0; -1 not known)
	static Int weaponStateAtFrameStart(const Object *obj, Int slot);
	static Int weaponBusyAtFrameStart(const Object *obj);
	static Int weaponBusy(const Object *obj);		///< as they are now
	static void setWeaponSetFlag(Object *obj, WeaponSetType wst, Bool on);	///< a flag without a model condition, when it changes
	static void setWeaponSetFlags(Object *obj, const WeaponSetFlags &which, const WeaponSetFlags &on);	///< (R5.8) several of them at once
	static void refreshNativeWeaponSet(Object *obj);	///< re-evaluates native linear weapon slots when status/upgrade changes
	static Int crushKillDelayMs(const Object *obj, const Object *crusher);

	// thrown down ----------------------------------------------------------------------------------
	/// (Red Alert 3, R5.7): thrown down (a shockwave): it lies (STUNNED) until that frame, then gets up
	/// (STUNNED_STANDING_UP) until it may act again (DISABLED_PARALYZED ends); checkDisabledStatus. Saved.
	static void setStandUpFrame(Object *obj, UnsignedInt frame) { make(obj).m_standUpFrame = frame; }
	static UnsignedInt standUpFrame(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_standUpFrame : 0; }	///< 0: not thrown down
	/// (11-02) the frame a knock-down's paralysis ends (WeaponEffect's shock): kept when another source lets go
	static void setKnockdownUntil(Object *obj, UnsignedInt frame) { make(obj).m_knockdownUntil = frame; }
	static UnsignedInt knockdownUntil(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_knockdownUntil : 0; }
	/// (rules 4, E226 12-11, the third cycle's L2: KNOCKDOWN_NODISABLE; R49-10, r49_result_B-cont 9-1: 778D00 / 757840 / 757950 /
	/// 757A10 / 771420 call no 7AE860 / 745A50 / 7274C0, E2; they set the model conditions STUNNED_FLAILING / STUNNED / STUNNED_STANDING_UP
	/// only (+0xBC bits 4..6), lying trunc(+32 x 15), E1; t39b: a move given while it lies runs, E3 (E252 12-14, R51A-21: t39b, t22g-2's
	/// debris trace, has no knock-down in it: E0)) a Red Alert 3 game of rules 4 with
	/// CSE_RA3_KNOCKDOWN_NODISABLE_OLD not 1: a knock-down (WeaponEffect's shock) puts no disable; its look runs on its own frames
	/// (x->m_standUpFrame, x->m_knockdownUntil: checkDisabledStatus, asked by GameLogic's end of the frame: knockTicks)
	static Bool knockNoDisableOn();
	/// (E226 12-11) lying or getting up after a knock-down: with knockNoDisableOn its own frames, else DISABLED_PARALYZED (the HEAD's)
	static Bool knockLies(const Object *obj) { return knockNoDisableOn() ? knockdownUntil( obj ) != 0 : obj->isDisabledByType( DISABLED_PARALYZED ); }
	/// (E226 12-11) GameLogic's end of the frame asks checkDisabledStatus for it too: not disabled, its knock-down's look to run
	static Bool knockTicks(const Object *obj) { return knockdownUntil( obj ) != 0 && knockNoDisableOn(); }
	/// (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_NOFIRE: R51-05 = R51A-17, r51_result_A-cont 4-2 (a): 759DF0's third gate,
	/// 759E21-759E36, the shooter's MC 228 STUNNED_FLAILING / 229 STUNNED (+0xBC bits 4 / 5) -> 759E09 returns 0, the exit of "no target" and
	/// NO_ATTACK, E2, checked again by the analysis session) with knockNoDisableOn, CSE_RA3_KNOCK_NOFIRE_OLD not 1: no fire request while
	/// it is thrown or lies. So E226's "a knock-down fires as ever" was ours, off the original's
	static Bool knockNoFireOn();
	/// (E252, KNOCK_NOFIRE) thrown or lying: from the throw (ShockEffect) to its stand-up frame (x->m_standUpFrame set, MC 228 / 229 on;
	/// checkDisabledStatus clears it as STUNNED_STANDING_UP goes on); getting up (230) holds nothing. Asked by the fire requests: RA3FsmTable.cpp
	/// weaponSetFireNow, TurretAI.cpp (AIM, the busy 10), fireIndependentWeapons
	static Bool knockHoldsFire(const Object *obj);
	/// (rules 4, E252 12-14, the fourth cycle's no. 2 KNOCK_AI_FREEZE: R51-05 = R51A-18, r51_result_A-cont 4-2 (b): 7A9870-7A99A0,
	/// called at 7DA106, E2) with knockNoDisableOn, CSE_RA3_KNOCK_AI_FREEZE_OLD not 1: knocked down (its mark, the physics' +0xE0: lying
	/// and getting up) its AI's machine is not updated (AIUpdateInterface::update). So E226's "its AI runs once it is down" was ours
	static Bool knockAiFreezeOn();
	/// (E252, KNOCK_AI_FREEZE) knocked down, its machine held: from the throw to the knock-down's end (x->m_knockdownUntil; in the air
	/// AIUpdateInterface's ra3InFlightNow holds it as before)
	static Bool knockFreezesAi(const Object *obj) { return knockdownUntil( obj ) != 0 && knockAiFreezeOn(); }
	/// (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8 / r28 8.5) a Red Alert 3 game of rules 4 with
	/// CSE_RA3_FREEZE_TYPE_OLD not 1: the freeze's disable (RA3SecondaryDamageTracker, kept in the SUBDUED slot, which nothing else of Red
	/// Alert 3 sets) read as the original's type 1 USER_PARALYZED (ours PARALYZED) where ours tells them apart
	static Bool freezeTypeOn();
	/// The engine's slot of Red Alert 3's disabled type 1, USER_PARALYZED: SUBDUED, as Red Alert 3 deals no subdual damage; its type 4, PARALYZED,
	/// has PARALYZED. CSE_RA3_PARALYZED_SPLIT_OLD=1, and any other game: PARALYZED for both
	static DisabledType userParalyzed();
	static Bool isUserParalyzed(const Object *obj);	///< (+620 bit 1) either slot when they are not apart
	static void showLowPower(Object *obj, Bool low);	///< (841E40, 7C2E80, 7CE3C0) the model condition 381 UNDERPOWERED on or off
	static Bool showsLowPower(const Object *obj);
	static Bool preFireBegins(const Object *obj);	///< PREFIRE_LOOK (727740) one of its weapons begins to aim: what it looks like. TRUE: that weapon is to be shown anew
	// price, place, sight --------------------------------------------------------------------------
	/// (rules 4, Phase 1B-1 PURCHASE_PRICE: Object+0x430 / +1072, 7C1C90 / 7BA770 / 754B70 / 77CC40, E1 + E2)
	/// purchase price recorded at creation/production/spawn (0.0f by default; saved)
	/// (Command & Conquer 3, 5CC361) the index of the player it was made for; -1: none
	/// (+236) the unit that is capturing it
	static ObjectID captorOf(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_captor : INVALID_ID; }
	static void setCaptor(Object *obj, ObjectID who) { if (RA3ObjectExtension *x = get(obj)) x->m_captor = who; }
	static void takeUpgradesBack(Object *obj);	///< (7279C0) its own upgrades go, and what every upgrade gave it, unless for good
	static Int firstOwner(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_firstOwner : -1; }
	static void setPurchasePrice(Object *obj, Real price) { make(obj).m_purchasePrice = price; }
	static Real purchasePrice(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_purchasePrice : 0.0f; }
	static Bool purchasePriceOn();
	/// (rules 4, E178 12-06, SYS-2: Object_onFrame 78E560 -> Object_savePose 6E0030, E1) the original's pose history: each frame
	/// after segment 1 (RA3ShieldSphereUpdate::ra3FrameStart) the position saved the frame before becomes the last one (+0x21C, +0x235)
	/// and the position now is saved (+0x1E8's translation, the frame +0x218, +0x234). Not saved in a game (E0: the original's Object
	/// xfer not found; its constructor 7C1C90 clears them)
	static void savePose(Object *obj, UnsignedInt frame);
	static Bool poseHasSaved(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_poseHasSaved : FALSE; }
	static UnsignedInt poseStamp(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_poseStamp : 0; }
	/// (+0x1E8) the pose saved last: at this frame's start; none yet: where it is
	static const Coord3D &poseSaved(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x && x->m_poseHasSaved ? x->m_poseSaved : *obj->getPosition(); }
	/// 6DAB30's start of a projectile's step: the last one (+0x21C) when there is one, else where it is
	static const Coord3D &poseLast(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x && x->m_poseHasLast ? x->m_poseLast : *obj->getPosition(); }
	/// its speed a frame by the pose history. steppedNow: where it is less where it was at the frame's start. For PhysicsBehavior's getVelocity, which
	/// the original does not have; what asks 6FD340 there asks speedToNext
	static void poseVelocity(const Object *obj, Coord3D &v, Bool steppedNow);
	/// (+552, +566) where it will be after its next step, as what moved it in this frame reckons: a locomotor (777DC0, 78D510), a curve it was
	/// thrown along (7D64E0), a Bezier flight (7D8670). savePose takes it off
	static void setNextPlace(Object *obj, const Coord3D &next);
	/// 6FD340 (E1): its speed a frame: to that place; none known: by the pose history. FALSE, v as it was: CSE_RA3_POSE_NEXT_OLD=1
	static Bool speedToNext(const Object *obj, Coord3D &v);
	static Bool nextPlaceOn();
	/// (rules 4, E242 12-13, the third cycle's group 2 no. 14 L8 LOS_CACHE: R49-19 = R49B-15, 6DD370, tu27.c E1 + the callers'
	/// pushes E2; R50-36 = R50B-24, E2: not saved) the original's two view cells (+0x23C: {target id, frame, result} x 2; +0x254 the cell a
	/// new target takes), cleared at construction (7C1DF6) and written by 6DD370 alone (RA3FsmTable.cpp lineOfSightCached): never let go,
	/// one target a cell whatever the weapon. losCacheFind: TRUE = the target's cell, computed within maxAge (maxAge + its frame >= now:
	/// its result as it is); FALSE = the cell to compute it into (its own cell when it is there, else the one +0x254 names). Not saved,
	/// not in the CRC (as the original's: empty after a load)
	Bool losCacheFind( ObjectID id, UnsignedInt maxAge, UnsignedInt now, Int &cell ) const
	{
		for ( cell = 0; cell < 2; ++cell )
			if ( m_losCacheId[cell] == id )
				return maxAge + m_losCacheFrame[cell] >= now;
		cell = m_losCacheNext;
		return FALSE;
	}
	Bool losCacheClear( Int cell ) const { return m_losCacheClear[cell]; }
	/// (E242, LOS_CACHE) 6DD370's write: the cell's target, the frame now, the result; the next new target takes the other cell
	void losCacheStore( Int cell, ObjectID id, UnsignedInt now, Bool clear )
	{
		m_losCacheId[cell] = id;
		m_losCacheFrame[cell] = now;
		m_losCacheClear[cell] = clear;
		m_losCacheNext = 1 - cell;
	}
	/// (rules 4, E271 12-16, the fifth cycle's no. 7 DISABLE_EXPIRY: R52-37 = R52B-11, dxp52: 745E10, called by Object_onFrame
	/// 78E560 (78E5C8) at segment 1's end, before the frame's module updates, E2; t52a: a Guardian EMPed at 47958 till 48108, off in
	/// 48108, E3) a Red Alert 3 game of rules 4 with CSE_RA3_DISABLE_EXPIRY_OLD not 1: the disabled types whose frame has come go off
	/// before the frame's updates (GameLogic::update's pass: expireDisabled), not at the frame's end
	static Bool disableExpiryOn();
	/// (E271, DISABLE_EXPIRY) that pass, for this object: each disabled type with now >= its frame cleared (clearDisabled: 745A50). The
	/// knock-down's two frames (x->m_standUpFrame, x->m_knockdownUntil) are not looked at: they stay with the frame's end
	/// (checkDisabledStatus), as the PARALYZED a knock-down of the old way holds
	static void expireDisabled(Object *obj);
	/// (727980; Object+0x46C) the status NO_COLLISIONS on till that frame has passed; expireNoCollisions (78E560, before each frame's updates)
	/// takes it off. Saved
	static void setNoCollisionsUntil(Object *obj, UnsignedInt frame);
	static void expireNoCollisions(Object *obj, UnsignedInt now);
	// modifiers, statuses --------------------------------------------------------------------------
	static SageAttributeModifierPool *attributeModifierPool(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_attributeModifiers : nullptr; }	///< (SageAttributeModifierPool sets it)
	static void setAttributeModifierPool(Object *obj, SageAttributeModifierPool *pool);
	static RA3WeaponStatuses *weaponStatuses(const Object *obj) { const RA3ObjectExtension *x = get(obj); return x ? x->m_weaponStatuses : nullptr; }	///< (R5.9)
	static void setWeaponStatuses(Object *obj, RA3WeaponStatuses *ws);
	/// (a load) a status on without what else its going on does
	static void loadStatus(Object *obj, Int engineBit) { statusBitsOf(obj).set((ObjectStatusTypes)engineBit); }

	// Snapshot -------------------------------------------------------------------------------------
	virtual void crc(Xfer *xfer) override;
	virtual void xfer(Xfer *xfer) override;
	virtual void loadPostProcess() override {}

	// ObjectExtension: its life and the small steps (RA3ObjectLife.cpp) ------------------------------
	virtual void makeModules(const ThingTemplate *tt, Team *team) override;
	virtual void initialize() override;
	virtual void destroyed() override;
	virtual void unmake() override;
	virtual void contained(Object *container) override;
	virtual void uncontained(Object *container) override;
	virtual void joinTeam(Team *team) override;
	virtual Relationship relationshipTo(const Object *other, const Team *ownTeam, const Team *otherTeam) const override;
	virtual void setScriptFlag(ObjectScriptStatusBit flag, Bool on) override;
	virtual void killNow(DamageType type, DeathType death) override;
	/// (78E560, 78E360) the hits kept from its AI's update that are due: their numbers; the one with that number carried out; all of them
	static void dueHits(const Object *obj, UnsignedInt now, std::vector<UnsignedInt> &orders);
	static void deliverKeptHit(Object *obj, UnsignedInt order);
	static void deliverKeptHits(Object *obj, UnsignedInt now);
	/// a shock wave's push (778D00): the way, from where, and the nugget's numbers
	struct Shock
	{
		Coord3D way, from;
		Real amount = 0.0f, radius = 0.0f, taperOff = 0.0f, zMult = 1.0f;
		UnsignedInt frame = 0, order = 0;		///< as a kept hit's
	};
	/// (7ADC50 -> 79EA10) one that is UPDATING_AI is pushed as any hit is: two frames later. TRUE: it is kept. CSE_RA3_SHOCK_KEPT_OLD=1: at once
	static Bool keepsShock(Object *obj, const Shock &shock);
	void hitToDeath(DamageType type, DeathType death);
	/// (7AE230) without a pilot it is nobody's, for the time being; (7B78D0) it has one again
	static void nobodyDrives(Object *obj);
	static void drivenAgain(Object *obj);
	/// (78E560, 78E360) a kill kept from its AI's update: which of the things kept for it (ra3TakeOrder) when it is due, 0 not; carried out
	static UnsignedInt dueKill(const Object *obj, UnsignedInt now);
	static void deliverKeptKill(Object *obj, UnsignedInt now);
	/// (status 75 UPDATING_AI, 7D9F10) as long as its AI is being updated
	class AIUpdateScope
	{
	public:
		explicit AIUpdateScope(Object *obj) : m_of(get(obj)) { if (m_of) m_of->m_aiUpdating = TRUE; }
		~AIUpdateScope() { if (m_of) m_of->m_aiUpdating = FALSE; }
	private:
		AIUpdateScope(const AIUpdateScope &) = delete;
		AIUpdateScope &operator=(const AIUpdateScope &) = delete;
		RA3ObjectExtension *m_of;
	};
	virtual void heal(Real amount, const Object *source) override;
	virtual void changeLayer(PathfindLayerEnum layer) override;
	virtual Bool changeHeight(Real height) override;
	/// (after a load) its shapes are made's: RA3GeometryInfo::relink
	void relinkShapes(const GeometryInfo &made);
	virtual RadarPriorityType radarPriority() const override;
	virtual Bool isMobile() const override;
	virtual void setDead(Bool dead) override;
	/// Resurrects an isEffectivelyDead() husk (KeepObjectDie / InitiateRepairDie / RepairUpdate)
	/// back into an active, targetable, firing unit at initialHealthPercent (or 1 HP if <= 0).
	static void resurrectHusk(Object *obj, Int initialHealthPercent);
	virtual void pauseAllPowers(Bool pause) override;
	virtual void collide(Object *other, const Coord3D *at, const Coord3D *normal) override;
	virtual Real heightAboveSurface() const override;
	virtual void noteTriggerAreas() override;
	/// (7D8FA0, 7BD650: +1104) the areas for scripts that was is in, and when it came into them, are now's
	static void takeTriggerAreas( const Object *was, Object *now );
	virtual void fireInHand(Object *target, const Coord3D *at, Bool noRange) override;
	virtual void applyMapProperties(Dict *properties) override;
	virtual Bool getHealthBox(Real &height, Real &width) const override;
	virtual void crcOfObject(Xfer *xfer) override;
	void takeModule(BehaviorModule *module);
	void giveUpBuilding();
	Bool leaveTeam();
	void outOfGame();
	void moodOfTeam(Team *team);

	// ObjectExtension: the whole steps (RA3ObjectRules.cpp) ----------------------------------------
	virtual void capture(Player *oldOwner, Player *newOwner) override;
	virtual void defect(Team *newTeam, UnsignedInt detectionTime) override;
	virtual void die(DamageInfo *damageInfo) override;
	virtual void attemptDamage(DamageInfo *damageInfo) override;
	static void hitPart(Object *part, DamageInfo *damageInfo);	///< (7D3170) a share of a bridge's hit
	virtual void scoreTheKill(const Object *victim) override;
	virtual Bool isAbleToAttack(Bool &able) const override;
	virtual void disabledEdge(Bool becomingDisabled) override;
	Bool constructionChanged();
	// (RA3ObjectSteps.cpp)
	virtual Bool changeTeam(Team *team, Bool restoring) override;
	virtual void disable(DisabledType type, UnsignedInt frame) override;
	virtual void enable(DisabledType type) override;
	void runDieModules(const DamageInfo *damageInfo);
	void diedInside();
	virtual void lookAgain() override;
	virtual Bool bound(Drawable *draw) override;
	Bool takesShroud() const;		///< 6FC830: the shroud counts for it
	Bool isLooking() const;
	Real howFar() const;
	PlayerMaskType whoSees() const;
	void look();
	void showToOthers();
	Bool entered(Object *container);
	Bool left(Object *container);
	virtual Bool canCrush(const Object *other, Bool &can) const override;
	/// 8EF5B0: the mouse meets it: as it was told last, else SELECTABLE, TARGETABLE or WALK_ON_TOP_OF_WALL. It may still not be selected (6FC4C0)
	static Bool canBeClicked( const Object *obj );
	virtual Bool canBeSelected(Bool &can) const override;
	virtual Bool canBeSelectedWithOthers(Bool &can) const override;
	virtual Bool turretMovesNobody() const override;
	virtual Bool setSight(Real range) override;
	void captured(Player *oldOwner, Player *newOwner);
	/// (7C5990) only a building an engineer takes counts as captured. CSE_RA3_CAPTURE_COUNT_OLD=1: whatever comes to a new owner, but by a script
	static Bool engineersCaptureCounts();
	/// (713950, 7CFBB0, 786C80) in the air: the status, which its locomotor gives it. 1.12 has no height for it, nor Zero Hour's three frames
	/// of a fall. CSE_RA3_AIRBORNE_STATUS_OLD=1: Zero Hour's
	static Bool isAirborne(const Object *obj);
	/// (745450) how far the longest of its weapons reaches, -1 without one
	static Real longestReach(const Object *obj);
	Object *whoScores() const;
	void scoreOnce(const Object *victim);
	Bool mayAttack() const;
	/// the frame's end (993420): those whose eyes are at another height, or see further or less far, look again
	static void lookFromNewHeights(Object *first);
	Int getMostTriggerAreas() const;
	virtual void moved(const Coord3D &from, Real fromAngle) override;
	virtual void changeStatus(const ObjectStatusMaskType &which, Bool on) override;
	virtual Bool levelChanged(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback) override;
	virtual Bool adjustPower(Bool incoming) override;
	Bool ignoresDisable(UnsignedInt frame) const;
	Bool lostPilot();
	void deadChanged();
	static void unpackingChanged(Object *obj);	///< (775270) it began or ended to unpack: its power anew
	/// (7AEDB0, 777350) one without a pilot gets a new one: what the last had learned is gone. CSE_RA3_UNMANNED_XP_OLD=1: gone with him
	static void newPilot(Object *obj);
	/// Red Alert 3 and Uprising, the behaviour's switch (its value) not 1
	static Bool isNew(const char *old);
	/// (4D7200 leaves an update's frame 0 and 4EE040 makes that the frame it is in, E2) an update whose constructor sets no frame of its own looks for the first time
	/// in the frame it is made in, in its place at the end of its phase. CSE_RA3_FIRST_WAKE_OLD=1: in the next
	static Bool looksWhenMade();
	/// (7AEDB0) it defects; evenInside: one in a container too; along: those in it go with it, even out of a container that turns them out;
	/// turnsOut FALSE: such a container leaves them where and whose they are
	static void defectWith(Object *obj, Team *team, UnsignedInt detectionTime, Bool evenInside, Bool along, Bool turnsOut = TRUE);
	/// (7C7190, 7B6960) how long one that is captured, or docks at what is, passes for nobody's. CSE_RA3_DEFECT_TIME_OLD=1: not
	static UnsignedInt capturedTime();
	/// (78DBB0) a change of owner gives no order by itself. CSE_RA3_CAPTURE_ORDER_OLD=1: it stops
	static Bool keepsItsOrders();
	Bool hasOwnHelpers() const;
	Bool hasOwnWeaponHelpers() const;
	virtual void shotFired(const Weapon *weapon, ObjectID victim) override;
	virtual Int getShotsInRowAt(ObjectID victim) const override { return victim == m_shotVictim ? m_shotsInRow : 0; }
	virtual ObjectID getLastShotVictim() const override { return m_shotVictim; }
	virtual Bool seesWhileBuilt(Real &range) const override;
	/// the frame's end: the model conditions of every object's weapons (CSE_RA3_WEAPON_HELPERS_OLD=1: the helpers' own updates)
	static void lookAtWeapons(Object *first);						///< those whose weapon set does not do it itself
	static void lookAtWeaponsOf(Object *obj);
	/// (RA3WeaponSetUpdate) TRUE for the object's first one: it runs the weapons
	static Bool claimWeapons(Object *obj);
	/// its weapons are run by a RA3WeaponSetUpdate of its own (claimWeapons)
	static Bool weaponsAreClaimed(const Object *obj);
	/// (7B7CA0) what is attached to one that changes hands defects too. CSE_RA3_ATTACH_DEFECT_OLD=1: only its team changes
	static void followTeam(Object *attached, Team *team);
	virtual void endSpecialConditionAt(UnsignedInt frame) override;
	virtual void startDefection(UnsignedInt frames, Bool show) override;
	virtual Bool attacksThroughOther(AbleToAttackType t, const Object *target, CommandSourceType commandSource, WeaponSlotType specificSlot, CanAttackResult &result) const override;
	virtual Bool isInactiveBody(const AsciiString &moduleName) const override;
	Bool revealsToAll() const;
	/// (717F70) its player is in his red alert, which shows all he has to the others
	Bool redAlertShares() const;

	// ObjectExtension: the parts of a step ---------------------------------------------------------
	Bool skipsModule(const ModuleData *data) const;
	Bool replacesContain(const ContainModuleInterface *current, const ContainModuleInterface *made) const;
	Bool keepsAI(const AIUpdateInterface *current) const;
	Bool isPhysicsModule(const Module *made) const;
	Bool createExperienceTracker(const Player *controller);
	void createdModule(BehaviorModule *module);
	void createdModules();
	void created();
	void initStarted();
	void initDone();
	void removed();
	void askUpgradesAgain(const Team *oldTeam);
	void teamSet(const Team *oldTeam);
	void teamChanged(Team *newTeam);
	void idleForNewOwner(AIUpdateInterface *ai);
	Bool canMoveWhenDisabled() const;
	virtual Bool seenThroughFog(Int playerIndex) const override;
	void applyMapStance(Dict *properties);
	void applyMapRecruitable(Bool recruitable);
	Bool applyMapUpgrade(const AsciiString &name);
	void applyMapUpgrades(Dict *properties);
	virtual ContainModuleInterface *getContainFor(const Object *rider, Bool checkCapacity) const override;
	void statusChanged();
	virtual void updateUpgradeModules() override;
	virtual void refreshSubObjectUpgrades() override;
	virtual Bool hasWeaponForUpgrade(const AsciiString &upgradeName) const override;
	virtual Bool getVeterancyLevel(VeterancyLevel &level) const override;
	virtual Bool grantVeterancy(VeterancyLevel oldLevel, VeterancyLevel newLevel, Bool provideFeedback) override;
	virtual void veterancyGranted(VeterancyLevel newLevel) override;
	virtual Bool resetExperience() override;
	Bool gainExperience(const Object *victim);
	virtual void undoAutoHeal() override;
	virtual Bool isSquad() const override;
	virtual Bool isSquadMember() const override;
	Bool pausePower(BehaviorModule *module, Bool pause);
	Int getUpgradedEnergyBonus() const;
	virtual UnsignedByte getCrusherLevel(const Object *victim) const override;
	virtual UnsignedByte getCrushableLevel() const override;
	virtual void topple(const Coord3D *direction, Real speed, UnsignedInt options) override;
	virtual Bool setFiringCondition() override;
	virtual Bool adjustModelConditionForWeaponStatus() override;
	Object *redirectShot(Object *target);
	Bool fireWeapon(Weapon *weapon, Object *target, Bool redirected, Bool noRange);
	Bool fireWeapon(Weapon *weapon, const Coord3D *pos, Bool noRange);
	Bool takeDamage(DamageInfo *damageInfo);
	Bool hitBody(DamageInfo *damageInfo);			///< (7D2310) FALSE: what leeches or protects it took the hit whole
	static Bool deadAskNothing();
	Bool holdsRadarEvent(const DamageInfo *damageInfo) const;
	void damaged(const DamageInfo *damageInfo);
	void dying(const DamageInfo *damageInfo);
	void diedModules(const DamageInfo *damageInfo);
	void died(const DamageInfo *damageInfo);
	void collided(const Object *other) const;
	Bool subduedIsFreeze() const;
	Bool pausesPowersLate() const;
	void pausePowers();
	void disabling(DisabledType type, UnsignedInt frame);
	void disabledSet(DisabledType type, Bool was);
	void disabledDone(DisabledType type);
	void enabling(DisabledType type);
	void enabled(DisabledType type);
	Bool passDisabled(ContainModuleInterface *contain, DisabledType type, UnsignedInt frame, Bool on);
	void getUntinted(DisabledMaskType &types) const;
	void tintDisabled(DisabledType type, Bool on);
	virtual Bool checkDisabledStatus(UnsignedInt now) override;
	Real getSurfaceHeight(Real groundHeight) const;
	Real getRevealToAllRange(Real range) const;
	virtual void getHealthBoxTop(Coord3D &pos) const override;
	void getHealthBoxSize(Real size, Real &height, Real &width) const;
	virtual Bool getDisguise(const ThingTemplate *&as, Int &playerIndex) const override;
	virtual Bool getHidden(const Object *viewer, Bool &hidden) const override;
	void crcUpgrades(Xfer *xfer);
	Snapshot *getExperienceSnapshot();		///< nullptr: the object's own tracker
	void xferUpgrades(Xfer *xfer);
	// (RA3ObjectSave.cpp)
	virtual void xferObject(Xfer *xfer, Int version) override;
	void xferAreas(Xfer *xfer);
	void xferModules(Xfer *xfer);
	virtual ~RA3ObjectExtension();

private:

	RA3ObjectExtension(Object *obj);
	static ObjectExtension *createFor(Object *obj, const ThingTemplate *tt, Bool always);
	void powerMayChange() { deadChanged(); }	///< a disabled type came or went: the same question
	void countPower(Bool joined);			///< (7191D0) its power is its player's, or no more: once each
	Bool heldBackAsZeroHour(Bool freeze) const;	///< tests of isAbleToAttack that are Zero Hour's
	void defectTo(Team *newTeam, UnsignedInt detectionTime, Bool evenInside, Bool along, Bool turnsOut = TRUE);
	void soundOfPower(DisabledType type, Bool on) const;	///< a building or a vehicle goes dead or comes back
	void tellSlaves(DisabledType type, UnsignedInt frame, Bool on);	///< whom it carries, those that are its weapons
	static Bool ownRules();		///< a SAGE 2 game: its objects' steps are these, not Zero Hour's
	void keepWeaponStateBefore();	///< (E233) keep it, on this frame's first change
	void showWeaponStates(Drawable *draw);	///< MC_BY_WEAPON (713310)
	void noteWeaponState(Int slot);	///< (E233) m_weaponState[slot] = the object's last weapon condition (after a state entered)
	static const Bool s_registered;

	Object *m_object;
	RA3ExperienceTracker *m_experienceTracker = nullptr;	///< of Red Alert 3 / Uprising; none: Zero Hour's
	RA3UpgradeMaskType m_upgradesCompleted;
	SageAttributeModifierPool *m_attributeModifiers = nullptr;
	RA3WeaponStatuses *m_weaponStatuses = nullptr;
	UnsignedInt m_standUpFrame = 0;				///< setStandUpFrame
	UnsignedInt m_knockdownUntil = 0;			///< setKnockdownUntil
	ObjectID m_captor = INVALID_ID;			///< (+236) whose capture it is; not saved: the capture says it again
	Int m_firstOwner = -1;							///< (Command & Conquer 3, 6584CC) the index of the player it was made for
	UnsignedInt m_noCollisionsUntil = 0;		///< setNoCollisionsUntil (0: none)
	Bool m_weaponsClaimed = FALSE;				///< (claimWeapons)
	Int m_shotsInRow = 0;								///< at the same one (or at the ground)
	ObjectID m_shotVictim = INVALID_ID;
	Bool m_scored = FALSE;							///< (Object+0x4D4) its loss has been counted
	Bool m_lowPowerShown = FALSE;				///< (Object+0xCC bit 29) showLowPower
	Bool m_lookLate = FALSE;							///< (its shroud proxy linked, 990F10) it looks again at the frame's end. Not saved: a load looks again
	Bool m_inNoTeam = FALSE;							///< (outOfGame) nobody's: it has the neutral player's default team but is not in its list
	/// (+256 of the object, 7482F0) a hit on it that waits: by whose weapon, its number among the things kept, and when; it is due after that frame
	struct KeptHit
	{
		DamageInfo hit;
		const WeaponTemplate *weapon = nullptr;
		const WeaponTemplate *fired = nullptr;	///< (RA3DamageWeaponScope::firedOf) not saved: it waits a frame at most
		UnsignedInt frame = 0, order = 0;
	};
	std::vector<KeptHit> m_keptHits;
	std::vector<Shock> m_keptShocks;		///< among them
	Bool keepsHit(const DamageInfo *damageInfo);
	void xferKeptHits(Xfer *xfer);
	Bool m_aiUpdating = FALSE;							///< (AIUpdateScope) not saved: no save is made meanwhile
	Bool m_killKept = FALSE;							///< (killNow) it is killed as a frame after m_keptFrame starts, by these
	UnsignedInt m_keptFrame = 0;
	UnsignedInt m_keptOrder = 0;						///< ra3TakeOrder
	Int m_keptDamageType = 0;
	Int m_keptDeathType = 0;
	Bool m_powerCounted = FALSE;					///< (Object+0x471, 0x20) countPower. Not saved: a load has the objects join their players again, which counts them
	Real m_purchasePrice = 0.0f;					///< (Phase 1B-1 PURCHASE_PRICE) Object+0x430 (+1072)
	Coord3D m_poseSaved = { 0.0f, 0.0f, 0.0f };	///< (E178 12-06, SYS-2) savePose: the position saved (+0x1E8)
	Coord3D m_poseLast = { 0.0f, 0.0f, 0.0f };	///< (E178, SYS-2) the one saved before it (+0x21C)
	UnsignedInt m_poseStamp = 0;					///< (E178, SYS-2) the frame of the last save (+0x218)
	Bool m_poseHasSaved = FALSE;					///< (E178, SYS-2) +0x234
	Bool m_poseHasLast = FALSE;						///< (E178, SYS-2) +0x235
	Bool m_poseHasNext = FALSE;						///< +566. Not saved, as the poses: gone at the next frame's start
	Coord3D m_poseNext = { 0.0f, 0.0f, 0.0f };	///< +552
	ObjectID m_losCacheId[2] = { INVALID_ID, INVALID_ID };	///< (E242 12-13, L8 LOS_CACHE) 6DD370's cells: the target (+0x23C)
	UnsignedInt m_losCacheFrame[2] = { 0, 0 };	///< (E242, LOS_CACHE) the frame each was computed in (+0x240 / +0x24C)
	Bool m_losCacheClear[2] = { FALSE, FALSE };	///< (E242, LOS_CACHE) its result (+0x244 / +0x250)
	Int m_losCacheNext = 0;								///< (E242, LOS_CACHE) the cell a new target takes (+0x254; not saved)
	Byte m_weaponState[RA3_WEAPONSLOT_COUNT];	///< (rules 4, E233 12-12, L7 FIELD_FIRESTATUS) each slot's state as its machine entered it (as the last weapon condition, but an attack's end does not clear it; not saved)
	Byte m_weaponStateBefore[RA3_WEAPONSLOT_COUNT];	///< (E233) m_weaponState before this frame's first change (not saved: read in that frame only)
	UnsignedInt m_weaponStateBeforeFrame = 0xFFFFFFFF;	///< (E233) the frame it was kept in (0xFFFFFFFF: none)
	UnsignedInt m_creationFrame = 0;					///< (CC3 +0x430 / RA3 +0x4C8) TheGameLogic->getFrame() when created

public:
	static UnsignedInt creationFrame(const Object *obj)
	{
		const RA3ObjectExtension *x = get(obj);
		return x != nullptr ? x->m_creationFrame : 0;
	}
	/// (538C50) its owner is told that it is under attack: the announcer and the radar
	static void warnOfAttack(Object *victim, const DamageInfo *damageInfo);

private:
	void sayHurt(const DamageInfo *damageInfo) const;		///< (538C50) the announcer
	void sayHurtOld(const DamageInfo *damageInfo);
	ContainModuleInterface *getContainForOld(const Object *rider, Bool checkCapacity) const;
	void applyMapUpgradesOld(Dict *properties);
	Bool warnsOnRadar(const DamageInfo *damageInfo) const;		///< (538C50) under attack
	Bool isHeardOf(const DamageInfo *damageInfo) const;			///< (78E2F0) the hit it has just had is announced
};
