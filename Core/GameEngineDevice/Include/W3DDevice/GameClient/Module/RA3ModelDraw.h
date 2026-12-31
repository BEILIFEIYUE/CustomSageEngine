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
// RA3ModelDraw.h -- draw module for imported Red Alert 3 objects: one per draw
// module of the RA3 GameObject (ScriptedModelDraw and the modules built on it).
// It draws the RA3 models (W3DContainer) with the RA3 shaders (RA3Render).
//
//   Draw = RA3ModelDraw ModuleTag_RA3Draw0
//     GameObject = #A834DE42        ; the RA3 GameObject (instance id or name)
//     DrawModule = 0                ; which of its Draws
//     Model = #12345678             ; the default state's model, turret (for when
//     TurretBone = Bone_Turret      ;  the states cannot be read)
//     TurretPitchBone = Bone_turret_pitch
//   End
//
// The states are read from the GameObject at run time (client only, nothing of it
// reaches the logic): each ModelConditionState (model, turret, texture swaps) and
// AnimationState (animations and how they play, sub-object scripts) applies when
// all its ConditionsYes are set on the drawable; of those, the one with the most
// conditions wins (the first one on a tie). RA3 conditions the engine does not
// have make a state unreachable; STRUCTURE_UNPACKING is the engine's
// construction (its build-up animation follows the construction percentage).
//
// The models are not W3D render objects.  The scene draws them in two steps of
// its own flush (renderPass): the opaque parts together with the scene's opaque
// geometry, the blended parts before the scene's translucent polygons, so smoke
// and particles in front of a model are drawn over it.  Before both, the models
// that cast shadows draw their depth into the sun's shadow map
// (renderShadowCasters, from RA3Shadows).  They are picked with their geometry
// (pick).  (R10.4) After the scene, what is selected or under the mouse is drawn
// again into the stencil buffer for Red Alert 3's outlines (renderOutlines).
//
// The weapons' bones (R5.3): a state's WeaponLaunchBone is where the weapon's
// projectiles start (getProjectileLaunchOffset, read by the logic: from the
// model's rest pose, which is the same on every machine, with or without a
// display), its WeaponFireFXBone where its FireFX plays (handleWeaponFireFX).
// WeaponSlots says which Red Alert 3 weapon each engine slot is:
//     WeaponSlots = 1 0 2 0      ; PRIMARY = slot ID 1, PRIMARY_WEAPON; SECONDARY = slot ID 2, PRIMARY_WEAPON
// Several bones for one weapon, or a bone name with 01, 02... after it, are barrels.
// ---------------------------------------------------------------------------

#pragma once

#include "W3DDevice/GameClient/W3DWorldExtension.h"
#include "Common/DrawModule.h"
#include "Common/GameType.h"
#include "GameLogic/GhostObject.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "WWMath/matrix3d.h"

class CameraClass;
class Drawable;
class Object;
class Vector3;
namespace RA3Particles { struct Template; }

class RA3ModelDrawModuleData : public ModuleData
{
public:
	AsciiString m_gameObject;
	Int m_drawModule;
	AsciiString m_model;
	AsciiString m_turretBone;
	AsciiString m_turretPitchBone;
	AsciiString m_moveAnimation;
	AsciiString m_idleAnimation;
	enum { MAX_WEAPON_SLOTS = 12 };
	Int m_weaponSlotId[MAX_WEAPON_SLOTS];       ///< the RA3 weapon slot ID of engine slot n
	Int m_weaponOrdering[MAX_WEAPON_SLOTS];     ///< and the weapon in it (WeaponSlotType: PRIMARY_WEAPON...)
	Int m_weaponSlotCount;

	RA3ModelDrawModuleData() : m_drawModule(-1), m_weaponSlotCount(0) {}
	virtual void initFromSageDraw(const AsciiString &gameObject, Int drawModule, const AsciiString &model,
		const AsciiString &turretBone, const AsciiString &turretPitchBone,
		const Int *weaponSlotIds, const Int *weaponOrderings, Int weaponSlotCount) override
	{
		m_gameObject = gameObject;
		m_drawModule = drawModule;
		m_model = model;
		m_turretBone = turretBone;
		m_turretPitchBone = turretPitchBone;
		m_weaponSlotCount = 0;
		for (Int i = 0; i < weaponSlotCount && i < MAX_WEAPON_SLOTS; ++i)
		{
			m_weaponSlotId[i] = weaponSlotIds[i];
			m_weaponOrdering[i] = weaponOrderings[i];
			m_weaponSlotCount = i + 1;
		}
	}
	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseWeaponSlots(INI *ini, void *instance, void *store, const void *userData);
};

