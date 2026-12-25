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

// FILE: RA3DrawableExtension.h ////////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 drawable has over a Zero Hour one: its look, its steps in Drawable's
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>
#include "GameClient/DrawableExtension.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"

class RA3AIUpdateInterface;
class SageFXList;
class RA3Locomotor;
namespace Sage { struct Asset; }

//-------------------------------------------------------------------------------------------------
/** Every drawable of a SAGE 2 game has one (and in Zero Hour an imported object's); a drawable without one that is given
	* such a state gets it then. The functions with a drawable answer for one without too. The client's only (0 CRC), not saved */
//-------------------------------------------------------------------------------------------------
class RA3DrawableExtension : public DrawableExtension
{
public:

	/// nullptr: it has none
	static RA3DrawableExtension *get(const Drawable *draw) { return draw ? static_cast<RA3DrawableExtension *>(draw->getExtension()) : nullptr; }
	static RA3DrawableExtension &make(Drawable *draw) { return *static_cast<RA3DrawableExtension *>(attach(draw)); }

	// model conditions, animation ------------------------------------------------------------------
	/// OpenCNC (1.1): the conditions and those only the drawing (the SAGE games' model states and sound loops) uses,
	/// worked out from the object now: turning, speeding up or slowing down, backing up, selected, attacking, aiming at
	/// something in the air, firing or pre-attacking / firing or reloading. Never for the logic (selection is this
	/// player's own).
	static ModelConditionFlags getDrawConditions(const Drawable *draw);
	/// SpecialPower SetModelCondition: until that logic frame
	static void setTimedModelCondition(Drawable *draw, ModelConditionFlagType mc, UnsignedInt untilFrame);
	/// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 ANIM_PAUSE: R51-78 = 51E010, called by W3DScriptedModelDraw each frame at
	/// 90EDAE with its AnimationsRequirePower, E2) whether its Red Alert 3 draw modules' animations go on: not while its object is disabled
	/// by EMP, USER_PARALYZED (STAND-IN: ours is PARALYZED, the original's PARALYZED (4) and USER_PARALYZED (1) in one type: one more kind
	/// stops it, r48 SHD-18) or UNMANNED, nor (requirePower) UNDERPOWERED; HELD, FREEFALL do not stop it. STAND-INs: the object's +0x470 bit 1
	/// (with power) and status 107 USER_POWERED_DOWN not taken (their meaning E0). TRUE: a game not of rules 4, GGC_RA3_ANIM_PAUSE_OLD=1, or
	/// no object
	static Bool mayAnimate(const Drawable *draw, Bool requirePower);

	// weapons and bones ----------------------------------------------------------------------------
	/// Drawable::handleWeaponFireFX with SAGE 2 effects for the draw modules that play them
	static Bool handleWeaponFireFX(Drawable *draw, WeaponSlotType wslot, Int specificBarrelToUse, const FXList *fxl, Real weaponSpeed,
		Real recoilAmount, Real recoilAngle, const Coord3D *victimPos, Real damageRadius, const SageFXList *ra3Fxl);
	/// (Red Alert 3, 2026-10-29) the barrel the slot's last shot came from (0 before any): the tracers and beams start there
	/// (WeaponFireFXBone BONE_MUZZLE_: BONE_MUZZLE_01, 02 in turn)
	static Int lastFiredBarrel(const Drawable *draw, WeaponSlotType wslot);
	/// (Red Alert 3, 2026-10-29) while a special ability fires its weapon (RA3SpecialAbilityUpdate), the game's weapon slot whose
	/// bones it fires from (WeaponFireSpecialAbilityUpdate's WeaponSlotID, WeaponSlotType: the carrier's EMP missile from slot 2's
	/// RunwayTakeOff, not the drones' slot 1) and the object firing: { slot ID, WeaponSlotType, object ID }; slot ID -1: none (the
	/// weapon in the engine slot says, RA3ModelDraw::ra3Weapon)
	static Int *firingSlot() { static Int slot[3] = {-1, 0, 0}; return slot; }
	/// (rules 4, E154 12-05, DRW-9; 703200 / 6E1E20, E1) the bones <prefix>01, 02... of the draw module at that place of the
	/// GameObject's Draws (-1: the first), in its default states (all-zero conditions): a building's debris pieces
	static Int defaultBonePositions(const Drawable *draw, Int drawIndex, const char *boneNamePrefix, Coord3D *positions, Matrix3D *transforms, Int maxBones);
	/// (rules 4, E148 12-04, DRW-2) WeaponBoneDrawInterface::getLaunchTurretPivot of the first module that answers (not -1)
	/// for the conditions now; -1: none
	static Int launchTurretPivot(const Drawable *draw, WeaponSlotType wslot, Coord3D *turretPos);
	/// (Phase 1B-3, GGC_RA3_ATTACH_PARITY_1B3_OLD: 51AEB0, E1 + E2) kick suspension pitch/roll angular rate
	static void applyBounce(Drawable *draw, Real bounceAmount, Real bounceAngle);
	static Real centerSmoothAngleForTest(Real dot);

