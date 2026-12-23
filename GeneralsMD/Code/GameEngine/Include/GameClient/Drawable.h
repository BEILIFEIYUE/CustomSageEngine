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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Drawable.h ///////////////////////////////////////////////////////////////////////////////
// Simple base drawable
// Author: Michael S. Booth, March 2001

#pragma once

#include "Common/AudioEventRTS.h"
#include "Common/GameType.h"
#include "Common/ModelState.h"
#include "Common/ModuleFactory.h"
#include "Common/Thing.h"
#include "Common/Geometry.h"
#include "GameClient/Color.h"
#include "WWMath/matrix3d.h"
#include "GameClient/DrawableInfo.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class PositionalSound;
class ThingTemplate;
class Particle;
class DisplayString;
class FXList;
class RA3FXList;
class DrawModule;
class ClientUpdateModule;
class View;
class Locomotor;
class RA3Locomotor;
class Anim2D;
class Shadow;
class ModuleInfo;
class Anim2DTemplate;
class Image;
class DynamicAudioEventInfo;
namespace Sage { struct Asset; }	// OpenCNC (E260 12-14, RIFT_SHADER) a ShaderOverride asset
enum BodyDamageType CPP_11(: Int);

// this is a very worthwhile performance win. left conditionally defined for now, just
// in case, but probably should be made permanent soon. (srj)
#define DIRTY_CONDITION_FLAGS

#define DEFAULT_TINT_COLOR_FADE_RATE (0.6f) // fast fade
#define DEF_ATTACK_FRAMES (1)
#define DEF_SUSTAIN_FRAMES (1)
#define DEF_DECAY_FRAMES (4)
#define SUSTAIN_INDEFINITELY (0xfffffffe) // forever and ever, amen.

//-----------------------------------------------------------------------------
//@TODO -- The drawable icon system needs to be implemented in a proper manner -- KM
//				 Fact 1: Every drawable in the world shouldn't have to have a pointer
//				 and frame counter for every possible icon type. It should be a dynamic vector.
//				 Fact 2: It's polling every frame for every object on screen for every possible icon condition...
// KM : I moved this into Drawable.cpp so I don't have to recompile the entire project
//      each time I add a new icon, and made the arrays dynamic...
// CD: No so good, core engine components should not be made dynamic in this way

enum DrawableIconType CPP_11(: Int)
{
/** NOTE: This enum MUST appear in the same order as TheDrawableIconNames array to be
	* indexed correctly using that array */
	ICON_INVALID = -1,

	ICON_DEFAULT_HEAL,
	ICON_STRUCTURE_HEAL,
	ICON_VEHICLE_HEAL,
#ifdef ALLOW_DEMORALIZE
	ICON_DEMORALIZED,
#else
	ICON_DEMORALIZED_OBSOLETE,
#endif
	ICON_BOMB_TIMED,
	ICON_BOMB_REMOTE,
	ICON_DISABLED,
	ICON_BATTLEPLAN_BOMBARD,
	ICON_BATTLEPLAN_HOLDTHELINE,
	ICON_BATTLEPLAN_SEARCHANDDESTROY,
	ICON_EMOTICON,
	ICON_ENTHUSIASTIC,
	ICON_ENTHUSIASTIC_SUBLIMINAL,
	ICON_CARBOMB,

	MAX_ICONS,
	ICON_FIRST = 0,
};

//-----------------------------------------------------------------------------
class DrawableIconInfo : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(DrawableIconInfo, "DrawableIconInfo" )
public:
	Anim2D*								m_icon[MAX_ICONS];
	UnsignedInt						m_keepTillFrame[MAX_ICONS];

	DrawableIconInfo();
	//~DrawableIconInfo();

	void clear();
	void killIcon(DrawableIconType t);

};

//-----------------------------------------------------------------------------
struct TWheelInfo
{
	Real m_frontLeftHeightOffset;			 ///< Height offsets for tires due to suspension sway
	Real m_frontRightHeightOffset;
	Real m_rearLeftHeightOffset;
	Real m_rearRightHeightOffset;
	Real m_wheelAngle;								///< Wheel angle.  0 = straight, >0 left, <0 right.
	Int	 m_framesAirborneCounter;			///< Counter.
	Int	 m_framesAirborne;						///< How many frames it was in the air.
};

//-----------------------------------------------------------------------------
class DrawableLocoInfo : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(DrawableLocoInfo, "DrawableLocoInfo" )
public:
	Real m_pitch;								///< pitch of the entire drawable
	Real m_pitchRate;						///< rate of change of pitch
	Real m_roll;								///< roll of the entire drawable
	Real m_rollRate;						///< rate of change of roll
	Real m_yaw;									///< yaw for entire drawable
	Real m_accelerationPitch;					///< pitch of the drawable due to impact/acceleration
	Real m_accelerationPitchRate;			///< rate of change of pitch
	Real m_accelerationRoll;					///< roll of the entire drawable
	Real m_accelerationRollRate;			///< rate of change of roll
	Real m_overlapZVel;					///< fake Z velocity
	Real m_overlapZ;						///< current height (additional)
	Real m_wobble;							///< for wobbling
  Real m_yawModulator;        ///< for the swimmy soft hover of a helicopter
  Real m_pitchModulator;        ///< for the swimmy soft hover of a helicopter
	Real m_rollModulator;				///< RA3 AeleronCorrectionDegree / Rate modulator (0x005214C0)
	TWheelInfo m_wheelInfo;			///< Wheel offset & angle info for a wheeled type locomotor.
	Coord3D m_ra3BankPos[3];			///< OpenCNC (E181 12-06, GGC_RA3_AIR_BANK_OLD) its last three logic frames' positions (51E800)
	UnsignedInt m_ra3BankFrame;		///< the logic frame of the last of them
	Int m_ra3BankCount;					///< how many there are (0..3)
	Real m_ra3PrevMoverSpeed;		///< previous logic frame's RA3Mover speed
	Real m_ra3MoverAccel;				///< current logic frame's RA3Mover forward accel
	UnsignedInt m_ra3PrevMoverFrame;	///< logic frame of m_ra3PrevMoverSpeed

	DrawableLocoInfo();
};