class RA3ModelDraw : public DrawModule, public WeaponBoneDrawInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ModelDraw, "RA3ModelDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ModelDraw, RA3ModelDrawModuleData )

public:
	RA3ModelDraw( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doDrawModule(const Matrix3D *transformMtx) override;
	virtual void setShadowsEnabled(Bool enable) override { m_castsShadow = enable; }
	virtual void releaseShadows() override {}
	virtual void allocateShadows() override {}
	virtual void setFullyObscuredByShroud(Bool fullyObscured) override { m_obscured = fullyObscured; }
	virtual void reactToTransformChange(const Matrix3D *oldMtx, const Coord3D *oldPos, Real oldAngle) override {}
	virtual void reactToGeometryChange() override {}
	virtual Bool isVisible() const override { return m_visibleFrame != 0; }

	virtual WeaponBoneDrawInterface* getWeaponBoneDrawInterface() override { return this; }
	virtual const WeaponBoneDrawInterface* getWeaponBoneDrawInterface() const override { return this; }

	// WeaponBoneDrawInterface: the weapons' bones
	virtual Bool getProjectileLaunchOffset(const ModelConditionFlags& condition, WeaponSlotType wslot, Int specificBarrelToUse,
		Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const override;
	virtual Bool handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const SageFXList* fxl, Real weaponSpeed,
		const Coord3D* victimPos, Real damageRadius) override;
	virtual Int getBarrelCount(WeaponSlotType wslot) const override;
	virtual Int getRestBonePositions(const ModelConditionFlags& condition, const char* boneNamePrefix, Int startIndex,
		Coord3D* positions, Matrix3D* transforms, Int maxBones) const override;
	/// CustomSageEngine (rules 4, E148 12-04, DRW-2: 8F40F0) see WeaponBoneDrawInterface
	virtual Int getLaunchTurretPivot(const ModelConditionFlags& condition, WeaponSlotType wslot, Coord3D* turretPos) const override;
	/// CustomSageEngine (rules 4, E154 12-05, the package 10 A2 / A3) see WeaponBoneDrawInterface
	virtual Int getDrawIndex() const override;
	virtual Int getRestBonePositionsFor(const ModelConditionFlags& condition, const char* boneNamePrefix, Int startIndex,
		Coord3D* positions, Matrix3D* transforms, Int maxBones) const override;
	virtual Bool chainsModules() const override;

	enum RenderPass { RENDER_OPAQUE = 1, RENDER_BLENDED = 2, RENDER_SHADOW = 4, RENDER_OUTLINE = 8 };
	/// draws one kind of parts of every RA3 model in view this frame (from the scene's flush)
	static void renderPass(CameraClass *camera, RenderPass pass);
	/// (V4, step 2) Red Alert 3 mode: the models in view this frame (but shrubs and trees) into the water's reflection, from
	/// its mirrored view (RA3Render::View; WaterReflection.scrapeh draws the units, structures, bridges and the solid and
	/// transparent bins there, not the props); while the water is drawn
	static void renderReflection(const void *view);
	/// (R10.4) Red Alert 3 mode: the outlines of the models in view this frame that are selected or under the mouse,
	/// marked for the glow the Vulkan backend draws around them (RA3Render::beginOutlines); after the scene's opaque
	/// parts are drawn, before endFrame (from W3DView::draw)
	static void renderOutlines(CameraClass *camera);
	/// (R10.5) Red Alert 3 mode: the loaded map's post effects (its PostEffectsChunk: bloom, colour lookup table; Red
	/// Alert 3's resolve curve always) on this frame's scene (RA3Render::setSceneGrade); from W3DView::draw with the
	/// outlines
	static void applyPostEffects();
	/// (R11) Red Alert 3 mode: the world of this frame is drawn in linear colours into the scene of floats (Red Alert 3's
	/// HDR frame target: RA3Render::setSceneLinear) until endFrame; its grade (applyPostEffects, always set then) turns
	/// them into the screen's. From W3DView::draw before the scene. CSE_RA3_HDR_OLD=1 (no scene of floats): nothing
	static void beginScene();
	/// (R10.12) Red Alert 3 mode: the placement grid (GameClient/RA3GameAPI.h RA3PlacementGrid) on the ground and the sea,
	/// with Red Alert 3's Decal effect (technique Alpha) and texture DecalBuildableSegment in UIDecalGrid's colours; from
	/// the scene's flush after the water, before the blended parts (the building being placed is drawn over it)
	static void renderPlacementGrid(CameraClass *camera);
	/// (R10.15) the radius cursor of what is aimed (RA3AimCursor) on the ground under the mouse
	static void renderRadiusCursor(CameraClass *camera);
	/// builds an RA3Render::View (`outView`) from `camera` for external scene passes
	static void buildRenderView(CameraClass *camera, void *outView);
	/// visits every non-obscured Drawable whose RA3ModelDraw was visible in the current render frame
	static void forEachVisibleDrawable(void (*fn)(const Drawable *draw, void *userData), void *userData);
	/// the models in view this frame that cast shadows, into the shadow map: `view` is an
	/// RA3Render::View from the sun (RA3Shadows, before the terrain and the models are drawn)
	static void renderShadowCasters(const void *view);
	/// the frame is drawn: the next doDrawModule calls collect the next one (from W3DView::draw)
	static void endFrame();
	/// the RA3-drawn drawable hit by a ray (start..end), nearest first; fraction along the ray. (R10.1) Only those a pick
	/// of that type (View.h PickType) may hit, as a W3D model's collision type says (W3DModelDraw: KindOf SELECTABLE,
	/// SHRUBBERY, MINE, FORCEATTACKABLE, none CLICK_THROUGH or dead): not the trees, the rocks, the cliffs
	static Drawable *pick(const Vector3 &start, const Vector3 &end, Real *fraction, UnsignedInt pickType);
	/// (E272 12-18, PICK_COLBOX) poses active drawables and picks along start..end for headless scenario verification
	static Drawable *scenarioPick(const Coord3D *start, const Coord3D *end, UnsignedInt pickType);
	/// where a weapon's bone of a drawable's RA3 model is now in the world: its WeaponFireFXBone, else its
	/// WeaponLaunchBone (beams, tracers: client only); false when it has none
	static Bool weaponBoneWorld(const Drawable *draw, WeaponSlotType wslot, Int barrel, Matrix3D &out);
	/// (8F43E0, E1) where its WeaponLaunchBone of that barrel is now; FALSE: it has none
	static Bool launchBoneWorld(const Drawable *draw, WeaponSlotType wslot, Int barrel, Matrix3D &out);
	/// where a bone of a drawable's RA3 model is now in the world (by name or "#hash")
	static Bool boneWorld(const Drawable *draw, const char *bone, Matrix3D &out);
	/// (R6.5) shows or hides a part of its model for good (a sub-object by name: SubObjectsUpgrade)
	void showPart(const char *name, Bool show);
	void xferLook(Xfer *xfer);		///< (0x90DF70) what of its look a saved game keeps
	/// (E153 12-05, package 9B Lua: LUA-3) a part shown (1) or hidden (0) for good by showPart, -1 never set
	Int partShown(const char *name) const;
	/// (Phase 6, CSE_RA3_DRAW_PARITY_P6_OLD: 703200 / 71BFD0 / 7A0810 / 6E1E80, E1) sets or queries bone visibility override
	void setDestructionBone(const char *boneName, Bool show);
	Bool flingPieces(const Coord3D &velocity);	///< a wreck's (DynamicsDraw) pieces thrown, units a second; FALSE: it is none
	Int destructionBoneShown(const char *boneName) const;
	Bool hasSubObject(const char *name) const;
	void onConstructionComplete();
	/// (R10.11) whether a drawable's RA3 models may show in the camera's view (their bounds where the drawable is now);
	/// true for one not drawn yet (its model not known), one drawn otherwise. For the drawables of the wider region of
	/// Red Alert 3's view (W3DView::getAxisAlignedViewRegion) outside Zero Hour's
	static Bool mayShow(const Drawable *draw, const CameraClass &camera);
	/// (2026-10-28) the engine slot that holds the RA3 weapon (slot ID, WeaponSlotType; -1 any) now, by the weapons the
	/// object has in its slots (a weapon set for an upgrade: the IFV's by who is inside, whose slots are not in
	/// WeaponSlots); -1 none
	static Int engineSlotNow(const RA3ModelDrawModuleData *d, const Object *obj, Int slotId, Int ordering);

	struct ExtraTreadSpec
	{
		std::string leftTrack;
		std::string rightTrack;
		float speedMult = 0.0f;
		float pivotSpeedFrac = 0.6f;
		float driveSpeedFrac = 0.3f;
	};
	struct ExtraDrawConfig
	{
		const RA3Particles::Template *leftDebrisSys = nullptr;
		const RA3Particles::Template *rightDebrisSys = nullptr;
		std::vector<ExtraTreadSpec> treads;
		std::vector<std::pair<std::string, std::string> > extraArticulationBones;
	};

	virtual Real queryObjectSpeedPerFrame(const Object *obj, const Drawable *draw) const;
	virtual Bool queryObjectMovingBackwards(const Object *obj) const;
	virtual Bool leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const;
	virtual const ExtraDrawConfig *getExtraDrawConfig() const { return nullptr; }

private:
	friend class RA3GhostSnapshot;
	void render(const void *view, RenderPass pass);
	/// (R11.4) the pose of this frame (its states, animation, place, colour), from the first render of the frame or a
	/// snapshot; nothing drawn
	void poseNow();
	/// the RA3 weapon (slot ID, WeaponSlotType) an engine slot is
	void ra3Weapon(WeaponSlotType wslot, Int &slotId, Int &ordering) const;
	Bool launchBone(WeaponSlotType wslot, Int barrel, Matrix3D &out) const;
	Bool weaponBone(WeaponSlotType wslot, Int barrel, Matrix3D &out) const;
	Bool fireFXBone(WeaponSlotType wslot, Int barrel, Matrix3D &out) const;	///< its WeaponFireFXBone's (8F7AA0)
	void pivotWorld(UnsignedInt container, Int pivot, Matrix3D &out) const;
	Bool namedBone(const char *bone, Matrix3D &out) const;

	Matrix3D m_transform;
	UnsignedInt m_visibleFrame;      ///< render frame it was last in view (0 = never)
	Bool m_obscured;
	Bool m_castsShadow;              ///< setShadowsEnabled (off: dying, detected stealth...)
	void *m_runtime;                 ///< the states and what plays now (RA3ModelDraw.cpp)
	RA3ModelDraw *m_nextDraw;        ///< all RA3 draw modules, for renderPass and pick
	RA3ModelDraw *m_prevDraw;
};

