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
#include "Common/Dict.h"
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
	/// CustomSageEngine (1.1): the conditions and those only the drawing (the SAGE games' model states and sound loops) uses,
	/// worked out from the object now: turning, speeding up or slowing down, backing up, selected, attacking, aiming at
	/// something in the air, firing or pre-attacking / firing or reloading. Never for the logic (selection is this
	/// player's own).
	static ModelConditionFlags getDrawConditions(const Drawable *draw);
	/// SpecialPower SetModelCondition: until that logic frame
	static void setTimedModelCondition(Drawable *draw, ModelConditionFlagType mc, UnsignedInt untilFrame);
	/// CustomSageEngine (rules 4, E260 12-14, the fourth cycle's no. 10 ANIM_PAUSE: R51-78 = 51E010, called by W3DScriptedModelDraw each frame at
	/// 90EDAE with its AnimationsRequirePower, E2) whether its Red Alert 3 draw modules' animations go on: not while its object is disabled
	/// by EMP, USER_PARALYZED (its status 145) or UNMANNED, or switched off (107 USER_POWERED_DOWN), nor (requirePower) UNDERPOWERED or unpowered
	/// by a script; HELD, FREEFALL and PARALYZED do not stop it. TRUE: a game not of rules 4, CSE_RA3_ANIM_PAUSE_OLD=1, or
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
	/// (Phase 1B-3, CSE_RA3_ATTACH_PARITY_1B3_OLD: 51AEB0, E1 + E2) kick suspension pitch/roll angular rate
	static void applyBounce(Drawable *draw, Real bounceAmount, Real bounceAngle);
	static Real centerSmoothAngleForTest(Real dot);

	// look -----------------------------------------------------------------------------------------
	/// see-through this much until that logic frame (TimedOpacityUpdate: the Shinobi's smoke bomb); 1: not
	static void setTimedOpacity(Drawable *draw, Real opacity, UnsignedInt untilFrame);
	static Real timedOpacity(const Drawable *draw);
	/// (E243 12-13, V1 CREATE_FX) its object's onCreate effects: 0 not looked at yet (its first update plays them), 1 none
	/// played (none, or not rules 4, or CSE_RA3_CREATE_FX_OLD=1, or a loaded drawable), 2 played
	static Int createFXState(const Drawable *draw);
	/// (rules 4, E260 12-14, RIFT_SHADER: R51-87) the ShaderOverride it is drawn with while out of time in the Chronal Rift (7CAA70's
	/// 539060; RA3TeleportStoredObjectsUpdate sets it, its return clears it); nullptr: none
	static void setRiftShader(Drawable *draw, const Sage::Asset *shader);
	static const Sage::Asset *riftShader(const Drawable *draw);
	/// (7DDB60) a lightning from one of its bones to another (SqueezeFlingUpdate's ParticleData): RA3ModelDraw makes it once and moves it
	struct BoneArc
	{
		AsciiString from, to, system;
	};
	static void setBoneArcs(Drawable *draw, const std::vector<BoneArc> &arcs);
	static const std::vector<BoneArc> *boneArcs(const Drawable *draw);		///< nullptr: none
	/// (0x0077C770 ReplaceDrawModuleBehavior) the template whose draws it takes in a store
	static void setStoreReplacementTemplate(Drawable *draw, const AsciiString &name);
	static const AsciiString &storeReplacementTemplate(const Drawable *draw);
	/// (0x006DCAE0 / 0x0052E280) TintObjectsNugget's tint envelope
	static void playCustomTint(Drawable *draw, const RGBColor *multColor, Real preSec, Real postSec, Real sustainSec, Real frequency = 0.0f, Real amplitude = 0.0f);
	static void keepTint(Drawable *draw, const RGBColor &multColor, UnsignedInt attackFrames);
	static void clearCustomTint(Drawable *draw);
	/// what its colour is multiplied by (5261A0, 51FBC0: 1 1 1 with no tint). FALSE: CSE_RA3_TINT_LADDER_OLD=1 or not Red Alert 3
	static Bool tintOf(const Drawable *draw, Real out[3]);
	static Bool tintLadderOn();
	/// (521540, a TintDrawable effect's) toward that colour and back, in client frames
	static void askTint(Drawable *draw, const Real colour[3], UnsignedInt attack, UnsignedInt decay, UnsignedInt sustain, Real frequency, Real amplitude);
	/// (A94BA0, 52E0F0) what is being placed: refused in red, else as it is
	static void tintPlaced(Drawable *draw, Bool refused);

	/// (52E8E0) how its stealth looks to who sits here: the fade there and the wave are its own. FALSE: CSE_RA3_STEALTH_FADE_OLD=1
	static Bool stealthFadeOn();
	static void showStealth(Drawable *draw, StealthLookType look);

	/// (80D950) the sound of moving is the move's: from its start to its end. FALSE: CSE_RA3_MOVE_LOOP_OLD=1
	static Bool moveLoopOn();
	static void startMoveLoop(const Object *obj);
	static void stopMoveLoop(const Object *obj);
	/// VoiceSelectUnderFireTimeout: not before that frame
	static UnsignedInt nextVoiceSelectUnderFireFrame(const Drawable *draw);
	static void setNextVoiceSelectUnderFireFrame(Drawable *draw, UnsignedInt frame);
	/// CustomSageEngine (rules 4, E260 12-14, HEAL_ICON: R51-35 = 527900, E2) whether the heal / repair icon is drawn over it for the local player:
	/// not a STRUCTURE, not NO_HEAL_ICON, not dead; the local player's own or an ally's (8498C0 == 2; with no local player: any); less than
	/// its full health; its last healing (the body's +0x20, 764E20) at most
	/// round(HealingIconDisplayTime x 15) frames ago. FALSE: a game not of rules 4 or CSE_RA3_HEAL_ICON_OLD=1
	static Bool healIconWanted(const Drawable *draw);

	// the draw modules' own (set by RA3ModelDraw; null: none) --------------------------------------
	/// (R6.5) shows or hides a part of a drawable's model (Drawable::showSubObject: the SubObjectsUpgrade)
	typedef void (*SubObjectShower)(Drawable *draw, const AsciiString &name, Bool show);
	static SubObjectShower s_subObjectShower;
	/// (E153 12-05, LUA-3; a test's aid) a part shown (1) or hidden (0) for good by name (RA3ModelDraw's permanent table:
	/// ObjectHideSubObjectPermanently, SubObjectsUpgrade), -1 never set
	typedef Int (*SubObjectQuery)(const Drawable *draw, const AsciiString &name);
	static SubObjectQuery s_subObjectQuery;
	/// (Phase 6, CSE_RA3_DRAW_PARITY_P6_OLD: 703200 / 71BFD0 / 7A0810 / 6E1E80, E1) shows or hides a sub-object
	/// (FillerMesh, isBone=FALSE) or bone pivot (<BonePrefix><NN>, isBone=TRUE) on draw module drawIndex (0: first)
	typedef void (*DestructionVisual)(Drawable *draw, Int drawIndex, const char *name, Bool isBone, Bool show);
	static DestructionVisual s_destructionVisual;
	typedef Int (*DestructionBoneQuery)(const Drawable *draw, Int drawIndex, const char *boneName);
	static DestructionBoneQuery s_destructionBoneQuery;
	/// (777400, E1) the velocity (units a second) given to what is drawn as rigid pieces (DynamicsDraw): only the picture's
	typedef void (*DynamicsFling)(Drawable *draw, const Coord3D &velocity);
	static DynamicsFling s_dynamicsFling;
	typedef Bool (*DynamicsQuery)(const char *gameObjectName, Int drawIndex, Int *outDrawPrio, Int *outLodPrio, Int *outBoneContactTag, Int *outUpdateContactTag, Int *outUpdateDrawPrio);
	static DynamicsQuery s_dynamicsQuery;
	typedef void (*ConstructionCompleteHook)(Drawable *draw);
	static ConstructionCompleteHook s_constructionComplete;

	virtual ~RA3DrawableExtension() override;

	// DrawableExtension ----------------------------------------------------------------------------
	virtual Real getScaleFactor(const ThingTemplate *tt) override;
	/// (78EC20, 616390) how much larger the map wants it; 1: nothing said, or CSE_RA3_MAP_SCALE_OLD=1
	static Real mapScale(const Dict *properties);
	static Bool drawsAtItsScale();
	virtual void loading() override;
	virtual void updating() override;
	virtual void stopSounds() override;
	virtual void conditionsChanged() override;
	virtual void showSubObject(const AsciiString &name, Bool show) override;
	virtual Real getOpacity() const override { return m_timedOpacityUntil ? timedOpacity(m_drawable) : 1.0f; }
	virtual void getFriendlyOpacity(Real &opacity) const override;
	virtual const RGBColor &getDisabledTint(const RGBColor &tint) const override;
	virtual Bool stepTint() override;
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
	virtual Bool showsNothingOver() const override;
	virtual Bool hidesConstructPercent() const override;
	virtual Bool turnConditionsEnabled() const;