//-----------------------------------------------------------------------------
//* TintEnvelope handles the fading of the tint color up, down stable etc...
//* assumes that 0,0,0, is the color for the AT REST state, used as decay target
//* works like an ADSR envelope,
//* except that SUSTAIN and RELEASE are randomly (or never) triggered, externally
class TintEnvelope : public MemoryPoolObject, public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TintEnvelope, "TintEnvelope" )
public:

	TintEnvelope();
	void update( Real stepMult = 1.0f );  ///< does all the work (E273 SELECT_FLASH_MULT: 2.0f -> 30 client steps/s in RA3)
	void play(const RGBColor *peak,
						UnsignedInt attackFrames = DEF_ATTACK_FRAMES,
						UnsignedInt decayFrames = DEF_DECAY_FRAMES,
						UnsignedInt sustainAtPeak = DEF_SUSTAIN_FRAMES ); // ask MLorenzen
	void sustain() { m_envState = ENVELOPE_STATE_SUSTAIN; }
	void release() { m_envState = ENVELOPE_STATE_DECAY; }
	void rest()    { m_envState = ENVELOPE_STATE_REST; } // goes away now!
	Bool isEffective() const { return m_affect; }
	const Vector3* getColor() const { return &m_currentColor; }
	void setModulatedColor( const RGBColor *c )
	{
		m_peakColor.Set( c->red, c->green, c->blue );
		if ( m_envState == ENVELOPE_STATE_SUSTAIN )
			m_currentColor.Set( c->red, c->green, c->blue );
	}

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:

	void setAttackFrames(UnsignedInt frames);
	void setDecayFrames( UnsignedInt frames);
	void setPeakColor( const RGBColor *peak) {m_peakColor = Vector3( peak->red, peak->green, peak->blue );};
	void setPeakColor( Real r, Real g, Real b ) {m_peakColor.Set( r, g, b );};

	enum EnvelopeStatesEnum
	{
		ENVELOPE_STATE_REST,
		ENVELOPE_STATE_ATTACK,
		ENVELOPE_STATE_DECAY,
		ENVELOPE_STATE_SUSTAIN ///< RELEASE IS THE LOGICAL COMPLIMENT TO SUSTAIN
	};

	Vector3							m_attackRate;		 	///< step amount to make tint turn on slow or fast
	Vector3							m_decayRate;			///< step amount to make tint turn off slow or fast
	Vector3							m_peakColor;			///< um, the peak color, what color we are headed toward during attack
	Vector3							m_currentColor;		///< um, the current color, how we are colored, now
	double							m_sustainCounter;
	Byte								m_envState;				///< a randomly switchable SUSTAIN state, release is compliment
	Bool								m_affect;         ///< set TRUE if this has any effect (has a non 0,0,0 color).
};
EMPTY_DTOR(TintEnvelope)

//-----------------------------------------------------------------------------
enum StealthLookType CPP_11(: Int)
{
	STEALTHLOOK_NONE,								///< unit is not stealthed at all
	STEALTHLOOK_VISIBLE_FRIENDLY,		///< unit is stealthed-but-visible due to friendly status
	STEALTHLOOK_DISGUISED_ENEMY,		///< we can have units that are disguised (instead of invisible)
	STEALTHLOOK_VISIBLE_DETECTED,		///< unit is stealthed and invisible, but a second material pass
																						///< is added to reveal the invisible unit as with heat vision
	STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED,		///< unit is stealthed-but-visible due to being detected,
																						///< and rendered in heatvision effect second material pass
	STEALTHLOOK_INVISIBLE						///< unit is stealthed-and-invisible
};

// ------------------------------------------------------------------------------------------------
/** Drawable status bits */
// ------------------------------------------------------------------------------------------------
typedef UnsignedInt DrawableStatusBits;
enum DrawableStatus CPP_11(: DrawableStatusBits)
{
	DRAWABLE_STATUS_NONE									= 0x00000000,		///< no status
	DRAWABLE_STATUS_DRAWS_IN_MIRROR				=	0x00000001,		///< drawable can reflect
	DRAWABLE_STATUS_SHADOWS								=	0x00000002,		///< use setShadowsEnabled() access method
	DRAWABLE_STATUS_NO_STATE_PARTICLES		= 0x00000008,		///< do *not* auto-create particle systems based on model condition
	DRAWABLE_STATUS_NO_SAVE								= 0x00000010,		///< do *not* save this drawable (UI fluff only). ignored (error, actually) if attached to an object

	DRAWABLE_STATUS_DEFAULT = DRAWABLE_STATUS_SHADOWS,
};

enum TintStatus CPP_11(: Int)
{
	TINT_STATUS_DISABLED		= 0x00000001,///< drawable tint color is deathly dark grey
	TINT_STATUS_IRRADIATED	= 0x00000002,///< drawable tint color is sickly green
	TINT_STATUS_POISONED		= 0x00000004,///< drawable tint color is open-sore red
	TINT_STATUS_GAINING_SUBDUAL_DAMAGE		= 0x00000008,///< When gaining subdual damage, we tint SUBDUAL_DAMAGE_COLOR
	TINT_STATUS_FRENZY			= 0x00000010,///< When frenzied, we tint FRENZY_COLOR
	TINT_STATUS_RA3_UNMANNED	= 0x00000020,///< OpenCNC (Red Alert 3, 2026-10-29): its pilot sniped: a little grey (Red Alert 3's 0x40)

};

//-----------------------------------------------------------------------------
//Keep this enum in sync with the TerrainDecalTextureName array in drawable.cpp
//
// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
// existing values!
//
enum TerrainDecalType CPP_11(: Int)
{
#ifdef ALLOW_DEMORALIZE
	TERRAIN_DECAL_DEMORALIZED = 0,
#else
	TERRAIN_DECAL_DEMORALIZED_OBSOLETE = 0,
#endif
	TERRAIN_DECAL_HORDE,
	TERRAIN_DECAL_HORDE_WITH_NATIONALISM_UPGRADE,
	TERRAIN_DECAL_HORDE_VEHICLE,
	TERRAIN_DECAL_HORDE_WITH_NATIONALISM_UPGRADE_VEHICLE,
	TERRAIN_DECAL_CRATE,
#if RTS_GENERALS && RETAIL_COMPATIBLE_XFER_SAVE
	TERRAIN_DECAL_NONE,
	TERRAIN_DECAL_HORDE_WITH_FANATICISM_UPGRADE,
	TERRAIN_DECAL_CHEMSUIT,
#else
	TERRAIN_DECAL_HORDE_WITH_FANATICISM_UPGRADE,
	TERRAIN_DECAL_CHEMSUIT,
	TERRAIN_DECAL_NONE,
#endif
	TERRAIN_DECAL_SHADOW_TEXTURE,	//use the shadow texture as the terrain decal.