/// (R11.4) what a player last saw of a drawable's Red Alert 3 models: each of its RA3ModelDraw modules as it was drawn
/// then (its model, pose, colour, hidden parts, textures, look), drawn in its place while it is in the fog, and picked
/// there, instead of the drawable itself, which may change or be gone by then (W3DGhostObject keeps it, as Zero Hour's
/// snapshots of render objects). Client only: the logic never looks at it
class RA3GhostSnapshot : public ClientGhostSnapshot
{
public:
	/// the drawable's models now, seen by that player (posed now); null when none of them has a model
	static RA3GhostSnapshot *capture(Drawable *draw, Int playerIndex);
	virtual ~RA3GhostSnapshot() override;
	/// shown (for the local player) instead of the drawable, or not
	virtual void setShown(Bool shown) override;
	virtual Bool isShown() const override { return m_shown; }
	/// the object's colour then (Object::getIndicatorColor) and whether it was neutral to the player who saw it
	virtual UnsignedInt color() const override { return m_info.color; }
	virtual Bool wasNeutral() const override { return m_info.neutral; }
	/// all it recorded of the object then: also its team and player, health, construction
	virtual const GhostClientInfo &info() const override { return m_info; }
	/// the shown snapshot of an object (for the radar), or null
	static const RA3GhostSnapshot *shownFor(ObjectID object);
	/// draws one kind of parts of the shown snapshots (RA3ModelDraw::RenderPass; `view` an RA3Render::View)
	static void renderShown(const void *view, Int pass);
	/// the drawables of the shown snapshots that are selected or under the mouse (outlineOf: their mark): their outline
	/// marks (between RA3Render::beginOutlines and endOutlines); the marks drawn
	static UnsignedInt renderOutlines(const void *view, UnsignedInt (*outlineOf)(const Drawable *));
	/// the drawable of a shown snapshot hit by the ray nearer than *t (start + t dir), and that t; null: none
	static Drawable *pick(const Vector3 &start, const Vector3 &dir, Real &t, Bool (*pickable)(Drawable *, UnsignedInt),
	                      UnsignedInt pickType);
	/// the nearest shown one hit by the ray whose building is not there any more; FALSE: none
	static Bool pickGone(const Vector3 &start, const Vector3 &dir, ObjectID &object, GhostClientInfo &seen);
	static Bool anyShown() { return s_shown != nullptr; }

	struct Piece;

private:
	RA3GhostSnapshot();
	void drawPieces(const void *view, Int pass) const;
	std::vector<Piece> *m_pieces;
	DrawableID m_drawable;
	ObjectID m_object;
	GhostClientInfo m_info;
	Bool m_shown;
	RA3GhostSnapshot *m_prevShown, *m_nextShown;
	static RA3GhostSnapshot *s_shown;
};
