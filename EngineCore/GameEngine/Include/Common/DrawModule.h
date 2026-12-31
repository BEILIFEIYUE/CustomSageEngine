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

// FILE: DrawModule.h /////////////////////////////////////////////////////////////////////////////////
// Author:
// Desc:
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/GameType.h"
#include "Common/Module.h"
#include "Common/ModelState.h"
#include "GameClient/Color.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Matrix3D;
class RenderCost;
class OBBoxClass;

// TYPES //////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/** DRAWABLE DRAW MODULE base class */
//-------------------------------------------------------------------------------------------------

class ObjectDrawInterface;
class DebrisDrawInterface;
class TracerDrawInterface;
class RopeDrawInterface;
class LaserDrawInterface;
class WeaponBoneDrawInterface;
class LaserBeamDrawInterface;
class FXList;
class SageFXList;
enum TerrainDecalType CPP_11(: Int);
enum ShadowType CPP_11(: Int);

//class ModelConditionFlags;

class DrawModule : public DrawableModule
{

	MEMORY_POOL_GLUE_ABC( DrawModule )
	MAKE_STANDARD_MODULE_MACRO_ABC( DrawModule )

public:

	DrawModule( Thing *thing, const ModuleData* moduleData );
	static ModuleType getModuleType() { return MODULETYPE_DRAW; }
	static Int getInterfaceMask() { return MODULEINTERFACE_DRAW; }

	virtual void doDrawModule(const Matrix3D* transformMtx) = 0;

	virtual void setShadowsEnabled(Bool enable) = 0;
	virtual void releaseShadows() = 0;	///< frees all shadow resources used by this module - used by Options screen.
	virtual void allocateShadows() = 0; ///< create shadow resources if not already present. Used by Options screen.

#if defined(RTS_DEBUG)
	virtual void getRenderCost(RenderCost & rc) const { };  ///< estimates the render cost of this draw module
#endif

	virtual void setTerrainDecal(TerrainDecalType type) {};
	virtual void setTerrainDecalSize(Real x, Real y) {};
	virtual void setTerrainDecalOpacity(Real o) {};

	virtual void setFullyObscuredByShroud(Bool fullyObscured) = 0;

	virtual Bool isVisible() const { return true; }	///< for limiting tree sway, etc to visible objects

	virtual void reactToTransformChange(const Matrix3D* oldMtx, const Coord3D* oldPos, Real oldAngle) = 0;
	virtual void reactToGeometryChange() = 0;

	virtual Bool isLaser() const { return false; }

	// interface acquisition
	virtual ObjectDrawInterface* getObjectDrawInterface() { return nullptr; }
	virtual const ObjectDrawInterface* getObjectDrawInterface() const { return nullptr; }

	virtual DebrisDrawInterface* getDebrisDrawInterface() { return nullptr; }
	virtual const DebrisDrawInterface* getDebrisDrawInterface() const { return nullptr; }

	virtual TracerDrawInterface* getTracerDrawInterface() { return nullptr; }
	virtual const TracerDrawInterface* getTracerDrawInterface() const { return nullptr; }

	virtual RopeDrawInterface* getRopeDrawInterface() { return nullptr; }
	virtual const RopeDrawInterface* getRopeDrawInterface() const { return nullptr; }

	virtual LaserDrawInterface* getLaserDrawInterface() { return nullptr; }
	virtual const LaserDrawInterface* getLaserDrawInterface() const { return nullptr; }

	virtual WeaponBoneDrawInterface* getWeaponBoneDrawInterface() { return nullptr; }
	virtual const WeaponBoneDrawInterface* getWeaponBoneDrawInterface() const { return nullptr; }

	virtual LaserBeamDrawInterface* getLaserBeamDrawInterface() { return nullptr; }

};
inline DrawModule::DrawModule( Thing *thing, const ModuleData* moduleData ) : DrawableModule( thing, moduleData ) { }
inline DrawModule::~DrawModule() { }
//-------------------------------------------------------------------------------------------------


//-------------------------------------------------------------------------------------------------
/** VARIOUS MODULE INTERFACES */
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
class DebrisDrawInterface
{
public:
	virtual void setModelName(AsciiString name, Color color, ShadowType t) = 0;
	virtual void setAnimNames(AsciiString initial, AsciiString flying, AsciiString finalAnim, const FXList* finalFX) = 0;
};