	TERRAIN_DECAL_MAX
};

//-----------------------------------------------------------------------------

constexpr const UnsignedInt InvalidShroudClearFrame = ~0u;

#define DRAWABLE_FRAMES_PER_FLASH ((Int)(LOGICFRAMES_PER_SECOND / 2))

//-----------------------------------------------------------------------------
/**
 * A Drawable is a graphical entity which is generally associated
 * with a GameLogic object.  Drawables are managed by TheGameClient.
 */
class Drawable : public Thing,
								 public Snapshot
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(Drawable, "Drawable" )

public:

	Drawable( const ThingTemplate *thing, DrawableStatusBits statusBits = DRAWABLE_STATUS_DEFAULT );

	void onDestroy();																							///< run from GameClient::destroyDrawable
  void onLevelStart();                                                ///< run from GameLogic::startNewGame

	Drawable *getNextDrawable() const { return m_nextDrawable; }	///< return the next drawable in the global list
	Drawable *getPrevDrawable() const { return m_prevDrawable; }  ///< return the prev drawable in the global list
	DrawableID getID() const;																			///< return this drawable's unique ID

	void friend_bindToObject( Object *obj ); ///< bind this drawable to an object ID. for use ONLY by GameLogic!
	void setIndicatorColor(Color color);

	void setTintStatus( TintStatus statusBits ) { BitSet( m_tintStatus, statusBits ); };
	void clearTintStatus( TintStatus statusBits ) { BitClear( m_tintStatus, statusBits ); };
	Bool testTintStatus( TintStatus statusBits ) const { return BitIsSet( m_tintStatus, statusBits ); };
	TintEnvelope *getColorTintEnvelope() { return m_colorTintEnvelope; }
	void setColorTintEnvelope( TintEnvelope &source ) { if (m_colorTintEnvelope) *m_colorTintEnvelope = source; }

  void imitateStealthLook( Drawable& otherDraw );

	void setTerrainDecal(TerrainDecalType type);	///<decal that is to appear under the drawable
	void setTerrainDecalSize(Real x, Real y);
	void setTerrainDecalFadeTarget(Real target, Real rate = 0.1f);

	Object *getObject() { return m_object; }								///< return object ID bound to this drawble
	const Object *getObject() const { return m_object; }		///< return object ID bound to this drawble

	DrawableInfo *getDrawableInfo() {return &m_drawableInfo;}

	void setDrawableHidden( Bool hidden );																		///< hide or unhide drawable
	//
	// note that this is not necessarily the 'get' reflection of setDrawableHidden, since drawables
	// can spontaneously hide via stealth. (srj)
	//
	Bool isDrawableEffectivelyHidden() const { return m_hidden || m_hiddenByStealth; }

	void setSelectable( Bool selectable );												///< Changes the drawables selectability
	Bool isSelectable() const;
	Bool isMassSelectable() const;


	void setStealthLook(StealthLookType look);
	StealthLookType getStealthLook() const { return m_stealthLook; }

	void updateDrawableClipStatus( UnsignedInt shotsRemaining, UnsignedInt maxShots, WeaponSlotType slot ); ///< This will do the show/hide work if ProjectileBoneFeedbackEnabled is set.
	void updateDrawableSupplyStatus( Int maxSupply, Int currentSupply ); ///< This will do visual feedback on Supplies carried

	void notifyDrawableDependencyCleared();///< If any of your draw modules were waiting for something, it's ready now.

	// Override.
	void setPosition( const Coord3D *pos );
	void reactToGeometryChange();

	const GeometryInfo& getDrawableGeometryInfo() const;

	void reactToBodyDamageStateChange(BodyDamageType newState);

	Real getScale () const ;

	// access to modules
	//---------------------------------------------------------------------------
	// since most things don't have CU modules, we allow this to be null!
	ClientUpdateModule** getClientUpdateModules() { return (ClientUpdateModule**)getModuleList(MODULETYPE_CLIENT_UPDATE); }
	ClientUpdateModule const** getClientUpdateModules() const { return (ClientUpdateModule const**)getModuleList(MODULETYPE_CLIENT_UPDATE); }
	ClientUpdateModule* findClientUpdateModule( NameKeyType key );

	// never returns null
	DrawModule** getDrawModulesNonDirty();
	DrawModule** getDrawModules();
	DrawModule const** getDrawModules() const;

	//---------------------------------------------------------------------------
	void setDrawableStatus( DrawableStatus bit )  { BitSet( m_status, bit ); }
	void clearDrawableStatus( DrawableStatus bit ) { BitClear( m_status, bit ); }
	Bool testDrawableStatus( DrawableStatus bit ) const { return (m_status & bit) != 0; }

	void setShroudClearFrame( UnsignedInt frame )  { m_shroudClearFrame = frame; }
	UnsignedInt getShroudClearFrame() { return m_shroudClearFrame; }

	void setShadowsEnabled(Bool enable);
	Bool getShadowsEnabled() const { return BitIsSet(m_status, DRAWABLE_STATUS_SHADOWS); }

	void releaseShadows();	///< frees all shadow resources used by this module - used by Options screen.
	void allocateShadows(); ///< create shadow resources if not already present. Used by Options screen.

	void setFullyObscuredByShroud(Bool fullyObscured);
	Bool getFullyObscuredByShroud() {return m_drawableFullyObscuredByShroud;}

	Bool getDrawsInMirror() const { return BitIsSet(m_status, DRAWABLE_STATUS_DRAWS_IN_MIRROR) || isKindOf(KINDOF_CAN_CAST_REFLECTIONS); }

	void colorFlash( const RGBColor *color, UnsignedInt decayFrames = DEF_DECAY_FRAMES, UnsignedInt attackFrames = 0, UnsignedInt sustainAtPeak = 0 );  ///< flash a drawable in the color specified for a short time
	void colorTint( const RGBColor *color );	 ///< tint this drawable the color specified
	void setTintEnvelope( const RGBColor *color, Real attack, Real decay );	 ///< how to transition color
	void flashAsSelected( const RGBColor *color = nullptr ); ///< drawable takes care of the details if you spec no color

	/// Return true if drawable has been marked as "selected"
	Bool isSelected() const {	return m_selected; }
	void onSelected();														///< Work unrelated to selection that must happen at time of selection
	void onUnselected();													///< Work unrelated to selection that must happen at time of unselection

	//---------------------------------------------------------------------------

	// an "instance" matrix defines the local transform of the Drawable, and is concatenated with the global transform
	void setInstanceMatrix( const Matrix3D *instance );									///< set the Drawable's instance transform
	const Matrix3D *getInstanceMatrix() const { return &m_instance; }		///< get drawable instance transform
	Bool isInstanceIdentity() const { return m_instanceIsIdentity; }

	Real getInstanceScale() const { return m_instanceScale; }		///< get scale that will be applied to instance matrix
	void setInstanceScale(Real value) { m_instanceScale = value;}	///< set scale that will be applied to instance matrix before rendering.

	const Matrix3D *getTransformMatrix() const;	///< return the world transform

	void draw();													///< render the drawable to the given view
	void getInterpolatedPosition(Coord3D* pos) const;	///< where the drawable is shown this render frame (render interpolation)
	void updateDrawable(Real timeScale);														///< update the drawable

	void drawIconUI();													///< draw "icon"(s) needed on drawable (health bars, veterency, etc)

	void startAmbientSound( Bool onlyIfPermanent = false );
	void stopAmbientSound();
	void enableAmbientSound( Bool enable );
	void setTimeOfDay( TimeOfDay tod );
  Bool getAmbientSoundEnabledFromScript() const { return m_ambientSoundEnabledFromScript; }

	void prependToList(Drawable **pListHead);
	void removeFromList(Drawable **pListHead);
	void setID( DrawableID id );											///< set this drawable's unique ID

	const ModelConditionFlags& getModelConditionFlags() const { return m_conditionState; }
	/// OpenCNC (1.1): the conditions and those only the drawing (the SAGE games' model states and sound loops) uses,
	/// worked out from the object now: turning, speeding up or slowing down, backing up, selected, attacking, aiming at
	/// something in the air, firing or pre-attacking / firing or reloading. Never for the logic (selection is this
	/// player's own).
	ModelConditionFlags getDrawConditions() const;

	//
	// NOTE: avoid repeated calls to the set and clear for the condition state as they
	// reconstruct and load models which is expensive ... wrap up all our bit flags to
	// set and clear into one function call
	//
	void clearModelConditionState( ModelConditionFlagType a ) { clearAndSetModelConditionState(a, MODELCONDITION_INVALID); }
	void setModelConditionState( ModelConditionFlagType a ) { clearAndSetModelConditionState(MODELCONDITION_INVALID, a); }
	void clearAndSetModelConditionState( ModelConditionFlagType clr, ModelConditionFlagType set );

	void clearModelConditionFlags( const ModelConditionFlags& clr ) { ModelConditionFlags empty; clearAndSetModelConditionFlags(clr, empty); }
	void setModelConditionFlags( const ModelConditionFlags& set ) { ModelConditionFlags empty; clearAndSetModelConditionFlags(empty, set); }
	void clearAndSetModelConditionFlags( const ModelConditionFlags& clr, const ModelConditionFlags& set );
	void replaceModelConditionFlags( const ModelConditionFlags &flags, Bool forceReplace = FALSE );

	Bool handleWeaponFireFX(
							WeaponSlotType wslot,
							Int specificBarrelToUse,
							const FXList* fxl,
							Real weaponSpeed,
							Real recoilAmount,
							Real recoilAngle,
							const Coord3D* victimPos,
							Real damageRadius,
							const RA3FXList* ra3Fxl = nullptr
							);

	Int getBarrelCount(WeaponSlotType wslot) const;
	/// OpenCNC (Red Alert 3, 2026-10-29): the barrel the slot's last shot came from (handleWeaponFireFX's; 0 before any): the
	/// tracers and beams start there (WeaponFireFXBone BONE_MUZZLE_: BONE_MUZZLE_01, 02 in turn)
	Int getLastFiredBarrel(WeaponSlotType wslot) const { return wslot >= 0 && wslot < WEAPONSLOT_COUNT ? m_lastFiredBarrel[wslot] : 0; }
	/// OpenCNC (Red Alert 3, 2026-10-29): while a special ability fires its weapon (RA3SpecialAbilityUpdate), the game's weapon
	/// slot whose bones it fires from (WeaponFireSpecialAbilityUpdate's WeaponSlotID, WeaponSlotType: the carrier's EMP missile
	/// from slot 2's RunwayTakeOff, not the drones' slot 1) and the object firing: { slot ID, WeaponSlotType, object ID };
	/// slot ID -1: none (the weapon in the engine slot says, RA3ModelDraw::ra3Weapon)
	static Int *ra3FiringSlot() { static Int slot[3] = {-1, 0, 0}; return slot; }

	// when our Object changes teams, it calls us to let us know, so
	// we can update our model, etc., if necessary. NOTE, we don't guarantee
	// that the new team is different from the old team, nor do we guarantee
	// that the team is nonnull.
	void changedTeam();

	const TWheelInfo *getWheelInfo() const { return m_locoInfo ? &m_locoInfo->m_wheelInfo : nullptr; }

	const DrawableLocoInfo *getLocoInfo() const { return m_locoInfo; }

	// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
	Bool clientOnly_getFirstRenderObjInfo(Coord3D* pos, Real* boundingSphereRadius, Matrix3D* transform);

	/**
		Find the bone(s) with the given name and return their positions and/or transforms in the given arrays.
		We look for a bone named "boneNamePrefixQQ", where QQ is 01, 02, 03, etc, starting at the
		value of "startIndex". Want to look for just a specific boneName with no numeric suffix?
		just pass zero (0) for startIndex. (no, we never look for "boneNamePrefix00".)
		We copy up to 'maxBones' into the array(s), and return the total count found.

		NOTE: this returns the positions and transform for the "ideal" model... that is,
		at its default rotation and scale, located at (0,0,0). You'll have to concatenate
		an Object's position and transform onto these in order to move 'em into "world space"!

		NOTE: this isn't very fast. Please call it sparingly and cache the result.
	*/
	Int getPristineBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const;
	Int getCurrentClientBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const;
	/// OpenCNC (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1) the bones <prefix>01, 02... of the draw module at
	/// that place of the GameObject's Draws (-1: the first), in its default states (all-zero conditions): a building's debris pieces
	Int ra3DefaultBonePositions(Int drawIndex, const char* boneNamePrefix, Coord3D* positions, Matrix3D* transforms, Int maxBones) const;

	// this is a special-purpose call for W3DModelDraw. (srj)
	Bool getCurrentWorldspaceClientBonePositions(const char* boneName, Matrix3D& transform) const;

	Bool getProjectileLaunchOffset(WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos = nullptr) const;
	/// OpenCNC (rules 4, E148 12-04, DRW-2) WeaponBoneDrawInterface::getLaunchTurretPivot of the first module that answers (not -1)
	/// for the conditions now; -1: none
	Int ra3LaunchTurretPivot(WeaponSlotType wslot, Coord3D* turretPos) const;
	/// OpenCNC (Phase 1B-3, GGC_RA3_ATTACH_PARITY_1B3_OLD: 51AEB0, E1 + E2) kick suspension pitch/roll angular rate (0-CRC client visual)
	void applyRA3Bounce(Real bounceAmount, Real bounceAngle);

	/**
		This call says, "I want the current animation (if any) to take n frames to complete a single cycle".
		If it's a looping anim, each loop will take n frames. someday, we may want to add the option to insert
		"pad" frames at the start and/or end, but for now, we always just "stretch" the animation to fit.
		Note that you must call this AFTER setting the condition codes.
	*/
	void setAnimationLoopDuration(UnsignedInt numFrames);
	/**
		similar to the above, but assumes that the current state is a "ONCE",
		and is smart about transition states... if there is a transition state
		"in between", it is included in the completion time.
	*/
	void setAnimationCompletionTime(UnsignedInt numFrames);

	//Kris: Manually set a drawable's current animation to specific frame.
	virtual void setAnimationFrame( int frame );

	void updateSubObjects();
	void showSubObject( const AsciiString& name, Bool show );