	// look -----------------------------------------------------------------------------------------
	/// see-through this much until that logic frame (TimedOpacityUpdate: the Shinobi's smoke bomb); 1: not
	static void setTimedOpacity(Drawable *draw, Real opacity, UnsignedInt untilFrame);
	static Real timedOpacity(const Drawable *draw);
	/// (E243 12-13, V1 CREATE_FX) its object's onCreate effects: 0 not looked at yet (its first update plays them), 1 none
	/// played (none, or not rules 4, or GGC_RA3_CREATE_FX_OLD=1, or a loaded drawable), 2 played
	static Int createFXState(const Drawable *draw);
	/// (rules 4, E260 12-14, RIFT_SHADER: R51-87) the ShaderOverride it is drawn with while out of time in the Chronal Rift (7CAA70's
	/// 539060; RA3ChronoUpdate sets it, its return clears it); nullptr: none
	static void setRiftShader(Drawable *draw, const Sage::Asset *shader);
	static const Sage::Asset *riftShader(const Drawable *draw);
	/// (0x0077C770 ReplaceDrawModuleBehavior) the template whose draws it takes in a store
	static void setStoreReplacementTemplate(Drawable *draw, const AsciiString &name);
	static const AsciiString &storeReplacementTemplate(const Drawable *draw);
	/// (0x006DCAE0 / 0x0052E280) TintObjectsNugget's tint envelope
	static void playCustomTint(Drawable *draw, const RGBColor *multColor, Real preSec, Real postSec, Real sustainSec, Real frequency = 0.0f, Real amplitude = 0.0f);
	static void keepTint(Drawable *draw, const RGBColor &multColor, UnsignedInt attackFrames);
	static void clearCustomTint(Drawable *draw);
	/// VoiceSelectUnderFireTimeout: not before that frame
	static UnsignedInt nextVoiceSelectUnderFireFrame(const Drawable *draw);
	static void setNextVoiceSelectUnderFireFrame(Drawable *draw, UnsignedInt frame);
	/// OpenCNC (rules 4, E260 12-14, HEAL_ICON: R51-35 = 527900, E2) whether the heal / repair icon is drawn over it for the local player:
	/// not a STRUCTURE, not NO_HEAL_ICON, not dead; the local player's own or an ally's (8498C0 == 2; with no local player: any); less than
	/// its full health; its last healing (STAND-IN: ActiveBody's healing timestamp for the body's +0x20, whose writers are E0) at most
	/// round(HealingIconDisplayTime x 15) frames ago. FALSE: a game not of rules 4 or GGC_RA3_HEAL_ICON_OLD=1
	static Bool healIconWanted(const Drawable *draw);