//-------------------------------------------------------------------------------------------------
class TracerDrawInterface
{
public:
	virtual void setTracerParms(Real speed, Real length, Real width, const RGBColor& color, Real initialOpacity) = 0;
};

//-------------------------------------------------------------------------------------------------
class RopeDrawInterface
{
public:
	virtual void initRopeParms(Real length, Real width, const RGBColor& color, Real wobbleLen, Real wobbleAmp, Real wobbleRate) = 0;
	virtual void setRopeCurLen(Real length) = 0;
	virtual void setRopeSpeed(Real curSpeed, Real maxSpeed, Real accel) = 0;
};

class LaserDrawInterface
{
public:
	virtual Real getLaserTemplateWidth() const = 0;
};

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine: the weapons' points of a draw module that has no ObjectDrawInterface (Red Alert 3 models,
	* RA3ModelDraw): where the projectiles start, where the FireFX plays, how many barrels. The Drawable asks
	* the ObjectDrawInterfaces first. */
class WeaponBoneDrawInterface
{
public:
	virtual Bool getProjectileLaunchOffset(const ModelConditionFlags& condition, WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const = 0;
	virtual Bool handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const SageFXList* fxl, Real weaponSpeed, const Coord3D* victimPos, Real damageRadius) = 0;
	virtual Int getBarrelCount(WeaponSlotType wslot) const = 0;
	/// (R5.8) bones named <prefix>01, <prefix>02... up to the first one missing (<prefix> alone for startIndex 0) in the
	/// rest pose of the model for these conditions, in the object's space, as ObjectDrawInterface's
	/// getPristineBonePositionsForConditionState: a garrison's or a transport's fire points
	virtual Int getRestBonePositions(const ModelConditionFlags& condition, const char* boneNamePrefix, Int startIndex,
		Coord3D* positions, Matrix3D* transforms, Int maxBones) const { return 0; }
	/// CustomSageEngine (rules 4, E148 12-04, DRW-2: 8F40F0 / 8EE6F0) whether the module that gives engine slot wslot's launch bone for these
	/// conditions turns it with a turret: -1 it has no launch bone for that weapon (the next module is asked), 0 no (its state has no
	/// Turret entry whose TurretID is the weapon's slot ID, or that slot is not a turret's), 1 yes: *turretPos is the entry's
	/// TurretNameKey bone (object space, the logic's pose)
	virtual Int getLaunchTurretPivot(const ModelConditionFlags& condition, WeaponSlotType wslot, Coord3D* turretPos) const { return -1; }
	/// CustomSageEngine (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1) its place in the GameObject's Draws (the module a
	/// BuildingDestruction's AssociatedModule names; -1: not known)
	virtual Int getDrawIndex() const { return -1; }
	/// (A2) as getRestBonePositions, for the conditions exactly as given (all-zero: the default states; not the drawable's derived
	/// ones): a building's debris pieces (703200)
	virtual Int getRestBonePositionsFor(const ModelConditionFlags& condition, const char* boneNamePrefix, Int startIndex,
		Coord3D* positions, Matrix3D* transforms, Int maxBones) const { return 0; }
	/// (rules 4, E154 12-05, the package 10 A3: DRW-4; 9000E0, E1) whether a <prefix>01... query joins every draw module's (the
	/// original's) instead of the first module with them: CSE_RA3_PUBLIC_BONES_OLD not 1
	virtual Bool chainsModules() const { return FALSE; }
};

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine: Red Alert 3 beams. A weapon's ActivateLaserNugget (WeaponEffect Laser) lights the shooter's laser
	* of that id (its LaserState and LaserDraw: RA3LaserDraw) for a number of logic frames, from the weapon's
	* bone to the target. For the eye only: nothing comes back to the logic. */
class LaserBeamDrawInterface
{
public:
	/// laserId: the LaserState's id (a weapon's beam, replaces the one before), or -1 (one more beam: a Prism node's)
	virtual void activateLaser(Int laserId, WeaponSlotType wslot, ObjectID victim, const Coord3D& target, UnsignedInt frames, Real overShoot, Bool onlyIfInactive = FALSE, const char* targetBone = nullptr, const Coord3D* localTarget = nullptr, Real widthScalar = 1.0f) = 0;
	virtual Bool getActiveLaserTarget(Int laserId, Coord3D& outTarget) const { (void)laserId; (void)outTarget; return FALSE; }
};

//-------------------------------------------------------------------------------------------------
class ObjectDrawInterface
{
public:

	// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
	virtual Bool clientOnly_getRenderObjInfo(Coord3D* pos, Real* boundingSphereRadius, Matrix3D* transform) const = 0;

	// (gth) C&C3 adding these accessors to render object properties
	virtual Bool clientOnly_getRenderObjBoundBox(OBBoxClass * boundbox) const = 0;
	virtual Bool clientOnly_getRenderObjBoneTransform(const AsciiString & boneName,Matrix3D * set_tm) const = 0;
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
	virtual Int getPristineBonePositionsForConditionState(const ModelConditionFlags& condition, const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const = 0;
	virtual Int getCurrentBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const = 0;
	virtual Bool getCurrentWorldspaceClientBonePositions(const char* boneName, Matrix3D& transform) const = 0;
	virtual Bool getProjectileLaunchOffset(const ModelConditionFlags& condition, WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const = 0;
	virtual void updateProjectileClipStatus( UnsignedInt shotsRemaining, UnsignedInt maxShots, WeaponSlotType slot ) = 0; ///< This will do the show/hide work if ProjectileBoneFeedbackEnabled is set.
	virtual void updateDrawModuleSupplyStatus( Int maxSupply, Int currentSupply ) = 0; ///< This will do visual feedback on Supplies carried
	virtual void notifyDrawModuleDependencyCleared() = 0; ///< if you were waiting for something before you drew, it's ready now

	virtual void setHidden(Bool h) = 0;
	virtual void replaceModelConditionState(const ModelConditionFlags& a) = 0;
	virtual void replaceIndicatorColor(Color color) = 0;
	virtual Bool handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const FXList* fxl, Real weaponSpeed, const Coord3D* victimPos, Real damageRadius) = 0;
	virtual Int getBarrelCount(WeaponSlotType wslot) const = 0;

	virtual void setSelectable(Bool selectable) = 0;

	/**
		This call says, "I want the current animation (if any) to take n frames to complete a single cycle".
		If it's a looping anim, each loop will take n frames. someday, we may want to add the option to insert
		"pad" frames at the start and/or end, but for now, we always just "stretch" the animation to fit.
		Note that you must call this AFTER setting the condition codes.
	*/
	virtual void setAnimationLoopDuration(UnsignedInt numFrames) = 0;

	/**
		similar to the above, but assumes that the current state is a "ONCE",
		and is smart about transition states... if there is a transition state
		"in between", it is included in the completion time.
	*/
	virtual void setAnimationCompletionTime(UnsignedInt numFrames) = 0;
	virtual Bool updateBonesForClientParticleSystems() = 0;///< this will reposition particle systems on the fly ML

	//Kris: Manually set a drawable's current animation to specific frame.
	virtual void setAnimationFrame( int frame ) = 0;

	/**
	  This call is used to pause or resume an animation.
	*/
	virtual void setPauseAnimation(Bool pauseAnim) = 0;

	virtual void updateSubObjects() = 0;
	virtual void showSubObject( const AsciiString& name, Bool show ) = 0;

	/**
		This call asks, "In the current animation (if any) how far along are you, from 0.0f to 1.0f".
	*/
#ifdef ALLOW_ANIM_INQUIRIES
// srj sez: not sure if this is a good idea, for net sync reasons...
	virtual Real getAnimationScrubScalar() const { return 0.0f;};
#endif
};

//-------------------------------------------------------------------------------------------------

class RenderCost
{
public:
	RenderCost() { clear(); }
	~RenderCost() { }

	void	clear() { m_drawCallCount = m_sortedMeshCount = m_boneCount = m_skinMeshCount = m_shadowDrawCount = 0; }
	void	addDrawCalls(int count) { m_drawCallCount += count; }
	void	addSortedMeshes(int count) { m_sortedMeshCount += count; }
	void	addSkinMeshes(int count) { m_skinMeshCount += count; }
	void	addBones(int count) { m_boneCount += count; }
	void	addShadowDrawCalls(int count) { m_shadowDrawCount += count; }

	int		getDrawCallCount() { return m_drawCallCount; }
	int		getSortedMeshCount() { return m_sortedMeshCount; }
	int		getSkinMeshCount() { return m_skinMeshCount; }
	int		getBoneCount() { return m_boneCount; }
	int		getShadowDrawCount() { return m_shadowDrawCount; }

protected:

	int		m_drawCallCount;
	int		m_sortedMeshCount;
	int		m_skinMeshCount;
	int		m_boneCount;
	int		m_shadowDrawCount;
};