#ifdef ALLOW_ANIM_INQUIRIES
// srj sez: not sure if this is a good idea, for net sync reasons...
	Real getAnimationScrubScalar() const; // lorenzen // returns 0 to 1... where are we between start and finish?
#endif

	UnsignedInt getExpirationDate() const { return m_expirationDate; }
	void setExpirationDate(UnsignedInt frame) { m_expirationDate = frame; }

	//
	// *ONLY* the InGameUI should do the actual drawable selection and de-selection
	//
	void friend_setSelected();							///< mark drawable as "selected"
	void friend_clearSelected();						///< clear drawable's "selected"

	Vector3 * getAmbientLight();					///< get color value to add to ambient light when drawing
	void setAmbientLight( Vector3 *ambient );		///< set color value to add to ambient light when drawing

	const Vector3 * getTintColor() const;					///< get FX color value to add to ALL LIGHTS when drawing
	const Vector3 * getSelectionColor() const;					///< get FX color value to add to ALL LIGHTS when drawing

	TerrainDecalType getTerrainDecalType() const { return m_terrainDecalType; }

	void setDrawableOpacity( Real value ) { m_explicitOpacity = value; }	///< set alpha/opacity value used to override defaults when drawing.

	// note that this is not the 'get' inverse of setDrawableOpacity, since stealthing can also affect the effective opacity!
	Real getEffectiveOpacity() const { return m_explicitOpacity * m_effectiveStealthOpacity * (m_ra3TimedOpacityUntil ? ra3TimedOpacity() : 1.0f); }		///< get alpha/opacity value used to override defaults when drawing.
	/// OpenCNC (Red Alert 3, 2026-10-31): see-through this much until that logic frame (TimedOpacityUpdate: the Shinobi's
	/// smoke bomb). Not saved: only the look, for seconds
	void setRA3TimedOpacity( Real opacity, UnsignedInt untilFrame ) { m_ra3TimedOpacity = opacity; m_ra3TimedOpacityUntil = untilFrame; }
	Real ra3TimedOpacity() const;
	void setRA3TimedModelCondition( ModelConditionFlagType mc, UnsignedInt untilFrame ) { m_ra3TimedModelCondition = mc; m_ra3TimedModelConditionUntil = untilFrame; }
	/// OpenCNC (E243 12-13, V1 CREATE_FX) its object's onCreate effects (UnitSpecificFX RA3CreateFX<n>, rules 4): 0 not looked at yet (its
	/// first update plays them), 1 none played (none, or not rules 4, or GGC_RA3_CREATE_FX_OLD=1, or a loaded drawable), 2 played. Not
	/// saved: only the look
	Int ra3CreateFXState() const { return m_ra3CreateFXState; }
	/// OpenCNC (rules 4, E260 12-14, RIFT_SHADER: R51-87) the ShaderOverride it is drawn with while out of time in the Chronal Rift (7CAA70's
	/// 539060; RA3ChronoUpdate sets it, its return clears it); nullptr: none. Not saved: only the look
	void setRA3RiftShader( const Sage::Asset *shader ) { m_ra3RiftShader = shader; }
	const Sage::Asset *getRA3RiftShader() const { return m_ra3RiftShader; }
	void setRA3StoreReplacementTemplate( const AsciiString &name ) { m_ra3StoreReplacementTemplate = name; }
	const AsciiString &getRA3StoreReplacementTemplate() const { return m_ra3StoreReplacementTemplate; }
	/// OpenCNC (Soviet Playtest-20 S13/S14: 0x006DCAE0 / 0x0052E280 TintObjectsNugget custom tint envelope, 0-CRC client visual)
	void playRA3CustomTint( const RGBColor *multColor, Real preSec, Real postSec, Real sustainSec, Real frequency = 0.0f, Real amplitude = 0.0f );
	void clearRA3CustomTint();
	Bool hasActiveRA3Tint() const;
	UnsignedInt getRA3NextVoiceSelectUnderFireFrame() const { return m_ra3NextVoiceSelectUnderFireFrame; }
	void setRA3NextVoiceSelectUnderFireFrame( UnsignedInt f ) { m_ra3NextVoiceSelectUnderFireFrame = f; }
	void setEffectiveOpacity( Real pulseFactor, Real explicitOpacity = -1.0f );

	// this is for the add'l pass fx which operates completely independently of the stealth opacity effects. Draw() does the fading every frame.
	Real getSecondMaterialPassOpacity() const { return m_secondMaterialPassOpacity; }		///< get alpha/opacity value used to render add'l  rendering pass.
	void setSecondMaterialPassOpacity( Real op ) { m_secondMaterialPassOpacity = op; }; ///< set alpha/opacity value used to render add'l  rendering pass.

	// both of these assume that you are starting at one extreme 100% or 0% opacity and are trying to go to the other!! -- amit
	void fadeOut( UnsignedInt frames );		///< fade object out...how gradually this is done is determined by frames
	void fadeIn( UnsignedInt frames );		///< fade object in...how gradually this is done is determined by frames
	/// OpenCNC (Red Alert 3, bridges, commit 5): fade in from opacity start (0..1) to all of it over frames (a rebuilt
	/// bridge piece: test13, 0.45 to 1 in 20 frames)
	void fadeInFrom( Real start, UnsignedInt frames )
	{
		if (start < 0.0f)
			start = 0.0f;
		if (start > 0.95f)
			start = 0.95f;
		fadeIn((UnsignedInt)((Real)frames / (1.0f - start) + 0.5f));
		m_timeElapsedFade = start * (Real)m_timeToFade;
		setDrawableOpacity(start);
	}

	void preloadAssets( TimeOfDay timeOfDay );	///< preload the assets

	Bool isVisible();											///< for limiting tree sway, etc to visible objects

	Bool getShouldAnimate( Bool considerPower ) const;
	/// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 ANIM_PAUSE: R51-78 = 51E010, called by W3DScriptedModelDraw each frame at
	/// 90EDAE with its AnimationsRequirePower, E2) whether its Red Alert 3 draw modules' animations go on: not while its object is disabled
	/// by EMP, USER_PARALYZED (STAND-IN: ours is PARALYZED, the original's PARALYZED (4) and USER_PARALYZED (1) in one type: one more kind
	/// stops it, r48 SHD-18) or UNMANNED, nor (requirePower) UNDERPOWERED; HELD, FREEFALL do not stop it. STAND-INs: the object's +0x470 bit 1
	/// (with power) and status 107 USER_POWERED_DOWN not taken (their meaning E0). TRUE: a game not of rules 4, GGC_RA3_ANIM_PAUSE_OLD=1, or
	/// no object
	Bool ra3MayAnimate( Bool requirePower ) const;
	/// OpenCNC (rules 4, E260 12-14, HEAL_ICON: R51-35 = 527900, E2) whether the heal / repair icon is drawn over it for the local player:
	/// not a STRUCTURE, not NO_HEAL_ICON, not dead; the local player's own or an ally's (8498C0 == 2; with no local player: any); less than
	/// its full health; its last healing (STAND-IN: ActiveBody's healing timestamp for the body's +0x20, whose writers are E0) at most
	/// round(HealingIconDisplayTime x 15) frames ago. FALSE: a game not of rules 4 or GGC_RA3_HEAL_ICON_OLD=1
	Bool ra3HealIconWanted() const;

	// flash drawable methods ---------------------------------------------------------
  Int getFlashCount() { return m_flashCount; }
	void setFlashCount( Int count ) { m_flashCount = count; }
	void setFlashColor( Color color ) { m_flashColor = color; }
  void saturateRGB(RGBColor& color, Real factor);// not strictly for flash color, but it is the only practical use for this
	//---------------------------------------------------------------------------------

	// caption text methods -----------------------------------------------------------
	void setCaptionText( const UnicodeString& captionText );
	void clearCaptionText();
	UnicodeString getCaptionText();
	//---------------------------------------------------------------------------------

	DrawableIconInfo* getIconInfo();															///< lazily allocates, if necessary
	void killIcon(DrawableIconType t) { if (m_iconInfo) m_iconInfo->killIcon(t); }
	Bool hasIconInfo() const { return m_iconInfo != nullptr; }


  Bool getReceivesDynamicLights() { return m_receivesDynamicLights; };
  void setReceivesDynamicLights( Bool set ) { m_receivesDynamicLights = set; };

  //---------------------------------------------------------------------------------
  // Stuff for overriding ambient sound
  const AudioEventInfo * getBaseSoundAmbientInfo() const; //< Possible starting point if only some parameters are customized
  void enableAmbientSoundFromScript( Bool enable );
  const AudioEventRTS * getAmbientSound() const { return m_ambientSound == nullptr ? nullptr : m_ambientSound.Peek(); }
  void setCustomSoundAmbientOff(); //< Kill the ambient sound
  void setCustomSoundAmbientInfo( DynamicAudioEventInfo * customAmbientInfo ); //< Set ambient sound.
  void clearCustomSoundAmbient() { clearCustomSoundAmbient( true ); } //< Return to using defaults
  Bool getAmbientSoundEnabled() const { return m_ambientSoundEnabled; }
  void mangleCustomAudioName( DynamicAudioEventInfo * audioToMangle ) const;


  Real friend_getStealthOpacity() { return m_stealthOpacity; }
  Real friend_getExplicitOpacity() { return m_explicitOpacity; }
  Real friend_getEffectiveStealthOpacity() { return m_effectiveStealthOpacity; }
  static Real ra3CenterSmoothAngleForTest( Real dot );

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
	void xferDrawableModules( Xfer *xfer );

	void	startAmbientSound( BodyDamageType dt, TimeOfDay tod, Bool onlyIfPermanent = false );

	virtual Drawable *asDrawableMeth() override { return this; }
	virtual const Drawable *asDrawableMeth() const override { return this; }

	Module** getModuleList(ModuleType i)
	{
		Module** m = m_modules[i - FIRST_DRAWABLE_MODULE_TYPE];
		return m;
	}

	Module* const* getModuleList(ModuleType i) const
	{
		Module** m = m_modules[i - FIRST_DRAWABLE_MODULE_TYPE];
		return m;
	}

	void applyPhysicsXform(Matrix3D* mtx);
	void interpolateTransform(Matrix3D* mtx);		///< blend from the previous logic frame's transform (render interpolation)

	struct PhysicsXformInfo
	{
		Real m_totalPitch;					///< Current total pitch for this frame.
		Real m_totalRoll;						///< Current total roll for this frame.
		Real m_totalYaw;						///< Current total yaw for this frame
		Real m_totalZ;

		Real m_prevTotalPitch;
		Real m_prevTotalRoll;
		Real m_prevTotalYaw;
		Real m_prevTotalZ;

		UnsignedInt m_syncTime;			///< WW3D sync time of the last calculation.

		PhysicsXformInfo() : m_totalPitch(0), m_totalRoll(0), m_totalYaw(0), m_totalZ(0),
			m_prevTotalPitch(0), m_prevTotalRoll(0), m_prevTotalYaw(0), m_prevTotalZ(0), m_syncTime(~0u) { }

		void setPrevTotals()
		{
			m_prevTotalPitch = m_totalPitch;
			m_prevTotalRoll = m_totalRoll;
			m_prevTotalYaw = m_totalYaw;
			m_prevTotalZ = m_totalZ;
		}
	};

	Bool calcPhysicsXform(PhysicsXformInfo& info);
	template <typename LocoT> void calcPhysicsXformThrust(const LocoT *locomotor, PhysicsXformInfo& info);
	template <typename LocoT> void calcPhysicsXformHoverOrWings(const LocoT *locomotor, PhysicsXformInfo& info);
	template <typename LocoT> void calcPhysicsXformTreads(const LocoT *locomotor, PhysicsXformInfo& info);
	template <typename LocoT> void calcPhysicsXformWheels(const LocoT *locomotor, PhysicsXformInfo& info);
	template <typename LocoT> void calcPhysicsXformMotorcycle(const LocoT *locomotor, PhysicsXformInfo& info);

	const AudioEventRTS& getAmbientSoundByDamage(BodyDamageType dt);

  void clearCustomSoundAmbient( bool restartSound ); //< Return to using defaults