	// the draw modules' own (set by RA3ModelDraw; null: none) --------------------------------------
	/// (R6.5) shows or hides a part of a drawable's model (Drawable::showSubObject: the SubObjectsUpgrade)
	typedef void (*SubObjectShower)(Drawable *draw, const AsciiString &name, Bool show);
	static SubObjectShower s_subObjectShower;
	/// (E153 12-05, LUA-3; a test's aid) a part shown (1) or hidden (0) for good by name (RA3ModelDraw's permanent table:
	/// ObjectHideSubObjectPermanently, SubObjectsUpgrade), -1 never set
	typedef Int (*SubObjectQuery)(const Drawable *draw, const AsciiString &name);
	static SubObjectQuery s_subObjectQuery;
	/// (Phase 6, GGC_RA3_DRAW_PARITY_P6_OLD: 703200 / 71BFD0 / 7A0810 / 6E1E80, E1) shows or hides a sub-object
	/// (FillerMesh, isBone=FALSE) or bone pivot (<BonePrefix><NN>, isBone=TRUE) on draw module drawIndex (0: first)
	typedef void (*DestructionVisual)(Drawable *draw, Int drawIndex, const char *name, Bool isBone, Bool show);
	static DestructionVisual s_destructionVisual;
	typedef Int (*DestructionBoneQuery)(const Drawable *draw, Int drawIndex, const char *boneName);
	static DestructionBoneQuery s_destructionBoneQuery;
	typedef Bool (*DynamicsQuery)(const char *gameObjectName, Int drawIndex, Int *outDrawPrio, Int *outLodPrio, Int *outBoneContactTag, Int *outUpdateContactTag, Int *outUpdateDrawPrio);
	static DynamicsQuery s_dynamicsQuery;

	virtual ~RA3DrawableExtension() override;

	// DrawableExtension ----------------------------------------------------------------------------
	virtual Real getScaleFactor(const ThingTemplate *tt) override;
	virtual void loading() override;
	virtual void updating() override;
	virtual void stopSounds() override;
	virtual void conditionsChanged() override;
	virtual void showSubObject(const AsciiString &name, Bool show) override;
	virtual Real getOpacity() const override { return m_timedOpacityUntil ? timedOpacity(m_drawable) : 1.0f; }
	virtual void getFriendlyOpacity(Real &opacity) const override;
	virtual const RGBColor &getDisabledTint(const RGBColor &tint) const override;
	virtual Bool playTint() override;
	virtual void tintUnchanged() override;
	virtual void updateColorTint(TintEnvelope &envelope) override;
	virtual Real getFlashRate() const override;
	virtual Bool calcPhysicsXform(PhysicsXformInfo &info, Bool &calculated) override;
	virtual Bool posesWhileHeld() const override;
	virtual Bool skipsBounce(Real maxSpeed) const override;
	virtual void weaponFired(WeaponSlotType wslot, Int specificBarrelToUse) override;
	virtual void adjustOverheadPosition(const Object *obj, Coord3D &pos) const override;
	virtual void adjustHealthRegion(const Object *obj, const ICoord2D &center, Real width, Real height, IRegion2D &region) const override;
	virtual Bool drawHealing(const IRegion2D *healthBarRegion) override;
	virtual Bool drawHealthBar(const IRegion2D *healthBarRegion, Bool &show) override;
	virtual void adjustHealthBarOutline(Color &color) const override;
	virtual Bool hidesConstructPercent() const override;

private:

	explicit RA3DrawableExtension(Drawable *draw) : m_drawable(draw) {}
	static DrawableExtension *createFor(Drawable *draw, const ThingTemplate *tt, Bool always);
	static void kick(Drawable *draw, Real amount, Real angle);	///< the suspension's, from that way (absolute)

	Bool hasTintStatus() const;		///< a tint before the custom one is on
	Bool hasActiveTint() const;
	void updateMoveLoop();