protected:

	explicit RA3DrawableExtension(Drawable *draw) : m_drawable(draw) {}
	Drawable *getDrawable() const { return m_drawable; }

private:

	static DrawableExtension *createFor(Drawable *draw, const ThingTemplate *tt, Bool always);
	static void kick(Drawable *draw, Real amount, Real angle);	///< the suspension's, from that way (absolute)

	Bool hasTintStatus() const;		///< a tint before the custom one is on
	Bool hasActiveTint() const;
	TintEnvelope &tintEnvelope();
	void playEnvelope(TintEnvelope &e, const Real colour[3], UnsignedInt attack, UnsignedInt decay, UnsignedInt sustain, Real frequency, Real amplitude);	///< 529450
	static void stepEnvelope(TintEnvelope &e);		///< 529500
	void chooseTint();								///< 52E280
	void stepStealth();								///< 532AC0
	void updateMoveLoop();

	const RA3Locomotor *getLocomotor() const;
	static Bool bodyPoseOn();		///< Red Alert 3's poses; CSE_RA3_BODY_POSE_OLD=1: as before
	void trackPosition();				///< (5296B0) its object's places of the last three logic frames
	DrawableLocoInfo *bodyInfo();
	void calcBodyPose(const RA3Locomotor *locomotor, PhysicsXformInfo &info);																		///< 532CA0
	void poseOnSuspension(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info);		///< 526BD0: FOUR_WHEELS, TREADS
	void poseInAir(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info);					///< 51E800: HOVER, HOVER_TANK, WINGS
	void poseOnWaves(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info);				///< 5262D0: SHIP
	void bounce(const RA3Locomotor *locomotor, DrawableLocoInfo *body, Real speed, Real topSpeed) const;		///< 5269C0
	void sway(const RA3Locomotor *locomotor, DrawableLocoInfo *body, PhysicsXformInfo &info);							///< 51A220
	void moveWheels(const RA3Locomotor *locomotor, DrawableLocoInfo *body, Real pitchHeight, Real rollHeight) const;

	// as before them (RA3DrawableExtensionOld.inl): Command & Conquer 3's, Kane's Wrath's and CSE_RA3_BODY_POSE_OLD=1's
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
	std::vector<BoneArc> m_boneArcs;
	AsciiString m_storeReplacementTemplate;

	Bool m_customTintActive = FALSE;
	Real m_customTintFreq = 0.0f;
	Real m_customTintAmp = 0.0f;
	Real m_customTintPhase = 0.0f;
	RGBColor m_customTintBaseDelta = {0.0f, 0.0f, 0.0f};

	Real m_clientClock = 0.0f;										///< the part of a client frame (30 a second) gone by
	Int m_clientSteps = 0;												///< the client frames of this update

	UnsignedInt m_tintShown = 0;									///< (+333) the tint's bits when they were last looked at
	Bool m_tintAsked = FALSE;											///< (+332's 0x20 / 0x80) a tint waits
	Real m_askedColour[3] = {1.0f, 1.0f, 1.0f};		///< (+396)
	UnsignedInt m_askedAttack = 0, m_askedDecay = 0, m_askedSustain = 0;	///< (+408, +412, +416)
	Real m_askedAmplitude = 0.0f, m_askedFrequency = 0.0f;	///< (+420, +424)
	Real m_tintAmplitude = 0.0f, m_tintFrequency = 0.0f;		///< the envelope's (+64, +68)
	Bool m_cloneSeen = FALSE, m_cloneTint = FALSE;	///< (0x10)

	StealthLookType m_stealthShown = STEALTHLOOK_NONE;	///< (+600)
	Real m_stealthNow = 1.0f, m_stealthFrom = 1.0f;			///< (+460, +472)
	Real m_stealthLow = 1.0f, m_stealthHigh = 1.0f;			///< (+448, +452)
	Int m_stealthLeft = 0;												///< (+476) client frames till it is all the new look
	Int m_hideLeft = 0;														///< (+456, +508) client frames till it is gone, or wholly back

	Bool m_loopAfterLoad = FALSE;

	UnsignedInt m_nextVoiceSelectUnderFireFrame = 0;
	Bool m_barShown = FALSE;												///< (5389D0) its health bar was drawn when it was last alive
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