#ifdef RTS_DEBUG
	void validatePos() const;
#endif

	virtual void reactToTransformChange(const Matrix3D* oldMtx, const Coord3D* oldPos, Real oldAngle) override;
	void updateHiddenStatus();

	void replaceModelConditionStateInDrawable();

private:

	const Locomotor* getLocomotor() const;
	const RA3Locomotor* getRA3Locomotor() const;

	// note, these are lazily allocated!
	TintEnvelope*		m_selectionFlashEnvelope;	///< used for selection flash, works WITH m_colorTintEnvelope
	TintEnvelope*		m_colorTintEnvelope;			///< house color flashing, etc... works WITH m_selectionFlashEnvelope
																//   this used to use m_ambientLight... but this replaces it
																//   int most places. It works harder to change the drawable's
																//   color, by tinting all four scene lights, not just ambient
																//   zero = no effect
																//   1    = full effect

	TerrainDecalType m_terrainDecalType; ///<current decal in use by m_terrainDecal

	Real m_explicitOpacity;			///< opacity level. 1.0f == Solid/Opaque.
	Real m_stealthOpacity;			///< <<minimum>> opacity due to stealth. pulse is between opaque and this
	Real m_effectiveStealthOpacity;			///< opacity actually used to render with, after the pulse and stuff.
	Real m_ra3TimedOpacity;					///< OpenCNC (Red Alert 3): see-through this much (setRA3TimedOpacity)
	UnsignedInt m_ra3TimedOpacityUntil;	///< until this logic frame; 0: not
	ModelConditionFlagType m_ra3TimedModelCondition;	///< OpenCNC (Red Alert 3): SpecialPower SetModelCondition (0-CRC draw only)
	UnsignedInt m_ra3TimedModelConditionUntil;	///< until this logic frame; 0: not
	Int m_ra3CreateFXState;				///< OpenCNC (E243 12-13, V1 CREATE_FX) ra3CreateFXState
	const Sage::Asset *m_ra3RiftShader;	///< OpenCNC (E260 12-14, RIFT_SHADER) getRA3RiftShader
	AsciiString m_ra3StoreReplacementTemplate;	///< OpenCNC (Soviet Playtest-20 S17: 0x0077C770 ReplaceDrawModuleBehavior)
	Bool m_ra3CustomTintActive = FALSE;
	Real m_ra3CustomTintFreq = 0.0f;
	Real m_ra3CustomTintAmp = 0.0f;
	Real m_ra3CustomTintPhase = 0.0f;
	RGBColor m_ra3CustomTintBaseDelta = {0.0f, 0.0f, 0.0f};
	UnsignedInt m_ra3NextVoiceSelectUnderFireFrame;	///< VoiceSelectUnderFireTimeout cooldown (0-CRC client only)
	Int m_ra3MoveLoopState = 0;				///< 0=none, 1=normal, 2=damaged move loop (0-CRC client only)
	std::vector<AudioHandle> m_ra3MoveLoops;

	Real m_decalOpacityFadeTarget;
	Real m_decalOpacityFadeRate;
	Real m_decalOpacity;

	Int m_lastFiredBarrel[WEAPONSLOT_COUNT] = {};	///< OpenCNC (2026-10-29): getLastFiredBarrel (not saved: the drawing only)

	Object *m_object;						///< object (if any) that this drawable represents

	DrawableID m_id;						///< this drawable's unique ID
	Drawable *m_nextDrawable;
	Drawable *m_prevDrawable;		///< list links

  DynamicAudioEventInfo *m_customSoundAmbientInfo; ///< If not nullptr, info about the ambient sound to attach to this object

	DrawableStatusBits m_status;		///< status bits (see DrawableStatus enum)
	UnsignedInt m_tintStatus;				///< tint color status bits (see TintStatus enum)
	UnsignedInt m_prevTintStatus;///< for edge testing with m_tintStatus

	enum FadingMode
	{
		FADING_NONE,
		FADING_IN,
		FADING_OUT
	};
	FadingMode		m_fadeMode;
	Real			m_timeElapsedFade;			///< for how many logic frames - incl. fractional ones - have i been fading
	UnsignedInt		m_timeToFade;						///< how slowly am I fading

	UnsignedInt		m_shroudClearFrame;						///< Last frame the local player saw this drawable "OBJECTSHROUD_CLEAR"

	DrawableLocoInfo*	m_locoInfo;	// lazily allocated

	PhysicsXformInfo* m_physicsXform;

	RefCountPtr<DynamicAudioEventRTS> m_ambientSound;		///< sound module for ambient sound (lazily allocated)

	Module** m_modules[NUM_DRAWABLE_MODULE_TYPES];

	StealthLookType m_stealthLook;

	Int m_flashCount;           ///< number of times to flash the drawable
	Color m_flashColor;					///< color to flash the drawable

	Matrix3D m_instance;				///< The instance matrix that holds the initial/default position & orientation
	Real m_instanceScale;				///< the uniform scale factor applied to the instance matrix before it is sent to W3D.

	DrawableInfo				m_drawableInfo;		///< structure pointed to by W3D render objects so they know which drawable they belong to.

	ModelConditionFlags	m_conditionState;				///< The Drawables current behavior state
	Real								m_lastConstructDisplayed;						///< last construct percent used to make the string
	DisplayString*			m_constructDisplayString;  ///< string to display construction % complete
	DisplayString*			m_captionDisplayString;		///< string to display caption
	DisplayString*			m_groupNumber;						///< string to display the group number of this drawable

	UnsignedInt					m_expirationDate;		///< if nonzero, Drawable should destroy itself at this frame
	DrawableIconInfo*		m_iconInfo;					///< lazily allocated!

	Real m_secondMaterialPassOpacity;			///< drawable gets rendered again in hardware with an extra material layer

	// Render interpolation: the transform seen in the last two logic frames this drawable was drawn in.
	Matrix3D m_interpPrevTransform;
	Matrix3D m_interpCurTransform;
	UnsignedInt m_interpFrame;					///< logic frame of m_interpCurTransform; ~0u = none yet
	// --------- BYTE-SIZED THINGS GO HERE
	Byte m_selected;						///< drawable is selected or not
	Bool m_hidden;							///< drawable is "hidden" or not (overrides stealth effects)
	Bool m_hiddenByStealth;			///< drawable is hidden due to stealth
	Bool m_instanceIsIdentity;	///< If true, instance matrix can be skipped
	Bool m_drawableFullyObscuredByShroud;	///<drawable is hidden by shroud/fog
  Bool m_ambientSoundEnabled;
  Bool m_ambientSoundEnabledFromScript;

  Bool m_receivesDynamicLights;