	const RA3Locomotor *getLocomotor() const;
	static Bool bodyPoseOn();		///< Red Alert 3's poses; GGC_RA3_BODY_POSE_OLD=1: as before
	void trackPosition();				///< (5296B0) its object's places of the last three logic frames
	DrawableLocoInfo *bodyInfo();
	void calcBodyPose(const RA3Locomotor *locomotor, PhysicsXformInfo &info);																		///< 532CA0
	void poseOnSuspension(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info);		///< 526BD0: FOUR_WHEELS, TREADS
	void poseInAir(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info);					///< 51E800: HOVER, HOVER_TANK, WINGS
	void poseOnWaves(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info);				///< 5262D0: SHIP
	void bounce(const RA3Locomotor *locomotor, DrawableLocoInfo *body, Real speed, Real topSpeed) const;		///< 5269C0
	void sway(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info);							///< 51A220
	void moveWheels(const RA3Locomotor *locomotor, DrawableLocoInfo *body, Real pitchHeight, Real rollHeight) const;

	// as before them (RA3DrawableExtensionOld.inl): Command & Conquer 3's, Kane's Wrath's and GGC_RA3_BODY_POSE_OLD=1's
	void calcPhysicsXformHoverOrWingsOld(const RA3Locomotor *locomotor, PhysicsXformInfo &info);
	void calcPhysicsXformTreadsOld(const RA3Locomotor *locomotor, PhysicsXformInfo &info);
	void calcPhysicsXformWheelsOld(const RA3Locomotor *locomotor, PhysicsXformInfo &info);
	Real moverAccel(const RA3AIUpdateInterface *ai);		///< its RA3Mover's forward acceleration this logic frame
	void addCorrections(const RA3Locomotor *locomotor, PhysicsXformInfo &info);	///< rudder, elevator, aileron

	static const Bool s_registered;

	Drawable *m_drawable;

	Real m_timedOpacity = 1.0f;
	UnsignedInt m_timedOpacityUntil = 0;					///< until this logic frame; 0: not
	ModelConditionFlagType m_timedModelCondition = MODELCONDITION_INVALID;
	UnsignedInt m_timedModelConditionUntil = 0;		///< until this logic frame; 0: not
	Int m_createFXState = 0;
	const Sage::Asset *m_riftShader = nullptr;
	AsciiString m_storeReplacementTemplate;

	Bool m_customTintActive = FALSE;
	Real m_customTintFreq = 0.0f;
	Real m_customTintAmp = 0.0f;
	Real m_customTintPhase = 0.0f;
	RGBColor m_customTintBaseDelta = {0.0f, 0.0f, 0.0f};

	UnsignedInt m_nextVoiceSelectUnderFireFrame = 0;
	Int m_moveLoopState = 0;											///< 0=none, 1=normal, 2=damaged move loop
	std::vector<AudioHandle> m_moveLoops;

	Int m_lastFiredBarrel[RA3_WEAPONSLOT_COUNT] = {};

	Real m_rollModulator = 0.0f;									///< (+52) the ailerons' swing
	Coord3D m_bankPos[3] = {};										///< (+196, +208, +220) its object's places of the last three logic frames
	UnsignedInt m_bankFrame = 0;									///< the logic frame of the last of them
	Int m_bankCount = 0;													///< how many there are (0..3)
	Real m_bankTarget = 0.0f;											///< (+12 of the body's record) the roll the bend of its way asks for
	UnsignedInt m_bankTargetFrame = 0;						///< (+912) the logic frame that is from
	Bool m_bodyInfoMade = FALSE;									///< its swings have their starts
	Real m_prevMoverSpeed = 0.0f;									///< previous logic frame's RA3Mover speed
	Real m_moverAccel = 0.0f;											///< current logic frame's RA3Mover forward accel
	UnsignedInt m_prevMoverFrame = ~0u;						///< logic frame of m_prevMoverSpeed
};