#ifdef DIRTY_CONDITION_FLAGS
	Bool m_isModelDirty;				///< if true, must call replaceModelConditionState() before drawing or accessing drawmodule info
#endif

	//*******************************************
	//Perhaps we can move this out of Drawable???
public:
	static void killStaticImages();

#ifdef DIRTY_CONDITION_FLAGS
	// only for StDrawableDirtyStuffLocker!
	static void friend_lockDirtyStuffForIteration();
	static void friend_unlockDirtyStuffForIteration();
#endif

	//For now, you can only have one emoticon at a time. Changing it will clear the previous one.
	void clearEmoticon();
	void setEmoticon( const AsciiString &name, Int duration );
	void drawUIText();				///< draw the group number of this unit // public so gameclient can call
private:
	// "icon" drawing methods **************
	void drawConstructPercent( const IRegion2D *healthBarRegion );  ///< display % construction complete
	void drawCaption( const IRegion2D *healthBarRegion );						///< draw caption
	void drawAmmo( const IRegion2D *healthBarRegion );							///< draw icons
	void drawContained( const IRegion2D *healthBarRegion );					///< draw icons
	void drawVeterancy( const IRegion2D *healthBarRegion );					///< draw veterency information

	void drawEmoticon( const IRegion2D* healthBarRegion );
	void drawHealthBar( const IRegion2D* healthBarRegion );					///< draw heath bar
	void drawHealing( const IRegion2D* healthBarRegion );						///< draw icons
	void drawEnthusiastic( const IRegion2D* healthBarRegin );				///< draw icons
#ifdef ALLOW_DEMORALIZE
	void drawDemoralized( const IRegion2D* healthBarRegion );				///< draw icons
#endif
	void drawBombed( const IRegion2D* healthBarRegion );						///< draw icons
	void drawDisabled( const IRegion2D* healthBarRegion );					///< draw icons
	void drawBattlePlans( const IRegion2D* healthBarRegion );				///< Icons rendering for active battle plan statii

	Bool drawsAnyUIText();

	static Bool							s_staticImagesInited;
	static const Image*			s_veterancyImage[LEVEL_COUNT];
	static const Image*			s_fullAmmo;
	static const Image*			s_emptyAmmo;
	static const Image*			s_fullContainer;
	static const Image*			s_emptyContainer;
	static Anim2DTemplate**	s_animationTemplates;

#ifdef DIRTY_CONDITION_FLAGS
	static Int							s_modelLockCount;
#endif


	static void initStaticImages();
	//*******************************************

};


#ifdef DIRTY_CONDITION_FLAGS
class StDrawableDirtyStuffLocker
{
public:
	StDrawableDirtyStuffLocker()
	{
		Drawable::friend_lockDirtyStuffForIteration();
	}
	~StDrawableDirtyStuffLocker()
	{
		Drawable::friend_unlockDirtyStuffForIteration();
	}
};

/// OpenCNC (Red Alert 3, R6.5): shows or hides a part of a drawable's Red Alert 3 model (Drawable::showSubObject: the
/// SubObjectsUpgrade); set by RA3ModelDraw, null: nothing
typedef void (*RA3SubObjectShower)(Drawable *draw, const AsciiString &name, Bool show);
extern RA3SubObjectShower TheRA3SubObjectShower;
/// OpenCNC (E153 12-05, package 9B Lua: LUA-3; a test's aid, the client's) a part of a drawable's Red Alert 3 model shown (1) or
/// hidden (0) for good by name (RA3ModelDraw's permanent table: ObjectHideSubObjectPermanently, SubObjectsUpgrade), -1 never set;
/// set by RA3ModelDraw, null: none
typedef Int (*RA3SubObjectQuery)(const Drawable *draw, const AsciiString &name);
extern RA3SubObjectQuery TheRA3SubObjectQuery;
/// OpenCNC (Phase 6, GGC_RA3_DRAW_PARITY_P6_OLD: 703200 / 71BFD0 / 7A0810 / 6E1E80, E1): shows or hides a sub-object
/// (FillerMesh, isBone=FALSE) or bone pivot (<BonePrefix><NN>, isBone=TRUE) on draw module drawIndex (0: first).
typedef void (*RA3DestructionVisualHook)(Drawable *draw, Int drawIndex, const char *name, Bool isBone, Bool show);
extern RA3DestructionVisualHook TheRA3DestructionVisual;
typedef Int (*RA3DestructionBoneQuery)(const Drawable *draw, Int drawIndex, const char *boneName);
extern RA3DestructionBoneQuery TheRA3DestructionBoneQuery;
typedef Bool (*RA3DynamicsQueryHook)(const char *gameObjectName, Int drawIndex, Int *outDrawPrio, Int *outLodPrio, Int *outBoneContactTag, Int *outUpdateContactTag, Int *outUpdateDrawPrio);
extern RA3DynamicsQueryHook TheRA3DynamicsQuery;

#endif
