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

// RA3ModelDraw.cpp -- see RA3ModelDraw.h.

#include <array>
#include <windows.h>
#include "Common/SageTextCase.h"
#include "Common/LogicSwitch.h"
#include <stdlib.h>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameCommon.h"
#include "Common/Geometry.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Game.h"
#include "Common/Team.h"
#include "Common/SageAssetManager.h"
#include "Common/ModelState.h"
#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"
#include "Common/SageEnums.h"
#include "Common/SageTokenized.h"
#include "Common/SageW3D.h"
#include "Common/Thing.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Module/RA3AnimationSoundClientBehavior.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/RA3DrawScripts.h"
#include "GameClient/RA3GameAPI.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameClient/SelectionInfo.h"
#include "GameClient/View.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "Common/INI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "GameLogic/Module/RA3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Module/UpdateModule.h"
#include "Common/FramePacer.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Pathfinder.h"	// (rules 4, E148 12-04: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/RA3Scripts.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "W3DDevice/GameClient/RA3/RA3WaterRender.h"
#include "WW3D2/camera.h"
#include "WW3D2/ww3d.h"
#include "WWMath/matrix4.h"
#include "WWMath/sphere.h"
#include "gfxprogram.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Mover.h"
#include "W3DDevice/GameClient/RA3/RA3TrackMarks.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace
{
RA3ModelDraw *s_first = nullptr;
UnsignedInt s_frame = 1;            // render frame being collected by doDrawModule

bool isRauDrawTag(const AsciiString &s)
{
	return TheRauAssetManager != nullptr && Sage::isDualDrawTag(s.str());
}

Sage::Game gameForDrawTag(const AsciiString &s)
{
	if (isRauDrawTag(s))
		return Sage::dualGame();
	return TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame();
}

uint32_t idOf(const AsciiString &s)
{
	if (s.isEmpty())
		return 0;
	const char *p = Sage::drawObjectName(s.str());
	if (p[0] == '#')
		return (uint32_t)strtoul(p + 1, nullptr, 16);
	return Sage::instanceHash(p);
}

// --- the states of a draw module, read from the RA3 GameObject (shared by all its drawables) ---

enum AnimMode { MODE_MANUAL, MODE_LOOP, MODE_ONCE, MODE_LOOP_BACKWARDS, MODE_ONCE_BACKWARDS, MODE_LOOP_PINGPONG,
                MODE_PLAY_TO_FRAME, MODE_MATCH_UNPACKING };
enum ParseCondStateType { PARSE_NORMAL, PARSE_DEFAULT, PARSE_TRANSITION };
enum AnimStateFlag { FLAG_RANDOMSTART = 1, FLAG_START_FRAME_FIRST = 2, FLAG_START_FRAME_LAST = 3,
                     FLAG_RESTART_WHEN_COMPLETE = 4, FLAG_MAINTAIN_FRAME = 5 /* ..8 */,
                     FLAG_DO_NOT_PLAY_WHEN_UNPOWERED = 9, FLAG_ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT = 10,
                     FLAG_IGNORE_MOVEMENT_SPEED = 11 };

struct DrawStatusRule
{
	std::vector<Int> need, forbid;
	bool any = false;
};

struct Conditions
{
	ModelConditionFlags yes;
	Int count = 0;
	bool reachable = true;          // false: needs a condition the engine does not have
	bool unpacking = false;         // needs STRUCTURE_UNPACKING (the construction)
};

/// a particle system a state keeps going at a bone ("NONE": the object's origin)
struct ParticleBone
{
	std::string bone;
	const RA3Particles::Template *system = nullptr;
	bool follow = false;
	// (2026-10-28) OnlyIfOnWater / OnlyIfOnLand: made only where the object is over water / land then (a death's splash,
	// its dust)
	bool onlyOnWater = false, onlyOnLand = false;
	// (2026-10-28) PersistID: a system of the same id (and the same system) in the states before goes on (the jets'
	// trails into their damaged states)
	int persist = 0;
};

/// a weapon's bone (WeaponLaunchBone, WeaponFireFXBone): the RA3 weapon (WeaponSlotType, slot ID) and the bone
struct WeaponBone
{
	Int ordering = 0;
	Int slotId = 1;
	std::string bone;
};

struct FXEventEntry
{
	uint32_t fx = 0;                // FXList instance id
	int frame = 0;
	int frameStep = 0;
	int frameStop = 0;
	bool fireWhenSkipped = false;
	bool onlyOnLand = false;
	bool onlyOnWater = false;
	std::string bone;
};

struct LuaEventEntry
{
	int frame = 0;
	int trigger = 0;                // 0=TRIGGER_ONFRAME, 1=TRIGGER_ONSTATEENTER, 2=TRIGGER_ONSTATELEAVE
	std::string data;
};

struct ModelVariation
{
	const RA3Render::Model *model = nullptr;
	uint32_t container = 0;
	bool extraMesh = false;
};

struct ModelState
{
	Conditions cond;
	bool retainSubObjects = false;              // @RetainSubObjects (0x0090C3A0)
	std::vector<ParticleBone> particles;
	std::vector<FXEventEntry> fxEvents;         // ModelConditionState <FXEvent> (0x004837B0 +156, 0x00903020)
	const RA3Render::Model *model = nullptr;    // nullptr: nothing drawn in this state (first primary model, for logic rest bones)
	uint32_t container = 0;                     // its W3DContainer (the logic's bones come from it)
	std::vector<ModelVariation> variations;     // multiple <Model Name ExtraMesh/> entries (0x008E8F90)
	std::vector<ModelVariation> extraMeshes;    // <Model ExtraMesh="true"/> entries (0x009035F0)
	std::string turret, pitch;
	std::string skeleton, portraitImage, buttonImage, overrideTooltip;
	std::vector<std::string> subObjects;
	std::vector<RA3Render::TextureSwap> textures;
	std::vector<WeaponBone> launchBones, fireFXBones, recoilBones, muzzleFlashBones;
	// (rules 4, E148 12-04, DRW-3: 9099C0 / 909240 / 9002A0) the weapon bones as the original keeps them: per slot ID a column by
	// WeaponSlotType (PRIMARY_WEAPON = 0...), the default state's copied first and this state's cells written over it; a cell the
	// data writes with no bone is "" (kept)
	std::map<Int, std::vector<std::string>> launchTable, fireFXTable, recoilTable, muzzleFlashTable;
	// (rules 4, E148 12-04, DRW-2) its Turret entries: TurretID (-1 when not written, the XSD's), TurretNameKey; the default's when
	// it has none: CSE_RA3_TURRET_MERGE_OLD=1's (else turretsMerged)
	std::vector<std::pair<Int, std::string>> turrets;
	// CustomSageEngine (rules 4, E243 12-13, V1 TURRET_MERGE: R47-11 (a), 9099C0 / 9082F0, E1 + E2) the original's table: the default's m entries,
	// the first min(n, m) written over by this state's own n (the ones past m unseen: the original's oddity B-D1); hasMerged: a state
	// after the default (else its own, as turrets). getLaunchTurretPivot takes it under rules 4 (ra3TurretMergeOn)
	std::vector<std::pair<Int, std::string>> turretsMerged;
	bool hasMerged = false;
	struct TurretVisual
	{
		Int id = -1;
		std::string yaw, pitch;
		float artYaw = 0.0f, artPitch = 0.0f;
	};
	std::vector<TurretVisual> turretVisuals;
	// CustomSageEngine (rules 4, E154 12-05, the package 10 A3: DRW-4; 9003F0 / 9000E0 / 90C0A0, E1) the bones the logic may find in this state
	// (lower case): its weapon bones (launch, fire FX, and under ra3DrawXsdBonesOn recoil / muzzle flash), its Turret / TurretPitch names,
	// the module's ExtraPublicBone; each also as <name>01..99 (isPublicBone); StandardPublicBone is empty in Red Alert 3's data
	std::set<std::string> publicNames;
	const RA3Render::Material *material = nullptr;  ///< (2026-10-30) its Material / FXShader (null: the parts' own)
	/// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 39) its ShadowInfo when an ADDITIVE_DECAL / ALPHA_DECAL (Type 3 / 2; 0:
	/// none): a texture laid on the ground under the object (the repair drones' ring of a selected war factory, naval yard,
	/// airfield, crane; the Allied engineer's tent's healing range; the commandos' mark). Not taken from the default state
	/// (no data tells: its decals are each in a module of their own, whose default state has none. 9099C0, which makes a state from the default's,
	/// was not read for it)
	int decalType = 0;
	bool noShadow = false;
	const Sage::Asset *decalTexture = nullptr;
	const Sage::Asset *decalAdditionalTexture = nullptr;
	float decalSizeX = 0, decalSizeY = 0, decalOffsetX = 0, decalOffsetY = 0, decalOpacity = 1;
	float decalOpacityStart = 0, decalFadeIn = 0, decalFadeOut = 0, decalOpacityEnd = 0;
	bool decalHouseColor = false, decalLocalOnly = false, decalTurns = true;
};

struct AnimEntry
{
	const Sage::W3DAnimationData *anim = nullptr;   // nullptr: the rest pose
	std::string animName;                           // asset instanceName (CurDrawablePrevAnimation)
	std::string nickName;                           // @AnimNickName (0x0042A420 +20)
	int mode = MODE_LOOP;
	float absoluteTime = 0;         // seconds for the whole animation (0: its own rate)
	float distance = 0;             // @Distance (0x0042A420 +24, 0x008F3790: world units per cycle)
	float speedMin = 1, speedMax = 1;
	float priority = 1;             // (1.3.2) how likely it is picked among the state's (AnimationPriority: a weight)
	float blendTime = 5;            // (V4, step 2) AnimationBlendTime: frames (of 30 a second) from the pose before
	uint32_t flags = 0;             // @Flags on <Animation>, ORed into state flags
	bool mustCompleteBlend = false; // @AnimationMustCompleteBlend
	float fadeBeginFrame = -1.0f, fadeEndFrame = -1.0f;
	bool fadingIn = false;
	bool useWeaponTiming = false;   // @UseWeaponTiming (0x0090D620)
	Int weaponTimingOrdering = 0;   // @WeaponTimingOrdering
	Int weaponTimingSlotId = 1;     // @WeaponTimingSlotID
};

struct SubObjectCommand
{
	std::string name;               // upper case
	bool show = false;
	bool permanent = false;
};

/// (V4, step 3) one branch of an if / elseif chain of a state's script: `Prev == "A" and Prev ~= "B" or ...` (OR of ANDs;
/// none: else), then CurDrawableSetTransitionAnimState("T")
struct TransitionTerm
{
	bool equal = true;
	std::string name;               // upper case
};
struct TransitionBranch
{
	std::vector<std::vector<TransitionTerm>> any;
	std::string target;             // upper case
};

struct AnimState
{
	Conditions cond;
	std::vector<ParticleBone> particles;
	std::vector<FXEventEntry> fxEvents;
	std::vector<LuaEventEntry> luaEvents;
	std::vector<AnimEntry> anims;   // one is picked at random
	uint32_t flags = 0;             // AnimationStateFlag bits
	uint32_t enteringStateFX = 0;   // @EnteringStateFX (0x00488CC0 +92, 0x0090C1B0)
	bool shareAnimation = false;    // @ShareAnimation
	bool allowRepeatInRandomPick = false; // @AllowRepeatInRandomPick (0x008E9030)
	bool similarRestart = false;    // @SimilarRestart (0x0090C1B0)
	std::string animNickName;       // @AnimNickName on AnimationState
	std::vector<SubObjectCommand> script;
	// (V4, step 3) StateName (upper case); a transition (PARSE_TRANSITION: played between two states when a state's
	// script asks for it); the script's if chains that pick one by the state before (CurDrawablePrevAnimationState)
	std::string name;
	bool transition = false;
	std::vector<std::vector<TransitionBranch>> chains;
	// (2026-10-29) its StateName as the data writes it (CurDrawablePrevAnimationState's answer) and its script run as Lua
	// (RA3DrawScripts: 0 none)
	std::string rawName;
	int scriptId = 0;
	// (rules 4, E148 12-04, DRW-1 / DRW-5) FrameForPristineBonePositions (0 when not written); ParseCondStateType DEFAULT
	int pristineFrame = 0;
	bool isDefault = false;
};

/// (2026-10-29) the draw modules' scripts run as Lua (RA3DrawScripts); CSE_RA3_DRAW_LUA_OLD=1: the patterns picked out
/// of their text, as before (readScript, readTransitions)
bool luaDrawScripts()
{
	static const bool old = getenv("CSE_RA3_DRAW_LUA_OLD") && getenv("CSE_RA3_DRAW_LUA_OLD")[0] == '1';
	return !old;
}

/// CSE_RA3_DRAW_XSD_OLD=1, or not rules 4: tableBarrels and fillPublicNames keep launch+fireFX only, as before
bool ra3DrawXsdBonesOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DRAW_XSD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (R5.12) a sound at frames of an animation (the GameObject's AnimationSoundClientBehavior: footsteps, a body falling)
struct AnimSound
{
	uint32_t anim = 0;              // W3DAnimation instance id
	AsciiString sound;
	ModelConditionFlags required, excluded;
	std::vector<int> frames;
};

struct DrawStates
{
	std::vector<ModelState> models;
	std::vector<AnimState> anims;
	std::vector<AnimSound> sounds;
	int defaultAnim = -1;           // (rules 4, E148 12-04, DRW-5: 8E9240) the DEFAULT animation state, else the last with no conditions
	std::string name;               // for the log: "AlliedConstructionYard/1"
	std::string moduleTag;          // BaseModules.xsd @id (for CurDrawableHideModule / CurDrawableShowModule)
	DrawStatusRule statusRule;      // BaseModules.xsd <ObjectStatusValidation>
	bool isProp = false;            // W3DPropDraw: client model only, never answers logic WeaponBoneDrawInterface
	std::string attachBone;         // (R10.10) AttachToBoneInAnotherModule: drawn at that bone of another draw module
	bool disguise = false;          // (R10.15) InvertStealthOpacity with empty default model: the Mirage tank's disguise draw
	bool affectedByStealth = true;  // @AffectedByStealth (0x00493A50 +211, default true)
	bool invertStealthOpacity = false; // @InvertStealthOpacity (0x00493A50 +212, default false)
	bool okToChangeModelColor = false; // @OkToChangeModelColor (+196)
	bool animRequiresPower = true;  // @AnimationsRequirePower (+197, default true)
	bool useYAxisForTurretRotation = false; // @UseYAxisForTurretRotation (+198, default false)
	bool trackMarksOnlyWhenCorneringQuickly = false; // @TrackMarksOnlyWhenCorneringQuickly (+199)
	bool useProducerTexture = false; // @UseProducerTexture (+200)
	bool noRotate = false;          // @NoRotate (+201, default false)
	bool useFiringArcRotation = false; // @UseFiringArcRotation (+202, default false)
	bool unpickable = false;        // UseFiringArcRotation, or Selectable false (8EF5B0's last test, 8E9980)
	bool randomTextureFixedRandomIndex = false; // @RandomTextureFixedRandomIndex (+204)
	bool particleBonesCheckDrawable = false;    // @ParticleBonesCheckDrawable (+205)
	bool shadowForceDisable = false; // @ShadowForceDisable (+206)
	bool noShadows = false;         // @NoShadows on W3DScriptedModelDrawModuleData
	bool switchModelLODMode = false; // @SwitchModelLODMode (+207)
	bool staticModelLODMode = false; // @StaticModelLODMode (+208)
	bool showShadowWhileContained = false; // @ShowShadowWhileContained (+209)
	bool multiPlayerOnly = false;   // @MultiPlayerOnly (+210)
	bool highDetailOnly = false;    // @HighDetailOnly (+213)
	int minLODRequired = 0;         // @MinLODRequired
	float highDetailLODThreshold = 0.0f, lowDetailLODThreshold = 0.0f;
	float recoilInitSpeed = 2.0f;   // @InitialRecoilSpeed (+16)
	float recoilMaxDist = 3.0f;     // @MaxRecoilDistance (+20)
	float recoilDamping = 0.4f;     // @RecoilDamping (+24)
	float recoilSettle = 0.065f;    // @RecoilSettleSpeed (+28)
	float alphaFadeOuter = 0.0f;    // @AlphaCameraFadeOuterRadius (+148)
	float alphaFadeInner = 0.0f;    // @AlphaCameraFadeInnerRadius (+152)
	float alphaAtInner = 1.0f;      // @AlphaCameraAtInnerRadius (+156, percentage 100% -> 1.0)
	UnsignedInt birthFadeFrames = 0; // @BirthFadeTime (+160)
	std::string trackMarksLeftBone, trackMarksRightBone;
	const Sage::Asset *trackMarksTexture = nullptr;
	const RA3Particles::Template *wadingParticleSys = nullptr;
	uint32_t projectileFeedbackSlots = 0;
	ModelConditionFlags dependencySharedFlags;
	struct EmbedPortalEntry
	{
		int portalType = 0;
		std::string bonePrefix;
	};
	std::vector<EmbedPortalEntry> embedPortals;
	struct AttachModelOption
	{
		const RA3Render::Model *model = nullptr;
		float probability = 1.0f;
	};
	struct AttachModelEntry
	{
		Conditions cond;
		std::string bone;
		int slot = 0;
		std::vector<AttachModelOption> options;
	};
	std::vector<AttachModelEntry> attachModels;
	// W3DTruckDraw & W3DTankDraw shared tread scrolling and terrain particles
	struct TreadScrollEntry
	{
		std::string leftTrack, rightTrack;
		float speedMult = 1.0f;
		float pivotSpeedFrac = 0.6f;
		float driveSpeedFrac = 0.2f;
	};
	struct TerrainParticleEntry
	{
		int terrainClass = 0;
		Conditions reqCond;
		ModelConditionFlags forbidCond;
		const RA3Particles::Template *system = nullptr;		// one at each track's bone
	};
	bool isTruck = false;
	std::string tireBones[16]; // 0..5 steered front pairs (LF,RF,LF2,RF2,MLF,MRF), 6..15 rear/mid pairs (LR,RR,LR2,RR2,MLR,MRR,MLM,MRM,MLM2,MRM2)
	float tireRotMult = 1.0f;
	float tireRotMultFront = 1.0f;
	float powerslideRotAdd = 0.0f;
	std::string cabBone, trailerBone;
	float cabRotMult = 1.0f, trailerRotMult = 1.0f, rotDamping = 1.0f;
	bool isTank = false;
	struct ArticulationEntry
	{
		std::string bone, helperBone;
	};
	std::vector<ArticulationEntry> articulationBones;
	std::vector<TreadScrollEntry> treadScrollMaps;
	std::vector<TerrainParticleEntry> terrainParticles;
	float terrainParticleAccelMult = 1.0f;
	bool setAnimsToLastFrameOnConstructionComplete = true; // KW 1.02 +0x12B (0x007D3BBE, 0x007A89D8)
	// W3DSpotlightDraw
	bool isSpotlight = false;
	bool spotlightAlwaysOn = false; // KW 1.02 +0x134 (0x007D427D, 0x007D240A)
	float spotlightRefreshSec = 1.0f;
	float spotlightSweepSec = 1.0f;
	// W3DDynamicsDraw
	struct DynamicsBone
	{
		std::string bone;
		float mass = 1.0f, spin = 0.0f, bounce = 0.3f, friction = 0.5f, staticFriction = 0.5f, half = 2.0f;
		float halfSize[3] = {2.0f, 2.0f, 2.0f};  // the Box's; the others': half three times
		bool box = false, sphere = false;
		float linearDrag = 0.0f, angularDrag = 0.05f;
		int contactTag = 0;         // DynamicsContactTag (0x8DD3A0 / 0x8ED6B0)
		bool hasOffset = false;
		float offset[3] = {0, 0, 0};
		float rot[4] = {0, 0, 0, 1};
	};
	struct DynamicsJoint
	{
		std::string parentBone, childBone;
		bool hasParentPos = false, hasChildPos = false;
		float parentPos[3] = {0, 0, 0}, childPos[3] = {0, 0, 0};
		int swingType = 0;          // DynamicsJointSwingType: 0=LOCKED, 1=CONE, 2=HINGE, 3=AXLE, 4=FREE (0x00886240)
		float swingDisp = 0.0f, swingAngle = 0.0f;
		int twistType = 0;          // DynamicsJointTwistType: 0=LOCKED, 1=ARC, 2=FREE (0x00886240)
		float twistDisp = 0.0f, twistAngle = 0.0f;
		float inertiaOverride = 0.2f;
	};
	bool dynamics = false;
	bool dynamicsInitiallyActive = true;
	int dynamicsCollision = 0;
	int dynamicsDrawPriority = 2;   // DynamicsDrawPriority: 0=REMOVABLE, 1=REMOVE_ONLY_IF_NEEDED, 2=MUST_BE_DRAWN (default 2)
	int dynamicsLodPriority = 0;    // EffectsLODType: 0=VERY_LOW..4=ULTRA_HIGH (default 0)
	bool hasDynamicsUpdate = false;
	int dynamicsUpdateContactTag = 0;
	int dynamicsUpdateDrawPriority = 0;
	float dynamicsClearanceMaxHeight = 0.0f;
	float dynamicsMaxLifetime = 0.0f;
	std::vector<DynamicsBone> dynamicsBones;
	std::vector<DynamicsJoint> dynamicsJoints;
	float explodiness = 0, fling = 0, sapDelay = 0, sapTime = 0;
	std::vector<std::string> extraPublic;   // (rules 4, E154 12-05, A3: DRW-4) the module's ExtraPublicBone, lower case
};

std::map<std::pair<uint32_t, Int>, std::unique_ptr<DrawStates>> s_states[2];

/// the engine's bit for a RA3 model condition (-1: none); STRUCTURE_UNPACKING is the construction
Int engineCondition(const char *ra3Name)
{
	if (!strcmp(ra3Name, "STRUCTURE_UNPACKING"))
		return MODELCONDITION_PARTIALLY_CONSTRUCTED;
	return ModelConditionFlags::getSingleBitFromName(ra3Name);
}

/// a flag set's names: its set bits named from the game's enumeration ("" for a bit it does not name); CC3 and KW write
/// some as a string of names (a model condition or animation state's ConditionsYes, an animation state's Flags)
std::vector<std::string> flagNames(const Sage::TokenObject &t, const char *field, const Sage::EnumName *names, unsigned words)
{
	std::vector<std::string> out;
	const std::string s = t.isStructure() ? t.getString(field) : std::string();
	if (!s.empty())
	{
		size_t i = 0;
		while (i < s.size())
		{
			while (i < s.size() && isspace((unsigned char)s[i]))
				++i;
			size_t j = i;
			while (j < s.size() && !isspace((unsigned char)s[j]))
				++j;
			if (j > i && Sage::upperCase(s.substr(i, j - i)) != "NONE")   // ("NONE": no flag)
				out.push_back(Sage::upperCase(s.substr(i, j - i)));
			i = j;
		}
		return out;
	}
	const std::vector<uint32_t> bits = t.getFlags(field, words);
	for (size_t w = 0; w < bits.size(); ++w)
		for (int b = 0; b < 32; ++b)
			if (bits[w] >> b & 1)
			{
				const char *name = Sage::enumName(names, (int)(w * 32 + b));
				out.push_back(name ? name : "");
			}
	return out;
}

/// a value of a Red Alert 3 enumeration by its name (-1: none); the draw module's enumerations are read as Red Alert 3's
int ra3Value(const Sage::EnumName *table, const std::string &name)
{
	for (; table->name; ++table)
		if (name == table->name)
			return table->value;
	return -1;
}

/// (0.6) a model condition the engine does not have: in the log once
void logMissingCondition(const std::string &name)
{
	static std::set<std::string> logged;
	if (logged.insert(name).second)
		fprintf(stderr, "[ra3draw] model condition %s: the engine does not have it (its states are not drawn)\n",
		        name.empty() ? "(a bit with no name)" : name.c_str());
	RA3Game::gapConditionUnknown(name);
}

Conditions readConditions(const Sage::TokenObject &t)
{
	Conditions c;
	for (const std::string &name : flagNames(t, "ConditionsYes", Sage::ModelConditionNames, Sage::ModelConditionWords))
	{
		const Int bit = name.empty() ? -1 : engineCondition(name.c_str());
		if (bit < 0)
		{
			logMissingCondition(name);
			c.reachable = false;
			continue;
		}
		if (name == "STRUCTURE_UNPACKING")
			c.unpacking = true;
		if (!c.yes.test(bit))
		{
			c.yes.set(bit);
			++c.count;
		}
	}
	return c;
}

/// a structure field; CC3 and KW have a list of some (a model condition state's Model, Turret): the first
Sage::TokenObject single(const Sage::TokenObject &t, const char *field)
{
	Sage::TokenObject o = t.object(field);
	if (!o.valid() && t.isStructure())
	{
		const std::vector<Sage::TokenObject> l = t.list(field);
		if (!l.empty())
			o = l[0];
	}
	return o;
}

/// a name stored either as a string or as its hash ("#XXXXXXXX")
std::string nameOrHash(const Sage::TokenObject &o, const char *field)
{
	std::string s = o.getString(field);
	bool printable = !s.empty();
	for (char c : s)
		if ((unsigned char)c < 32 || (unsigned char)c > 126)
			printable = false;
	if (printable)
		return s;
	const uint32_t h = o.getU32(field);
	return h ? Sage::hashName(h) : std::string();
}

const Sage::Asset *reference(const Sage::TokenObject &o, const char *field, const char *type)
{
	if (const Sage::Asset *a = o.getRef(field))
		return a;
	const uint32_t h = o.getU32(field);
	if (!h)
		return nullptr;
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *found = mgr ? mgr->find(Sage::hash(type), h) : nullptr;
	return found ? found : SageAssetManager::findAny(Sage::hash(type), h);
}

void readWeaponBones(const Sage::TokenObject &st, const char *field, std::vector<WeaponBone> &out)
{
	for (const Sage::TokenObject &b : st.list(field))
	{
		WeaponBone w;
		w.ordering = b.getInt("WeaponSlotType", 0);
		w.slotId = b.getInt("WeaponSlotID", 1);
		w.bone = nameOrHash(b, "BoneName");
		if (!w.bone.empty())
			out.push_back(w);
	}
}

/// (rules 4, E148 12-04, DRW-3) a state's weapon bone cells as the data writes them, an empty bone too
void readWeaponCells(const Sage::TokenObject &st, const char *field, std::vector<WeaponBone> &out)
{
	for (const Sage::TokenObject &b : st.list(field))
	{
		WeaponBone w;
		w.ordering = b.getInt("WeaponSlotType", 0);
		w.slotId = b.getInt("WeaponSlotID", 1);
		w.bone = nameOrHash(b, "BoneName");
		out.push_back(w);
	}
}

/// (rules 4, E148 12-04, DRW-3: 9002A0) cells written over a table (a column grows to the WeaponSlotType written)
void writeWeaponCells(std::map<Int, std::vector<std::string>> &table, const std::vector<WeaponBone> &cells)
{
	for (const WeaponBone &w : cells)
	{
		if (w.ordering < 0 || w.ordering > 31)
			continue;
		std::vector<std::string> &column = table[w.slotId];
		if ((Int)column.size() <= w.ordering)
			column.resize(w.ordering + 1);
		column[w.ordering] = w.bone;
	}
}

void readParticleBones(const Sage::TokenObject &st, std::vector<ParticleBone> &out)
{
	for (const Sage::TokenObject &pb : st.list("ParticleSysBone"))
	{
		ParticleBone b;
		b.bone = nameOrHash(pb, "BoneName");
		if (const Sage::Asset *a = pb.getRef("FXParticleSystemTemplate"))
			b.system = RA3Particles::findTemplate(a->instanceId);
		else
			b.system = RA3Particles::findTemplate(pb.getU32("FXParticleSystemTemplate"));
		b.follow = pb.getBool("FollowBone");
		b.onlyOnWater = pb.getBool("OnlyIfOnWater");
		b.onlyOnLand = pb.getBool("OnlyIfOnLand");
		b.persist = pb.getInt("PersistID");
		if (b.system)
			out.push_back(b);
	}
}

/// CurDrawableShowSubObject("x"), CurDrawableHideSubObjectPermanently("x") ... of a state's script
void readScript(const std::string &script, std::vector<SubObjectCommand> &out)
{
	static const char *const CALLS[] = {"CurDrawableShowSubObjectPermanently", "CurDrawableHideSubObjectPermanently",
	                                    "CurDrawableShowSubObject", "CurDrawableHideSubObject"};
	size_t at = 0;
	while (at < script.size())
	{
		size_t best = std::string::npos;
		int which = -1;
		for (int k = 0; k < 4; ++k)
		{
			const size_t p = script.find(CALLS[k], at);
			if (p < best || (p == best && which >= 0 && strlen(CALLS[k]) > strlen(CALLS[which])))
			{
				best = p;
				which = k;
			}
		}
		if (best == std::string::npos)
			break;
		const size_t open = script.find('"', best), close = open == std::string::npos ? open : script.find('"', open + 1);
		at = best + strlen(CALLS[which]);
		if (close == std::string::npos)
			break;
		SubObjectCommand c;
		c.name = Sage::upperCase(script.substr(open + 1, close - open - 1));
		c.show = which == 0 || which == 2;
		c.permanent = which < 2;
		out.push_back(c);
		at = close + 1;
	}
}

/// (V4, step 3) the transitions a state's script picks: every `if <Prev conditions> then
/// CurDrawableSetTransitionAnimState("T") [elseif ... | else ...] end` (all 505 in Red Alert 3's data are of this form)
void readTransitions(const std::string &script, std::vector<std::vector<TransitionBranch>> &out)
{
	// tokens: names, "strings", == ~= ( ) ;
	std::vector<std::string> tok;
	for (size_t i = 0; i < script.size();)
	{
		const char c = script[i];
		if (c == '-' && i + 1 < script.size() && script[i + 1] == '-')
		{
			while (i < script.size() && script[i] != '\n')
				++i;
			continue;
		}
		if (isspace((unsigned char)c) || c == ';' || c == '(' || c == ')')
		{
			++i;
			continue;
		}
		if (c == '"')
		{
			const size_t e = script.find('"', i + 1);
			if (e == std::string::npos)
				break;
			tok.push_back("\"" + Sage::upperCase(script.substr(i + 1, e - i - 1)));
			i = e + 1;
			continue;
		}
		if ((c == '=' || c == '~') && i + 1 < script.size() && script[i + 1] == '=')
		{
			tok.push_back(std::string(1, c) + "=");
			i += 2;
			continue;
		}
		size_t e = i;
		while (e < script.size() && (isalnum((unsigned char)script[e]) || script[e] == '_' || script[e] == '.'))
			++e;
		if (e == i)
			++e;
		tok.push_back(script.substr(i, e - i));
		i = e;
	}
	std::vector<TransitionBranch> chain;
	bool inChain = false;
	for (size_t i = 0; i < tok.size(); ++i)
	{
		if (tok[i] == "if" || tok[i] == "elseif" || tok[i] == "else")
		{
			if (tok[i] == "if")
			{
				chain.clear();
				inChain = true;
			}
			if (!inChain)
				continue;
			TransitionBranch b;
			bool ok = true;
			if (tok[i] != "else")
			{
				// the condition up to "then"
				std::vector<TransitionTerm> group;
				size_t k = i + 1;
				for (; k < tok.size() && tok[k] != "then"; )
				{
					if (tok[k] == "and")
					{
						++k;
						continue;
					}
					if (tok[k] == "or")
					{
						b.any.push_back(group);
						group.clear();
						++k;
						continue;
					}
					if (k + 2 < tok.size() && tok[k] == "Prev" && (tok[k + 1] == "==" || tok[k + 1] == "~=") && tok[k + 2][0] == '"')
					{
						TransitionTerm t;
						t.equal = tok[k + 1] == "==";
						t.name = tok[k + 2].substr(1);
						group.push_back(t);
						k += 3;
						continue;
					}
					ok = false;
					++k;
				}
				b.any.push_back(group);
				i = k;
			}
			// the action: CurDrawableSetTransitionAnimState "T" before the next branch or the end
			for (size_t k = i + 1; k < tok.size() && tok[k] != "elseif" && tok[k] != "else" && tok[k] != "end"; ++k)
				if (tok[k] == "CurDrawableSetTransitionAnimState" && k + 1 < tok.size() && tok[k + 1][0] == '"')
					b.target = tok[k + 1].substr(1);
			if (ok && !b.target.empty())
				chain.push_back(b);
			else if (ok)
				chain.push_back(TransitionBranch());     // (a branch that sets none still ends the chain's search)
		}
		else if (tok[i] == "end" && inChain)
		{
			inChain = false;
			bool any = false;
			for (const TransitionBranch &b : chain)
				any |= !b.target.empty();
			if (any)
				out.push_back(chain);
			chain.clear();
		}
	}
}

/// (V4, step 3) the transition a state's script picks after the state `prev` (its StateName; "" none): the last chain
/// that sets one (each chain: its first branch that holds); -1 none
int transitionFor(const DrawStates &ds, const AnimState &st, const std::string &prev)
{
	std::string target;
	for (const std::vector<TransitionBranch> &chain : st.chains)
		for (const TransitionBranch &b : chain)
		{
			bool holds = b.any.empty();
			for (const std::vector<TransitionTerm> &group : b.any)
			{
				bool all = true;
				for (const TransitionTerm &t : group)
					all = all && ((prev == t.name) == t.equal);
				holds = holds || all;
			}
			if (holds)
			{
				if (!b.target.empty())
					target = b.target;
				break;
			}
		}
	if (target.empty())
		return -1;
	for (size_t i = 0; i < ds.anims.size(); ++i)
		if (ds.anims[i].transition && ds.anims[i].name == target)
			return (int)i;
	return -1;
}

/// (A3) a draw module's ExtraPublicBone (a StringList: the names apart by spaces, or as list items), lower case
std::vector<std::string> extraPublicOf(const Sage::TokenObject &d)
{
	std::vector<std::string> out;
	auto add = [&out](const std::string &text)
	{
		size_t p = 0;
		while (p < text.size())
		{
			while (p < text.size() && isspace((unsigned char)text[p]))
				++p;
			size_t q = p;
			while (q < text.size() && !isspace((unsigned char)text[q]))
				++q;
			if (q > p)
				out.push_back(Sage::lowerCase(text.substr(p, q - p)));
			p = q;
		}
	};
	add(d.getString("ExtraPublicBone"));
	for (uint32_t off : d.valueList("ExtraPublicBone"))
		add(d.stringAt(off));
	return out;
}

void readDrawStatusRule(const Sage::TokenObject &module, DrawStatusRule &rule)
{
	const Sage::TokenObject v = module.object("ObjectStatusValidation");
	if (!v.valid())
		return;
	const std::vector<uint32_t> need = v.getFlags("RequiredStatus", Sage::ObjectStatusWords);
	const std::vector<uint32_t> forbid = v.getFlags("ForbiddenStatus", Sage::ObjectStatusWords);
	for (const Sage::EnumName *e = Sage::ObjectStatusNames; e && e->name; ++e)
		if (e->value >= 0)
		{
			const size_t w = (size_t)e->value / 32;
			const uint32_t bit = 1u << (e->value % 32);
			const Int canon = RA3WeaponStatuses::statusIndex(e->name);
			if (canon < 0)
				continue;
			if (w < need.size() && (need[w] & bit))
				rule.need.push_back(canon);
			if (w < forbid.size() && (forbid[w] & bit))
				rule.forbid.push_back(canon);
		}
	rule.any = !rule.need.empty() || !rule.forbid.empty();
}

bool drawStatusAllows(const DrawStatusRule &rule, const Object *obj)
{
	if (!rule.any || !obj || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return true;
	static const Int isFiringIdx = RA3WeaponStatuses::statusIndex("IS_FIRING_WEAPON");
	for (Int i : rule.need)
		if (!RA3WeaponStatuses::isOn(obj, i) &&
		    !(i == isFiringIdx && obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON)))
			return false;
	for (Int i : rule.forbid)
		if (RA3WeaponStatuses::isOn(obj, i) ||
		    (i == isFiringIdx && obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON)))
			return false;
	return true;
}

void readFXEvents(const Sage::TokenObject &st, std::vector<FXEventEntry> &out)
{
	static const bool fxEventOld = getenv("CSE_RA3_FXEVENT_OLD") && getenv("CSE_RA3_FXEVENT_OLD")[0] == '1';
	if (fxEventOld)
		return;
	for (const Sage::TokenObject &ev : st.list("FXEvent"))
	{
		FXEventEntry fe;
		const Sage::Asset *fx = reference(ev, "Effect", "FXList");
		fe.fx = fx ? fx->instanceId : ev.getU32("Effect");
		fe.frame = ev.getInt("Frame", 0);
		fe.frameStep = ev.getInt("FrameStep", 0);
		fe.frameStop = ev.getInt("FrameStop", 0);
		fe.fireWhenSkipped = ev.getBool("FireWhenSkipped", false);
		fe.onlyOnLand = ev.getBool("OnlyIfOnLand", false);
		fe.onlyOnWater = ev.getBool("OnlyIfOnWater", false);
		fe.bone = nameOrHash(ev, "Bone");
		if (fe.fx)
			out.push_back(fe);
	}
}

/// (A3) a state's public names (ModelState::publicNames), once its bones are all read (the default's taken over)
void fillPublicNames(ModelState &m, const std::vector<std::string> &extra)
{
	for (const std::string &s : extra)
		m.publicNames.insert(s);
	for (const WeaponBone &b : m.launchBones)
		m.publicNames.insert(Sage::lowerCase(b.bone));
	for (const WeaponBone &b : m.fireFXBones)
		m.publicNames.insert(Sage::lowerCase(b.bone));
	for (const auto &cells : m.launchTable)
		for (const std::string &n : cells.second)
			if (!n.empty())
				m.publicNames.insert(Sage::lowerCase(n));
	for (const auto &cells : m.fireFXTable)
		for (const std::string &n : cells.second)
			if (!n.empty())
				m.publicNames.insert(Sage::lowerCase(n));
	if (ra3DrawXsdBonesOn())
	{
		for (const WeaponBone &b : m.recoilBones)
			m.publicNames.insert(Sage::lowerCase(b.bone));
		for (const WeaponBone &b : m.muzzleFlashBones)
			m.publicNames.insert(Sage::lowerCase(b.bone));
		for (const auto &cells : m.recoilTable)
			for (const std::string &n : cells.second)
				if (!n.empty())
					m.publicNames.insert(Sage::lowerCase(n));
		for (const auto &cells : m.muzzleFlashTable)
			for (const std::string &n : cells.second)
				if (!n.empty())
					m.publicNames.insert(Sage::lowerCase(n));
	}
	for (const std::pair<Int, std::string> &t : m.turrets)
		if (!t.second.empty())
			m.publicNames.insert(Sage::lowerCase(t.second));
	for (const ModelState::TurretVisual &tv : m.turretVisuals)
		if (!tv.pitch.empty())
			m.publicNames.insert(Sage::lowerCase(tv.pitch));
	if (!m.turret.empty())
		m.publicNames.insert(Sage::lowerCase(m.turret));
	if (!m.pitch.empty())
		m.publicNames.insert(Sage::lowerCase(m.pitch));
}

/// (A3: 9003F0) the logic may find this bone in that state: a public name, or one with two digits after it
bool isPublicBone(const ModelState &m, const char *name)
{
	const std::string n = Sage::lowerCase(name ? name : "");
	if (m.publicNames.count(n))
		return true;
	const size_t k = n.size();
	return k > 2 && isdigit((unsigned char)n[k - 1]) && isdigit((unsigned char)n[k - 2]) && m.publicNames.count(n.substr(0, k - 2)) > 0;
}

static bool cc3TiberiumRenderOn()
{
	// (getenv is slow on Windows: read once; env vars are start-up settings)
	static const bool old = getenv("CSE_CC3_TIBERIUM_RENDER_OLD") != nullptr && getenv("CSE_CC3_TIBERIUM_RENDER_OLD")[0] == '1';
	return Sage::tiberiumGame() && !old;
}

static void applyShadowInfo(const Sage::TokenObject &si, ModelState &m)
{
	if (!si.valid())
		return;
	const int type = (int)si.getInt("Type", 0);
	if (type == 0)
	{
		m.noShadow = true;
		return;
	}
	const bool isTiberiumRoot = cc3TiberiumRenderOn() && (type == 9 || type == 10);
	if ((type >= 2 && type <= 6) || isTiberiumRoot)
	{
		m.decalType = isTiberiumRoot ? 9 : type;
		m.decalTexture = reference(si, "Texture", "Texture");
		m.decalAdditionalTexture = isTiberiumRoot ? reference(si, "AdditionalTexture", "Texture") : nullptr;
		m.decalSizeX = si.getFloat("SizeX");
		m.decalSizeY = si.getFloat("SizeY");
		m.decalOffsetX = si.getFloat("OffsetX");
		m.decalOffsetY = si.getFloat("OffsetY");
		m.decalOpacity = si.has("OpacityPeak") ? si.getFloat("OpacityPeak") : 1.0f;
		m.decalOpacityStart = si.getFloat("OpacityStart", 0.0f);
		m.decalFadeIn = si.getFloat("OpacityFadeInTime", 0.0f);
		m.decalFadeOut = si.getFloat("OpacityFadeOutTime", 0.0f);
		m.decalOpacityEnd = si.getFloat("OpacityEnd", 0.0f);
		m.decalHouseColor = si.getBool("UseHouseColor");
		m.decalLocalOnly = si.getBool("LocalPlayerOnly");
		m.decalTurns = isTiberiumRoot ? true : (si.has("IsRotatingWithObject") ? si.getBool("IsRotatingWithObject") : true);
	}
}

const DrawStates *drawStates(uint32_t gameObjectId, Int index)
{
	const int slot = SageAssetManager::activeIsRau() ? 1 : 0;
	SageAssetManager *mgr = SageAssetManager::active();
	const std::pair<uint32_t, Int> key(gameObjectId, index);
	auto it = s_states[slot].find(key);
	if (it != s_states[slot].end())
		return it->second.get();
	std::unique_ptr<DrawStates> ds;
	const Sage::Asset *go = mgr ? mgr->find(Sage::hash("GameObject"), gameObjectId) : nullptr;
	if (!go && TheSageAssetManager && TheSageAssetManager != mgr)
		go = TheSageAssetManager->find(Sage::hash("GameObject"), gameObjectId);
	const std::vector<Sage::TokenObject> draws = go ? Sage::TokenObject::root(*go).list("Draws") : std::vector<Sage::TokenObject>();
	if (index >= 0 && index < (Int)draws.size())
	{
		ds.reset(new DrawStates);
		ds->name = std::string(go->instanceName()) + "/" + std::to_string(index);
		const Sage::TokenObject &d = draws[index];
		ds->moduleTag = nameOrHash(d, "Tag");
		if (ds->moduleTag.empty())
			ds->moduleTag = nameOrHash(d, "id");
		readDrawStatusRule(d, ds->statusRule);
		const Sage::TokenObject goRoot = Sage::TokenObject::root(*go);
		for (const Sage::TokenObject &bm : goRoot.list("Behaviors"))
		{
			if (bm.isType("DynamicsUpdate"))
			{
				ds->hasDynamicsUpdate = true;
				ds->dynamicsUpdateContactTag = bm.getInt("ContactTag", 0);
				ds->dynamicsUpdateDrawPriority = bm.getInt("DrawPriority", 0);
			}
		}
		const Sage::TokenObject goShadow = single(goRoot, "ShadowInfo");
		// W3DPropDraw / PropDraw (0x0042A780, 0x008E92E0): inherits DrawModuleData directly, single Model, falls back to GameObject ShadowInfo
		if (d.isType("W3DPropDraw") || d.isType("PropDraw"))
		{
			ds->isProp = true;
			ModelState m;
			if (const Sage::Asset *c = reference(d, "Model", "W3DContainer"))
			{
				m.container = c->instanceId;
				m.model = RA3Render::model(c->instanceId);
				m.variations.push_back({m.model, m.container, false});
			}
			applyShadowInfo(goShadow, m);
			ds->models.push_back(m);
			const DrawStates *r = ds.get();
			s_states[slot][key] = std::move(ds);
			return r;
		}
		// (R10.10) a tech building's flag: at its main model's BoneFlag01
		ds->attachBone = d.getString("AttachToBoneInAnotherModule");
		ds->affectedByStealth = d.getBool("AffectedByStealth", true);
		ds->invertStealthOpacity = d.getBool("InvertStealthOpacity", false);
		ds->okToChangeModelColor = d.getBool("OkToChangeModelColor", false);
		// CustomSageEngine (rules 4, E260 12-14: R51-78 / R51-89, 493A50, E2) read for ANIM_PAUSE and DRAW_PICKABLE (used only under rules 4)
		ds->animRequiresPower = d.getBool("AnimationsRequirePower", true);
		ds->useYAxisForTurretRotation = d.getBool("UseYAxisForTurretRotation", false);
		ds->trackMarksOnlyWhenCorneringQuickly = d.getBool("TrackMarksOnlyWhenCorneringQuickly", false);
		ds->useProducerTexture = d.getBool("UseProducerTexture", false);
		ds->noRotate = d.getBool("NoRotate", false);
		ds->useFiringArcRotation = d.getBool("UseFiringArcRotation", false);
		ds->unpickable = ds->useFiringArcRotation || !d.getBool("Selectable", true);
		ds->randomTextureFixedRandomIndex = d.getBool("RandomTextureFixedRandomIndex", false);
		ds->particleBonesCheckDrawable = d.getBool("ParticleBonesCheckDrawable", false);
		ds->shadowForceDisable = d.getBool("ShadowForceDisable", false);
		ds->noShadows = d.getBool("NoShadows", false);
		ds->switchModelLODMode = d.getBool("SwitchModelLODMode", false);
		ds->staticModelLODMode = d.getBool("StaticModelLODMode", false);
		ds->showShadowWhileContained = d.getBool("ShowShadowWhileContained", false);
		ds->multiPlayerOnly = d.getBool("MultiPlayerOnly", false);
		ds->highDetailOnly = d.getBool("HighDetailOnly", false);
		ds->minLODRequired = d.getInt("MinLODRequired", 0);
		ds->highDetailLODThreshold = d.getFloat("HighDetailLODThreshold", 0.0f);
		ds->lowDetailLODThreshold = d.getFloat("LowDetailLODThreshold", 0.0f);
		ds->recoilInitSpeed = d.getFloat("InitialRecoilSpeed", 2.0f);
		ds->recoilMaxDist = d.getFloat("MaxRecoilDistance", 3.0f);
		ds->recoilDamping = d.getFloat("RecoilDamping", 0.4f);
		ds->recoilSettle = d.getFloat("RecoilSettleSpeed", 0.065f);
		ds->alphaFadeOuter = d.getFloat("AlphaCameraFadeOuterRadius", 0.0f);
		ds->alphaFadeInner = d.getFloat("AlphaCameraFadeInnerRadius", 0.0f);
		ds->alphaAtInner = d.getFloat("AlphaCameraAtInnerRadius", 1.0f);
		ds->birthFadeFrames = (UnsignedInt)std::max(0, (int)d.getInt("BirthFadeTime", 0));
		ds->trackMarksTexture = reference(d, "TrackMarks", "Texture");
		ds->trackMarksLeftBone = nameOrHash(d, "TrackMarksLeftBone");
		ds->trackMarksRightBone = nameOrHash(d, "TrackMarksRightBone");
		if (const Sage::Asset *wp = reference(d, "WadingParticleSys", "FXParticleSystemTemplate"))
			ds->wadingParticleSys = RA3Particles::findTemplate(wp->instanceId);
		else if (const uint32_t wpId = d.getU32("WadingParticleSys"))
			ds->wadingParticleSys = RA3Particles::findTemplate(wpId);
		{
			const std::vector<uint32_t> pfb = d.getFlags("ProjectileBoneFeedbackEnabledSlots", 1);
			if (!pfb.empty())
				ds->projectileFeedbackSlots = pfb[0];
			for (const std::string &fn : flagNames(d, "DependencySharedModelFlags", Sage::ModelConditionNames, Sage::ModelConditionWords))
			{
				const Int bit = fn.empty() ? -1 : engineCondition(fn.c_str());
				if (bit >= 0)
					ds->dependencySharedFlags.set(bit);
			}
		}
		for (const Sage::TokenObject &ep : d.list("EmbedPortal"))
		{
			DrawStates::EmbedPortalEntry e;
			e.portalType = ep.getInt("PortalType", 0);
			e.bonePrefix = nameOrHash(ep, "BonePrefix");
			ds->embedPortals.push_back(e);
		}
		for (const Sage::TokenObject &am : d.list("AttachModel"))
		{
			DrawStates::AttachModelEntry e;
			for (const std::string &fn : flagNames(am, "FlagMask", Sage::ModelConditionNames, Sage::ModelConditionWords))
			{
				const Int bit = fn.empty() ? -1 : engineCondition(fn.c_str());
				if (bit < 0)
					e.cond.reachable = false;
				else if (!e.cond.yes.test(bit))
				{
					e.cond.yes.set(bit);
					++e.cond.count;
				}
			}
			e.bone = nameOrHash(am, "Bone");
			e.slot = am.getInt("Slot", 0);
			for (const Sage::TokenObject &mo : am.list("Model"))
			{
				if (const Sage::Asset *mc = reference(mo, "Object", "W3DContainer"))
					if (const RA3Render::Model *rm = RA3Render::model(mc->instanceId))
						e.options.push_back({rm, std::max(0.0f, mo.getFloat("Probability", 1.0f))});
			}
			if (e.cond.reachable && !e.options.empty())
				ds->attachModels.push_back(e);
		}
		// (rules 4, E154 12-05, the package 10 A3: DRW-4) its ExtraPublicBone
		ds->extraPublic = extraPublicOf(d);
		// Shared helper for W3DTruckDraw / W3DTankDraw TreadScrollingMap & TreadTerrainParticles
		auto readTreadsAndTerrainParticles = [&](const Sage::TokenObject &mod)
		{
			for (const Sage::TokenObject &tm : mod.list("TreadScrollingMap"))
			{
				DrawStates::TreadScrollEntry te;
				te.leftTrack = nameOrHash(tm, "LeftTrack");
				te.rightTrack = nameOrHash(tm, "RightTrack");
				te.speedMult = tm.getFloat("SpeedMultiplier", 1.0f);
				te.pivotSpeedFrac = tm.getFloat("TreadPivotSpeedFraction", 0.6f);
				te.driveSpeedFrac = tm.getFloat("TreadDriveSpeedFraction", 0.2f);
				if (!te.leftTrack.empty() || !te.rightTrack.empty())
					ds->treadScrollMaps.push_back(te);
			}
			if (const Sage::Asset *tpm = reference(mod, "TreadTerrainParticles", "TerrainParticleMapping"))
			{
				const Sage::TokenObject root = Sage::TokenObject::root(*tpm);
				ds->terrainParticleAccelMult = root.getFloat("AccelerationMultiplier", 1.0f);
				for (const Sage::TokenObject &en : root.list("Mapping"))
				{
					DrawStates::TerrainParticleEntry pe;
					pe.terrainClass = en.getInt("TerrainClass", 0);
					for (const std::string &fn : flagNames(en, "RequiredModelConditions", Sage::ModelConditionNames, Sage::ModelConditionWords))
					{
						const Int bit = fn.empty() ? -1 : engineCondition(fn.c_str());
						if (bit < 0)
							pe.reqCond.reachable = false;
						else
							pe.reqCond.yes.set(bit);
					}
					for (const std::string &fn : flagNames(en, "ForbiddenModelConditions", Sage::ModelConditionNames, Sage::ModelConditionWords))
					{
						const Int bit = fn.empty() ? -1 : engineCondition(fn.c_str());
						if (bit >= 0)
							pe.forbidCond.set(bit);
					}
					if (const Sage::Asset *a = reference(en, "ParticleSystem", "FXParticleSystemTemplate"))
						pe.system = RA3Particles::findTemplate(a->instanceId);
					if (pe.reqCond.reachable && pe.system)
						ds->terrainParticles.push_back(pe);
				}
			}
		};
		// W3DTruckDraw (0x00494510, 0x008EA2F0, 0x00910230)
		if (d.isType("W3DTruckDraw") || d.isType("TruckDraw"))
		{
			ds->isTruck = true;
			static const char *const TIRE_FIELDS[16] = {
				"LeftFrontTireBone", "RightFrontTireBone", "LeftFrontTireBone2", "RightFrontTireBone2",
				"MidLeftFrontTireBone", "MidRightFrontTireBone",
				"LeftRearTireBone", "RightRearTireBone", "LeftRearTireBone2", "RightRearTireBone2",
				"MidLeftRearTireBone", "MidRightRearTireBone",
				"MidLeftMidTireBone", "MidRightMidTireBone", "MidLeftMidTireBone2", "MidRightMidTireBone2"
			};
			for (int ti = 0; ti < 16; ++ti)
				ds->tireBones[ti] = nameOrHash(d, TIRE_FIELDS[ti]);
			ds->tireRotMult = d.getFloat("TireRotationMultiplier", 1.0f);
			ds->tireRotMultFront = d.has("TireRotationMultiplierFront") ? d.getFloat("TireRotationMultiplierFront", 1.0f) : ds->tireRotMult;
			if (ds->tireRotMultFront == 1.0f && !d.has("TireRotationMultiplierFront"))
				ds->tireRotMultFront = ds->tireRotMult;
			ds->powerslideRotAdd = d.getFloat("PowerslideRotationAddition", 0.0f);
			ds->cabBone = nameOrHash(d, "CabBone");
			ds->trailerBone = nameOrHash(d, "TrailerBone");
			ds->cabRotMult = d.getFloat("CabRotationMultiplier", 1.0f);
			ds->trailerRotMult = d.getFloat("TrailerRotationMultiplier", 1.0f);
			ds->rotDamping = d.getFloat("RotationDamping", 1.0f);
			readTreadsAndTerrainParticles(d);
		}
		// W3DTankDraw (0x00494420, 0x00903A00, 0x008F8860)
		if (d.isType("W3DTankDraw") || d.isType("TankDraw"))
		{
			ds->isTank = true;
			for (const Sage::TokenObject &ab : d.list("ArticulationBone"))
			{
				DrawStates::ArticulationEntry ae;
				ae.bone = nameOrHash(ab, "ArticulationBoneName");
				ae.helperBone = nameOrHash(ab, "ArticulationHelperBoneName");
				if (!ae.bone.empty() && !ae.helperBone.empty())
					ds->articulationBones.push_back(ae);
			}
			readTreadsAndTerrainParticles(d);
		}
		ds->setAnimsToLastFrameOnConstructionComplete = d.getBool("SetAnimsToLastFrameOnConstructionComplete", true);
		// W3DSpotlightDraw (0x00494CE0, 0x008F8500, 0x008F81D0)
		if (d.isType("W3DSpotlightDraw") || d.isType("SpotlightDraw"))
		{
			ds->isSpotlight = true;
			ds->spotlightAlwaysOn = d.getBool("AlwaysOn", false);
			ds->spotlightRefreshSec = std::max(0.05f, d.getFloat("RefreshTime", 1.0f));
			ds->spotlightSweepSec = std::max(0.05f, d.getFloat("SweepTime", 1.0f));
		}
		// (R10.18) a wreck's pieces (W3DDynamicsDraw)
		if (d.isType("DynamicsDraw") || d.isType("W3DDynamicsDraw"))
		{
			ds->dynamics = true;
			ds->dynamicsInitiallyActive = d.getBool("InitiallyActive", true);
			ds->dynamicsCollision = d.getInt("Collision", 0);
			ds->dynamicsDrawPriority = d.getInt("DrawPriority", 2);
			ds->dynamicsLodPriority = d.getInt("LODPriority", 0);
			ds->dynamicsClearanceMaxHeight = d.getFloat("ClearanceMaxHeight", 0.0f);
			ds->explodiness = d.getFloat("Explodiness");
			ds->fling = d.getFloat("FlingPerturbation");
			const Sage::TokenObject life = d.object("Lifetime");
			if (life.valid())
			{
				ds->sapDelay = life.has("UpdateDelay") ? life.getFloat("UpdateDelay") : life.getFloat("Delay");
				ds->sapTime = life.has("FadeStart") ? life.getFloat("FadeStart") : life.getFloat("FadeTime");
				ds->dynamicsMaxLifetime = life.getFloat("MaxLifetime", 0.0f);
			}
			auto readDynVec3 = [](const Sage::TokenObject &o, const char *field, float out[3]) -> bool
			{
				if (!o.valid())
					return false;
				const Sage::TokenObject sub = o.object(field);
				if (sub.valid() && (sub.has("x") || sub.has("y") || sub.has("z")))
				{
					out[0] = sub.getFloat("x");
					out[1] = sub.getFloat("y");
					out[2] = sub.getFloat("z");
					return true;
				}
				if (const uint32_t off = o.offset(field))
				{
					out[0] = o.floatAt(off);
					out[1] = o.floatAt(off + 4);
					out[2] = o.floatAt(off + 8);
					return true;
				}
				return false;
			};
			auto readDynQuat = [](const Sage::TokenObject &o, const char *field, float out[4]) -> bool
			{
				if (!o.valid())
					return false;
				const Sage::TokenObject sub = o.object(field);
				if (sub.valid() && (sub.has("w") || sub.has("x") || sub.has("y") || sub.has("z")))
				{
					out[0] = sub.getFloat("x");
					out[1] = sub.getFloat("y");
					out[2] = sub.getFloat("z");
					out[3] = sub.getFloat("w", 1.0f);
					return true;
				}
				if (const uint32_t off = o.offset(field))
				{
					out[0] = o.floatAt(off);
					out[1] = o.floatAt(off + 4);
					out[2] = o.floatAt(off + 8);
					out[3] = o.floatAt(off + 12);
					return true;
				}
				return false;
			};
			const Sage::TokenObject set = d.object("BoneVolumes");
			for (const Sage::TokenObject &bv : set.valid() ? set.list("BoneVolume") : d.list("BoneVolume"))
			{
				DrawStates::DynamicsBone b;
				b.bone = nameOrHash(bv, "BoneName");
				if (b.bone.empty())
					continue;
				b.mass = std::max(0.01f, bv.getFloat("Mass", 1.0f));
				b.spin = bv.getFloat("Spinniness", 0.0f);
				b.linearDrag = std::max(0.0f, std::min(1.0f, bv.getFloat("LinearDrag", 0.0f)));
				b.angularDrag = std::max(0.0f, std::min(1.0f, bv.getFloat("AngularDrag", 0.05f)));
				b.contactTag = bv.getInt("ContactTag", 0);
				b.bounce = bv.has("Bounce") ? bv.getFloat("Bounce", 0.3f) : bv.getFloat("Bounciness", 0.3f);
				b.friction = bv.has("DynamicFriction") ? bv.getFloat("DynamicFriction", 0.5f) : bv.getFloat("KineticFriction", 0.5f);
				b.staticFriction = bv.getFloat("StaticFriction", b.friction);
				// (each a list, most of them empty: object() takes an empty one for a shape)
				auto firstOf = [&bv](const char *kind)
				{
					const std::vector<Sage::TokenObject> all = bv.list(kind);
					return all.empty() ? Sage::TokenObject() : all.front();
				};
				const Sage::TokenObject box = firstOf("Box"), sphere = firstOf("Sphere");
				const Sage::TokenObject capsule = firstOf("Capsule"), cylinder = firstOf("Cylinder");
				const Sage::TokenObject triangle = firstOf("Triangle");
				Sage::TokenObject shape;
				if (box.valid())
				{
					shape = box;
					b.half = std::max(0.5f, std::min(box.getFloat("HalfSizeX"), std::min(box.getFloat("HalfSizeY"), box.getFloat("HalfSizeZ"))));
					b.halfSize[0] = box.getFloat("HalfSizeX");
					b.halfSize[1] = box.getFloat("HalfSizeY");
					b.halfSize[2] = box.getFloat("HalfSizeZ");
					b.box = true;
				}
				else if (sphere.valid())
				{
					shape = sphere;
					b.sphere = true;
					b.half = std::max(0.5f, sphere.getFloat("Radius"));
				}
				else if (capsule.valid())
				{
					shape = capsule;
					b.half = std::max(0.5f, std::min(capsule.getFloat("Radius", 1.0f), std::max(0.5f, capsule.getFloat("HalfLength", capsule.getFloat("Radius", 1.0f)))));
				}
				else if (cylinder.valid())
				{
					shape = cylinder;
					b.half = std::max(0.5f, std::min(cylinder.getFloat("Radius", 1.0f), std::max(0.5f, cylinder.getFloat("HalfLength", cylinder.getFloat("Radius", 1.0f)))));
				}
				else if (triangle.valid())
				{
					shape = triangle;
					b.half = std::max(0.5f, bv.getFloat("EdgeRadius", 0.5f));
				}
				if (!box.valid())
					b.halfSize[0] = b.halfSize[1] = b.halfSize[2] = b.half;
				b.hasOffset = readDynVec3(shape, "Translation", b.offset) || readDynVec3(bv, "Translation", b.offset);
				if (!readDynQuat(shape, "Rotation", b.rot))
					readDynQuat(bv, "Rotation", b.rot);
				const float qn = sqrtf(b.rot[0] * b.rot[0] + b.rot[1] * b.rot[1] + b.rot[2] * b.rot[2] + b.rot[3] * b.rot[3]);
				if (qn > 1e-5f)
					for (int c = 0; c < 4; ++c)
						b.rot[c] /= qn;
				else
				{
					b.rot[0] = b.rot[1] = b.rot[2] = 0.0f;
					b.rot[3] = 1.0f;
				}
				ds->dynamicsBones.push_back(b);
			}
			// RAU 1.0 E2: W3DDynamicsDraw::createJoints (0x008A69C0 -> 0x00886240) parses Joints/Joint/Frame(Child, Parent) and Limits.
			const Sage::TokenObject jset = d.object("Joints");
			for (const Sage::TokenObject &jv : jset.valid() ? jset.list("Joint") : d.list("Joint"))
			{
				DrawStates::DynamicsJoint j;
				const Sage::TokenObject frame = jv.object("Frame");
				const Sage::TokenObject parent = frame.valid() ? frame.object("Parent") : jv.object("Parent");
				const Sage::TokenObject child = frame.valid() ? frame.object("Child") : jv.object("Child");
				j.parentBone = parent.valid() ? nameOrHash(parent, "BoneName") : nameOrHash(jv, "BoneName1");
				j.childBone = child.valid() ? nameOrHash(child, "BoneName2").empty() ? nameOrHash(child, "BoneName") : nameOrHash(child, "BoneName2") : nameOrHash(jv, "BoneName2");
				if (j.parentBone.empty() || j.childBone.empty())
					continue;
				j.hasParentPos = readDynVec3(parent, "Position", j.parentPos);
				j.hasChildPos = readDynVec3(child, "Position", j.childPos);
				const Sage::TokenObject lim = jv.object("Limits");
				if (lim.valid())
				{
					j.swingType = lim.getInt("SwingType", 0);
					j.swingDisp = std::max(0.0f, lim.getFloat("SwingDisplacementLimit", 0.0f));
					j.swingAngle = std::max(0.0f, lim.getFloat("SwingAngleLimit", 0.0f));
					j.twistType = lim.getInt("TwistType", 0);
					j.twistDisp = std::max(0.0f, lim.getFloat("TwistDisplacementLimit", 0.0f));
					j.twistAngle = std::max(0.0f, lim.getFloat("TwistAngleLimit", 0.0f));
					j.inertiaOverride = std::max(0.01f, lim.getFloat("InertiaOverride", 0.2f));
				}
				ds->dynamicsJoints.push_back(j);
			}
		}
		int defaultModel = -1;
		unsigned unreachable = 0;
		for (const Sage::TokenObject &st : d.list("ModelConditionState"))
		{
			ModelState m;
			m.cond = readConditions(st);
			m.retainSubObjects = st.getBool("RetainSubObjects", false);
			m.skeleton = nameOrHash(st, "Skeleton");
			m.portraitImage = st.getString("PortraitImage");
			m.buttonImage = st.getString("ButtonImage");
			m.overrideTooltip = st.getString("OverrideTooltip");
			for (const Sage::TokenObject &so : st.list("SubObject"))
			{
				const std::string subName = nameOrHash(so, "SubObjectName");
				if (!subName.empty())
					m.subObjects.push_back(subName);
			}
			if (st.getInt("ParseCondStateType", PARSE_NORMAL) == PARSE_TRANSITION)
				m.cond.reachable = false;
			// Multiple <Model Name="..." ExtraMesh="..."/> entries (0x0041D8E0, 0x008E8F90, 0x009035F0)
			std::vector<Sage::TokenObject> modelList = st.list("Model");
			if (modelList.empty())
			{
				const Sage::TokenObject singleModel = st.object("Model");
				if (singleModel.valid())
					modelList.push_back(singleModel);
			}
			bool inherit = modelList.empty();
			for (const Sage::TokenObject &mo : modelList)
			{
				const bool extra = mo.getBool("ExtraMesh", false);
				const Sage::Asset *c = reference(mo, "Name", "W3DContainer");
				const uint32_t cid = c ? c->instanceId : 0;
				const RA3Render::Model *rm = cid ? RA3Render::model(cid) : nullptr;
				if (extra)
				{
					if (rm)
						m.extraMeshes.push_back({rm, cid, true});
				}
				else
				{
					m.variations.push_back({rm, cid, false});
					if (!m.container && cid)
					{
						m.container = cid;
						m.model = rm;
					}
				}
			}
			const Sage::TokenObject model = single(st, "Model");
			// (2026-10-28) CSE_RA3_PARTICLEBONES=2: a model named that is not loaded, and what the name is
			static const bool psbLog = getenv("CSE_RA3_PARTICLEBONES") && getenv("CSE_RA3_PARTICLEBONES")[0] == '2';
			if (psbLog && model.valid() && !m.model)
			{
				const Sage::Asset *c = model.getRef("Name");
				const uint32_t h = c ? c->instanceId : model.getU32("Name");
				std::string kinds;
				static const char *const TYPES[] = {"W3DContainer", "W3DMesh", "W3DHierarchy", "W3DCollisionBox", "W3DAnimation"};
				for (const char *t : TYPES)
					if (mgr && mgr->find(Sage::hash(t), h))
						kinds += std::string(" ") + t;
				fprintf(stderr, "[ra3psb] model %s state %u: %s (%08X) not loaded; assets of that id:%s\n", ds->name.c_str(),
				        (unsigned)ds->models.size(), c ? c->name : "-", h, kinds.empty() ? " none" : kinds.c_str());
			}
			const Sage::TokenObject tu = single(st, "Turret");
			if (tu.valid())
			{
				m.turret = nameOrHash(tu, "TurretNameKey");
				m.pitch = nameOrHash(tu, "TurretPitch");
			}
			readParticleBones(st, m.particles);
			readFXEvents(st, m.fxEvents);
			readWeaponBones(st, "WeaponLaunchBone", m.launchBones);
			readWeaponBones(st, "WeaponFireFXBone", m.fireFXBones);
			readWeaponBones(st, "WeaponRecoilBone", m.recoilBones);
			readWeaponBones(st, "WeaponMuzzleFlash", m.muzzleFlashBones);
			// (rules 4, E148 12-04, DRW-2 / DRW-3) its Turret entries and weapon bone cells (written over the default's below)
			std::vector<WeaponBone> ownLaunch, ownFireFX, ownRecoil, ownMuzzle;
			readWeaponCells(st, "WeaponLaunchBone", ownLaunch);
			readWeaponCells(st, "WeaponFireFXBone", ownFireFX);
			readWeaponCells(st, "WeaponRecoilBone", ownRecoil);
			readWeaponCells(st, "WeaponMuzzleFlash", ownMuzzle);
			{
				std::vector<Sage::TokenObject> entries = st.list("Turret");
				if (entries.empty() && tu.valid())
					entries.push_back(tu);
				for (const Sage::TokenObject &te : entries)
				{
					m.turrets.push_back(std::make_pair((Int)te.getInt("TurretID", -1), nameOrHash(te, "TurretNameKey")));
					ModelState::TurretVisual tv;
					tv.id = (Int)te.getInt("TurretID", -1);
					tv.yaw = nameOrHash(te, "TurretNameKey");
					tv.pitch = nameOrHash(te, "TurretPitch");
					tv.artYaw = te.getFloat("TurretArtAngle", 0.0f);
					tv.artPitch = te.getFloat("TurretArtPitch", 0.0f);
					m.turretVisuals.push_back(tv);
				}
			}
			for (const Sage::TokenObject &tx : st.list("Texture"))
			{
				const Sage::Asset *original = reference(tx, "Original", "Texture");
				const Sage::Asset *replacement = reference(tx, "New", "Texture");
				const uint32_t originalId = original ? original->instanceId : tx.getU32("Original");
				if (originalId && replacement)
					m.textures.push_back({originalId, replacement});
			}
			// (2026-10-30, test5) its own material (the Japanese buildings: the green hologram, BasicW3DHolographic, and the
			// build-up, BuildingsJapanBuildup, while they unpack). CSE_RA3_STATE_MATERIAL_OLD=1: the parts' own, as before
			static const bool materialOld = getenv("CSE_RA3_STATE_MATERIAL_OLD") && getenv("CSE_RA3_STATE_MATERIAL_OLD")[0] == '1';
			if (!materialOld)
			{
				const Sage::TokenObject mat = single(st, "Material");
				const Sage::TokenObject fxs = mat.valid() ? mat : single(st, "FXShader");
				if (fxs.valid())
					m.material = RA3Render::material(fxs);
			}
			// ModelConditionState ShadowInfo, falling back to GameObject ShadowInfo when !ds->noShadows (0x0090C3A0)
			{
				const Sage::TokenObject si = single(st, "ShadowInfo");
				if (si.valid())
					applyShadowInfo(si, m);
				else if (!ds->noShadows && goShadow.valid())
					applyShadowInfo(goShadow, m);
			}
			// a state starts as the default one (as the engine's condition states do)
			if (defaultModel >= 0)
			{
				const ModelState &def = ds->models[defaultModel];
				if (inherit)
				{
					m.model = def.model;
					m.container = def.container;
					m.variations = def.variations;
					if (m.extraMeshes.empty())
						m.extraMeshes = def.extraMeshes;
				}
				if (m.launchBones.empty())
					m.launchBones = def.launchBones;
				if (m.fireFXBones.empty())
					m.fireFXBones = def.fireFXBones;
				if (m.recoilBones.empty())
					m.recoilBones = def.recoilBones;
				if (m.muzzleFlashBones.empty())
					m.muzzleFlashBones = def.muzzleFlashBones;
				// (rules 4, E148 12-04, DRW-3 / DRW-2: 9082F0) the default's tables first; its turrets when it names none
				m.launchTable = def.launchTable;
				m.fireFXTable = def.fireFXTable;
				m.recoilTable = def.recoilTable;
				m.muzzleFlashTable = def.muzzleFlashTable;
				// CustomSageEngine (rules 4, E243 12-13, V1 TURRET_MERGE: 9099C0) the default's entries, its own written over the first of them
				m.turretsMerged = def.turrets;
				for (size_t k = 0; k < m.turrets.size() && k < m.turretsMerged.size(); ++k)
					m.turretsMerged[k] = m.turrets[k];
				m.hasMerged = true;
				if (m.turrets.empty())
					m.turrets = def.turrets;
				if (m.turretVisuals.empty())
					m.turretVisuals = def.turretVisuals;
				// (R10.16, the user's issue 20: the Guardian tank's painter states, USER_1, name no turret: the default's
				// turned with the logic's turret)
				const bool before = CSE_LOGIC_ENV("CSE_RA3_WEAPONBONES_OLD") && CSE_LOGIC_ENV("CSE_RA3_WEAPONBONES_OLD")[0] == '1';
				if (!before && (!tu.valid() || m.turret.empty()))
				{
					m.turret = def.turret;
					m.pitch = def.pitch;
				}
			}
			if (!m.cond.reachable)
				++unreachable;
			// (rules 4, E148 12-04, DRW-3) this state's cells over the default's
			writeWeaponCells(m.launchTable, ownLaunch);
			writeWeaponCells(m.fireFXTable, ownFireFX);
			writeWeaponCells(m.recoilTable, ownRecoil);
			writeWeaponCells(m.muzzleFlashTable, ownMuzzle);
			fillPublicNames(m, ds->extraPublic);	// (rules 4, E154 12-05, the package 10 A3)
			if (m.cond.count == 0 && m.cond.reachable && defaultModel < 0)
				defaultModel = (int)ds->models.size();
			ds->models.push_back(m);
		}
		// (R10.15) the Mirage tank's disguise draw: InvertStealthOpacity on a module whose default state has no model of its own
		ds->disguise = ds->invertStealthOpacity && (defaultModel < 0 || !ds->models[defaultModel].model);
		for (const Sage::TokenObject &st : d.list("AnimationState"))
		{
			AnimState a;
			a.cond = readConditions(st);
			// a transition (played between two named states by the scripts) is not chosen by conditions
			if (st.getInt("ParseCondStateType", PARSE_NORMAL) == PARSE_TRANSITION)
			{
				a.cond.reachable = false;
				a.transition = true;
			}
			a.rawName = st.getString("StateName");
			a.name = Sage::upperCase(a.rawName);
			a.animNickName = st.getString("AnimNickName");
			a.shareAnimation = st.getBool("ShareAnimation", false);
			a.allowRepeatInRandomPick = st.getBool("AllowRepeatInRandomPick", false);
			a.similarRestart = st.getBool("SimilarRestart", false);
			if (const Sage::Asset *efx = reference(st, "EnteringStateFX", "FXList"))
				a.enteringStateFX = efx->instanceId;
			else
				a.enteringStateFX = st.getU32("EnteringStateFX");
			// (rules 4, E148 12-04, DRW-1 / DRW-5) the frame the logic's bones are read at; the default state
			a.pristineFrame = st.getInt("FrameForPristineBonePositions", 0);
			a.isDefault = st.getInt("ParseCondStateType", PARSE_NORMAL) == PARSE_DEFAULT;
			for (const std::string &name : flagNames(st, "Flags", Sage::AnimationStateFlagNames, Sage::AnimationStateFlagWords))
			{
				const int bit = ra3Value(Sage::Enums::RedAlert3::AnimationStateFlagNames, name);
				if (bit >= 0 && bit < 32)
					a.flags |= 1u << bit;
			}
			for (const Sage::TokenObject &an : st.list("Animation"))
			{
				AnimEntry e;
				if (const Sage::Asset *aa = reference(an, "AnimationName", "W3DAnimation"))
				{
					e.anim = RA3Render::animation(aa->instanceId);
					if (aa->name)
						e.animName = aa->name;
				}
				e.nickName = an.getString("AnimNickName");
				e.mode = an.has("AnimationMode") ? an.getInt("AnimationMode", MODE_LOOP) : MODE_LOOP;
				// (CC3, KW: the mode's name)
				const std::string mode = an.isStructure() ? an.getString("AnimationMode") : std::string();
				if (!mode.empty())
				{
					const int v = ra3Value(Sage::Enums::RedAlert3::AnimationModeNames, Sage::upperCase(mode));
					e.mode = v >= 0 ? v : MODE_LOOP;
				}
				for (const std::string &fn : flagNames(an, "Flags", Sage::AnimationStateFlagNames, Sage::AnimationStateFlagWords))
				{
					const int bit = ra3Value(Sage::Enums::RedAlert3::AnimationStateFlagNames, fn);
					if (bit >= 0 && bit < 32)
						e.flags |= 1u << bit;
				}
				e.absoluteTime = an.getFloat("AnimationAbsoluteTime", 0);
				e.distance = an.getFloat("Distance", 0.0f);
				e.speedMin = an.getFloat("AnimationSpeedFactorMin", 1);
				e.speedMax = an.getFloat("AnimationSpeedFactorMax", 1);
				e.priority = an.getNumber("AnimationPriority", 1);
				e.blendTime = an.getFloat("AnimationBlendTime", 5);
				e.mustCompleteBlend = an.getBool("AnimationMustCompleteBlend", false);
				e.fadeBeginFrame = an.getFloat("FadeBeginFrame", -1.0f);
				e.fadeEndFrame = an.getFloat("FadeEndFrame", -1.0f);
				e.fadingIn = an.getBool("FadingIn", false);
				e.useWeaponTiming = an.getBool("UseWeaponTiming", false);
				e.weaponTimingOrdering = an.getInt("WeaponTimingOrdering", 0);
				e.weaponTimingSlotId = an.getInt("WeaponTimingSlotID", 1);
				if (e.priority < 0)
					e.priority = 0;
				a.anims.push_back(e);
			}
			readScript(st.getString("Script"), a.script);
			readTransitions(st.getString("Script"), a.chains);
			if (luaDrawScripts())
				a.scriptId = RA3DrawScripts::compile(st.getString("Script"), ds->name + " " + (a.rawName.empty() ? std::string("state ") +
				                                     std::to_string(ds->anims.size()) : a.rawName));
			readParticleBones(st, a.particles);
			readFXEvents(st, a.fxEvents);
			for (const Sage::TokenObject &le : st.list("LuaEvent"))
			{
				LuaEventEntry lv;
				lv.frame = le.getInt("Frame", 0);
				lv.trigger = le.getInt("Trigger", 0);
				lv.data = le.getString("Data");
				a.luaEvents.push_back(lv);
			}
			if (!a.cond.reachable)
				++unreachable;
			ds->anims.push_back(a);
			// (rules 4, E148 12-04, DRW-5: 8E9240) the default animation state: the DEFAULT one, else the last with no conditions
			if (ds->defaultAnim < 0 || !ds->anims[ds->defaultAnim].isDefault)
				if (a.isDefault || (a.cond.count == 0 && (a.cond.reachable || a.transition)))
					ds->defaultAnim = (int)ds->anims.size() - 1;
		}
		// (R5.12) the sounds at frames of its animations (AnimationSoundClientBehavior); a required condition the engine
		// does not have: never (left out), an excluded one: never set (dropped)
		for (const Sage::TokenObject &cb : Sage::TokenObject::root(*go).list("ClientBehaviors"))
		{
			if (!cb.isType("AnimationSoundClientBehavior"))
				continue;
			for (const Sage::TokenObject &snd : cb.list("Sound"))
			{
				AnimSound a;
				const Sage::Asset *ev = snd.getRef("Sound");
				a.anim = snd.getU32("Animation");
				if (!ev || !a.anim)
					continue;
				a.sound = ev->instanceName();
				bool reachable = true;
				for (int k = 0; k < 2; ++k)
				{
					for (const std::string &name : flagNames(snd, k == 0 ? "RequiredMC" : "ExcludedMC", Sage::ModelConditionNames,
					                                         Sage::ModelConditionWords))
					{
						const Int bit = name.empty() ? -1 : engineCondition(name.c_str());
						if (bit < 0)
							reachable = reachable && k == 1;
						else
							(k == 0 ? a.required : a.excluded).set(bit);
					}
				}
				for (uint32_t off : snd.valueList("Frame"))
					a.frames.push_back((int)snd.u32At(off));
				if (reachable && !a.frames.empty())
					ds->sounds.push_back(a);
			}
		}
		fprintf(stderr, "[ra3draw] %s: %u model states, %u animation states, %u unreachable, %u animation sounds\n", ds->name.c_str(),
		        (unsigned)ds->models.size(), (unsigned)ds->anims.size(), unreachable, (unsigned)ds->sounds.size());
		fflush(stderr);
		// (R11.1) the model conditions its states need, for the gap log (needed, never set)
		if (RA3Game::gapLogging())
		{
			for (const ModelState &m : ds->models)
				for (Int bit = 0; bit < ModelConditionFlags::NumBits; ++bit)
					if (m.cond.reachable && m.cond.yes.test(bit))
						RA3Game::gapConditionNeeded(bit, go->instanceName());
			for (const AnimState &a : ds->anims)
				for (Int bit = 0; bit < ModelConditionFlags::NumBits; ++bit)
					if (a.cond.reachable && a.cond.yes.test(bit))
						RA3Game::gapConditionNeeded(bit, go->instanceName());
		}
	}
	const DrawStates *r = ds.get();
	s_states[slot][key] = std::move(ds);
	return r;
}

/// the state for the conditions: all its conditions set, the most of them, the first on a tie
template <class STATE>
int bestState(const std::vector<STATE> &states, const ModelConditionFlags &now)
{
	int best = -1, bestCount = -1;
	for (size_t i = 0; i < states.size(); ++i)
	{
		const Conditions &c = states[i].cond;
		if (c.reachable && c.count > bestCount && now.testForAll(c.yes))
		{
			best = (int)i;
			bestCount = c.count;
		}
	}
	return best;
}

/// (rules 4, E148 12-04, DRW-5: 8E9150 / 8E9240) the original's pick: no condition set, the default; else the first state in the
/// data's order whose conditions are not empty and all set; none, the default
template <class STATE>
int firstMatch(const std::vector<STATE> &states, const ModelConditionFlags &now, int defaultIndex)
{
	if (!now.any())
		return defaultIndex;
	for (size_t i = 0; i < states.size(); ++i)
	{
		const Conditions &c = states[i].cond;
		if (c.reachable && c.count > 0 && now.testForAll(c.yes))
			return (int)i;
	}
	return defaultIndex;
}

// --- the rest pose of a model's skeleton, for the logic (projectile launch bones) ---

/// the pivots of a W3DContainer's hierarchy in its rest pose (model space), read from the asset alone:
/// the same on every machine, whether the model can be drawn or not (no display, effects missing)
struct RestPose
{
	std::vector<uint32_t> names;                // hash of each pivot's name
	RA3Render::Pose pivots;
	// (rules 4, E148 12-04, DRW-1) the hierarchy and its pivots (base translation, rotation, parent), for a frame of an animation
	const Sage::Asset *hierarchy = nullptr;
	std::vector<Sage::W3DPivot> h;

	int find(const std::string &nameOrHash) const
	{
		if (nameOrHash.empty())
			return -1;
		uint32_t hashes[3] = {0, 0, 0};
		if (nameOrHash[0] == '#')
			hashes[0] = (uint32_t)strtoul(nameOrHash.c_str() + 1, nullptr, 16);
		else
		{
			std::string lower = nameOrHash, up = Sage::upperCase(nameOrHash);
			for (char &c : lower)
				c = (char)tolower((unsigned char)c);
			hashes[0] = Sage::hash(nameOrHash.c_str());
			hashes[1] = Sage::hash(lower.c_str());
			hashes[2] = Sage::hash(up.c_str());
		}
		for (size_t i = 0; i < names.size(); ++i)
			for (uint32_t h : hashes)
				if (h && names[i] == h)
					return (int)i;
		return -1;
	}
};

std::map<uint32_t, std::unique_ptr<RestPose>> s_poses[2];

const RestPose *restPose(uint32_t containerId)
{
	const int slot = SageAssetManager::activeIsRau() ? 1 : 0;
	SageAssetManager *mgr = SageAssetManager::active();
	auto it = s_poses[slot].find(containerId);
	if (it != s_poses[slot].end())
		return it->second.get();
	std::unique_ptr<RestPose> rp;
	const Sage::Asset *c = containerId && mgr ? mgr->find(Sage::hash("W3DContainer"), containerId) : nullptr;
	if (!c && containerId)
		c = SageAssetManager::findAny(Sage::hash("W3DContainer"), containerId);
	Sage::W3DContainerData cont;
	std::vector<Sage::W3DPivot> h;
	std::string err;
	if (c && Sage::readContainer(*c, cont, err) && cont.hierarchy && Sage::readHierarchy(*cont.hierarchy, h, err) && !h.empty())
	{
		rp.reset(new RestPose);
		rp->names.resize(h.size());
		rp->pivots.assign(h.size(), RA3Render::Xform());
		rp->hierarchy = cont.hierarchy;     // (rules 4, E148 12-04, DRW-1)
		rp->h = h;
		for (size_t i = 0; i < h.size(); ++i)
		{
			rp->names[i] = h[i].name;
			if (i == 0)
				continue;
			// as RA3Render::pose without an animation: parent * base translation * base rotation
			RA3Render::Xform local;
			memcpy(local.q, h[i].rotation, sizeof(local.q));
			memcpy(local.t, h[i].translation, sizeof(local.t));
			const int parent = h[i].parent >= 0 && h[i].parent < (int)i ? h[i].parent : 0;
			rp->pivots[i] = RA3Render::compose(rp->pivots[parent], local);
		}
	}
	const RestPose *r = rp.get();
	s_poses[slot][containerId] = std::move(rp);
	return r;
}

/// (rules 4, E148 12-04, DRW-1: 8EDC30 / 9A4310) CSE_RA3_PRISTINEFRAME_OLD=1, or not rules 4: the launch bones in the rest pose
bool ra3PristineFrameOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_PRISTINEFRAME_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (rules 4, E148 12-04, DRW-3: 8F40F0 / 90A790) CSE_RA3_LAUNCHBONE_SLOT_OLD=1, or not rules 4: the bone lists as before
bool ra3LaunchSlotOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LAUNCHBONE_SLOT_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (rules 4, E154 12-05, the package 10 A1: DRWD-2 / DRWP2; 8EDC30 / 9A4310, E1; R46T-9 / -10, E3) CSE_RA3_RESTBONE_FRAME_OLD=1, or not
/// rules 4: the other logic bones (garrison / transport fire and exit points, docks, pads, debris...) in the rest pose, as before
bool ra3RestBoneFrameOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_RESTBONE_FRAME_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (rules 4, E154 12-05, the package 10 A3: DRW-4; 9003F0 / 9000E0, E1) CSE_RA3_PUBLIC_BONES_OLD=1, or not rules 4: any bone of the
/// skeleton, the first module with them, as before
bool ra3PublicBonesOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_PUBLIC_BONES_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// CustomSageEngine (rules 4, E243 12-13, the third cycle's group 2 no. 16 V1 TURRET_MERGE: R47-11 (a), 9099C0, E1 + E2) CSE_RA3_TURRET_MERGE_OLD=1,
/// or not rules 4: a state's Turret table its own, else the default's, as before. The Red Alert 3 data has no
/// state where the two differ (diag/e243/tools/turretcount.py: 44 states with Turret entries, each as many as its default's)
bool ra3TurretMergeOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TURRET_MERGE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (A3) CSE_RA3_PUBLIC_LOG=1: each bone a logic query finds in the skeleton that is not public (once per module, state and bone; any
/// switch: what A3 hides), a log only
void logHidden(const DrawStates &ds, int state, const char *bone, bool hidden)
{
	static const bool log = getenv("CSE_RA3_PUBLIC_LOG") && getenv("CSE_RA3_PUBLIC_LOG")[0] == '1';
	if (!log)
		return;
	static std::set<std::string> logged;
	char key[512];
	snprintf(key, sizeof(key), "%s state %d %s", ds.name.c_str(), state, bone ? bone : "");
	if (!logged.insert(key).second)
		return;
	fprintf(stderr, "[ra3public] %s: not public (%s)\n", key, hidden ? "hidden" : "found: CSE_RA3_PUBLIC_BONES_OLD=1 or not rules 4");
	fflush(stderr);
}

std::map<std::pair<uint32_t, std::pair<const void *, int>>, std::unique_ptr<RestPose>> s_framePoses[2];

/// (rules 4, E148 12-04, DRW-1) a W3DContainer's skeleton posed at a frame of an animation (8EDC30: (float)(int)
/// FrameForPristineBonePositions; 9A4310: the channels' value at that frame, past the last frame the last, no blending, a pivot
/// with no channel in its base pose), object space as restPose. The rest pose when there is no animation or it is of another
/// hierarchy (9003F0 compares the hierarchies' ids: here the same hierarchy asset, whose id it is). The original's "pivot
/// past the animation's pivot count -> identity" cannot happen for the same hierarchy. Read from the assets alone; one per
/// (container, animation, frame)
const RestPose *framePose(uint32_t containerId, const Sage::W3DAnimationData *anim, int frame)
{
	const int slot = SageAssetManager::activeIsRau() ? 1 : 0;
	const RestPose *rp = restPose(containerId);
	if (!rp || !anim || !anim->frameCount || !anim->hierarchy || !rp->hierarchy ||
		anim->hierarchy->instanceId != rp->hierarchy->instanceId || rp->h.size() != rp->names.size())
		return rp;
	if (frame < 0)
		frame = 0;
	if ((unsigned)frame >= anim->frameCount)
		frame = (int)anim->frameCount - 1;
	const auto key = std::make_pair(containerId, std::make_pair((const void *)anim, frame));
	auto it = s_framePoses[slot].find(key);
	if (it != s_framePoses[slot].end())
		return it->second.get();
	std::unique_ptr<RestPose> fp(new RestPose);
	fp->names = rp->names;
	fp->hierarchy = rp->hierarchy;
	const size_t n = rp->h.size();
	std::vector<float> at(n * 3, 0.0f), aq(n * 4, 0.0f);
	for (size_t i = 0; i < n; ++i)
		aq[i * 4 + 3] = 1;
	for (const Sage::W3DAnimChannel &c : anim->channels)
	{
		if (c.pivot >= n || c.values.size() < (size_t)(frame + 1) * c.vectorLen)
			continue;
		const float *v = &c.values[(size_t)frame * c.vectorLen];
		if (c.type == Sage::W3DAnimChannel::X_TRANSLATION || c.type == Sage::W3DAnimChannel::Y_TRANSLATION ||
			c.type == Sage::W3DAnimChannel::Z_TRANSLATION)
			at[c.pivot * 3 + c.type] = v[0];
		else if (c.type == Sage::W3DAnimChannel::ORIENTATION && c.vectorLen == 4)
			memcpy(&aq[c.pivot * 4], v, 4 * sizeof(float));
	}
	fp->pivots.assign(n, RA3Render::Xform());
	for (size_t i = 1; i < n; ++i)
	{
		// as RA3Render::pose: (base translation, base rotation) * (the channels' translation, rotation)
		RA3Render::Xform base, moved;
		memcpy(base.q, rp->h[i].rotation, sizeof(base.q));
		memcpy(base.t, rp->h[i].translation, sizeof(base.t));
		memcpy(moved.q, &aq[i * 4], sizeof(moved.q));
		memcpy(moved.t, &at[i * 3], sizeof(moved.t));
		const int parent = rp->h[i].parent >= 0 && rp->h[i].parent < (int)i ? rp->h[i].parent : 0;
		fp->pivots[i] = RA3Render::compose(fp->pivots[parent], RA3Render::compose(base, moved));
	}
	const RestPose *r = fp.get();
	s_framePoses[slot][key] = std::move(fp);
	return r;
}

/// a rigid transform as the engine's matrix (column vectors)
Matrix3D toMatrix3D(const RA3Render::Xform &x)
{
	const RA3Render::Mat m = RA3Render::toMat(x);
	Matrix3D out(true);
	for (int i = 0; i < 3; ++i)
	{
		for (int j = 0; j < 3; ++j)
			out[i][j] = m.m[j][i];
		out[i][3] = m.m[3][i];
	}
	return out;
}

/// the pivots of a weapon's bones in a skeleton: each of its bones, or the barrels <bone>01, <bone>02...
void weaponPivots(const std::vector<WeaponBone> &bones, Int slotId, Int ordering, const RestPose &rp, std::vector<int> &out)
{
	out.clear();
	for (const WeaponBone &b : bones)
	{
		if (b.slotId != slotId || b.ordering != ordering)
			continue;
		const int p = rp.find(b.bone);
		if (p >= 0)
		{
			out.push_back(p);
			continue;
		}
		if (b.bone[0] == '#')
			continue;
		for (int n = 1; n < 100; ++n)
		{
			char name[16];
			snprintf(name, sizeof(name), "%02d", n);
			const int q = rp.find(b.bone + name);
			if (q < 0)
				break;
			out.push_back(q);
		}
	}
}

/// the conditions a state is chosen by (a building waiting for or under construction is "unpacking")
ModelConditionFlags stateConditions(const ModelConditionFlags &flags)
{
	ModelConditionFlags now = flags;
	if (now.test(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED) || now.test(MODELCONDITION_AWAITING_CONSTRUCTION))
		now.set(MODELCONDITION_PARTIALLY_CONSTRUCTED);
	return now;
}

/// CustomSageEngine (rules 4, E161 12-06, the playtest's issue 3: PT6-4) a building unpacking as the data's STRUCTURE_UNPACKING: since S-A3c
/// (758F70 / 775270, E1) the unpack sets MODELCONDITION_STRUCTURE_UNPACKING alone, and the data's name is read as PARTIALLY_CONSTRUCTED
/// (engineCondition), so the 342 building states on it (the BLD model, its build-up animation, the construction particles) never
/// matched. For the drawing only (poseNow's states, the animation sounds): the logic's bone readers keep stateConditions (DRW-1, the
/// CRC). CSE_RA3_UNPACK_DRAW_OLD=1 (a client switch), or not rules 4: as before
bool ra3UnpackDrawOn()
{
	static const bool old = getenv("CSE_RA3_UNPACK_DRAW_OLD") && getenv("CSE_RA3_UNPACK_DRAW_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game();
}

ModelConditionFlags ra3UnpackAsData(const ModelConditionFlags &flags)
{
	ModelConditionFlags now = flags;
	if (now.test(MODELCONDITION_STRUCTURE_UNPACKING) && ra3UnpackDrawOn())
		now.set(MODELCONDITION_PARTIALLY_CONSTRUCTED);
	return now;
}

/// (E161 12-06, PT6-4) the conditions the drawing picks its states by: stateConditions' with the unpack read as the data's
ModelConditionFlags drawStateConditions(const ModelConditionFlags &flags)
{
	return ra3UnpackAsData(stateConditions(flags));
}

/// (rules 4, E148 12-04, DRW-1) the pose the logic reads a model state's launch bones (and its turret's bone) in, for conditions
/// `now` (stateConditions'): the first matching animation state's (DRW-5) first animation at its FrameForPristineBonePositions;
/// the rest pose when that state has none, or CSE_RA3_PRISTINEFRAME_OLD=1 / not rules 4
const RestPose *logicPose(const DrawStates &ds, const ModelState &ms, const ModelConditionFlags &now)
{
	const RestPose *rp = restPose(ms.container);
	if (!rp || !ra3PristineFrameOn())
		return rp;
	const int as = firstMatch(ds.anims, now, ds.defaultAnim);
	if (as < 0 || as >= (int)ds.anims.size() || ds.anims[as].anims.empty())
		return rp;
	return framePose(ms.container, ds.anims[as].anims[0].anim, ds.anims[as].pristineFrame);
}

/// (rules 4, E201 12-07, 8b-2) the switches of the logic's own model conditions (logicAnimConditions): rules 4, the switch not 1
static bool ra3OwnWeaponStateOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_WEAPON_STATE_MC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
static bool ra3OwnEngagedOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_ENGAGED_MC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}
static bool ra3OwnAimOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AIM_WEAPON_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (rules 4, E148 12-05, DRW-1 / DRW-5; a1 cal: the Javelin fired in its default state) the conditions the logic's animation state is
/// picked by: the drawable's with Red Alert 3's own derived from them as the draw takes them (RA3DrawableExtension::getDrawConditions:
/// FIRING_OR_PREATTACK_x, FIRING_OR_RELOADING_x, ENGAGED, AIM_HIGH, the turns...; the original's are real model conditions), but
/// SELECTED (the local player's: never in the logic)
ModelConditionFlags logicAnimConditions(const Drawable *draw, const ModelConditionFlags &condition)
{
	if (draw == nullptr)
		return stateConditions(condition);
	ModelConditionFlags now = RA3DrawableExtension::getDrawConditions(draw);
	if (!condition.test(MODELCONDITION_SELECTED))
		now.set(MODELCONDITION_SELECTED, 0);
	// CustomSageEngine (rules 4, E201 12-07, 8b-2: R47A-20..22 M-c, MCB1-1) those the original's logic sets itself, the object's own, not the
	// drawing's: FIRING_OR_PREATTACK_x / FIRING_OR_RELOADING_x as 713310 sets them (CSE_RA3_WEAPON_STATE_MC_OLD), ENGAGED as 7215B0
	// (CSE_RA3_ENGAGED_MC_OLD), AIM_HIGH as AimWeaponBehavior 7020E0 (CSE_RA3_AIM_WEAPON_OLD: only the Javelin's and the Flak trooper's);
	// each =1: the drawing's, as before
	// (E228 12-11, the third cycle's L3: R49-25 (2) / (3), r49_result_C 2, E2) AIM_HIGH: AimWeaponBehavior 7020E0 its only writer (push 116h,
	// its 4 places all in 7020E0), the client none: ours the original's. The others: the original's
	// logic sets them all (ACCELERATE / DECELERATE / WALKING 777DC0, the turns 7788C0, AFFECTED_BY_EMP 7AE860 / 745A50, the doors 767E60 /
	// 768570 / 7A56B0, the ore amounts 8496B0 / 844280, E2); the drawing's kept (the coordinator's 12-07 (a): no logic reads them yet)
	{
		const ModelConditionFlags &own = draw->getModelConditionFlags();
		if (ra3OwnWeaponStateOn())
		{
			static const ModelConditionFlagType OWN[6] = {MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B,
				MODELCONDITION_FIRING_OR_PREATTACK_C, MODELCONDITION_FIRING_OR_RELOADING_A, MODELCONDITION_FIRING_OR_RELOADING_B,
				MODELCONDITION_FIRING_OR_RELOADING_C};
			for (int k = 0; k < 6; ++k)
				now.set(OWN[k], own.test(OWN[k]) ? 1 : 0);
		}
		if (ra3OwnEngagedOn())
			now.set(MODELCONDITION_ENGAGED, own.test(MODELCONDITION_ENGAGED) ? 1 : 0);
		if (ra3OwnAimOn())
			now.set(MODELCONDITION_AIM_HIGH, own.test(MODELCONDITION_AIM_HIGH) ? 1 : 0);
	}
	return stateConditions(now);
}

/// (rules 4, E148 12-04, DRW-1) CSE_RA3_PRISTINE_LOG=1: each bone the logic reads, once per (draw module, state, bone): where it is
/// in the rest pose and in the logic's pose (a log only)
void logPristine(const DrawStates &ds, int state, const ModelState &ms, const ModelConditionFlags &now, const std::string &bone)
{
	static const bool log = getenv("CSE_RA3_PRISTINE_LOG") && getenv("CSE_RA3_PRISTINE_LOG")[0] == '1';
	if (!log)
		return;
	static std::set<std::string> logged;
	const RestPose *rest = restPose(ms.container);
	const int as = firstMatch(ds.anims, now, ds.defaultAnim);
	const AnimState *a = as >= 0 && as < (int)ds.anims.size() ? &ds.anims[as] : nullptr;
	const Sage::W3DAnimationData *anim = a && !a->anims.empty() ? a->anims[0].anim : nullptr;
	const RestPose *fp = framePose(ms.container, anim, a ? a->pristineFrame : 0);
	char key[512];
	snprintf(key, sizeof(key), "%s ms %d as %d %s", ds.name.c_str(), state, as, bone.c_str());
	if (!rest || !logged.insert(key).second)
		return;
	const int p = rest->find(bone);
	const float *r = p >= 0 ? rest->pivots[p].t : nullptr;
	const float *f = p >= 0 && fp ? fp->pivots[p].t : nullptr;
	fprintf(stderr, "[ra3pristine] %s anim %s frame %d%s rest (%.4f, %.4f, %.4f) anim (%.4f, %.4f, %.4f) d=%.4f\n", key,
			anim && anim->asset && anim->asset->name ? anim->asset->name : "-", a ? a->pristineFrame : 0,
			fp == rest ? " (rest pose)" : "", r ? r[0] : 0.0f, r ? r[1] : 0.0f, r ? r[2] : 0.0f, f ? f[0] : 0.0f, f ? f[1] : 0.0f,
			f ? f[2] : 0.0f, r && f ? sqrtf((r[0] - f[0]) * (r[0] - f[0]) + (r[1] - f[1]) * (r[1] - f[1]) + (r[2] - f[2]) * (r[2] - f[2])) : 0.0f);
	fflush(stderr);
}

/// (rules 4, E148 12-04, DRW-3: 8F40F0, 8EEB28) a weapon's launch bone from a state's table: -1 none (the slot ID not in it, or the
/// bone not in the skeleton: the next module is asked); 0 the cell names no bone (the object's origin; no other module is asked);
/// 1 *out set. A WeaponSlotType past its column takes cell 0; the bone itself, else <bone><barrel + 1, two digits>
int tableBone(const std::map<Int, std::vector<std::string>> &table, Int slotId, Int ordering, Int barrel, const RestPose &rp,
			  Matrix3D &out, std::string *name = nullptr)
{
	auto it = table.find(slotId);
	if (it == table.end() || it->second.empty())
		return -1;
	const std::string &bone = it->second[ordering >= 0 && ordering < (Int)it->second.size() ? ordering : 0];
	if (bone.empty())
	{
		out.Make_Identity();
		return 0;
	}
	int p = rp.find(bone);
	std::string used = bone;
	if (p < 0 && bone[0] != '#')
	{
		char num[16];
		snprintf(num, sizeof(num), "%02d", (int)(barrel < 0 ? 0 : barrel) + 1);
		used = bone + num;
		p = rp.find(used);
	}
	if (p < 0)
		return -1;
	out = toMatrix3D(rp.pivots[p]);
	if (name)
		*name = used;
	return 1;
}

/// (8F7C50, 90B7C0) CSE_RA3_WEAPON_FIRE_DRAW_OLD=1: a shot's effects at its launch bone when it has no WeaponFireFXBone, its recoil begun
/// anew while it goes on, as before
bool weaponFireDrawOn()
{
	static const bool old = getenv("CSE_RA3_WEAPON_FIRE_DRAW_OLD") && getenv("CSE_RA3_WEAPON_FIRE_DRAW_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

/// (8F7AA0 on the barrels 90A790 makes, E1) the bone a barrel's shot shows its effects at: <WeaponFireFXBone><barrel + 1>, or the one before's
/// when it has none but a muzzle flash; without numbered barrels the bone itself. A barrel past the last counts as the first. No launch bone
/// stands in for it. -1: none
int fireFXPivot(const ModelState &ms, Int slotId, Int ordering, Int barrel, const RestPose &rp)
{
	auto cell = [&](const std::map<Int, std::vector<std::string>> &t) -> std::string
	{
		auto it = t.find(slotId);
		return it != t.end() && ordering >= 0 && ordering < (Int)it->second.size() ? it->second[ordering] : std::string();
	};
	const std::string fire = cell(ms.fireFXTable), launch = cell(ms.launchTable), recoil = cell(ms.recoilTable), muzzle = cell(ms.muzzleFlashTable);
	if (fire.empty() && launch.empty())
		return -1;
	std::vector<int> pivots;
	for (int n = 1; n <= 99; ++n)
	{
		char num[16];
		snprintf(num, sizeof(num), "%02d", n);
		auto find = [&](const std::string &name) { return name.empty() || name[0] == '#' ? -1 : rp.find(name + num); };
		const int flash = find(muzzle);
		int at = find(fire);
		if (at < 0 && flash >= 0 && !fire.empty() && !pivots.empty())
			at = pivots.back();
		if (at < 0 && flash < 0 && find(recoil) < 0 && find(launch) < 0)
			break;
		pivots.push_back(at);
	}
	if (pivots.empty())
		return fire.empty() ? -1 : rp.find(fire);
	return pivots[barrel >= 0 && barrel < (Int)pivots.size() ? barrel : 0];
}

/// (rules 4, E148 12-04, DRW-3 / DRW-6: 90A790, 8F7A40) a weapon's barrels: its cell (that very WeaponSlotType; past the column 0)
/// of the launch, FireFX, and (under ra3DrawXsdBonesOn) Recoil and MuzzleFlash columns; <name>01, 02... in any, up to the first missing;
/// none numbered: 1 if any bone itself is there; else 0
Int tableBarrels(const ModelState &ms, Int slotId, Int ordering, const RestPose &rp)
{
	std::vector<std::string> names;
	auto addCol = [&](const std::map<Int, std::vector<std::string>> &t)
	{
		auto it = t.find(slotId);
		if (it != t.end() && ordering >= 0 && ordering < (Int)it->second.size() && !it->second[ordering].empty())
			names.push_back(it->second[ordering]);
	};
	addCol(ms.launchTable);
	addCol(ms.fireFXTable);
	if (ra3DrawXsdBonesOn())
	{
		addCol(ms.recoilTable);
		addCol(ms.muzzleFlashTable);
	}
	Int n = 0;
	for (; n < 99; ++n)
	{
		char num[16];
		snprintf(num, sizeof(num), "%02d", (int)n + 1);
		bool any = false;
		for (const std::string &s : names)
			any = any || (s[0] != '#' && rp.find(s + num) >= 0);
		if (!any)
			break;
	}
	if (n == 0)
		for (const std::string &s : names)
			if (rp.find(s) >= 0)
				return 1;
	return n;
}

// --- what one drawable shows now ---

struct Runtime
{
	bool resolved = false;
	const DrawStates *states = nullptr;
	DrawStates legacy;              // without a GameObject: the INI's model and animations
	int modelState = -1, animState = -1;
	int pendingState = -1;          // (V4, step 3) while a transition plays (animState): the state after it
	const RA3Render::Model *model = nullptr;
	bool deferClearModel = false;   // keep previous model during transition to a Model=None state (Mirage TRANS_FromField)
	int turretPivot = -1, pitchPivot = -1;
	struct TurretBonePair
	{
		Int id = -1;
		int yawPivot = -1, pitchPivot = -1;
		float artYaw = 0.0f, artPitch = 0.0f;
	};
	std::vector<TurretBonePair> turretPivots;
	int anim = -1;                  // in the animation state
	float animTime = 0;             // seconds into it (times the speed)
	float speed = 1;
	float startFrame = 0;
	std::map<std::string, bool> permanent;      // sub-object -> shown (permanent across all states)
	std::map<std::string, bool> stateSubObjects;// sub-object -> shown (cleared on ModelConditionState change unless RetainSubObjects: 0x0090C3A0)
	std::map<std::string, bool> destructionBones; // BuildingDestructionBehavior piece bone -> shown (0x6E1E80)
	bool terrainLike = false;                   // (R10.10) a TERRAIN_LIKE_GROUND_OBJECT: lifted over the ground
	bool scriptHidden = false;                  // CurDrawableHideModule / CurDrawableShowModule
	float resumeAt = -1;            // (a loaded game) the part of its first animation that is over, 0 .. 1; -1: none
	float resumeSpeed = 0;
	bool resumeParts = false;       // (a loaded game) stateSubObjects are the saved ones: the first state does not clear them
	uint32_t variationSeed = 0;                 // deterministic per-drawable model variation index (0x008E8F90)
	UnsignedInt birthFrame = 0;                 // BirthFadeTime start frame
	std::vector<SubObjectCommand> temporary;    // legacy non-Lua temporary sub-object overrides
	std::vector<RA3DrawScripts::ModuleToggle> pendingModuleToggles;
	std::vector<uint32_t> pendingEnteringFX;    // EnteringStateFX queued on state entry (0x0090C1B0)
	std::string requestedAnimNick;              // Lua `return "AnimNickName"` (0x0090D620)
	bool allowToContinue = false;               // CurDrawableAllowToContinue()
	std::vector<std::string> scriptSounds;      // (2026-10-29) its scripts' CurDrawablePlaySound, played when next drawn
	// Per-barrel recoil & muzzle flash state (0x0090B7C0)
	struct RecoilSlot
	{
		Int slotId = 1, ordering = 0, barrel = 0;
		std::string recoilBone, muzzleSubObj;
		int state = 0;              // 0=idle, 1=recoiling(muzzle flash on), 2=settling
		float dist = 0.0f, vel = 0.0f;
	};
	std::vector<RecoilSlot> recoils;
	UnsignedInt lastWeaponShotFrame[RA3_WEAPONSLOT_COUNT] = {};
	// W3DTruckDraw & W3DTankDraw runtime state
	float frontWheelRot = 0.0f, rearWheelRot = 0.0f;
	float cabRot = 0.0f, trailerRot = 0.0f;
	std::vector<std::pair<float, float>> treadUVs; // per TreadScrollEntry: (leftU, rightU) in [0..1)
	float lastHeadingVec[2] = {1.0f, 0.0f};
	struct ArticulationState
	{
		float q[4] = {0, 0, 0, 1};
	};
	std::vector<ArticulationState> articulations;
	RA3Particles::SystemId terrainLeftSys = 0, terrainRightSys = 0;
	const RA3Particles::Template *terrainLeftTmpl = nullptr, *terrainRightTmpl = nullptr;
	/// (909770) the tracks' dust, left and right, for each entry of its TerrainParticleMapping
	std::vector<std::array<RA3Particles::SystemId, 2>> trackDust;
	// W3DSpotlightDraw runtime state (0x008F8500, 0x008F81D0)
	bool spotlightActive = false;
	ObjectID spotlightTarget = INVALID_ID;
	float spotlightRefreshLeft = 0.0f, spotlightSweepElapsed = 0.0f;
	float spotlightYaw = 0.0f, spotlightPitch = 0.0f;
	float spotlightFromYaw = 0.0f, spotlightFromPitch = 0.0f;
	// <AttachModel> chosen option per entry
	std::vector<int> attachChoices;
	std::vector<uint8_t> hidden;    // per part of the model
	bool hiddenDirty = true;
	unsigned trackMarks = 0;		// (RA3TrackMarks)
	// the particle systems of the states now: the system and where it is emitted from
	struct ActiveParticles
	{
		RA3Particles::SystemId id = 0;
		const ParticleBone *bone = nullptr;
		int pivot = -1;
		RA3Render::Xform local;     // (2026-10-28) its place in the object: FollowBone, its bone's at the last pose; else
		                            // its bone's when it was made
		bool paused = false;        // (2026-10-28) not emitting: the drawable hidden or in the fog
	};
	std::vector<ActiveParticles> particles;
	std::vector<ActiveParticles> autoParticles; // AutoParticleSystemSettings (0x90BAC0)
	uint8_t autoParticleMask = 0;
	std::vector<RA3Particles::SystemId> boneArcs;	// (RA3DrawableExtension::boneArcs) one each, made once
	bool particlesDirty = true;
	uint32_t random = 1;
	UnsignedInt lastRenderTime = 0;
	UnsignedInt lastAnimFrame = 0;  // (CSE_RA3_LOGIC_CLOCK=1) the logic frame the animation was last advanced at
	bool animPaused = false;        // (E273 12-18, ANIM_POWER_FLAG: 8EED80's paused state)
	// the pose of the frame being drawn, from its opaque pass, reused by its blended pass
	UnsignedInt poseFrame = 0;
	RA3Render::Pose pivots;
	// (V4, step 2) the animations blend (AnimationBlendTime): the model and object transform of the last pose, and while
	// a new animation blends in, the pose it started from (in the object: pivots relative to the object's transform)
	const RA3Render::Model *poseModel = nullptr;
	RA3Render::Xform poseWorld;
	RA3Render::Pose blendFrom;
	float blendLeft = 0, blendTotal = 0;     // frames
	// (IDA round 8, 8.9.2) the animation before goes on while the new one blends in: the last pose's animation, frame and
	// pace (frames a second, backwards negative; looping), and while blending, the one before's
	const Sage::W3DAnimationData *lastPoseAnim = nullptr;
	float lastPoseFrame = 0, lastPoseStep = 0;
	bool lastPoseLoop = false;
	const Sage::W3DAnimationData *blendAnim = nullptr;
	float blendAnimFrame = 0, blendAnimStep = 0;
	bool blendAnimLoop = false;
	RA3Render::Pose blendPose;
	unsigned rgb = 0;
	bool flashes = false;
	// (R10.18, the user's issue 22) the size it is drawn at (shrunk: its COLLISION_GEOMETRY_SIZE_MULT), going there
	// in a few frames; about where it stands
	float scale = 1;
	float shrunkTo = 1;			///< the part of it that is the Shrink ray's
	float scaleOrigin[3] = {0, 0, 0};
	// (R10.18, the user's issue 24) per part: the Athena's shield dome drawn the shield's size
	std::vector<float> partScales;
	// (R10.18, the user's issue 26) a wreck's pieces in flight (runDynamics): each BoneVolume's pivot; the other pivots
	// go with the piece they hang off
	struct Body
	{
		int pivot = -1;
		RA3Render::Xform start;       // rigid body initial world transform at collapse creation (0x008A6510 / 0x00889620)
		float p[3] = {0, 0, 0}, v[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, w[3] = {0, 0, 0};
		float prevP[3] = {0, 0, 0}, prevQ[4] = {0, 0, 0, 1};
		float invMass = 1.0f, invInertia = 1.0f;
		float invInertiaBox[3] = {1, 1, 1};   // about its own axes (0x00A27BA0)
		float maxInertia = 1.0f, spin = 0.0f;
		float boundsMin[3] = {0, 0, 0}, boundsMax[3] = {0, 0, 0};  // its shape's, about the object's origin (0x008DE6E0)
		float staticFriction = 0.6f;
		float halfSize[3] = {2, 2, 2};
		float radius = 0.0f;                  // a ball's; 0: no ball
		bool thin = false;                    // a triangle (0x008DC370), its corners about its middle; else a box
		float corner[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
		float linearDrag = 0.0f, angularDrag = 0.05f;
		float half = 2, bounce = 0.3f, friction = 0.5f;
		int contactTag = 0;
		bool hitWater = false;
		bool hitGround = false;
	};
	struct ActiveJoint
	{
		int bodyA = -1, bodyB = -1;
		float localAnchorA[3] = {0, 0, 0}, localAnchorB[3] = {0, 0, 0};
		float restRelQ[4] = {0, 0, 0, 1};
		float localAxisB[3] = {1, 0, 0};
		int swingType = 0, twistType = 0;
		float swingAngle = 0.0f, twistAngle = 0.0f, maxDisp = 0.0f;
		float swingRate = 0.0f, twistRate = 0.0f;       // SwingDisplacementLimit, TwistDisplacementLimit: radians a step
		float reach[3] = {0, 0, 0};                     // from the parent's middle to the child's bone, in the parent's axes
	};
	bool dynamicsStarted = false;
	std::vector<Body> bodies;
	std::vector<ActiveJoint> joints;
	std::vector<int> pivotBody;       // per pivot: the body it goes with (-1: none)
	float dynamicsAge = 0;
	float dynamicsOrigin[3] = {0, 0, 0};    // the object's place then (it sinks: the pieces with it)
	DWORD dynamicsTick = 0;
	UnsignedInt dynamicsFrame = 0;
	std::vector<Coord3D> dynamicsFlings;    // the velocities given it (0x00777400 -> 0x00908110), not yet dealt out
	bool dynamicsFrameKnown = false;        // dynamicsFrame: the frame of the first of them, before the first drawing
	float dynamicsLeft = 0;                 // the time not yet stepped (less than a step)
	double decalStartSec = -1.0;
	UnsignedInt decalStartFrame = 0;
	// (R5.12) the animation sounds: the animation and frame they were last checked at
	const Sage::W3DAnimationData *soundAnim = nullptr;
	int soundAnimState = -1;
	float soundFrame = -1;
	// (2026-10-30) the FX events likewise
	const Sage::W3DAnimationData *fxAnim = nullptr;
	int fxAnimState = -1;
	float fxFrame = -1;
	// (the miner module) the object's dock with a turntable (asked once), the table's pivot in the model drawn
	bool dockAsked = false;
	const RA3QueueDockBehavior *dock = nullptr;
	const RA3Render::Model *tableModel = nullptr;
	int tablePivot = -1;

	float rand01()
	{
		random = random * 1664525u + 1013904223u;
		return (random >> 8) / 16777216.0f;
	}
};

/// (R10.11) whether a model at this place may show in the view: its rest pose's bounding sphere (grown by half and
/// 10 units: animations, the parts that blend) against the planes of the view's frustum (viewProj: world -> clip, row
/// vectors, z in 0..1). Red Alert 3's view draws the drawables of a wider region than Zero Hour's (W3DView::
/// getAxisAlignedViewRegion: the cliffs' rock faces at the screen's edge); what of it is off the screen is posed as
/// before and not drawn. The shadows' view (the sun's) by its sides only: what casts a shadow may stand nearer to the
/// sun than its near plane. CSE_RA3_MODELCULL=0: every one drawn.
bool modelInView(const RA3Render::View &view, const RA3Render::Model &model, const Matrix3D &m, bool sidesOnly)
{
	static const bool cull = !getenv("CSE_RA3_MODELCULL") || getenv("CSE_RA3_MODELCULL")[0] != '0';
	if (!cull)
		return true;
	Vector3 c;
	Matrix3D::Transform_Vector(m, Vector3(model.center[0], model.center[1], model.center[2]), &c);
	const float scale = std::max(m.Get_X_Vector().Length(), std::max(m.Get_Y_Vector().Length(), m.Get_Z_Vector().Length()));
	const float radius = model.radius * scale * 1.5f + 10.0f;
	const float (&v)[4][4] = view.viewProj.m;
	// the planes: w + x, w - x, w + y, w - y, z, w - z (each column k of the matrix: v[0..3][k])
	static const int A[6] = {3, 3, 3, 3, 2, 3}, B[6] = {0, 0, 1, 1, -1, 2};
	static const float S[6] = {1, -1, 1, -1, 0, -1};
	for (int i = 0; i < (sidesOnly ? 4 : 6); ++i)
	{
		float p[4];
		for (int r = 0; r < 4; ++r)
			p[r] = v[r][A[i]] + (B[i] >= 0 ? S[i] * v[r][B[i]] : 0.0f);
		const float len = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
		if (len <= 0)
			continue;
		if ((p[0] * c.X + p[1] * c.Y + p[2] * c.Z + p[3]) / len < -radius)
			return false;
	}
	return true;
}

/// (R10.18, the user's issue 22) the size an object is drawn at: its attribute modifiers' COLLISION_GEOMETRY_SIZE_MULT
/// (the Shrink ray: 50%; Red Alert 3 draws a shrunk unit that much smaller, its data has nothing else for it).
/// CSE_RA3_SHRINK=0: drawn at its size (to compare)
static float drawnScaleOf(const Object *obj)
{
	static const bool off = getenv("CSE_RA3_SHRINK") && getenv("CSE_RA3_SHRINK")[0] == '0';
	const SageAttributeModifierPool *pool = off ? nullptr : SageAttributeModifierPool::of(obj);
	const Real s = pool ? pool->multiplier(SageAttributeModifierPool::COLLISION_GEOMETRY_SIZE_MULT) : 1.0f;
	return s > 0.05f && s < 20.0f ? (float)s : 1.0f;
}

/// the view with what is drawn made `scale` times its size about `origin` (in the world: clip = p M viewProj); the
/// lighting, the fog and the shadow lookup still see the unscaled places, near enough for a unit
static RA3Render::View scaledView(const RA3Render::View &view, float scale, const float origin[3])
{
	RA3Render::Mat m = RA3Render::Mat::identity();
	for (int k = 0; k < 3; ++k)
	{
		m.m[k][k] = scale;
		m.m[3][k] = origin[k] * (1.0f - scale);
	}
	RA3Render::View out = view;
	out.viewProj = m * view.viewProj;
	return out;
}

/// (R7.8) how see-through and tinted the drawable is: its opacity (a building being placed, stealth); a tint only
/// for a drawable of no object (what is being placed: red where it cannot be)
void lookOf(const Drawable *draw, const DrawStates *ds, RA3Render::DrawOptions &options)
{
	if (!draw)
		return;
	// (R10.15, the user's issue 18) frozen, the Iron Curtain, the Chronal Rift: its attribute modifiers' Shader
	if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(draw->getObject()))
		options.shaderOverride = RA3Render::shaderOverride(pool->shaderOverride());
	// CustomSageEngine (rules 4, E260 12-14, the fourth cycle's no. 10 RIFT_SHADER: R51-87, 539060 / R52-33 520460, E2) out of time in the Chronal Rift
	// (or a placement ghost's BuildPlacementShader): against an attribute modifier's by Priority, the higher (of equal ones the later-pushed)
	if (const Sage::Asset *rift = RA3DrawableExtension::riftShader(draw))
	{
		const RA3Render::ShaderOverride *o = RA3Render::shaderOverride(rift);
		if (o && (!options.shaderOverride || RA3Render::shaderOverridePriority(o) >= RA3Render::shaderOverridePriority(options.shaderOverride)))
			options.shaderOverride = o;
	}
	Real opacity = draw->getEffectiveOpacity();
	if (ds && (!ds->affectedByStealth || (ds->invertStealthOpacity && !ds->disguise)))
	{
		Drawable *mut = const_cast<Drawable *>(draw);
		const Real explicitOp = mut->friend_getExplicitOpacity() * RA3DrawableExtension::timedOpacity(draw);
		if (!ds->affectedByStealth)
			opacity = explicitOp;
		else
			opacity = explicitOp * (1.0f - mut->friend_getEffectiveStealthOpacity());
	}
	options.opacity = opacity < 0.0f ? 0.0f : opacity > 1.0f ? 1.0f : opacity;
	if (RA3DrawableExtension::tintOf(draw, options.tint))
		return;
	// (2026-10-29, the user's issue) an object's too: Red Alert 3's tints multiply (its envelope rests at 1 1 1; Drawable's
	// Red Alert 3 colours are its less one, so one is added back): an EMP or no power a quarter as bright, a sniped pilot's
	// vehicle 0.8. CSE_RA3_TINT_OLD=1: none on objects, as before
	static const bool tintOld = getenv("CSE_RA3_TINT_OLD") && getenv("CSE_RA3_TINT_OLD")[0] == '1';
	const Vector3 *objectTint = draw->getObject() && !tintOld && TheGlobalData->m_ra3Only ? draw->getTintColor() : nullptr;
	if (objectTint)
		for (int k = 0; k < 3; ++k)
		{
			const Real v = 1.0f + (k == 0 ? objectTint->X : k == 1 ? objectTint->Y : objectTint->Z);
			options.tint[k] = v > 0.0f ? v : 0.0f;
		}
	const Vector3 *tint = draw->getObject() ? nullptr : draw->getTintColor();
	if (tint)
	{
		// (Zero Hour adds its tint to the lights; here it is multiplied in: the tint's colour brighter, the others
		// darkened)
		const Real c[3] = {tint->X, tint->Y, tint->Z};
		Real most = c[0];
		for (int k = 1; k < 3; ++k)
			if (c[k] > most)
				most = c[k];
		for (int k = 0; k < 3; ++k)
		{
			const Real v = 1.0f + c[k] - 0.8f * most;
			options.tint[k] = v > 0.0f ? v : 0.0f;
		}
	}
}

const ModelState *currentModelState(const Runtime &r)
{
	return r.states && r.modelState >= 0 ? &r.states->models[r.modelState] : nullptr;
}

const AnimState *currentAnimState(const Runtime &r)
{
	return r.states && r.animState >= 0 ? &r.states->anims[r.animState] : nullptr;
}

/// a new animation of the state: picked at random, its speed and its start
RA3Render::Xform inverseOf(const RA3Render::Xform &x);

void startAnimation(Runtime &r, bool keepTime)
{
	const AnimState *as = currentAnimState(r);
	const int prevAnimIdx = r.anim;
	r.anim = -1;
	if (!as || as->anims.empty())
		return;
	// 0x0090D620: if the state's Lua <Script> returned an AnimNickName string, select that <Animation> first
	int forced = -1;
	if (!r.requestedAnimNick.empty())
	{
		for (size_t i = 0; i < as->anims.size(); ++i)
			if (!as->anims[i].nickName.empty() && _stricmp(as->anims[i].nickName.c_str(), r.requestedAnimNick.c_str()) == 0)
			{
				forced = (int)i;
				break;
			}
		r.requestedAnimNick.clear();
	}
	r.anim = forced >= 0 ? forced : 0;
	if (forced < 0 && as->anims.size() > 1)
	{
		// 0x008E9030: avoid repeating previous index when AllowRepeatInRandomPick is false
		const int avoid = (!as->allowRepeatInRandomPick && prevAnimIdx >= 0 && prevAnimIdx < (int)as->anims.size()) ? prevAnimIdx : -1;
		float total = 0;
		for (size_t i = 0; i < as->anims.size(); ++i)
			if ((int)i != avoid)
				total += as->anims[i].priority;
		if (total > 0)
		{
			float pick = r.rand01() * total;
			for (size_t i = 0; i < as->anims.size(); ++i)
			{
				if ((int)i == avoid)
					continue;
				r.anim = (int)i;
				if (pick < as->anims[i].priority)
					break;
				pick -= as->anims[i].priority;
			}
		}
		else
		{
			r.anim = (int)(r.rand01() * as->anims.size()) % (int)as->anims.size();
			if (r.anim == avoid)
				r.anim = (r.anim + 1) % (int)as->anims.size();
		}
	}
	const AnimEntry &e = as->anims[r.anim];
	const uint32_t effFlags = as->flags | e.flags;
	// (V4, step 2) blended in from the pose it had (AnimationBlendTime, in frames of 30 a second; Red Alert 3's default 5),
	// unless the animation goes on where it was (MAINTAIN_FRAME_ACROSS_STATES) or the model changed (another skeleton);
	// CSE_RA3_ANIM_BLEND=0: switched at once, as before
	static const bool blending = !getenv("CSE_RA3_ANIM_BLEND") || getenv("CSE_RA3_ANIM_BLEND")[0] != '0';
	if (!(e.mustCompleteBlend && r.blendLeft > 0.0f))
		r.blendLeft = 0;
	// (IDA round 8, 8.9.3) the blend's length is kept within 1 .. the new animation's frames - 1 (none for one shorter)
	const float newFrames = e.anim && e.anim->frameCount ? (float)e.anim->frameCount : 0.0f;
	const float blendTime = std::min(std::max(e.blendTime, 1.0f), newFrames - 1.0f);
	if (r.blendLeft <= 0.0f && blending && r.model && !r.model->isGltf() && !keepTime && e.blendTime > 0 && blendTime >= 1.0f && r.model && r.poseModel == r.model && !r.pivots.empty() &&
	    r.pivots.size() == r.model->pivotCount() && !(r.states && r.states->dynamics))
	{
		const RA3Render::Xform toObject = inverseOf(r.poseWorld);
		r.blendFrom.resize(r.pivots.size());
		for (size_t i = 0; i < r.pivots.size(); ++i)
			r.blendFrom[i] = RA3Render::compose(toObject, r.pivots[i]);
		r.blendLeft = r.blendTotal = blendTime;
		r.blendAnim = r.lastPoseAnim;
		r.blendAnimFrame = r.lastPoseFrame;
		r.blendAnimStep = r.lastPoseStep;
		r.blendAnimLoop = r.lastPoseLoop;
	}
	const Sage::W3DAnimationData *an = e.anim;
	const float frames = an && an->frameCount ? (float)an->frameCount : 1.0f;
	const float rate = an && an->frameRate ? (float)an->frameRate : 30.0f;
	r.speed = e.speedMin + (e.speedMax - e.speedMin) * r.rand01();
	if (e.absoluteTime > 0.001f)
		r.speed = frames / rate / e.absoluteTime;
	if (r.speed <= 0)
		r.speed = 1;
	const bool backwards = e.mode == MODE_LOOP_BACKWARDS || e.mode == MODE_ONCE_BACKWARDS;
	r.startFrame = 0;
	if (effFlags >> FLAG_RANDOMSTART & 1)
		r.startFrame = r.rand01() * (frames - 1);
	else if ((effFlags >> FLAG_START_FRAME_LAST & 1) && !backwards)
		r.startFrame = frames - 1;
	else if ((effFlags >> FLAG_START_FRAME_FIRST & 1) && backwards)
		r.startFrame = frames - 1;
	if (!keepTime)
		r.animTime = 0;
	if (r.resumeAt >= 0)
	{
		// (0x90DF70 -> 0x90D620) in a loaded game it goes on as far as it was, whichever of the state's it is now
		const float at = r.resumeAt * (frames - 1);
		r.startFrame = backwards ? frames - 1 - at : at;
		r.animTime = 0;
		r.blendLeft = 0;
		if (r.resumeSpeed > 0)
			r.speed = r.resumeSpeed;
		r.resumeAt = -1;
	}
}

/// Retail RA3 1.12 client sub-frame interpolation (0x008F3850 *(float *)(TheGameClient + 96) & 0x006F6CB0 a3=0 render clock):
/// smooths 15 Hz GameLogic construction/unpack state across 60-144+ Hz render frames unless CSE_RA3_UNPACK_SMOOTH_ANIM_OLD=1
/// or CSE_RA3_LOGIC_CLOCK=1.
static bool unpackSmoothAnimOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNPACK_SMOOTH_ANIM_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(old != nullptr && old[0] == '1');
}

static float clientSubFrameAlphaNow()
{
	static const bool logicClock = getenv("CSE_RA3_LOGIC_CLOCK") && getenv("CSE_RA3_LOGIC_CLOCK")[0] == '1';
	if (logicClock || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isGamePaused())
		return 0.0f;
	static UnsignedInt s_trackedFrame = ~0u;
	static UnsignedInt s_frameStartMs = 0u;
	const UnsignedInt curFrame = TheGameLogic->getFrame();
	const UnsignedInt nowMs = RA3Render::clientMilliseconds();
	if (curFrame != s_trackedFrame)
	{
		s_trackedFrame = curFrame;
		s_frameStartMs = nowMs;
	}
	const float elapsedSec = nowMs >= s_frameStartMs ? (float)(nowMs - s_frameStartMs) * 0.001f : 0.0f;
	const float alpha = elapsedSec * (float)LOGICFRAMES_PER_SECOND;
	return alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
}

static float smoothConstructionPercentOf(const Object *obj, float subFrameAlpha)
{
	if (!obj)
		return 0.0f;
	Real pct = obj->getConstructionPercent();
	if (const RA3StructureUnpackUpdate *upk = RA3StructureUnpackUpdate::of(obj))
	{
		if (upk->isActive())
			return upk->ra3ClientSmoothFraction(subFrameAlpha) * 100.0f;
		pct += subFrameAlpha * upk->ra3ClientPercentPerFrame();
	}
	else if (subFrameAlpha > 0.0f && obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD))
	{
		const Player *p = obj->getControllingPlayer();
		const Real totalFrames = p ? (Real)obj->getTemplate()->calcTimeToBuild(p) : 0.0f;
		if (totalFrames > 0.0f)
			pct += subFrameAlpha * (100.0f / totalFrames);
	}
	return pct < 0.0f ? 0.0f : (pct > 100.0f ? 100.0f : (float)pct);
}

/// the frame of the animation now; `done` when a one-shot one has played to its end
float animationFrame(const Runtime &r, const Object *obj, bool &done, float subFrameAlpha = 0.0f)
{
	done = false;
	const AnimState *as = currentAnimState(r);
	if (!as || r.anim < 0)
		return 0;
	const AnimEntry &e = as->anims[r.anim];
	if (!e.anim || !e.anim->frameCount)
		return 0;
	const float n = (float)e.anim->frameCount, last = n - 1;
	const float rate = e.anim->frameRate ? (float)e.anim->frameRate : 30.0f;
	// Retail RA3 1.12 W3DModelDraw::pose (0x0090ECF0):
	// - case 7 (MODE_MATCH_UNPACKING): queries 0x006FD550 -> 0x006F6CB0(unpack, &frac, a3=0) using live render-clock progress
	//   (falling back to smooth interpolated constructionPercent when no active StructureUnpackUpdate is present).
	// - case 2 (MODE_ONCE), MODE_MANUAL, MODE_PLAY_TO_FRAME: advance smoothly at render dt via r.animTime (NEVER snapped to
	//   15 Hz obj->getConstructionPercent()!).
	if (unpackSmoothAnimOn())
	{
		if (e.mode == MODE_MATCH_UNPACKING && obj)
		{
			const float effAlpha = r.animPaused ? 0.0f : subFrameAlpha;
			if (const RA3StructureUnpackUpdate *upk = RA3StructureUnpackUpdate::of(obj))
				if (upk->isActive())
					return upk->ra3ClientSmoothFraction(effAlpha) * last;
			if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				return (smoothConstructionPercentOf(obj, effAlpha) * 0.01f) * last;
		}
	}
	else if (as->cond.unpacking && obj && obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
	         (e.mode == MODE_ONCE || e.mode == MODE_MATCH_UNPACKING || e.mode == MODE_MANUAL || e.mode == MODE_PLAY_TO_FRAME))
	{
		Real pct = obj->getConstructionPercent();
		pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
		return pct / 100.0f * last;
	}
	const float f = r.startFrame + r.animTime * rate;
	switch (e.mode)
	{
	case MODE_MANUAL:
	{
		// CC3 1.9 IDA 0x005F8336 + 0x005E3E84 -> 0x00471037 -> 0x007856E6: TiberiumCrystalBehavior drives manual
		// animation frame continuously during stage growth (v11: last -> 0) and harvesting (v12: 0 -> last).
		if (cc3TiberiumRenderOn() && obj)
		{
			if (const RA3TiberiumCrystalBehavior *crystal = RA3TiberiumCrystalBehavior::of(obj))
			{
				const float effAlpha = r.animPaused ? 0.0f : subFrameAlpha;
				const float full = crystal->visualFullnessFraction(effAlpha);
				const float clamped = full < 0.0f ? 0.0f : (full > 1.0f ? 1.0f : full);
				return (1.0f - clamped) * last;
			}
		}
		// (multi-game 1.4.1) a Tiberium crystal (one of the engine's supply warehouses: CC3Tiberium.h): the frame shows
		// how much of a full one it holds (its cells sink into the ground one by one: the first frame full, the last
		// empty)
		static const NameKeyType warehouseKey = NAMEKEY("SupplyWarehouseDockUpdate");
		const RA3OreNodeBehavior *oreNode = obj ? RA3OreNodeBehavior::of(obj) : nullptr;
		const SupplyWarehouseDockUpdate *w =
			(!oreNode && obj) ? static_cast<const SupplyWarehouseDockUpdate *>(obj->findUpdateModule(warehouseKey)) : nullptr;
		const Int startBoxes = oreNode ? oreNode->getStartingBoxes() : (w ? w->getStartingBoxes() : 0);
		const Int curBoxes = oreNode ? oreNode->getBoxesStored() : (w ? w->getBoxesStored() : 0);
		if (startBoxes > 0)
		{
			const float held = (float)curBoxes / (float)startBoxes;
			return (1.0f - (held < 0 ? 0 : held > 1 ? 1 : held)) * last;
		}
		return r.startFrame;
	}
	case MODE_LOOP:
		return fmodf(f, n);
	case MODE_LOOP_BACKWARDS:
		return last - fmodf(f, n);
	case MODE_ONCE_BACKWARDS:
		done = f >= last;
		return f >= last ? 0 : last - f;
	case MODE_LOOP_PINGPONG:
	{
		if (last <= 0)
			return 0;
		const float p = fmodf(f, 2 * last);
		return p <= last ? p : 2 * last - p;
	}
	default:     // ONCE, PLAY_TO_FRAME, MATCH_UNPACKING
		done = f >= last;
		return f >= last ? last : f;
	}
}

/// (R10.10) whether the GameObject is a TERRAIN_LIKE_GROUND_OBJECT (the city's street segments: flat meshes a little
/// below their place, which the ground would hide)
bool terrainLikeObject(uint32_t gameObjectId)
{
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *go = mgr ? mgr->find(Sage::hash("GameObject"), gameObjectId) : nullptr;
	if (!go)
		return false;
	int bit = -1;
	for (const Sage::EnumName *e = Sage::KindOfNames; e && e->name; ++e)
		if (strcmp(e->name, "TERRAIN_LIKE_GROUND_OBJECT") == 0)
			bit = e->value;
	if (bit < 0)
		return false;
	const std::vector<uint32_t> kinds = Sage::TokenObject::root(*go).getFlags("KindOf", Sage::KindOfWords);
	return (size_t)(bit / 32) < kinds.size() && ((kinds[bit / 32] >> (bit % 32)) & 1) != 0;
}

/// The original's way (1.12; Uprising's the same). CSE_RA3_DYNAMICS_OLD=1, Command & Conquer 3's and 4's: gravity -600, a step up to
/// 60 a second, every wreck thrown apart by itself, its drag 30 times a second
bool dynamicsAsOriginal()
{
	static const bool old = getenv("CSE_RA3_DYNAMICS_OLD") && getenv("CSE_RA3_DYNAMICS_OLD")[0] == '1';
	return !old && Sage::isRedAlert3Family();
}

/// CSE_RA3_DYNAMICS_LOG=1: the throws and each step of the pieces in the log
bool dynamicsLogged()
{
	static const bool on = getenv("CSE_RA3_DYNAMICS_LOG") && getenv("CSE_RA3_DYNAMICS_LOG")[0] == '1';
	return on;
}

/// (0x008E2850: the world made with CDBC94, the logic's 1/15 s, and the gravity at CB27A8 (Uprising 0x00923BE0: CC6A3C) = 0 0 -160;
/// 0x00A1BF90's 1/60 and -600 are only its defaults, written over)
const float DYNAMICS_STEP = 1.0f / 15.0f;
const float DYNAMICS_GRAVITY = 160.0f;

/** (0x00908110 -> 0x008E2040 -> 0x008DE6E0, 0x008E1090, E1) the velocity (units a second) given the whole wreck, and to each piece what is its own:
	* its place from the object's origin times Explodiness, and up to FlingPerturbation either way along each axis. Turned by it at a point drawn in its
	* bounds (without the mass: little), and by up to Spinniness times its greatest inertia either way about each axis: a thin piece spins more about
	* its long axis. Nothing given (0x007BF320: only what is above 0): the pieces just fall */
void flingDynamics(Runtime &r, const DrawStates &ds, const Coord3D &objectPos, const Coord3D &given)
{
	const bool log = dynamicsLogged();
	for (Runtime::Body &b : r.bodies)
	{
		const float off[3] = {b.p[0] - objectPos.x, b.p[1] - objectPos.y, b.p[2] - objectPos.z};
		const float g[3] = {given.x, given.y, given.z};
		float v[3], at[3], arm[3], j[3], turn[3], local[3];
		for (int c = 0; c < 3; ++c)
			v[c] = g[c] + off[c] * ds.explodiness + (r.rand01() * 2.0f - 1.0f) * ds.fling;
		for (int c = 0; c < 3; ++c)
			at[c] = b.boundsMin[c] + (b.boundsMax[c] - b.boundsMin[c]) * r.rand01();
		RA3Render::qrot(b.q, at, arm);
		for (int c = 0; c < 3; ++c)
		{
			const int d = (c + 1) % 3, e = (c + 2) % 3;
			j[c] = (arm[d] * v[e] - arm[e] * v[d]) * DYNAMICS_STEP + (r.rand01() * 2.0f - 1.0f) * b.spin * b.maxInertia;
		}
		const float inv[4] = {-b.q[0], -b.q[1], -b.q[2], b.q[3]};
		RA3Render::qrot(inv, j, local);
		for (int c = 0; c < 3; ++c)
			local[c] *= b.invInertiaBox[c];
		RA3Render::qrot(b.q, local, turn);
		for (int c = 0; c < 3; ++c)
		{
			b.v[c] += v[c];
			b.w[c] += turn[c];
		}
		if (log)
			fprintf(stderr, "[ra3dynamics] f=%u %s pivot %d: from the origin %.2f %.2f %.2f given %.1f %.1f %.1f v %.1f %.1f %.1f w %.2f %.2f %.2f\n",
			        TheGameLogic ? TheGameLogic->getFrame() : 0, ds.name.c_str(), b.pivot, off[0], off[1], off[2], g[0], g[1], g[2],
			        b.v[0], b.v[1], b.v[2], b.w[0], b.w[1], b.w[2]);
	}
}

/// what a step finds out about a piece before it is moved
struct PieceStep
{
	float before[3], beforeTurn[3];       // its speeds as they were, and with the gravity: units a step
	float v[3], w[3];
	float add[3] = {0, 0, 0}, addTurn[3] = {0, 0, 0};       // what the pushes gave it
	float moved[3] = {0, 0, 0}, movedTurn[3] = {0, 0, 0};   // and only moved it by
};

/// a corner the ground pushed in a step (0x00A1D0E0)
struct GroundHit
{
	int body = 0;
	float force = 0.0f;                   // the push up over its mass: units a step
	float at[3] = {0, 0, 0};
};

/// a piece's corner on the ground or under it (0x008DB440)
struct GroundContact
{
	int body = 0;
	float arm[3];                 // from its middle
	float dir[3][3];              // the ground's normal, the way its corner turns, across that
	float turn[3][3];             // what a push along each turns it
	float per[3];                 // the push for one unit of each: 1 / (invMass + ...)
	float want[4];                // the pushes asked for: the three, and by how much it is moved out
	float push[4] = {0, 0, 0, 0};
};

/// two pieces held together (0x00A22A80)
struct HeldPair
{
	int a = 0, b = 0;             // the parent's and the child's
	float armA[3], armB[3];
	float dir[3][3], turnA[3][3], turnB[3][3], per[3], gap[3];                // the places
	float axis[3][3], spinA[3][3], spinB[3][3], perTurn[3], low[3], high[3];  // the turning: about the twist, then the swing
	float push[3] = {0, 0, 0}, twist[3] = {0, 0, 0};
};

inline float dot3(const float a[3], const float c[3]) { return a[0] * c[0] + a[1] * c[1] + a[2] * c[2]; }
inline void cross3(const float a[3], const float c[3], float out[3])
{
	out[0] = a[1] * c[2] - a[2] * c[1];
	out[1] = a[2] * c[0] - a[0] * c[2];
	out[2] = a[0] * c[1] - a[1] * c[0];
}

/// (0x008DF120, E1) the ground below a point: the cell's (10 a side) four heights mixed, the normal of the cell's half the point is over; the point on
/// the ground nearest, along that normal. FALSE: off the map
bool groundUnder(const float at[3], float normal[3], float &above)
{
	const float CELL = 10.0f;
	if (!TheTerrainLogic)
		return false;
	const float cx = floorf(at[0] / CELL) * CELL, cy = floorf(at[1] / CELL) * CELL;
	const float fx = (at[0] - cx) / CELL, fy = (at[1] - cy) / CELL;
	const float h00 = TheTerrainLogic->getGroundHeight(cx, cy), h10 = TheTerrainLogic->getGroundHeight(cx + CELL, cy);
	const float h01 = TheTerrainLogic->getGroundHeight(cx, cy + CELL), h11 = TheTerrainLogic->getGroundHeight(cx + CELL, cy + CELL);
	const float height = (h00 * (1.0f - fx) + h10 * fx) * (1.0f - fy) + (h01 * (1.0f - fx) + h11 * fx) * fy;
	const bool first = fx + fy < 1.0f;
	const float dx = first ? h10 - h00 : h11 - h01, dy = first ? h01 - h00 : h11 - h10;
	const float length = sqrtf(dx * dx + dy * dy + CELL * CELL);
	normal[0] = -dx / length;
	normal[1] = -dy / length;
	normal[2] = CELL / length;
	above = (at[2] - height) * normal[2];
	return true;
}

/// a push's turning of a piece: its inverse inertia, in the world
void turnedBy(const Runtime::Body &b, const float j[3], float out[3])
{
	const float inverse[4] = {-b.q[0], -b.q[1], -b.q[2], b.q[3]};
	float local[3];
	RA3Render::qrot(inverse, j, local);
	for (int c = 0; c < 3; ++c)
		local[c] *= b.invInertiaBox[c];
	RA3Render::qrot(b.q, local, out);
}

/** (0x008E1CD0 -> 0x008DF570; 0x008DB440, 0x00A254C0, E1) what of a piece meets the ground, under it or not yet: a ball's lowest point, a thin piece's
	* three corners, else the four corners of the side facing down most. Each asks to be pushed up as far as it would be under after the step, and
	* Bounciness times what it came at, and to stop sideways */
void findContacts(const Runtime::Body &b, PieceStep &st, int body, std::vector<GroundContact> &contacts)
{
	float arms[4][3];
	int corners = 0;
	if (b.radius > 0.0f)
	{
		arms[0][0] = arms[0][1] = arms[0][2] = 0.0f;
		corners = 1;
	}
	else if (b.thin)
	{
		for (; corners < 3; ++corners)
			RA3Render::qrot(b.q, b.corner[corners], arms[corners]);
	}
	else
	{
		float axis[3][3], steep[3];
		for (int a = 0; a < 3; ++a)
		{
			const float along[3] = {a == 0 ? b.halfSize[0] : 0.0f, a == 1 ? b.halfSize[1] : 0.0f, a == 2 ? b.halfSize[2] : 0.0f};
			const float unit[3] = {a == 0 ? 1.0f : 0.0f, a == 1 ? 1.0f : 0.0f, a == 2 ? 1.0f : 0.0f};
			float straight[3];
			RA3Render::qrot(b.q, along, axis[a]);
			RA3Render::qrot(b.q, unit, straight);
			steep[a] = fabsf(straight[2]);
		}
		const int down = steep[0] <= steep[1] ? (steep[1] > steep[2] ? 1 : 2) : (steep[0] > steep[2] ? 0 : 2);
		const int one = down == 0 ? 1 : 0, two = down == 2 ? 1 : 2;
		const float sign = axis[down][2] < 0.0f ? 1.0f : -1.0f;
		for (; corners < 4; ++corners)
			for (int c = 0; c < 3; ++c)
				arms[corners][c] = sign * axis[down][c] + ((corners & 1) ? -axis[one][c] : axis[one][c]) + ((corners & 2) ? -axis[two][c] : axis[two][c]);
	}
	for (int k = 0; k < corners; ++k)
	{
		GroundContact g;
		g.body = body;
		float above;
		const float at[3] = {b.p[0] + arms[k][0], b.p[1] + arms[k][1], b.p[2] + arms[k][2]};
		if (!groundUnder(at, g.dir[0], above))
			continue;
		above -= b.radius;
		for (int c = 0; c < 3; ++c)
			g.arm[c] = arms[k][c] - g.dir[0][c] * b.radius;
		cross3(g.arm, g.dir[0], g.dir[1]);
		float length2 = dot3(g.dir[1], g.dir[1]);
		if (length2 < 0.0001f)
		{
			const float aside[3] = {fabsf(g.dir[0][0]) > 0.7071f ? 0.0f : 1.0f, fabsf(g.dir[0][0]) > 0.7071f ? 1.0f : 0.0f, 0.0f};
			cross3(g.dir[0], aside, g.dir[1]);
			length2 = dot3(g.dir[1], g.dir[1]);
		}
		const float scale = 1.0f / sqrtf(length2);
		for (int c = 0; c < 3; ++c)
			g.dir[1][c] *= scale;
		cross3(g.dir[0], g.dir[1], g.dir[2]);
		float was[3], goes[3], spun[3];
		cross3(st.beforeTurn, g.arm, spun);
		for (int c = 0; c < 3; ++c)
			was[c] = st.before[c] + spun[c];
		cross3(st.w, g.arm, spun);
		for (int c = 0; c < 3; ++c)
			goes[c] = st.v[c] + spun[c];
		for (int d = 0; d < 3; ++d)
		{
			float lever[3];
			cross3(g.arm, g.dir[d], lever);
			turnedBy(b, lever, g.turn[d]);
			g.per[d] = 1.0f / (b.invMass + dot3(lever, g.turn[d]));
			g.want[d] = -dot3(g.dir[d], goes) * g.per[d];
		}
		const float under = -above * g.per[0];
		const float back = b.bounce * dot3(g.dir[0], was) * g.per[0];		// (below 0: it came at the ground)
		g.want[0] += under;
		g.want[3] = under;
		if (g.want[0] > back)
			g.want[0] -= under < 0.0f ? (back < 0.0f ? under + back : 0.0f) : back;
		contacts.push_back(g);
	}
}

/** (Uprising 0x00A32650, 1.12 0x00A22A80, E1) a joint's asks: the child's middle where the parent holds it, all of it at once; the twist gone, all of it; the
	* child's x axis no further from the parent's than SwingAngleLimit (SWING_CONE); and neither to turn more against the parent than
	* TwistDisplacementLimit, SwingDisplacementLimit a step. (The data has SWING_CONE and SWING_LOCKED with TWIST_LOCKED only: a hinge and an axle are
	* taken for a cone, an arc for locked) */
void findHold(const std::vector<Runtime::Body> &bodies, const std::vector<PieceStep> &steps, const Runtime::ActiveJoint &joint, HeldPair &h)
{
	const float FAR_OFF = 1.0e30f;
	h.a = joint.bodyA;
	h.b = joint.bodyB;
	const Runtime::Body &a = bodies[h.a], &b = bodies[h.b];
	const PieceStep &sa = steps[h.a], &sb = steps[h.b];
	RA3Render::qrot(a.q, joint.reach, h.armA);
	h.armB[0] = h.armB[1] = h.armB[2] = 0.0f;
	float goesA[3], goesB[3], apart[3], against[3];
	cross3(sa.w, h.armA, goesA);
	cross3(sb.w, h.armB, goesB);
	for (int c = 0; c < 3; ++c)
	{
		apart[c] = (b.p[c] + h.armB[c] + sb.v[c] + goesB[c]) - (a.p[c] + h.armA[c] + sa.v[c] + goesA[c]);
		against[c] = sb.w[c] - sa.w[c];
	}
	for (int d = 0; d < 3; ++d)
	{
		const float unit[3] = {d == 0 ? 1.0f : 0.0f, d == 1 ? 1.0f : 0.0f, d == 2 ? 1.0f : 0.0f};
		float leverA[3], leverB[3];
		RA3Render::qrot(b.q, unit, h.dir[d]);
		cross3(h.armA, h.dir[d], leverA);
		cross3(h.armB, h.dir[d], leverB);
		turnedBy(a, leverA, h.turnA[d]);
		turnedBy(b, leverB, h.turnB[d]);
		h.per[d] = 1.0f / (a.invMass + b.invMass + dot3(leverA, h.turnA[d]) + dot3(leverB, h.turnB[d]));
		h.gap[d] = dot3(h.dir[d], apart) * h.per[d];
	}
	// the child's turning seen from the parent's, and how a turn about each of the world's axes changes it (0x00A1FF50)
	const float inverse[4] = {-a.q[0], -a.q[1], -a.q[2], a.q[3]};
	float seen[4], change[3][3];
	RA3Render::qmul(inverse, b.q, seen);
	for (int e = 0; e < 3; ++e)
	{
		const float about[4] = {e == 0 ? 1.0f : 0.0f, e == 1 ? 1.0f : 0.0f, e == 2 ? 1.0f : 0.0f, 0.0f};
		float first[4], both[4];
		RA3Render::qmul(inverse, about, first);
		RA3Render::qmul(first, b.q, both);
		for (int d = 0; d < 3; ++d)
			change[d][e] = both[d] * 0.5f;
	}
	const float along[3] = {1, 0, 0}, beside[3] = {0, 1, 0}, over[3] = {0, 0, 1};
	float axisA[3], axisB[3];
	RA3Render::qrot(a.q, along, axisA);
	RA3Render::qrot(b.q, along, axisB);
	for (int d = 0; d < 3; ++d)
	{
		h.low[d] = -FAR_OFF;
		h.high[d] = FAR_OFF;
	}
	if (joint.twistType == 2)
		memcpy(h.axis[0], axisB, sizeof(axisB));
	else
	{
		memcpy(h.axis[0], change[0], sizeof(change[0]));
		h.low[0] = h.high[0] = seen[0];
	}
	const float cosine = dot3(axisA, axisB);
	if (joint.swingType == 0)
		for (int d = 1; d < 3; ++d)
		{
			memcpy(h.axis[d], change[d], sizeof(change[d]));
			h.low[d] = h.high[d] = seen[d];
		}
	else if (joint.swingType == 4 || cosine >= 0.99999f)
	{
		RA3Render::qrot(b.q, beside, h.axis[1]);
		RA3Render::qrot(b.q, over, h.axis[2]);
	}
	else
	{
		cross3(axisA, axisB, h.axis[1]);
		const float sine = sqrtf(std::max(1.0e-12f, dot3(h.axis[1], h.axis[1])));
		for (int c = 0; c < 3; ++c)
			h.axis[1][c] /= sine;
		cross3(h.axis[1], axisA, h.axis[2]);
		h.low[1] = (cosf(joint.swingAngle) - cosine) / sine;
	}
	for (int d = 0; d < 3; ++d)
	{
		turnedBy(a, h.axis[d], h.spinA[d]);
		turnedBy(b, h.axis[d], h.spinB[d]);
		h.perTurn[d] = 0.5f / (dot3(h.axis[d], h.spinA[d]) + dot3(h.axis[d], h.spinB[d]));
		const float turning = dot3(h.axis[d], against), rate = d == 0 ? joint.twistRate : joint.swingRate;
		const float low = h.low[d] + turning, high = h.high[d] + turning;
		h.low[d] = std::max(low, std::min(turning - rate, high)) * h.perTurn[d];
		h.high[d] = std::min(high, std::max(turning + rate, low)) * h.perTurn[d];
	}
}

/** (0x00A1BD00, E1) one step of the pieces, all in units a step. The pushes the ground and the joints ask for, one after the other, 20 times over (0x008E2850;
	* 0x00A1E0D0, 0x00A1F0F0): the ground's sideways ones up to StaticFriction times the push up of the time before, past that KineticFriction times;
	* how far a piece is under already moves it but gives it no speed. Then the place and the turning, then the drags, at most 1 radian a step kept
	* (0x00A1F910, 0x00A1F840). hits: every corner the ground pushed, where it is then (0x00A1D0E0) */
void stepOriginal(Runtime &r, std::vector<GroundHit> &hits)
{
	std::vector<PieceStep> steps;
	const float dt = DYNAMICS_STEP;
	std::vector<Runtime::Body> &bodies = r.bodies;
	std::vector<GroundContact> contacts;
	contacts.reserve(bodies.size() * 4);
	std::vector<HeldPair> holds(r.joints.size());
	steps.assign(bodies.size(), PieceStep());
	for (size_t i = 0; i < bodies.size(); ++i)
	{
		PieceStep &st = steps[i];
		for (int c = 0; c < 3; ++c)
		{
			st.before[c] = st.v[c] = bodies[i].v[c] * dt;
			st.beforeTurn[c] = st.w[c] = bodies[i].w[c] * dt;
		}
		st.v[2] -= DYNAMICS_GRAVITY * dt * dt;
		findContacts(bodies[i], st, (int)i, contacts);
	}
	for (size_t i = 0; i < holds.size(); ++i)
		findHold(bodies, steps, r.joints[i], holds[i]);

	for (int it = 0; it < 20 && (!contacts.empty() || !holds.empty()); ++it)
	{
		for (GroundContact &g : contacts)
		{
			const Runtime::Body &b = bodies[g.body];
			PieceStep &st = steps[g.body];
			float real[3], only[3];
			cross3(st.addTurn, g.arm, real);
			cross3(st.movedTurn, g.arm, only);
			for (int c = 0; c < 3; ++c)
			{
				only[c] += st.moved[c];
				real[c] += st.add[c] + only[c];
			}
			float push[4];
			for (int d = 0; d < 3; ++d)
				push[d] = g.push[d] + g.want[d] - dot3(g.dir[d], real) * g.per[d];
			push[3] = std::max(0.0f, g.push[3] + g.want[3] - dot3(g.dir[0], only) * g.per[0]);
			const float hold = b.staticFriction * g.push[0], slide = b.friction * g.push[0];
			for (int d = 1; d < 3; ++d)
				push[d] = push[d] <= -hold ? -slide : push[d] > hold ? slide : push[d];
			push[0] = std::max(0.0f, push[0]);
			for (int d = 0; d < 3; ++d)
				for (int c = 0; c < 3; ++c)
				{
					st.add[c] += g.dir[d][c] * (push[d] - g.push[d]) * b.invMass;
					st.addTurn[c] += g.turn[d][c] * (push[d] - g.push[d]);
				}
			for (int c = 0; c < 3; ++c)
			{
				st.moved[c] += g.dir[0][c] * (push[3] - g.push[3]) * b.invMass;
				st.movedTurn[c] += g.turn[0][c] * (push[3] - g.push[3]);
			}
			memcpy(g.push, push, sizeof(g.push));
		}
		for (HeldPair &h : holds)
		{
			PieceStep &sa = steps[h.a], &sb = steps[h.b];
			float byA[3], byB[3], apart[3], against[3], more[3], moreTurn[3];
			cross3(sa.addTurn, h.armA, byA);
			cross3(sb.addTurn, h.armB, byB);
			for (int c = 0; c < 3; ++c)
			{
				apart[c] = sb.add[c] + byB[c] - sa.add[c] - byA[c];
				against[c] = sb.addTurn[c] - sa.addTurn[c];
			}
			for (int d = 0; d < 3; ++d)
			{
				const float push = h.push[d] + dot3(h.dir[d], apart) * h.per[d] + h.gap[d];
				const float twist = h.twist[d] + dot3(h.axis[d], against) * h.perTurn[d];
				const float held = std::min(twist + h.high[d], 0.0f) + std::max(twist + h.low[d], 0.0f);
				more[d] = push - h.push[d];
				moreTurn[d] = held - h.twist[d];
				h.push[d] = push;
				h.twist[d] = held;
			}
			for (int d = 0; d < 3; ++d)
				for (int c = 0; c < 3; ++c)
				{
					sa.add[c] += h.dir[d][c] * more[d] * bodies[h.a].invMass;
					sb.add[c] -= h.dir[d][c] * more[d] * bodies[h.b].invMass;
					sa.addTurn[c] += h.turnA[d][c] * more[d] + h.spinA[d][c] * moreTurn[d];
					sb.addTurn[c] -= h.turnB[d][c] * more[d] + h.spinB[d][c] * moreTurn[d];
				}
		}
	}

	for (size_t i = 0; i < bodies.size(); ++i)
	{
		Runtime::Body &b = bodies[i];
		const PieceStep &st = steps[i];
		float v[3], w[3], spin[4], q[4];
		for (int c = 0; c < 3; ++c)
		{
			v[c] = st.v[c] + st.add[c];
			w[c] = st.w[c] + st.addTurn[c];
			spin[c] = (w[c] + st.movedTurn[c]) * 0.5f;
		}
		// two pieces far out of their joint's place can throw each other ever faster (1.12's own code does): such a one stays where it is
		const float far2 = dot3(v, v) + dot3(w, w) + dot3(st.moved, st.moved) + dot3(st.movedTurn, st.movedTurn);
		if (!(far2 < 1.0e6f))
		{
			memset(b.v, 0, sizeof(b.v));
			memset(b.w, 0, sizeof(b.w));
			continue;
		}
		for (int c = 0; c < 3; ++c)
			b.p[c] += v[c] + st.moved[c];
		spin[3] = 1.0f;
		RA3Render::qmul(spin, b.q, q);
		const float length = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
		for (int c = 0; c < 4; ++c)
			b.q[c] = q[c] / length;
		for (int c = 0; c < 3; ++c)
		{
			v[c] *= 1.0f - b.linearDrag;
			w[c] *= 1.0f - b.angularDrag;
		}
		const float turning = sqrtf(dot3(w, w));
		for (int c = 0; c < 3; ++c)
		{
			b.v[c] = v[c] / dt;
			b.w[c] = (turning > 1.0f ? w[c] / turning : w[c]) / dt;
		}
	}
	hits.clear();
	for (const GroundContact &g : contacts)
	{
		if (!(g.push[0] > 0.0f))
			continue;
		const Runtime::Body &b = bodies[g.body];
		GroundHit hit;
		hit.body = g.body;
		hit.force = g.push[0] * b.invMass;
		cross3(b.w, g.arm, hit.at);
		for (int c = 0; c < 3; ++c)
			hit.at[c] = hit.at[c] * dt + g.arm[c] + b.p[c];
		hits.push_back(hit);
	}
}

/// W3DDynamicsDraw simulation (addresses of Uprising 1.0 where not said):
/// - 0x008A6510 (createBoneVolumes) & 0x00889620 (captureBoneRestTransforms): each BoneVolume's shape offset is relative
///   to the object's world transform; bone rest offsets are captured relative to their governing rigid body's initial transform.
/// - 0x008A69C0 (createJoints) & 0x00886240 (initJointLimits): connects parent/child BoneVolume bodies at the child pivot rest
///   origin with SwingType (LOCKED/CONE/HINGE/AXLE/FREE), TwistType (LOCKED/ARC/FREE), displacement limits, and InertiaOverride.
/// - 0x008AC250 -> 0x00921DA0 -> 0x009228F0 -> 0x009217F0: the throw (flingDynamics).
/// - 0x00A2B830 -> 0x00A2F4E0 (1.12: 0x00A1F910): one step a logic frame of 1/15 s: the velocity plus the gravity's, the place plus that, then
///   the velocity times (1 - LinearDrag), the turning times (1 - AngularDrag), once a step; at most 1 radian a step. + 0x00A2CF90 / 0x00A32650 / 0x00A2E970
///   (iterative positional ball-and-socket + swing-twist cone projection and velocity coupling) -> 0x008A0C30 bone writeback.
void runDynamics(Runtime &r, const DrawStates &ds, const Coord3D &objectPos, const RA3Render::Xform &world)
{
	static const bool off = getenv("CSE_RA3_DYNAMICS") && getenv("CSE_RA3_DYNAMICS")[0] == '0';
	if (off || !ds.dynamics || !r.model || r.pivots.empty())
		return;
	if (RA3VisualSettings6::drawParityOn())
	{
		const int effLod = RA3VisualSettings6::configuredEffectsLOD();
		if ((ds.dynamicsDrawPriority == 0 && effLod < 2) || ds.dynamicsLodPriority > effLod)
			return;
	}
	const size_t pivots = r.pivots.size();
	const bool original = dynamicsAsOriginal();
	auto qconj = [](const float q[4], float out[4])
	{
		out[0] = -q[0];
		out[1] = -q[1];
		out[2] = -q[2];
		out[3] = q[3];
	};
	auto qnorm = [](float q[4])
	{
		const float n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
		if (n > 1e-6f)
			for (int c = 0; c < 4; ++c)
				q[c] /= n;
		else
		{
			q[0] = q[1] = q[2] = 0.0f;
			q[3] = 1.0f;
		}
	};
	if (!r.dynamicsStarted)
	{
		r.dynamicsStarted = true;
		r.dynamicsOrigin[0] = objectPos.x;
		r.dynamicsOrigin[1] = objectPos.y;
		r.dynamicsOrigin[2] = objectPos.z;
		r.dynamicsTick = RA3Render::clientMilliseconds();
		if (!original || !r.dynamicsFrameKnown)
			r.dynamicsFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
		for (const DrawStates::DynamicsBone &b : ds.dynamicsBones)
		{
			const int pivot = r.model->pivotIndex(b.bone);
			if (pivot < 0 || (size_t)pivot >= pivots)
				continue;
			Runtime::Body body;
			body.pivot = pivot;
			if (b.hasOffset)
			{
				RA3Render::Xform localVol;
				memcpy(localVol.t, b.offset, sizeof(localVol.t));
				memcpy(localVol.q, b.rot, sizeof(localVol.q));
				body.start = RA3Render::compose(world, localVol);
			}
			else
			{
				body.start = r.pivots[pivot];
			}
			memcpy(body.p, body.start.t, sizeof(body.p));
			memcpy(body.q, body.start.q, sizeof(body.q));
			qnorm(body.q);
			body.invMass = 1.0f / std::max(0.01f, b.mass);
			const float rSq = std::max(1.0f, b.half * b.half);
			body.invInertia = 1.0f / std::max(0.05f, 0.4f * b.mass * rSq);
			body.linearDrag = b.linearDrag;
			body.angularDrag = b.angularDrag;
			body.half = b.half;
			body.bounce = b.bounce;
			body.friction = b.friction;
			body.contactTag = b.contactTag != 0 || original ? b.contactTag : ds.dynamicsUpdateContactTag;
			// RAU 1.0 E2 (0x008AC250 -> 0x00921DA0 -> 0x009217F0 -> 0x00A2F4E0):
			// v = (comWorld - originWorld) * Explodiness + Vec3(rand(-Fling, +Fling)); w from Spinniness.
			const float offVec[3] = {body.p[0] - objectPos.x, body.p[1] - objectPos.y, body.p[2] - objectPos.z};
			if (original)
			{
				// a box's bounds as they stand about the object's origin; a box thinner than 1 (its half) is a triangle (0x008DC370), its middle and
				// its inertia its bounds' (0x00A279A0)
				float hs[3] = {b.halfSize[0], b.halfSize[1], b.halfSize[2]};
				body.staticFriction = b.staticFriction;
				body.radius = b.sphere ? b.half : 0.0f;
				body.thin = b.box && (hs[0] < 1.0f || hs[1] < 1.0f || hs[2] < 1.0f);
				if (body.thin)
				{
					const float x = hs[0], y = hs[1], z = hs[2];
					const float flatY[3][3] = {{0, 0, z}, {x, 0, -z}, {-x, 0, -z}}, flatZ[3][3] = {{0, y, 0}, {x, -y, 0}, {-x, -y, 0}};
					const float flatX[3][3] = {{0, 0, z}, {0, y, -z}, {0, -y, -z}};
					const float (*flat)[3] = y < 1.0f ? flatY : z < 1.0f ? flatZ : flatX;
					for (int k = 0; k < 3; ++k)
					{
						RA3Render::qrot(b.rot, flat[k], body.corner[k]);
						for (int c = 0; c < 3; ++c)
						{
							const float at = body.corner[k][c] + b.offset[c];
							body.boundsMin[c] = k == 0 ? at : std::min(body.boundsMin[c], at);
							body.boundsMax[c] = k == 0 ? at : std::max(body.boundsMax[c], at);
						}
					}
					RA3Render::Xform middle;
					middle.q[0] = middle.q[1] = middle.q[2] = 0.0f;
					middle.q[3] = 1.0f;
					for (int c = 0; c < 3; ++c)
					{
						middle.t[c] = (body.boundsMin[c] + body.boundsMax[c]) * 0.5f;
						hs[c] = (body.boundsMax[c] - body.boundsMin[c]) * 0.5f;
						for (int k = 0; k < 3; ++k)
							body.corner[k][c] += b.offset[c] - middle.t[c];
					}
					body.start = RA3Render::compose(world, middle);
					memcpy(body.p, body.start.t, sizeof(body.p));
					memcpy(body.q, body.start.q, sizeof(body.q));
					qnorm(body.q);
				}
				memcpy(body.halfSize, hs, sizeof(body.halfSize));
				const float least = std::max(0.0000001f, std::max(hs[0], std::max(hs[1], hs[2])) * 0.05f);		// (0x00A260A0)
				for (int c = 0; c < 3; ++c)
					hs[c] = std::max(hs[c], least);
				for (int c = 0; c < 3; ++c)
				{
					const float o1 = hs[(c + 1) % 3], o2 = hs[(c + 2) % 3];
					const float inertia = b.mass * (o1 * o1 + o2 * o2) / 3.0f;
					body.invInertiaBox[c] = 1.0f / inertia;
					body.maxInertia = c == 0 ? inertia : std::max(body.maxInertia, inertia);
				}
				if (b.sphere)
				{
					body.maxInertia = 0.4f * b.mass * b.half * b.half;
					body.invInertiaBox[0] = body.invInertiaBox[1] = body.invInertiaBox[2] = 1.0f / body.maxInertia;
				}
				body.spin = b.spin;
				float reach[3] = {0, 0, 0};
				for (int a = 0; a < 3; ++a)
				{
					const float axis[3] = {a == 0 ? b.halfSize[0] : 0.0f, a == 1 ? b.halfSize[1] : 0.0f, a == 2 ? b.halfSize[2] : 0.0f};
					float turned[3];
					RA3Render::qrot(b.rot, axis, turned);
					for (int c = 0; c < 3; ++c)
						reach[c] += fabsf(turned[c]);
				}
				for (int c = 0; c < 3 && !body.thin; ++c)
				{
					body.boundsMin[c] = b.offset[c] - reach[c];
					body.boundsMax[c] = b.offset[c] + reach[c];
				}
				memcpy(body.prevP, body.p, sizeof(body.p));
				memcpy(body.prevQ, body.q, sizeof(body.q));
			}
			else
			{
				for (int c = 0; c < 3; ++c)
					body.v[c] = offVec[c] * ds.explodiness + (r.rand01() * 2.0f - 1.0f) * ds.fling;
				for (int c = 0; c < 3; ++c)
					body.w[c] = (r.rand01() * 2.0f - 1.0f) * b.spin * 2.0f;
			}
			r.bodies.push_back(body);
		}
		// Build ragdoll joints (0x008A69C0 / 0x00886240)
		auto findBodyByBone = [&](const std::string &boneName) -> int
		{
			const int piv = r.model->pivotIndex(boneName);
			if (piv < 0)
				return -1;
			for (size_t bi = 0; bi < r.bodies.size(); ++bi)
				if (r.bodies[bi].pivot == piv)
					return (int)bi;
			return -1;
		};
		for (const DrawStates::DynamicsJoint &jd : ds.dynamicsJoints)
		{
			const int bA = findBodyByBone(jd.parentBone);
			const int bB = findBodyByBone(jd.childBone);
			if (bA < 0 || bB < 0 || bA == bB)
				continue;
			Runtime::Body &bodyA = r.bodies[bA];
			Runtime::Body &bodyB = r.bodies[bB];
			Runtime::ActiveJoint aj;
			aj.bodyA = bA;
			aj.bodyB = bB;
			// Anchor in world space at rest: child pivot rest origin (0x008A69C0 lines 505-511)
			float anchorWorld[3] = {r.pivots[bodyB.pivot].t[0], r.pivots[bodyB.pivot].t[1], r.pivots[bodyB.pivot].t[2]};
			if (jd.hasChildPos)
			{
				float offW[3];
				RA3Render::qrot(world.q, jd.childPos, offW);
				for (int c = 0; c < 3; ++c)
					anchorWorld[c] = world.t[c] + offW[c];
			}
			float invQA[4], invQB[4];
			qconj(bodyA.start.q, invQA);
			qconj(bodyB.start.q, invQB);
			const float relA[3] = {anchorWorld[0] - bodyA.start.t[0], anchorWorld[1] - bodyA.start.t[1], anchorWorld[2] - bodyA.start.t[2]};
			const float relB[3] = {anchorWorld[0] - bodyB.start.t[0], anchorWorld[1] - bodyB.start.t[1], anchorWorld[2] - bodyB.start.t[2]};
			RA3Render::qrot(invQA, relA, aj.localAnchorA);
			RA3Render::qrot(invQB, relB, aj.localAnchorB);
			RA3Render::qmul(invQA, bodyB.start.q, aj.restRelQ);
			qnorm(aj.restRelQ);
			float axisW[3] = {bodyB.start.t[0] - anchorWorld[0], bodyB.start.t[1] - anchorWorld[1], bodyB.start.t[2] - anchorWorld[2]};
			float axisLen = sqrtf(axisW[0] * axisW[0] + axisW[1] * axisW[1] + axisW[2] * axisW[2]);
			if (axisLen < 1e-3f)
			{
				axisW[0] = bodyB.start.t[0] - bodyA.start.t[0];
				axisW[1] = bodyB.start.t[1] - bodyA.start.t[1];
				axisW[2] = bodyB.start.t[2] - bodyA.start.t[2];
				axisLen = sqrtf(axisW[0] * axisW[0] + axisW[1] * axisW[1] + axisW[2] * axisW[2]);
			}
			if (axisLen > 1e-3f)
			{
				for (int c = 0; c < 3; ++c)
					axisW[c] /= axisLen;
				RA3Render::qrot(invQB, axisW, aj.localAxisB);
			}
			else
			{
				aj.localAxisB[0] = 1.0f;
				aj.localAxisB[1] = aj.localAxisB[2] = 0.0f;
			}
			aj.swingType = jd.swingType;
			aj.twistType = jd.twistType;
			aj.swingAngle = jd.swingAngle;
			aj.twistAngle = jd.twistAngle;
			aj.maxDisp = std::max(0.0f, std::min(jd.swingDisp, jd.twistDisp));
			// 0x008A69C0 lines 578-615: InertiaOverride stabilizes joined ragdoll bodies
			const float iOverride = std::max(0.05f, jd.inertiaOverride * 0.25f / std::max(0.01f, bodyA.invMass));
			bodyA.invInertia = std::min(bodyA.invInertia, 1.0f / iOverride);
			bodyB.invInertia = std::min(bodyB.invInertia, 1.0f / iOverride);
			// (0x008A69C0) from the parent's bone to the child's, at rest; and how hard both are to turn is the joint's, whatever their mass and size
			aj.swingRate = jd.swingDisp;
			aj.twistRate = jd.twistDisp;
			const float apart[3] = {r.pivots[bodyB.pivot].t[0] - r.pivots[bodyA.pivot].t[0], r.pivots[bodyB.pivot].t[1] - r.pivots[bodyA.pivot].t[1],
			                        r.pivots[bodyB.pivot].t[2] - r.pivots[bodyA.pivot].t[2]};
			const float unturn[4] = {-world.q[0], -world.q[1], -world.q[2], world.q[3]};
			RA3Render::qrot(unturn, apart, aj.reach);
			if (original)
				for (Runtime::Body *held : {&bodyA, &bodyB})
				{
					for (int c = 0; c < 3; ++c)
						held->invInertiaBox[c] = jd.inertiaOverride * 0.25f;
					held->maxInertia = 1.0f / held->invInertiaBox[0];
				}
			r.joints.push_back(aj);
		}
		// which piece each pivot goes with: itself or the nearest one above it
		r.pivotBody.assign(pivots, -1);
		for (size_t i = 0; i < pivots; ++i)
		{
			int at = (int)i;
			for (int guard = 0; at >= 0 && guard < 256 && r.pivotBody[i] < 0; ++guard)
			{
				for (size_t b = 0; b < r.bodies.size(); ++b)
					if (r.bodies[b].pivot == at)
						r.pivotBody[i] = (int)b;
				at = r.model->pivotParent((size_t)at);
			}
		}
	}
	if (original)
		for (const Coord3D &given : r.dynamicsFlings)
			flingDynamics(r, ds, objectPos, given);
	r.dynamicsFlings.clear();
	// the time since the last frame
	static const bool logicClock = getenv("CSE_RA3_LOGIC_CLOCK") && getenv("CSE_RA3_LOGIC_CLOCK")[0] == '1';
	float dt;
	float between = 1.0f;		// how far the picture is from the last step but one to the last (0x008E8230 -> 0x0099AF30)
	int wholeSteps = 0;
	if (original && TheGameLogic)
	{
		// (0x008E4110) a step each logic frame, drawn or not
		const UnsignedInt f = TheGameLogic->getFrame();
		const DWORD now = RA3Render::clientMilliseconds();
		const float frame = 1.0f / (float)LOGICFRAMES_PER_SECOND;
		dt = f > r.dynamicsFrame ? (f - r.dynamicsFrame) * frame : 0.0f;
		if (f != r.dynamicsFrame)
			r.dynamicsTick = now;
		r.dynamicsFrame = f;
		r.dynamicsLeft += dt;
		wholeSteps = (int)(r.dynamicsLeft / DYNAMICS_STEP + 0.01f);
		r.dynamicsLeft = std::max(0.0f, r.dynamicsLeft - wholeSteps * DYNAMICS_STEP);
		wholeSteps = std::min(wholeSteps, 300);
		const float since = logicClock ? frame : std::min(frame, (now - r.dynamicsTick) / 1000.0f);
		between = std::min(1.0f, (r.dynamicsLeft + since) / DYNAMICS_STEP);
	}
	else if (logicClock && TheGameLogic)
	{
		const UnsignedInt f = TheGameLogic->getFrame();
		dt = f >= r.dynamicsFrame ? (f - r.dynamicsFrame) / (float)LOGICFRAMES_PER_SECOND : 0.0f;
		r.dynamicsFrame = f;
	}
	else
	{
		const DWORD now = RA3Render::clientMilliseconds();
		dt = (now - r.dynamicsTick) / 1000.0f;
		r.dynamicsTick = now;
	}
	dt = std::max(0.0f, original ? dt : std::min(dt, 0.1f));
	if (!original)
		r.dynamicsAge += dt;
	float sap = 1;
	if (r.dynamicsAge > ds.sapDelay)
		sap = ds.sapTime > 0 ? std::max(0.0f, 1.0f - (r.dynamicsAge - ds.sapDelay) / ds.sapTime) : 0.0f;
	const float GRAVITY = original ? DYNAMICS_GRAVITY : 600.0f;
	if ((original ? wholeSteps > 0 : sap > 0.0f && dt > 0.0f) && !r.bodies.empty())
	{
		const float totalStep = dt * sap;
		const int subSteps = original ? wholeSteps : std::max(1, std::min(4, (int)ceilf(totalStep * 60.0f)));
		const float step = original ? DYNAMICS_STEP : totalStep / (float)subSteps;
		const bool hasJoints = !r.joints.empty();
		auto fireContactFX = [](int tagA, int tagB, float force, float x, float y, float z)
		{
			if (tagA <= 0 || tagB <= 0 || !RA3VisualSettings6::drawParityOn())
				return;
			const uint32_t fx = RA3VisualSettings6::lookupContactFX(tagA, tagB, force);
			if (dynamicsLogged() && force > 0.5f)
				fprintf(stderr, "[ra3dynamics] contact %d-%d force %.2f at %.1f %.1f %.1f: %s\n", tagA, tagB, force, x, y, z, fx != 0 ? "its FX" : "none");
			if (fx != 0)
			{
				Coord3D pos = {x, y, z};
				Matrix3D mtx(true);
				mtx.Set_Translation(Vector3(x, y, z));
				SageFXListStore::playFXListById(fx, &pos, &mtx, nullptr, nullptr, nullptr);
			}
		};
		for (int sub = 0; sub < subSteps; ++sub)
		{
			bool resting = false;
			if (original)
			{
				// Lifetime (0x009080B0 -> 0x008E25F0, E1): 1/30 s older each time; past Delay the velocities times what is left of FadeTime, past that at rest
				for (int half = 0; half < 2; ++half)
				{
					r.dynamicsAge += 1.0f / 30.0f;
					if (r.dynamicsAge > ds.sapDelay)
					{
						const float past = r.dynamicsAge - ds.sapDelay;
						if (past >= ds.sapTime)
							resting = true;
						else
							for (Runtime::Body &b : r.bodies)
								for (int c = 0; c < 3; ++c)
								{
									b.v[c] *= 1.0f - past / ds.sapTime;
									b.w[c] *= 1.0f - past / ds.sapTime;
								}
					}
				}
			}
			for (Runtime::Body &b : r.bodies)
			{
				memcpy(b.prevP, b.p, sizeof(b.p));
				memcpy(b.prevQ, b.q, sizeof(b.q));
			}
			if (original && !resting)
			{
				// (0x008E4110 -> 0x008DD3A0, E1) each corner pushed, each step, harder than its pair of tags' MinForce: the FX there. (Not those of a
				// second ago and more, when it was not drawn meanwhile)
				std::vector<GroundHit> hits;
				stepOriginal(r, hits);
				for (const GroundHit &hit : hits)
					if (subSteps - sub <= 15)
						fireContactFX(RA3VisualSettings6::CONTACT_TAG_GROUND, r.bodies[hit.body].contactTag, hit.force, hit.at[0], hit.at[1], hit.at[2]);
			}
			for (Runtime::Body &b : r.bodies)
			{
				if (resting)
					continue;
				if (!original)
					b.v[2] -= GRAVITY * step;
				const float linKeep = original ? 1.0f : b.linearDrag > 0.0f ? powf(std::max(0.0f, 1.0f - b.linearDrag), step * 30.0f) : 1.0f;
				const float angKeep = original ? 1.0f : b.angularDrag > 0.0f ? powf(std::max(0.0f, 1.0f - b.angularDrag), step * 30.0f) : 1.0f;
				for (int c = 0; c < 3; ++c)
				{
					b.v[c] *= linKeep;
					b.w[c] *= angKeep;
					if (!original)
						b.p[c] += b.v[c] * step;
				}
				// 0x8ED6B0: water surface crossing triggers DynamicsContactTagMapping (WATER=2, bodyTag, force=100.0) once per body.
				if (!b.hitWater && b.contactTag > 0 && TheTerrainLogic && RA3VisualSettings6::drawParityOn())
				{
					Real waterZ = 0.0f;
					if (TheTerrainLogic->isUnderwater(b.p[0], b.p[1], &waterZ) && b.prevP[2] > waterZ && b.p[2] <= waterZ)
					{
						b.hitWater = true;
						fireContactFX(RA3VisualSettings6::CONTACT_TAG_WATER, b.contactTag, 100.0f, b.p[0], b.p[1], waterZ);
					}
				}
				const float rate = sqrtf(b.w[0] * b.w[0] + b.w[1] * b.w[1] + b.w[2] * b.w[2]);
				if (rate > 1e-4f && !original)
				{
					float dq[4], nq[4];
					RA3Render::qaxis(b.w[0] / rate, b.w[1] / rate, b.w[2] / rate, rate * step, dq);
					RA3Render::qmul(dq, b.q, nq);
					memcpy(b.q, nq, sizeof(b.q));
					qnorm(b.q);
				}
			}
			if (resting)
				continue;
			if (original)
				;		// (all in stepOriginal)
			else if (hasJoints)
			{
				// RAU 1.0 E2 (0x00A2CF90 / 0x00A32650): iterative positional attachment & swing-twist cone projection.
				const int iters = 16;
				for (int it = 0; it < iters; ++it)
				{
					for (const Runtime::ActiveJoint &j : r.joints)
					{
						Runtime::Body &bA = r.bodies[j.bodyA];
						Runtime::Body &bB = r.bodies[j.bodyB];
						const float wSum = bA.invMass + bB.invMass;
						if (wSum <= 1e-6f)
							continue;
						// 1. Swing-twist angular limit projection (0x00A32650)
						float qRef[4], invQRef[4], qRel[4];
						RA3Render::qmul(bA.q, j.restRelQ, qRef);
						qnorm(qRef);
						qconj(qRef, invQRef);
						RA3Render::qmul(invQRef, bB.q, qRel);
						qnorm(qRel);
						if (qRel[3] < 0.0f)
							for (int c = 0; c < 4; ++c)
								qRel[c] = -qRel[c];
						const float dotAxis = qRel[0] * j.localAxisB[0] + qRel[1] * j.localAxisB[1] + qRel[2] * j.localAxisB[2];
						float qTwist[4] = {j.localAxisB[0] * dotAxis, j.localAxisB[1] * dotAxis, j.localAxisB[2] * dotAxis, qRel[3]};
						const float twistNorm = sqrtf(qTwist[0] * qTwist[0] + qTwist[1] * qTwist[1] + qTwist[2] * qTwist[2] + qTwist[3] * qTwist[3]);
						if (twistNorm > 1e-6f)
							for (int c = 0; c < 4; ++c)
								qTwist[c] /= twistNorm;
						else
						{
							qTwist[0] = qTwist[1] = qTwist[2] = 0.0f;
							qTwist[3] = 1.0f;
						}
						if (qTwist[3] < 0.0f)
							for (int c = 0; c < 4; ++c)
								qTwist[c] = -qTwist[c];
						float invTwist[4], qSwing[4];
						qconj(qTwist, invTwist);
						RA3Render::qmul(qRel, invTwist, qSwing);
						qnorm(qSwing);
						if (qSwing[3] < 0.0f)
							for (int c = 0; c < 4; ++c)
								qSwing[c] = -qSwing[c];
						bool clamped = false;
						const float maxTwist = (j.twistType == 0) ? 0.0f : (j.twistType == 1) ? j.twistAngle : 3.14159265f;
						const float twistVecLen = sqrtf(qTwist[0] * qTwist[0] + qTwist[1] * qTwist[1] + qTwist[2] * qTwist[2]);
						const float curTwist = 2.0f * atan2f(twistVecLen, std::max(0.0f, qTwist[3]));
						if (curTwist > maxTwist + 1e-4f)
						{
							clamped = true;
							if (maxTwist <= 1e-4f || twistVecLen <= 1e-6f)
							{
								qTwist[0] = qTwist[1] = qTwist[2] = 0.0f;
								qTwist[3] = 1.0f;
							}
							else
							{
								RA3Render::qaxis(qTwist[0] / twistVecLen, qTwist[1] / twistVecLen, qTwist[2] / twistVecLen, maxTwist, qTwist);
							}
						}
						const float maxSwing = (j.swingType == 0) ? 0.0f : (j.swingType >= 1 && j.swingType <= 3) ? j.swingAngle : 3.14159265f;
						const float swingVecLen = sqrtf(qSwing[0] * qSwing[0] + qSwing[1] * qSwing[1] + qSwing[2] * qSwing[2]);
						const float curSwing = 2.0f * atan2f(swingVecLen, std::max(0.0f, qSwing[3]));
						if (curSwing > maxSwing + 1e-4f)
						{
							clamped = true;
							if (maxSwing <= 1e-4f || swingVecLen <= 1e-6f)
							{
								qSwing[0] = qSwing[1] = qSwing[2] = 0.0f;
								qSwing[3] = 1.0f;
							}
							else
							{
								RA3Render::qaxis(qSwing[0] / swingVecLen, qSwing[1] / swingVecLen, qSwing[2] / swingVecLen, maxSwing, qSwing);
							}
						}
						if (clamped)
						{
							float qClampedRel[4], qGoalB[4], invQB[4], qErr[4];
							RA3Render::qmul(qSwing, qTwist, qClampedRel);
							RA3Render::qmul(qRef, qClampedRel, qGoalB);
							qconj(bB.q, invQB);
							RA3Render::qmul(qGoalB, invQB, qErr);
							qnorm(qErr);
							if (qErr[3] < 0.0f)
								for (int c = 0; c < 4; ++c)
									qErr[c] = -qErr[c];
							const float eLen = sqrtf(qErr[0] * qErr[0] + qErr[1] * qErr[1] + qErr[2] * qErr[2]);
							if (eLen > 1e-6f)
							{
								const float eAng = 2.0f * atan2f(eLen, std::max(0.0f, qErr[3]));
								const float ax = qErr[0] / eLen, ay = qErr[1] / eLen, az = qErr[2] / eLen;
								const float shareA = bA.invMass / wSum, shareB = bB.invMass / wSum;
								float dqA[4], dqB[4], nqA[4], nqB[4];
								RA3Render::qaxis(ax, ay, az, -eAng * shareA, dqA);
								RA3Render::qaxis(ax, ay, az, eAng * shareB, dqB);
								RA3Render::qmul(dqA, bA.q, nqA);
								RA3Render::qmul(dqB, bB.q, nqB);
								memcpy(bA.q, nqA, sizeof(bA.q));
								memcpy(bB.q, nqB, sizeof(bB.q));
								qnorm(bA.q);
								qnorm(bB.q);
							}
						}
						// 2. Positional ball-and-socket attachment with coupled angular rotation (0x00A2CF90)
						float rA[3], rB[3];
						RA3Render::qrot(bA.q, j.localAnchorA, rA);
						RA3Render::qrot(bB.q, j.localAnchorB, rB);
						const float err[3] = {(bB.p[0] + rB[0]) - (bA.p[0] + rA[0]),
						                      (bB.p[1] + rB[1]) - (bA.p[1] + rA[1]),
						                      (bB.p[2] + rB[2]) - (bA.p[2] + rA[2])};
						const float dist = sqrtf(err[0] * err[0] + err[1] * err[1] + err[2] * err[2]);
						if (dist > j.maxDisp + 1e-5f)
						{
							const float n[3] = {err[0] / dist, err[1] / dist, err[2] / dist};
							const float rnA[3] = {rA[1] * n[2] - rA[2] * n[1], rA[2] * n[0] - rA[0] * n[2], rA[0] * n[1] - rA[1] * n[0]};
							const float rnB[3] = {rB[1] * n[2] - rB[2] * n[1], rB[2] * n[0] - rB[0] * n[2], rB[0] * n[1] - rB[1] * n[0]};
							const float kEff = wSum +
							                   bA.invInertia * (rnA[0] * rnA[0] + rnA[1] * rnA[1] + rnA[2] * rnA[2]) +
							                   bB.invInertia * (rnB[0] * rnB[0] + rnB[1] * rnB[1] + rnB[2] * rnB[2]);
							const float lambda = (dist - j.maxDisp) / std::max(1e-5f, kEff);
							for (int c = 0; c < 3; ++c)
							{
								bA.p[c] += n[c] * (lambda * bA.invMass);
								bB.p[c] -= n[c] * (lambda * bB.invMass);
							}
							const float dThetaA[3] = {rnA[0] * lambda * bA.invInertia, rnA[1] * lambda * bA.invInertia, rnA[2] * lambda * bA.invInertia};
							const float dThetaB[3] = {-rnB[0] * lambda * bB.invInertia, -rnB[1] * lambda * bB.invInertia, -rnB[2] * lambda * bB.invInertia};
							const float angA = sqrtf(dThetaA[0] * dThetaA[0] + dThetaA[1] * dThetaA[1] + dThetaA[2] * dThetaA[2]);
							if (angA > 1e-5f)
							{
								float dq[4], nq[4];
								RA3Render::qaxis(dThetaA[0] / angA, dThetaA[1] / angA, dThetaA[2] / angA, std::min(angA, 0.5f), dq);
								RA3Render::qmul(dq, bA.q, nq);
								memcpy(bA.q, nq, sizeof(bA.q));
								qnorm(bA.q);
							}
							const float angB = sqrtf(dThetaB[0] * dThetaB[0] + dThetaB[1] * dThetaB[1] + dThetaB[2] * dThetaB[2]);
							if (angB > 1e-5f)
							{
								float dq[4], nq[4];
								RA3Render::qaxis(dThetaB[0] / angB, dThetaB[1] / angB, dThetaB[2] / angB, std::min(angB, 0.5f), dq);
								RA3Render::qmul(dq, bB.q, nq);
								memcpy(bB.q, nq, sizeof(bB.q));
								qnorm(bB.q);
							}
						}
					}
					for (Runtime::Body &b : r.bodies)
					{
						const float ground = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(b.p[0], b.p[1]) : b.start.t[2];
						if (b.p[2] < ground + b.half)
							b.p[2] = ground + b.half;
					}
				}
				// Velocity coupling from projected pose (0x00A2E970) + ground friction
				const float invStep = 1.0f / std::max(1e-5f, step);
				for (Runtime::Body &b : r.bodies)
				{
					for (int c = 0; c < 3; ++c)
						b.v[c] = (b.p[c] - b.prevP[c]) * invStep;
					float invPrevQ[4], dq[4];
					qconj(b.prevQ, invPrevQ);
					RA3Render::qmul(b.q, invPrevQ, dq);
					qnorm(dq);
					if (dq[3] < 0.0f)
						for (int c = 0; c < 4; ++c)
							dq[c] = -dq[c];
					const float dLen = sqrtf(dq[0] * dq[0] + dq[1] * dq[1] + dq[2] * dq[2]);
					if (dLen > 1e-5f)
					{
						const float angRate = (2.0f * atan2f(dLen, std::max(0.0f, dq[3]))) * invStep;
						b.w[0] = dq[0] / dLen * angRate;
						b.w[1] = dq[1] / dLen * angRate;
						b.w[2] = dq[2] / dLen * angRate;
					}
					else
					{
						b.w[0] = b.w[1] = b.w[2] = 0.0f;
					}
					const float ground = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(b.p[0], b.p[1]) : b.start.t[2];
					if (b.p[2] <= ground + b.half + 0.05f)
					{
						const float keep = std::max(0.0f, 1.0f - b.friction * 0.35f);
						b.v[0] *= keep;
						b.v[1] *= keep;
						for (int c = 0; c < 3; ++c)
							b.w[c] *= keep;
					}
				}
			}
			else
			{
				for (Runtime::Body &b : r.bodies)
				{
					const float ground = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(b.p[0], b.p[1]) : b.start.t[2];
					if (b.p[2] < ground + b.half)
					{
						if (!b.hitGround && b.contactTag > 0 && b.v[2] < -1.0f)
						{
							b.hitGround = true;
							const float force = fabsf(b.v[2]) * 0.02f / std::max(0.01f, b.invMass);
							fireContactFX(RA3VisualSettings6::CONTACT_TAG_GROUND, b.contactTag, force, b.p[0], b.p[1], ground);
						}
						b.p[2] = ground + b.half;
						if (b.v[2] < 0)
							b.v[2] = -b.v[2] * b.bounce;
						if (b.v[2] < 20)
							b.v[2] = 0;
						const float keep = std::max(0.0f, 1.0f - b.friction * 0.6f);
						b.v[0] *= keep;
						b.v[1] *= keep;
						for (int c = 0; c < 3; ++c)
							b.w[c] *= keep;
					}
					else if (b.p[2] > ground + b.half + 2.0f)
					{
						b.hitGround = false;
					}
				}
			}
			if (dynamicsLogged() && original && !r.joints.empty())
			{
				float worst = 0.0f, bent = 0.0f;
				int at = 0, bentAt = 0;
				for (size_t i = 0; i < r.joints.size(); ++i)
				{
					const Runtime::Body &a = r.bodies[r.joints[i].bodyA], &b = r.bodies[r.joints[i].bodyB];
					const float along[3] = {1, 0, 0};
					float arm[3], xa[3], xb[3], off[3];
					RA3Render::qrot(a.q, r.joints[i].reach, arm);
					RA3Render::qrot(a.q, along, xa);
					RA3Render::qrot(b.q, along, xb);
					for (int c = 0; c < 3; ++c)
						off[c] = b.p[c] - a.p[c] - arm[c];
					const float angle = acosf(std::max(-1.0f, std::min(1.0f, dot3(xa, xb))));
					if (angle > bent)
					{
						bent = angle;
						bentAt = (int)i;
					}
					if (dot3(off, off) > worst)
					{
						worst = dot3(off, off);
						at = (int)i;
					}
				}
				fprintf(stderr, "[ra3dynamics] joints age %.3f %s: %d, the furthest apart %.2f (%d: %d-%d), the most bent %.2f (%d: swing %d, %.2f, %.2f a step; twist %d, %.2f a step)\n", r.dynamicsAge, ds.name.c_str(),
				        (int)r.joints.size(), sqrtf(worst), at, r.bodies[r.joints[at].bodyA].pivot, r.bodies[r.joints[at].bodyB].pivot, bent,
				        bentAt, r.joints[bentAt].swingType, r.joints[bentAt].swingAngle, r.joints[bentAt].swingRate, r.joints[bentAt].twistType, r.joints[bentAt].twistRate);
			}
			if (dynamicsLogged())
				for (const Runtime::Body &b : r.bodies)
					fprintf(stderr, "[ra3dynamics] age %.3f %s@%.0f,%.0f pivot %d at %.2f %.2f %.2f v %.1f %.1f %.1f w %.2f %.2f %.2f%s\n", r.dynamicsAge, ds.name.c_str(), r.dynamicsOrigin[0], r.dynamicsOrigin[1], b.pivot,
					        b.p[0] - r.dynamicsOrigin[0], b.p[1] - r.dynamicsOrigin[1], b.p[2] - r.dynamicsOrigin[2], b.v[0], b.v[1], b.v[2],
					        b.w[0], b.w[1], b.w[2], b.thin ? " thin" : "");
		}
	}
	// each pivot where its piece took it (and down with the object, sinking)
	const float sink[3] = {objectPos.x - r.dynamicsOrigin[0], objectPos.y - r.dynamicsOrigin[1], objectPos.z - r.dynamicsOrigin[2]};
	for (size_t i = 0; i < pivots && i < r.pivotBody.size(); ++i)
	{
		if (r.pivotBody[i] < 0)
			continue;
		const Runtime::Body &b = r.bodies[r.pivotBody[i]];
		// the pivot relative to its piece's start, then the piece now
		RA3Render::Xform inv;
		inv.q[0] = -b.start.q[0];
		inv.q[1] = -b.start.q[1];
		inv.q[2] = -b.start.q[2];
		inv.q[3] = b.start.q[3];
		float t[3];
		RA3Render::qrot(inv.q, b.start.t, t);
		for (int c = 0; c < 3; ++c)
			inv.t[c] = -t[c];
		RA3Render::Xform now;
		memcpy(now.q, b.q, sizeof(now.q));
		for (int c = 0; c < 3; ++c)
			now.t[c] = b.p[c] + sink[c];
		if (original)
		{
			const float dot = b.prevQ[0] * b.q[0] + b.prevQ[1] * b.q[1] + b.prevQ[2] * b.q[2] + b.prevQ[3] * b.q[3];
			for (int c = 0; c < 3; ++c)
				now.t[c] = b.prevP[c] + (b.p[c] - b.prevP[c]) * between + sink[c];
			for (int c = 0; c < 4; ++c)
				now.q[c] = (dot < 0.0f ? -b.prevQ[c] : b.prevQ[c]) * (1.0f - between) + b.q[c] * between;
			qnorm(now.q);
		}
		const float visibility = r.pivots[i].visibility;
		r.pivots[i] = RA3Render::compose(now, RA3Render::compose(inv, r.pivots[i]));
		r.pivots[i].visibility = visibility;
	}
}

void updateHidden(Runtime &r)
{
	r.hiddenDirty = false;
	r.hidden.clear();
	if (!r.model)
		return;
	const size_t n = r.model->partCount();
	r.hidden.resize(n);
	for (size_t i = 0; i < n; ++i)
	{
		bool hide = r.model->partHidden(i);
		for (const auto &kv : r.permanent)
			if (r.model->partIs(i, kv.first.c_str()))
				hide = !kv.second;
		for (const auto &kv : r.stateSubObjects)
			if (r.model->partIs(i, kv.first.c_str()))
				hide = !kv.second;
		for (const SubObjectCommand &c : r.temporary)
			if (r.model->partIs(i, c.name.c_str()))
				hide = !c.show;
		// 0x0090B7C0: WeaponMuzzleFlash sub-objects are shown only while their barrel is in recoil state 1
		for (const Runtime::RecoilSlot &rc : r.recoils)
			if (!rc.muzzleSubObj.empty() && r.model->partIs(i, rc.muzzleSubObj.c_str()))
				hide = (rc.state != 1);
		r.hidden[i] = hide ? 1 : 0;
	}
}

/// (2026-10-29) a state's script run as Lua (RA3DrawScripts) after the state `prev` (its StateName): the parts it shows
/// or hides for good at once, the others into `r.stateSubObjects`, its sounds queued when `sounds`; the transition it asks for (-1 none)
int runStateScript(Runtime &r, const Drawable *draw, const AnimState &st, const AnimState *prev, int prevAnimIdx, float prevAnimFrac,
                   std::vector<SubObjectCommand> *temporary, bool sounds)
{
	if (!st.scriptId || !r.states)
		return -1;
	RA3DrawScripts::Context ctx;
	ctx.prevState = prev ? prev->rawName : std::string();
	if (prev && prevAnimIdx >= 0 && prevAnimIdx < (int)prev->anims.size())
		ctx.prevAnim = !prev->anims[prevAnimIdx].nickName.empty() ? prev->anims[prevAnimIdx].nickName : prev->anims[prevAnimIdx].animName;
	ctx.prevAnimFraction = prevAnimFrac;
	ctx.drawable = draw;
	ctx.object = draw ? draw->getObject() : nullptr;
	RA3DrawScripts::Result res;
	{
		RA3DrawStats::Scope statsScript(RA3DrawStats::POSE_SCRIPT);
		RA3DrawScripts::run(st.scriptId, ctx, res);
	}
	for (const RA3DrawScripts::SubObject &c : res.subObjects)
	{
		if (c.permanent)
			r.permanent[Sage::upperCase(c.name)] = c.show;
		else if (temporary)
			r.stateSubObjects[Sage::upperCase(c.name)] = c.show;
	}
	if (!res.subObjects.empty())
		r.hiddenDirty = true;
	for (const RA3DrawScripts::ModuleToggle &mt : res.modules)
		r.pendingModuleToggles.push_back(mt);
	if (!res.animNickName.empty())
		r.requestedAnimNick = res.animNickName;
	if (res.allowToContinue)
		r.allowToContinue = true;
	if (sounds)
		r.scriptSounds.insert(r.scriptSounds.end(), res.sounds.begin(), res.sounds.end());
	int found = -1;
	if (!res.transition.empty())
	{
		const std::string want = Sage::upperCase(res.transition);
		for (size_t i = 0; i < r.states->anims.size() && found < 0; ++i)
			if (r.states->anims[i].transition && r.states->anims[i].name == want)
				found = (int)i;
	}
	if (RA3DrawScripts::logging())
	{
		fprintf(stderr, "[ra3drawscript] %s: %s after %s:", r.states->name.c_str(), st.rawName.empty() ? "(a state)" : st.rawName.c_str(),
		        prev && !prev->rawName.empty() ? prev->rawName.c_str() : "-");
		for (const RA3DrawScripts::SubObject &c : res.subObjects)
			fprintf(stderr, " %s%s %s", c.show ? "show" : "hide", c.permanent ? "!" : "", c.name.c_str());
		for (const std::string &snd : res.sounds)
			fprintf(stderr, " sound %s", snd.c_str());
		if (!res.transition.empty())
			fprintf(stderr, " transition %s%s", res.transition.c_str(), found < 0 ? " (none of that name)" : "");
		if (!res.animNickName.empty())
			fprintf(stderr, " nick %s", res.animNickName.c_str());
		fprintf(stderr, "\n");
	}
	return found;
}

void buildStateRecoils(Runtime &r, const ModelState *m)
{
	r.recoils.clear();
	if (!m || !r.model)
		return;
	std::set<std::pair<Int, Int>> keys;
	for (const auto &kv : m->recoilTable)
		for (size_t ord = 0; ord < kv.second.size(); ++ord)
			if (!kv.second[ord].empty())
				keys.insert({kv.first, (Int)ord});
	for (const auto &kv : m->muzzleFlashTable)
		for (size_t ord = 0; ord < kv.second.size(); ++ord)
			if (!kv.second[ord].empty())
				keys.insert({kv.first, (Int)ord});
	for (const auto &so : keys)
	{
		std::string rBase, mBase;
		auto itR = m->recoilTable.find(so.first);
		if (itR != m->recoilTable.end() && so.second < (Int)itR->second.size())
			rBase = itR->second[so.second];
		auto itM = m->muzzleFlashTable.find(so.first);
		if (itM != m->muzzleFlashTable.end() && so.second < (Int)itM->second.size())
			mBase = itM->second[so.second];
		auto subExists = [&](const std::string &sub) -> bool
		{
			if (sub.empty())
				return false;
			for (size_t pi = 0; pi < r.model->partCount(); ++pi)
				if (r.model->partIs(pi, sub.c_str()))
					return true;
			return false;
		};
		int numbered = 0;
		for (int b = 1; b <= 99; ++b)
		{
			char num[16];
			snprintf(num, sizeof(num), "%02d", b);
			const std::string rb = (!rBase.empty() && rBase[0] != '#') ? rBase + num : std::string();
			const std::string mb = (!mBase.empty() && mBase[0] != '#') ? mBase + num : std::string();
			const bool hasR = !rb.empty() && r.model->pivotIndex(rb) >= 0;
			const bool hasM = subExists(mb);
			if (!hasR && !hasM)
				break;
			Runtime::RecoilSlot rs;
			rs.slotId = so.first;
			rs.ordering = so.second;
			rs.barrel = b - 1;
			if (hasR)
				rs.recoilBone = rb;
			if (hasM)
				rs.muzzleSubObj = mb;
			r.recoils.push_back(rs);
			++numbered;
		}
		if (numbered == 0)
		{
			const bool hasR = !rBase.empty() && r.model->pivotIndex(rBase) >= 0;
			const bool hasM = subExists(mBase);
			if (hasR || hasM)
			{
				Runtime::RecoilSlot rs;
				rs.slotId = so.first;
				rs.ordering = so.second;
				rs.barrel = -1;
				if (hasR)
					rs.recoilBone = rBase;
				if (hasM)
					rs.muzzleSubObj = mBase;
				r.recoils.push_back(rs);
			}
		}
	}
}

/// the model and animation states for the drawable's conditions now
void updateStates(Runtime &r, const Drawable *draw, const RA3ModelDrawModuleData *d, const ModelConditionFlags &now)
{
	const char *mirageFadeOld = CSE_LOGIC_ENV("CSE_RA3_MIRAGE_FIELD_FADE_OLD");
	const bool mirageFadeOn = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(mirageFadeOld != nullptr && mirageFadeOld[0] == '1');
	const RA3Render::Model *prevModel = r.model;
	bool clearedModelThisStep = false;
	const int ms = bestState(r.states->models, now);
	if (ms != r.modelState)
	{
		r.modelState = ms;
		const ModelState *m = currentModelState(r);
		// 0x0090C3A0 line 7678: clear non-permanent sub-object overrides unless RetainSubObjects is true
		if (!(m && m->retainSubObjects) && !r.resumeParts)
		{
			r.stateSubObjects.clear();
			r.temporary.clear();
			r.hiddenDirty = true;
		}
		r.resumeParts = false;
		const RA3Render::Model *model = m ? m->model : nullptr;
		if (m && m->variations.size() > 1)
		{
			const size_t idx = r.variationSeed % m->variations.size();
			if (m->variations[idx].model)
				model = m->variations[idx].model;
		}
		r.deferClearModel = false;
		if (model != r.model)
		{
			if (!model && prevModel && mirageFadeOn)
				clearedModelThisStep = true;
			r.model = model;
			r.hiddenDirty = true;
		}
		buildStateRecoils(r, m);
		if (!r.recoils.empty())
			r.hiddenDirty = true;
		r.particlesDirty = true;
		r.decalStartSec = RA3Render::clientSeconds();
		r.decalStartFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
		r.turretPivot = r.pitchPivot = -1;
		r.turretPivots.clear();
		if (m && model)
		{
			r.turretPivot = m->turret.empty() ? -1 : model->pivotIndex(m->turret);
			r.pitchPivot = m->pitch.empty() ? -1 : model->pivotIndex(m->pitch);
			for (const ModelState::TurretVisual &tv : m->turretVisuals)
			{
				Runtime::TurretBonePair bp;
				bp.id = tv.id;
				bp.yawPivot = tv.yaw.empty() ? -1 : model->pivotIndex(tv.yaw);
				bp.pitchPivot = tv.pitch.empty() ? -1 : model->pivotIndex(tv.pitch);
				bp.artYaw = tv.artYaw;
				bp.artPitch = tv.artPitch;
				if (bp.yawPivot >= 0 || bp.pitchPivot >= 0)
					r.turretPivots.push_back(bp);
			}
		}
	}
	const char *animFirstOld = CSE_LOGIC_ENV("CSE_RA3_ANIM_FIRSTMATCH_LASER_UV_OLD");
	const bool animFirstOn = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(animFirstOld != nullptr && animFirstOld[0] == '1');
	const int as = animFirstOn
		? firstMatch(r.states->anims, now, r.states->defaultAnim)
		: bestState(r.states->anims, now);
	const int logical = r.pendingState >= 0 ? r.pendingState : r.animState;
	if (as != logical)
	{
		const AnimState *old = currentAnimState(r);     // (a transition, when one is playing)
		const int prevAnimIdx = r.anim;
		float prevFrac = 0.0f;
		if (old && prevAnimIdx >= 0 && prevAnimIdx < (int)old->anims.size())
		{
			const Sage::W3DAnimationData *pa = old->anims[prevAnimIdx].anim;
			if (pa && pa->frameCount > 1)
				prevFrac = std::max(0.0f, std::min(1.0f, r.lastPoseFrame / (float)(pa->frameCount - 1)));
		}
		r.animState = as;
		r.pendingState = -1;
		r.allowToContinue = false;
		r.requestedAnimNick.clear();
		const AnimState *st = currentAnimState(r);
		if (st && st->enteringStateFX)
			r.pendingEnteringFX.push_back(st->enteringStateFX);
		// the same MAINTAIN_FRAME_ACROSS_STATES flag in both: the animation goes on from where it was
		const uint32_t maintain = 0xFu << FLAG_MAINTAIN_FRAME;
		bool keep = old && st && (old->flags & st->flags & maintain) != 0;
		// (V4, step 3) the transition its script asks for after the state before (the refinery's ore pile draining
		// after the miner unloads: TRANS_Unload; a Guardian turning to look: TRANS_toLookLeft); not for the first
		// state. CSE_RA3_TRANSITIONS=0: none, as before
		static const bool transitions = !getenv("CSE_RA3_TRANSITIONS") || getenv("CSE_RA3_TRANSITIONS")[0] != '0';
		// (2026-10-29) the state's script (Lua): what it shows and hides, its sounds, the transition it asks for
		std::vector<SubObjectCommand> scriptTemporary;
		const bool lua = luaDrawScripts();
		const int asked = lua && st ? runStateScript(r, draw, *st, old, prevAnimIdx, prevFrac, &scriptTemporary, true) : -1;
		if (r.allowToContinue)
			keep = true;
		if (transitions && old && st && (lua || !st->chains.empty()))
		{
			const int t = lua ? asked : transitionFor(*r.states, *st, old->name);
			if (t >= 0 && t != as)
			{
				r.pendingState = as;
				r.animState = t;
				keep = false;
				const AnimState *ts = currentAnimState(r);
				if (ts && ts->enteringStateFX)
					r.pendingEnteringFX.push_back(ts->enteringStateFX);
				if (lua)
					runStateScript(r, draw, *ts, old, prevAnimIdx, prevFrac, nullptr, true);
				else
					for (const SubObjectCommand &c : ts->script)
						if (c.permanent)
							r.permanent[c.name] = c.show;
			}
		}
		startAnimation(r, keep);
		if (clearedModelThisStep && r.pendingState >= 0 && prevModel)
		{
			const AnimState *ts = currentAnimState(r);
			const Sage::W3DAnimationData *ta = (ts && r.anim >= 0 && r.anim < (int)ts->anims.size()) ? ts->anims[r.anim].anim : nullptr;
			if (ta && RA3Render::canPlay(*prevModel, ta))
			{
				r.model = prevModel;
				r.deferClearModel = true;
				r.hiddenDirty = true;
			}
		}
		r.particlesDirty = true;
		// CSE_RA3_STATES=1: every state change in the log
		static const bool logStates = getenv("CSE_RA3_STATES") && getenv("CSE_RA3_STATES")[0] == '1';
		if (logStates)
		{
			const AnimState *played = currentAnimState(r);
			const AnimEntry *e = played && r.anim >= 0 && r.anim < (int)played->anims.size() ? &played->anims[r.anim] : nullptr;
			fprintf(stderr, "[ra3draw] %s: model state %d (%s), animation state %d%s: %s, %u frames at %u/s, mode %d, speed %.2f, from %.0f%s\n",
			        r.states->name.c_str(), r.modelState, r.model && r.model->container ? r.model->container->name : "no model",
			        r.animState, r.pendingState >= 0 ? " (a transition)" : "", e && e->anim && e->anim->asset ? e->anim->asset->name : "-", e && e->anim ? e->anim->frameCount : 0u,
			        e && e->anim ? e->anim->frameRate : 0u, e ? e->mode : -1, r.speed, r.startFrame,
			        e && e->anim && r.model && !RA3Render::canPlay(*r.model, e->anim) ? " (another skeleton: not played)" : "");
			fflush(stderr);
		}
		if (!lua && st)
		{
			r.temporary.clear();
			for (const SubObjectCommand &c : st->script)
			{
				if (c.permanent)
					r.permanent[c.name] = c.show;
				else
					r.stateSubObjects[c.name] = c.show;
			}
		}
		r.hiddenDirty = true;
	}
	(void)d;
}

/// (R10.15) the model a template is drawn with: its first draw module's default model (a prop's PropDraw model; a
/// unit's default model state); per template once
std::map<const ThingTemplate *, const RA3Render::Model *> s_defaultModels;

const RA3Render::Model *defaultModelOf(const ThingTemplate *t)
{
	if (!t)
		return nullptr;
	const auto it = s_defaultModels.find(t);
	if (it != s_defaultModels.end())
		return it->second;
	const RA3Render::Model *found = nullptr;
	const ModuleInfo &info = t->getDrawModuleInfo();
	for (Int i = 0; i < info.getCount() && !found; ++i)
	{
		const RA3ModelDrawModuleData *md = dynamic_cast<const RA3ModelDrawModuleData *>(info.getNthData(i));
		if (!md)
			continue;
		Sage::ScopedGame sg(gameForDrawTag(md->m_gameObject));
		if (md->m_gameObject.isNotEmpty() && md->m_drawModule >= 0)
			if (const DrawStates *ds = drawStates(idOf(md->m_gameObject), md->m_drawModule))
				for (const ModelState &m : ds->models)
					if (m.cond.count == 0 && m.model)
					{
						found = m.model;
						break;
					}
		if (!found && md->m_model.isNotEmpty())
			found = RA3Render::model(md->m_model.str());
	}
	s_defaultModels[t] = found;
	return found;
}

/// (2026-10-28) the map's streams are about to go (RA3Render::whenMapAssetsGo): the states, rest poses and default models
/// (their models, animations and particle templates are let go) are made again when next asked for. No draw is left
/// from the game before (its objects went with it)
void forgetStates(const std::unordered_set<const Sage::Asset *> &)
{
	if (s_first)
		fprintf(stderr, "[ra3draw] the map's assets go while draws are left: their states are kept\n");
	else
	{
		s_states[0].clear();
		s_states[1].clear();
	}
	s_poses[0].clear();
	s_poses[1].clear();
	s_framePoses[0].clear();
	s_framePoses[1].clear();
	s_defaultModels.clear();
}
const bool s_forgets = (RA3Render::whenMapAssetsGo(&forgetStates), true);
// (2026-10-28) the Mirage tank's disguise by the ground it stands on (TerrainData): the terrain drawing's kind of ground
const bool s_terrainClass = (RA3SpecialDisguiseUpdate::setTerrainClassQuery(&RA3TerrainRender::terrainClassAt), true);

/// (R10.15, the user's issue 25) a disguise draw (InvertStealthOpacity: the Mirage tank's): while its object is
/// disguised and keeps its own drawable (its own player's and its allies' view: StealthUpdate::changeVisualDisguise),
/// what it is disguised as (the tree's model), with the object's other draws; else its states' model (none).
/// (2026-10-28) In that view the tree blinks: shown 14 logic frames, gone 16, every 2 seconds, the tank drawn as it is
/// (the original, test2 f7185-7260: on at f7185.5, 7215.8, 7245.5, off at 7199, 7229.3; measured on the green of the
/// palm). The enemies' view (the tree's own drawable) does not. CSE_RA3_DISGUISE_BLINK=0: always shown
void showDisguise(Runtime &r, const Drawable *draw, const Object *obj)
{
	static const bool blink = !(getenv("CSE_RA3_DISGUISE_BLINK") && getenv("CSE_RA3_DISGUISE_BLINK")[0] == '0');
	const ModelState *m = currentModelState(r);
	const RA3Render::Model *want = m ? m->model : nullptr;
	if (obj && draw && draw->getTemplate() == obj->getTemplate() && obj->testStatus(OBJECT_STATUS_DISGUISED))
		if (obj->isDisguised())
		{
			want = defaultModelOf(obj->getDisguisedTemplate());
			const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
			if (blink && (frame + 15) % 30 >= 14)
				want = nullptr;
		}
	if (want != r.model)
	{
		r.model = want;
		r.hiddenDirty = true;
		r.particlesDirty = true;
		r.decalStartSec = RA3Render::clientSeconds();
		r.decalStartFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
		r.turretPivot = r.pitchPivot = -1;
		r.turretPivots.clear();
	}
}

void stopParticles(Runtime &r)
{
	for (const Runtime::ActiveParticles &p : r.particles)
		RA3Particles::stop(p.id);
	r.particles.clear();
	for (const Runtime::ActiveParticles &p : r.autoParticles)
		RA3Particles::stop(p.id);
	r.autoParticles.clear();
	for (RA3Particles::SystemId id : r.boneArcs)
		RA3Particles::stop(id);
	r.boneArcs.clear();
	r.autoParticleMask = 0;
	for (const std::array<RA3Particles::SystemId, 2> &pair : r.trackDust)
		for (const RA3Particles::SystemId id : pair)
			RA3Particles::stop(id);
	r.trackDust.clear();
	if (r.terrainLeftSys)
	{
		RA3Particles::stop(r.terrainLeftSys);
		r.terrainLeftSys = 0;
		r.terrainLeftTmpl = nullptr;
	}
	if (r.terrainRightSys)
	{
		RA3Particles::stop(r.terrainRightSys);
		r.terrainRightSys = 0;
		r.terrainRightTmpl = nullptr;
	}
}

/// (7DDB60, 7BC230 -> 7248E0, E1) each lightning goes from its one bone to its other, wherever they are now; without one of them it stays
void moveBoneArcs(Runtime &r, const Drawable *draw, const RA3Render::Xform &world)
{
	const std::vector<RA3DrawableExtension::BoneArc> *arcs = draw && r.model ? RA3DrawableExtension::boneArcs(draw) : nullptr;
	if (!arcs)
		return;
	const bool made = !r.boneArcs.empty();
	for (size_t i = 0; i < arcs->size(); ++i)
	{
		const RA3DrawableExtension::BoneArc &arc = (*arcs)[i];
		RA3Render::Xform ends[2];
		bool known = true;
		for (int e = 0; e < 2; ++e)
		{
			const int pivot = r.model->pivotIndex(e == 0 ? arc.from.str() : arc.to.str());
			known = known && pivot >= 0 && (size_t)pivot < r.pivots.size();
			if (!known)
				break;
			ends[e] = r.pivots[pivot];
			for (int k = 0; k < 3; ++k)
				ends[e].t[k] = world.t[k] + (ends[e].t[k] - world.t[k]) * r.scale;
		}
		if (!made)
			r.boneArcs.push_back(RA3Particles::create(RA3Particles::findTemplate(arc.system.str()), known ? ends[0] : world));
		if (!known || i >= r.boneArcs.size())
			continue;
		RA3Particles::move(r.boneArcs[i], ends[0]);
		RA3Particles::aim(r.boneArcs[i], ends[1].t);
	}
}

/// (R5.12) the sounds at the frames the animation has passed since the last time (all of them on a new animation from
/// its start; going round a loop: to its end, then from its start), for the drawable's conditions now
void playAnimationSounds(Runtime &r, const Drawable *draw, const Sage::W3DAnimationData *anim, float frame)
{
	if (!r.states || !draw || !TheAudio)
		return;
	const bool restarted = anim != r.soundAnim || r.animState != r.soundAnimState;
	const float from = restarted ? -1.0f : r.soundFrame;
	r.soundAnim = anim;
	r.soundAnimState = r.animState;
	r.soundFrame = frame;
	if (!anim || !anim->asset || (!restarted && frame == from))
		return;
	// (E161 12-06, PT6-4) the unpack read as the data's STRUCTURE_UNPACKING (RequiredMC: the Japanese yard's unpack sounds)
	const ModelConditionFlags now = ra3UnpackAsData(draw->getModelConditionFlags());
	const bool wrapped = !restarted && frame < from;
	if (RA3AnimationSoundClientBehavior::notifyAnimationFrames(draw, anim->asset->instanceId, now, from, frame, wrapped ? TRUE : FALSE))
		return;
	if (r.states->sounds.empty())
		return;
	for (const AnimSound &s : r.states->sounds)
	{
		if (s.anim != anim->asset->instanceId || !now.testSetAndClear(s.required, s.excluded))
			continue;
		for (int f : s.frames)
		{
			const float ff = (float)f;
			const bool passed = wrapped ? (ff > from || ff <= frame) : (ff > from && ff <= frame);
			if (!passed)
				continue;
			AudioEventRTS sound(s.sound);
			sound.setDrawableID(draw->getID());
			TheAudio->addAudioEvent(&sound);
			break;     // once a frame
		}
	}
}

void playFXEventList(Runtime &r, const Drawable *draw, const std::vector<FXEventEntry> &events, float from, float frame, bool wrapped)
{
	for (const FXEventEntry &e : events)
	{
		auto shouldFireAt = [&](int targetFrame) -> bool
		{
			const float ff = (float)targetFrame;
			if (from < 0.0f && e.fireWhenSkipped && ff <= frame)
				return true;
			return wrapped ? (ff > from || ff <= frame) : (ff > from && ff <= frame);
		};
		bool fire = false;
		if (e.frameStep > 0 && e.frameStop > e.frame)
		{
			for (int tf = e.frame; tf <= e.frameStop; tf += e.frameStep)
				if (shouldFireAt(tf))
				{
					fire = true;
					break;
				}
		}
		else
		{
			fire = shouldFireAt(e.frame);
		}
		if (!fire)
			continue;
		Matrix3D mtx = *draw->getTransformMatrix();
		Coord3D pos = *draw->getPosition();
		const int pivot = r.model && !e.bone.empty() ? r.model->pivotIndex(e.bone) : -1;
		if (pivot >= 0 && (size_t)pivot < r.pivots.size())
		{
			pos.x = r.pivots[pivot].t[0];
			pos.y = r.pivots[pivot].t[1];
			pos.z = r.pivots[pivot].t[2];
			mtx.Set_Translation(Vector3(pos.x, pos.y, pos.z));
		}
		if ((e.onlyOnWater || e.onlyOnLand) && TheTerrainLogic)
		{
			Real waterZ = 0;
			const bool overWater = TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) && pos.z <= waterZ + 1.0f;
			if (e.onlyOnWater && !overWater)
				continue;
			if (e.onlyOnLand && overWater)
				continue;
		}
		SageFXListStore::playFXListById(e.fx, &pos, &mtx, draw->getObject(), nullptr, nullptr);
	}
}

/// (2026-10-30, test5) the state's FX events at the frames the animation has passed since the last time (as the sounds),
/// at their bones as last posed (none, or no such bone: the object's place)
void playFXEvents(Runtime &r, const Drawable *draw, const ModelState *ms, const AnimState *as, const Sage::W3DAnimationData *anim, float frame)
{
	const bool restarted = anim != r.fxAnim || r.animState != r.fxAnimState;
	const float from = restarted ? -1.0f : r.fxFrame;
	r.fxAnim = anim;
	r.fxAnimState = r.animState;
	r.fxFrame = frame;
	const bool hasMS = ms && !ms->fxEvents.empty();
	const bool hasAS = as && !as->fxEvents.empty();
	if ((!hasMS && !hasAS) || !draw || (!restarted && frame == from))
		return;
	if (draw->isDrawableEffectivelyHidden())
		return;
	const bool wrapped = !restarted && frame < from;
	if (hasMS)
		playFXEventList(r, draw, ms->fxEvents, from, frame, wrapped);
	if (hasAS)
		playFXEventList(r, draw, as->fxEvents, from, frame, wrapped);
}

/// (2026-10-28) the inverse of a rotation and translation
RA3Render::Xform inverseOf(const RA3Render::Xform &x)
{
	RA3Render::Xform inv;
	inv.q[0] = -x.q[0];
	inv.q[1] = -x.q[1];
	inv.q[2] = -x.q[2];
	inv.q[3] = x.q[3];
	float t[3];
	RA3Render::qrot(inv.q, x.t, t);
	for (int c = 0; c < 3; ++c)
		inv.t[c] = -t[c];
	return inv;
}

/// (2026-10-28) a drawable's transform -> rotation + translation (its scale left out), as poseNow's
RA3Render::Xform worldOf(const Matrix3D &t)
{
	float rows[3][3];
	for (int i = 0; i < 3; ++i)
	{
		float len = 0;
		for (int k = 0; k < 3; ++k)
		{
			rows[i][k] = t[k][i];
			len += rows[i][k] * rows[i][k];
		}
		len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
		for (int k = 0; k < 3; ++k)
			rows[i][k] *= len;
	}
	RA3Render::Xform world;
	RA3Render::quatFromRows(rows, world.q);
	world.t[0] = t[0][3];
	world.t[1] = t[1][3];
	world.t[2] = t[2][3];
	return world;
}

/// (2026-10-28) a state's particle system's place in the object now: its bone's at this pose ("NONE" or a bone the model
/// has not: the object's origin, as Zero Hour's bone index 0)
RA3Render::Xform particleLocal(const Runtime &r, int pivot, const RA3Render::Xform &toObject)
{
	if (pivot < 0 || pivot >= (int)r.pivots.size())
		return RA3Render::Xform();
	return RA3Render::compose(toObject, r.pivots[pivot]);
}

/// (2026-10-28) the state particle systems go with the object (world: its place; local: theirs in it) -- a shrunk object's
/// (Runtime::scale) nearer its origin, as its model is drawn -- and stop emitting while it is hidden or in the fog (Zero
/// Hour's doStartOrStopParticleSys), going on when it shows again
/// (IDA round 8, 8.10.2) an OnlyIfOnWater / OnlyIfOnLand system emits only while where it is (each frame) is over water
/// -- at most a unit above the water's surface, inside the water -- or not
static bool wrongGround(const ParticleBone *b, const RA3Render::Xform &w)
{
	if (!b || (!b->onlyOnWater && !b->onlyOnLand) || !TheTerrainLogic)
		return false;
	static const bool once = getenv("CSE_RA3_PSB_WATER_ONCE") && getenv("CSE_RA3_PSB_WATER_ONCE")[0] == '1';
	if (once)
		return false;	// (decided once when made, as before)
	Real waterZ = 0;
	const bool overWater = TheTerrainLogic->isUnderwater(w.t[0], w.t[1], &waterZ) && w.t[2] <= waterZ + 1.0f;
	return b->onlyOnWater != overWater;
}

void moveParticles(Runtime &r, const RA3Render::Xform &world, bool hidden)
{
	auto moveList = [&](std::vector<Runtime::ActiveParticles> &list)
	{
		for (Runtime::ActiveParticles &p : list)
		{
			RA3Render::Xform w = RA3Render::compose(world, p.local);
			if (r.scale != 1.0f)
				for (int k = 0; k < 3; ++k)
					w.t[k] = world.t[k] + (w.t[k] - world.t[k]) * r.scale;
			RA3Particles::move(p.id, w);
			const bool pause = hidden || wrongGround(p.bone, w);
			if (p.paused != pause)
			{
				RA3Particles::pause(p.id, pause);
				p.paused = pause;
			}
		}
	};
	moveList(r.particles);
	moveList(r.autoParticles);
}

/// the particle systems of the states now (ParticleSysBone): made when a state begins, stopped when it ends. As Zero
/// Hour's W3DModelDraw (recalcBonesForClientParticleSystems: attached to the drawable at its bone's place in the model)
/// a system goes with the object, at its bone's place when it was made; FollowBone: at its bone as that moves too (the
/// animations, the turret). (2026-10-28) OnlyIfOnWater / OnlyIfOnLand: made only where the object is over water / land
/// then; PersistID: one of the same id and system in the states before goes on; none for a drawable of
/// DRAWABLE_STATUS_NO_STATE_PARTICLES. world: the object's place at this pose. CSE_RA3_PARTICLEBONES=1: the bones a model
/// has not (the system at the object's origin) and the systems left out for water or land, each once
void updateParticles(Runtime &r, const Drawable *draw, const RA3Render::Xform &world, bool hidden)
{
	static const bool log = getenv("CSE_RA3_PARTICLEBONES") && getenv("CSE_RA3_PARTICLEBONES")[0] == '1';
	const RA3Render::Xform toObject = inverseOf(world);
	uint8_t wantAutoMask = 0;
	if (draw && RA3VisualSettings6::drawParityOn() && RA3VisualSettings6::visualSettingsOn())
	{
		const ModelConditionFlags &dcf = draw->getModelConditionFlags();
		if (dcf.test(MODELCONDITION_DAMAGED) || dcf.test(MODELCONDITION_REALLY_DAMAGED) || dcf.test(MODELCONDITION_RUBBLE))
			wantAutoMask |= 1u;
		if (dcf.test(MODELCONDITION_AFLAME))
			wantAutoMask |= 2u;
	}
	if (wantAutoMask != r.autoParticleMask)
	{
		r.autoParticleMask = wantAutoMask;
		r.particlesDirty = true;
	}
	if (r.particlesDirty)
	{
		r.particlesDirty = false;
		std::vector<Runtime::ActiveParticles> before;
		before.swap(r.particles);
		const ModelState *ms = currentModelState(r);
		const AnimState *as = currentAnimState(r);
		const bool none = draw && draw->testDrawableStatus(DRAWABLE_STATUS_NO_STATE_PARTICLES);
		int overWater = -1;     // not looked at yet
		for (int k = 0; k < 2 && !none; ++k)
		{
			const std::vector<ParticleBone> *list = k == 0 ? (ms ? &ms->particles : nullptr) : (as ? &as->particles : nullptr);
			if (!list)
				continue;
			for (const ParticleBone &b : *list)
			{
				// (IDA round 8, 8.10.2: made all the same, emitting only over the right ground, looked at each frame:
				// moveParticles; CSE_RA3_PSB_WATER_ONCE=1: decided here once, as before)
				static const bool once = getenv("CSE_RA3_PSB_WATER_ONCE") && getenv("CSE_RA3_PSB_WATER_ONCE")[0] == '1';
				if (once && (b.onlyOnWater || b.onlyOnLand))
				{
					if (overWater < 0)
						overWater = TheTerrainLogic && TheTerrainLogic->isUnderwater(world.t[0], world.t[1]) ? 1 : 0;
					if (b.onlyOnWater != (overWater == 1))
					{
						if (log)
						{
							static std::set<std::string> told;
							const std::string key = r.states->name + " " + RA3Particles::templateName(b.system);
							if (told.insert(key).second)
							{
								fprintf(stderr, "[ra3psb] %s: %s only over %s: left out (over %s)\n", r.states->name.c_str(),
								        RA3Particles::templateName(b.system), b.onlyOnWater ? "water" : "land", overWater ? "water" : "land");
								fflush(stderr);
							}
						}
						continue;
					}
				}
				Runtime::ActiveParticles p;
				p.bone = &b;
				p.pivot = r.model && !b.bone.empty() ? r.model->pivotIndex(b.bone) : -1;
				if (log && p.pivot < 0 && !b.bone.empty() && Sage::upperCase(b.bone) != "NONE")
				{
					static std::set<std::string> told;
					const char *model = r.model && r.model->container ? r.model->container->name : "no model";
					const std::string key = r.states->name + " " + b.bone + " " + model;
					if (told.insert(key).second)
					{
						fprintf(stderr, "[ra3psb] %s: bone %s not in %s (%s at the origin)\n", r.states->name.c_str(), b.bone.c_str(),
						        model, RA3Particles::templateName(b.system));
						fflush(stderr);
					}
				}
				p.local = particleLocal(r, p.pivot, toObject);
				if (b.persist)
					for (Runtime::ActiveParticles &q : before)
						if (q.id && q.bone && q.bone->persist == b.persist && q.bone->system == b.system && RA3Particles::alive(q.id))
						{
							p.id = q.id;
							p.paused = q.paused;
							q.id = 0;
							break;
						}
				if (!p.id)
				{
					const RA3Render::Xform at = RA3Render::compose(world, p.local);
					// (test4) a UseHouseColor system: its object's player colour (the Vacuum Imploder's pink beacon smoke)
					const Object *owner = draw ? draw->getObject() : nullptr;
					RA3Particles::HouseColorScope house(owner ? (int)((unsigned)owner->getIndicatorColor() & 0xFFFFFFu) : -1);
					p.id = RA3Particles::create(b.system, at);
					// (not a puff on the wrong ground before its first frame)
					if (p.id && wrongGround(&b, at))
					{
						RA3Particles::pause(p.id, true);
						p.paused = true;
					}
				}
				if (p.id)
					r.particles.push_back(p);
			}
		}
		for (const Runtime::ActiveParticles &q : before)
			if (q.id)
				RA3Particles::stop(q.id);
		// 0x90BAC0: AutoParticleSystemSettings bone scan (FireSmall..SmokeLarge on DAMAGED/REALLY_DAMAGED/RUBBLE; Aflame on AFLAME).
		for (const Runtime::ActiveParticles &q : r.autoParticles)
			if (q.id)
				RA3Particles::stop(q.id);
		r.autoParticles.clear();
		if (!none && r.model && r.autoParticleMask != 0)
		{
			const RA3VisualSettings6::AutoParticleSystemSpec &aps = RA3VisualSettings6::autoParticles();
			if (aps.valid)
			{
				const Object *owner = draw ? draw->getObject() : nullptr;
				RA3Particles::HouseColorScope house(owner ? (int)((unsigned)owner->getIndicatorColor() & 0xFFFFFFu) : -1);
				for (int slot = 0; slot < 7; ++slot)
				{
					const bool active = slot < 6 ? ((r.autoParticleMask & 1u) != 0) : ((r.autoParticleMask & 2u) != 0);
					if (!active)
						continue;
					const RA3VisualSettings6::AutoParticleEntry &ae = aps.entries[slot];
					if (ae.particlePrefix.empty() || ae.particleSystemId == 0)
						continue;
					const RA3Particles::Template *tmpl = RA3Particles::findTemplate(ae.particleSystemId);
					if (!tmpl)
						continue;
					const int maxB = std::min(99, std::max(1, ae.particleMax));
					for (int bi = 1; bi <= maxB; ++bi)
					{
						char boneBuf[128];
						snprintf(boneBuf, sizeof(boneBuf), "%s%02d", ae.particlePrefix.c_str(), bi);
						const int piv = r.model->pivotIndex(boneBuf);
						if (piv < 0)
							continue;
						Runtime::ActiveParticles ap;
						ap.bone = nullptr;
						ap.pivot = piv;
						ap.local = particleLocal(r, piv, toObject);
						const RA3Render::Xform at = RA3Render::compose(world, ap.local);
						ap.id = RA3Particles::create(tmpl, at);
						if (ap.id)
							r.autoParticles.push_back(ap);
					}
				}
			}
		}
	}
	else
	{
		for (Runtime::ActiveParticles &p : r.particles)
			if (p.bone && p.bone->follow)
				p.local = particleLocal(r, p.pivot, toObject);
		for (Runtime::ActiveParticles &p : r.autoParticles)
			p.local = particleLocal(r, p.pivot, toObject);
	}
	moveParticles(r, world, hidden);
}

/// (2026-10-28) CSE_RA3_PARTICLEBONES=2: once, the states of every template's draw modules: each particle bone (a model
/// state's in its model, an animation state's in the draw's default model) its model has not -- its system is made at the
/// object's origin -- and the totals
void auditParticleBones()
{
	if (!TheThingFactory)
		return;
	std::set<std::pair<uint32_t, Int>> seen;
	unsigned draws = 0, bones = 0, origin = 0, missing = 0, elsewhere = 0;
	for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
	{
		const ModuleInfo &info = t->getDrawModuleInfo();
		for (Int i = 0; i < info.getCount(); ++i)
		{
			const RA3ModelDrawModuleData *md = dynamic_cast<const RA3ModelDrawModuleData *>(info.getNthData(i));
			if (!md || md->m_gameObject.isEmpty() || md->m_drawModule < 0)
				continue;
			Sage::ScopedGame sg(gameForDrawTag(md->m_gameObject));
			if (!seen.insert({idOf(md->m_gameObject) ^ (SageAssetManager::activeIsRau() ? 0x80000000u : 0u), md->m_drawModule}).second)
				continue;
			const DrawStates *ds = drawStates(idOf(md->m_gameObject), md->m_drawModule);
			if (!ds)
				continue;
			++draws;
			const RA3Render::Model *def = nullptr;
			for (const ModelState &m : ds->models)
				if (m.cond.count == 0 && m.model)
				{
					def = m.model;
					break;
				}
			for (int k = 0; k < 2; ++k)
			{
				const size_t n = k == 0 ? ds->models.size() : ds->anims.size();
				for (size_t s = 0; s < n; ++s)
				{
					const std::vector<ParticleBone> &list = k == 0 ? ds->models[s].particles : ds->anims[s].particles;
					const RA3Render::Model *model = k == 0 ? ds->models[s].model : def;
					for (const ParticleBone &b : list)
					{
						++bones;
						if (b.bone.empty() || Sage::upperCase(b.bone) == "NONE")
						{
							++origin;
							continue;
						}
						if (model && model->pivotIndex(b.bone) >= 0)
							continue;
						const char *other = nullptr;
						for (const ModelState &m : ds->models)
							if (m.model && m.model != model && m.model->pivotIndex(b.bone) >= 0)
							{
								other = m.model->container ? m.model->container->name : "?";
								break;
							}
						++(other ? elsewhere : missing);
						fprintf(stderr, "[ra3psb] audit %s %s state %u: bone %s not in %s%s%s (%s)\n", ds->name.c_str(),
						        k == 0 ? "model" : "animation", (unsigned)s, b.bone.c_str(),
						        model && model->container ? model->container->name : "no model", other ? "; in " : "", other ? other : "",
						        RA3Particles::templateName(b.system));
					}
				}
			}
		}
	}
	fprintf(stderr, "[ra3psb] audit: %u draws, %u particle bones (%u at the origin by name), %u not in their model (%u of them in "
	        "another model of the draw)\n", draws, bones, origin, missing + elsewhere, elsewhere);
	fflush(stderr);
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ModelDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "GameObject",      INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_gameObject ) },
		{ "DrawModule",      INI::parseInt,         nullptr, offsetof( RA3ModelDrawModuleData, m_drawModule ) },
		{ "Model",           INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_model ) },
		{ "TurretBone",      INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_turretBone ) },
		{ "TurretPitchBone", INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_turretPitchBone ) },
		{ "MoveAnimation",   INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_moveAnimation ) },
		{ "IdleAnimation",   INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_idleAnimation ) },
		{ "WeaponSlots",     parseWeaponSlots,      nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/** WeaponSlots = <slot ID> <WeaponSlotType> ...: the RA3 weapon of each engine slot, in order */
//-------------------------------------------------------------------------------------------------
void RA3ModelDrawModuleData::parseWeaponSlots(INI *ini, void *instance, void *store, const void *userData)
{
	RA3ModelDrawModuleData *d = static_cast<RA3ModelDrawModuleData *>(instance);
	d->m_weaponSlotCount = 0;
	for (;;)
	{
		const char *id = INI::getNextTokenOrNull();
		const char *ordering = id ? INI::getNextTokenOrNull() : nullptr;
		if (!ordering)
			break;
		if (d->m_weaponSlotCount < MAX_WEAPON_SLOTS)
		{
			d->m_weaponSlotId[d->m_weaponSlotCount] = INI::scanInt(id);
			d->m_weaponOrdering[d->m_weaponSlotCount] = INI::scanInt(ordering);
			++d->m_weaponSlotCount;
		}
	}
}

//-------------------------------------------------------------------------------------------------
RA3ModelDraw::RA3ModelDraw( Thing *thing, const ModuleData *moduleData ) : DrawModule( thing, moduleData )
{
	m_transform.Make_Identity();
	m_visibleFrame = 0;
	m_obscured = FALSE;
	m_castsShadow = TRUE;
	m_runtime = nullptr;
	m_prevDraw = nullptr;
	m_nextDraw = s_first;
	if (s_first)
		s_first->m_prevDraw = this;
	s_first = this;
}

//-------------------------------------------------------------------------------------------------
RA3ModelDraw::~RA3ModelDraw()
{
	if (m_runtime)
	{
		stopParticles(*static_cast<Runtime *>(m_runtime));
		RA3TrackMarks::release(static_cast<Runtime *>(m_runtime)->trackMarks);
	}
	delete static_cast<Runtime *>(m_runtime);
	m_runtime = nullptr;
	if (m_prevDraw)
		m_prevDraw->m_nextDraw = m_nextDraw;
	else if (s_first == this)
		s_first = m_nextDraw;
	if (m_nextDraw)
		m_nextDraw->m_prevDraw = m_prevDraw;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::doDrawModule(const Matrix3D *transformMtx)
{
	m_transform = *transformMtx;
	m_visibleFrame = s_frame;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::render(const void *viewPtr, RenderPass pass)
{
	const RA3Render::View &view = *static_cast<const RA3Render::View *>(viewPtr);
	const RA3Render::Pass parts = pass == RENDER_OPAQUE ? RA3Render::OPAQUE_PARTS
	                            : pass == RENDER_SHADOW ? RA3Render::SHADOW_CASTERS
	                            : pass == RENDER_OUTLINE ? RA3Render::OUTLINE_MARKS : RA3Render::BLENDED_PARTS;
	// (R10.4) the outlines' marks go over what was drawn this frame, as it was drawn
	const Runtime *posed = static_cast<const Runtime *>(m_runtime);
	if (pass == RENDER_OUTLINE && (!posed || posed->poseFrame != s_frame))
		return;
	// (the first render of a frame poses it; the later ones reuse the pose)
	if (!posed || posed->poseFrame != s_frame)
	{
		if (pass == RENDER_SHADOW)
		{
			RA3DrawStats::Scope statsPose(RA3DrawStats::SHADOW_POSE);
			poseNow();
		}
		else if (pass == RENDER_OPAQUE)
		{
			RA3DrawStats::Scope statsPose(RA3DrawStats::OPAQUE_POSE);
			poseNow();
		}
		else
			poseNow();
	}
	Runtime &r = *static_cast<Runtime *>(m_runtime);
	const Drawable *draw = getDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!r.model || r.scriptHidden)
		return;
	const ModelState *ms = currentModelState(r);
	if (r.states)
	{
		if (!drawStatusAllows(r.states->statusRule, obj))
			return;
		if (r.states->isSpotlight && !r.spotlightActive)
			return;
		if (r.states->dynamics && RA3VisualSettings6::drawParityOn())
		{
			const int effLod = RA3VisualSettings6::configuredEffectsLOD();
			if ((r.states->dynamicsDrawPriority == 0 && effLod < 2) || r.states->dynamicsLodPriority > effLod)
				return;
		}
		if (pass == RENDER_SHADOW)
		{
			if (r.states->shadowForceDisable || r.states->noShadows || (ms && ms->noShadow))
				return;
			if (obj && obj->getContainedBy() != nullptr && !r.states->showShadowWhileContained)
				return;
		}
	}
	RA3Render::DrawOptions options;
	options.hiddenParts = &r.hidden;
	options.textures = ms && !ms->textures.empty() ? &ms->textures : nullptr;
	options.material = ms ? ms->material : nullptr;
	lookOf(draw, r.states, options);
	if (r.states)
	{
		// 0x008E9D10: AlphaCameraFadeInnerRadius / AlphaCameraFadeOuterRadius / AlphaCameraAtInnerRadius
		if (r.states->alphaAtInner < 1.0f && r.states->alphaFadeOuter > 0.0f)
		{
			const Vector3 at = m_transform.Get_Translation();
			const float dx = at.X - view.eye[0], dy = at.Y - view.eye[1];
			const float dist = sqrtf(dx * dx + dy * dy);
			float fade = 1.0f;
			if (dist <= r.states->alphaFadeInner)
				fade = r.states->alphaAtInner;
			else if (dist < r.states->alphaFadeOuter)
				fade = r.states->alphaAtInner + (1.0f - r.states->alphaAtInner) *
				       ((dist - r.states->alphaFadeInner) / std::max(0.001f, r.states->alphaFadeOuter - r.states->alphaFadeInner));
			options.opacity *= std::max(0.0f, std::min(1.0f, fade));
		}
		// BirthFadeTime (+160)
		if (r.states->birthFadeFrames > 0 && TheGameLogic)
		{
			const UnsignedInt nowF = TheGameLogic->getFrame();
			if (nowF < r.birthFrame + r.states->birthFadeFrames)
				options.opacity *= (float)(nowF - r.birthFrame) / (float)r.states->birthFadeFrames;
		}
		// Dynamics MaxLifetime fade-out
		if (r.states->dynamics && r.states->dynamicsMaxLifetime > 0.0f && r.dynamicsStarted)
		{
			if (r.dynamicsAge >= r.states->dynamicsMaxLifetime)
				return;
			if (r.states->sapTime > 0.0f && r.dynamicsAge > r.states->sapTime)
			{
				const float rem = std::max(0.0f, (r.states->dynamicsMaxLifetime - r.dynamicsAge) /
				                  std::max(0.001f, r.states->dynamicsMaxLifetime - r.states->sapTime));
				options.opacity *= std::min(1.0f, rem);
			}
		}
	}
	// CustomSageEngine (E231 12-12, UI-4: the playtest 12-09 issue 4, Q4.mp4 E3) the selection flash: the drawn colour times one plus it (not the
	// shadow's or the outline's marks; RA3UIData::selectionFlash; CSE_RA3_SELECT_FLASH_OLD=1: none)
	float selectFlash[3];
	if (pass != RENDER_SHADOW && pass != RENDER_OUTLINE && RA3UIData::selectionFlash(draw, selectFlash))
		for (int k = 0; k < 3; ++k)
			options.tint[k] *= 1.0f + selectFlash[k];
	options.partScales = r.partScales.empty() ? nullptr : &r.partScales;
	const RA3Render::View &useView = r.scale != 1.0f ? scaledView(view, r.scale, r.scaleOrigin) : view;
	Matrix3D sized = m_transform;
	if (r.scale > 1.0f)
		sized.Scale(r.scale);
	bool statsInView;
	{
		const RA3DrawStats::Part statsViewPart = pass == RENDER_SHADOW ? RA3DrawStats::SHADOW_VIEW
		                                       : pass == RENDER_OPAQUE ? RA3DrawStats::OPAQUE_VIEW : RA3DrawStats::COUNT;
		RA3DrawStats::Scope statsViewScope(statsViewPart);
		statsInView = modelInView(view, *r.model, sized, pass == RENDER_SHADOW) != 0;
	}
	if (statsInView)
	{
		const RA3DrawStats::Part statsDrawPart = pass == RENDER_SHADOW ? RA3DrawStats::SHADOW_DRAW
		                                       : pass == RENDER_OPAQUE ? RA3DrawStats::OPAQUE_DRAW : RA3DrawStats::COUNT;
		RA3DrawStats::Scope statsDrawScope(statsDrawPart);
		RA3Render::draw(*r.model, r.pivots, useView, r.rgb, r.flashes, parts, &options);
		// ExtraMesh="true" companion models in the active ModelConditionState (0x009035F0)
		if (ms && !ms->extraMeshes.empty())
		{
			RA3Render::DrawOptions extraOpt = options;
			extraOpt.hiddenParts = nullptr;
			extraOpt.partScales = nullptr;
			for (const ModelVariation &em : ms->extraMeshes)
				if (em.model && em.model->pivotCount() <= r.pivots.size())
					RA3Render::draw(*em.model, r.pivots, useView, r.rgb, r.flashes, parts, &extraOpt);
		}
		// <AttachModel> attachments matching current conditions (0x008EE4F0)
		if (r.states && !r.states->attachModels.empty() && draw)
		{
			const ModelConditionFlags mcf = drawStateConditions(RA3DrawableExtension::getDrawConditions(draw));
			RA3Render::DrawOptions attOpt = options;
			attOpt.hiddenParts = nullptr;
			attOpt.partScales = nullptr;
			RA3Render::Pose attPose;
			for (size_t ai = 0; ai < r.states->attachModels.size(); ++ai)
			{
				const DrawStates::AttachModelEntry &ae = r.states->attachModels[ai];
				if (!mcf.testForAll(ae.cond.yes))
					continue;
				const int optIdx = (ai < r.attachChoices.size() && r.attachChoices[ai] >= 0 && r.attachChoices[ai] < (int)ae.options.size())
				                 ? r.attachChoices[ai] : 0;
				const RA3Render::Model *am = ae.options[optIdx].model;
				if (!am)
					continue;
				const int bp = !ae.bone.empty() ? r.model->pivotIndex(ae.bone) : 0;
				const RA3Render::Xform atXf = (bp >= 0 && (size_t)bp < r.pivots.size()) ? r.pivots[bp] : r.poseWorld;
				RA3Render::pose(*am, atXf, nullptr, 0.0f, nullptr, 0, attPose);
				RA3Render::draw(*am, attPose, useView, r.rgb, false, parts, &attOpt);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3ModelDraw::queryObjectSpeedPerFrame(const Object *obj, const Drawable * /*draw*/) const
{
	const PhysicsBehavior *phys = obj ? obj->getPhysics() : nullptr;
	return phys ? phys->getVelocityMagnitude() : 0.0f;
}

Bool RA3ModelDraw::queryObjectMovingBackwards(const Object *obj) const
{
	const AIUpdateInterface *ai = obj ? obj->getAI() : nullptr;
	return ai && ai->isCurLocomotorMovingBackwards();
}

Bool RA3ModelDraw::leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const
{
	if (!draw || !obj || maxSpeed <= 0.0f)
		return FALSE;
	const ModelConditionFlags &now = draw->getModelConditionFlags();
	const PhysicsBehavior *phys = obj->getPhysics();
	return (now.test(MODELCONDITION_TURN_LEFT_HIGH_SPEED) || now.test(MODELCONDITION_TURN_RIGHT_HIGH_SPEED)) &&
	       phys != nullptr && phys->getVelocityMagnitude() / maxSpeed > 0.75f;
}

/** (909770, 8F3160, 8F2FD0, E1) The dust its tracks raise: for each entry of its TerrainParticleMapping one system at TrackMarksLeftBone and one at
	TrackMarksRightBone (without the bone, where the object is), which go while it moves on the entry's kind of ground with all of the entry's
	RequiredModelConditions and none of its ForbiddenModelConditions. The slower it goes the weaker they are; while it gathers speed they are
	AccelerationMultiplier as strong. CSE_RA3_TREAD_DUST_OLD=1: none, as before */
static void raiseTrackDust(Runtime &r, const Drawable *draw, const Object *obj, const RA3Render::Xform &world, bool hidden)
{
	static const bool s_old = getenv("CSE_RA3_TREAD_DUST_OLD") && getenv("CSE_RA3_TREAD_DUST_OLD")[0] == '1';
	if (s_old || Sage::tiberiumGame() || draw == nullptr || r.model == nullptr)
		return;
	const std::vector<DrawStates::TerrainParticleEntry> &entries = r.states->terrainParticles;
	Coord3D drawn;
	const bool dragged = RA3WeaponStatuses::isOn(obj, "IS_BEING_DRAGGED") && RA3ObjectExtension::speedToNext(obj, drawn);
	const PhysicsBehavior *physics = obj->getPhysics();
	const float perSecond = (dragged ? (float)drawn.length() : physics != nullptr ? (float)physics->getVelocityMagnitude() : 0.0f) * (float)LOGICFRAMES_PER_SECOND;
	const float speed = perSecond / 15.0f;		// (in one of the original's frames)
	const bool goes = !hidden && speed > 0.0001f;
	if (r.trackDust.size() != entries.size())
	{
		if (!goes)
			return;
		r.trackDust.assign(entries.size(), {});
	}
	const ModelConditionFlags &now = draw->getModelConditionFlags();
	const int ground = goes ? RA3TerrainRender::terrainClassAt(world.t[0], world.t[1]) : 0;
	const float root = sqrtf(speed), gathers = now.test(MODELCONDITION_ACCELERATE) ? r.states->terrainParticleAccelMult : 1.0f;
	const float along = std::min(1.0f, root * 0.5f + 0.1f) * gathers, up = std::min(1.0f, root + 0.1f) * gathers;
	const float velocity[3] = {along, along, up};
	const std::string *const bones[2] = {&r.states->trackMarksLeftBone, &r.states->trackMarksRightBone};
	for (size_t i = 0; i < entries.size(); ++i)
	{
		const DrawStates::TerrainParticleEntry &entry = entries[i];
		const bool raised = goes && entry.terrainClass == ground && now.testSetAndClear(entry.reqCond.yes, entry.forbidCond);
		for (int side = 0; side < 2; ++side)
		{
			RA3Particles::SystemId &id = r.trackDust[i][side];
			if (id && !RA3Particles::alive(id))
				id = 0;
			if (!id && !raised)
				continue;
			const int pivot = bones[side]->empty() ? -1 : r.model->pivotIndex(*bones[side]);
			const RA3Render::Xform &at = pivot >= 0 && (size_t)pivot < r.pivots.size() ? r.pivots[pivot] : world;
			if (!id)
				id = RA3Particles::create(entry.system, at);
			else
				RA3Particles::move(id, at);
			RA3Particles::pause(id, !raised);
			RA3Particles::scale(id, velocity, up);
		}
	}
	static const bool s_log = getenv("CSE_RA3_TREAD_DUST_LOG") != nullptr;
	if (s_log && goes)
		fprintf(stderr, "[dust] f%u %s %u ground %d speed %.2f velocity %.2f %.2f count %.2f\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			(unsigned)obj->getID(), ground, speed, along, up, up);
}

/// (8F4470, E1) whether what it drives on takes marks: the ground itself, not from a garrison or attached to another, no ship; with
/// TrackMarksOnlyWhenCorneringQuickly only in a fast turn at over 3/4 of its top speed, else not while it flies
static bool leavesTrackMarks(const RA3ModelDraw *self, const Drawable *draw, const Object *obj, bool onlyCornering)
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::fromAI(obj->getAIUpdateInterface());
	const RA3Locomotor *mover = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	if (mover == nullptr || obj->getLayer() != LAYER_GROUND || RA3WeaponStatuses::isOn(obj, "ATTACHED") || RA3WeaponStatuses::isOn(obj, "INSIDE_GARRISON"))
		return false;
	Int ship = -1;
	for (const Sage::EnumName *e = Sage::AppearanceNames; e->name != nullptr; ++e)
		if (strcmp(e->name, "SHIP") == 0)
			ship = e->value;
	if (mover->getLocomotorTemplate()->getRA3Appearance() == ship || mover->getLocomotorTemplate()->getBehaviorZ() == Z_SEA_LEVEL)
		return false;
	if (!onlyCornering)
		return !RA3WeaponStatuses::isOn(obj, "AIRBORNE_TARGET");
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real most = mover->getMaxSpeedForCondition(body != nullptr ? body->getDamageState() : BODY_PRISTINE);
	return self->leavesCorneringTrackMarks(draw, obj, most) != FALSE;
}

/// (5C2420, 5D1C30, E1) its strip: midway between the two track bones, as wide as they are apart and 4 more; 14 without them; times its size
static void leaveTrackMarks(const RA3ModelDraw *self, Runtime &r, const Drawable *draw, const Object *obj, const RA3Render::Xform &world)
{
	if (!RA3TrackMarks::on() || r.states == nullptr || r.states->trackMarksTexture == nullptr || r.model == nullptr || obj == nullptr)
		return;
	if (r.trackMarks == 0)
		r.trackMarks = RA3TrackMarks::create(RA3Render::assetTexture(r.states->trackMarksTexture));
	if (r.trackMarks == 0)
		return;
	const int left = r.states->trackMarksLeftBone.empty() ? -1 : r.model->pivotIndex(r.states->trackMarksLeftBone);
	const int right = r.states->trackMarksRightBone.empty() ? -1 : r.model->pivotIndex(r.states->trackMarksRightBone);
	float x = world.t[0], y = world.t[1], width = 14.0f;
	if (left >= 0 && right >= 0 && (size_t)left < r.pivots.size() && (size_t)right < r.pivots.size())
	{
		const float *a = r.pivots[left].t, *b = r.pivots[right].t;
		x = (a[0] + b[0]) * 0.5f;
		y = (a[1] + b[1]) * 0.5f;
		width = sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])) + 4.0f;
	}
	if (RA3DrawableExtension::drawsAtItsScale())
		width *= draw->getInstanceScale();
	RA3TrackMarks::move(r.trackMarks, x, y, width, leavesTrackMarks(self, draw, obj, r.states->trackMarksOnlyWhenCorneringQuickly));
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::poseNow()
{
	RA3DrawStats::Scope statsPoseTotal(RA3DrawStats::POSE_TOTAL);
	RA3DrawStats::count(RA3DrawStats::POSE_TOTAL);
	RA3DrawStats::Mark statsMark = RA3DrawStats::start();
	using namespace RA3Render;
	if (!m_runtime)
		m_runtime = new Runtime;
	Runtime &r = *static_cast<Runtime *>(m_runtime);
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const Drawable *draw = getDrawable();
	if (!r.resolved)
	{
		r.resolved = true;
		const uint32_t did = draw ? (uint32_t)draw->getID() : 1u;
		r.random = 2654435761u * did + 12345u;
		r.variationSeed = did * 1103515245u + 12345u;
		r.birthFrame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
		if (d->m_gameObject.isNotEmpty() && d->m_drawModule >= 0)
			r.states = drawStates(idOf(d->m_gameObject), d->m_drawModule);
		if (d->m_gameObject.isNotEmpty())
			r.terrainLike = terrainLikeObject(idOf(d->m_gameObject));
		if (!r.states)
		{
			// the INI's model, turret and animations (no GameObject to read the states from)
			ModelState m;
			m.model = RA3Render::model(d->m_model.str());
			m.turret = d->m_turretBone.str();
			m.pitch = d->m_turretPitchBone.str();
			r.legacy.models.push_back(m);
			AnimState idle;
			if (d->m_idleAnimation.isNotEmpty())
			{
				AnimEntry e;
				e.anim = m.model ? RA3Render::animation(*m.model,d->m_idleAnimation.str()) : nullptr;
				idle.anims.push_back(e);
			}
			r.legacy.anims.push_back(idle);
			if (d->m_moveAnimation.isNotEmpty())
			{
				AnimState move;
				move.cond.yes.set(MODELCONDITION_MOVING);
				move.cond.count = 1;
				AnimEntry e;
				e.anim = m.model ? RA3Render::animation(*m.model,d->m_moveAnimation.str()) : nullptr;
				move.anims.push_back(e);
				r.legacy.anims.push_back(move);
			}
			r.states = &r.legacy;
		}
		if (r.states && !r.states->attachModels.empty())
		{
			r.attachChoices.resize(r.states->attachModels.size(), 0);
			for (size_t ai = 0; ai < r.states->attachModels.size(); ++ai)
			{
				const auto &opts = r.states->attachModels[ai].options;
				float sum = 0.0f;
				for (const auto &o : opts)
					sum += o.probability;
				if (sum > 0.0f && opts.size() > 1)
				{
					float pick = r.rand01() * sum;
					for (size_t oi = 0; oi < opts.size(); ++oi)
					{
						r.attachChoices[ai] = (int)oi;
						if (pick <= opts[oi].probability)
							break;
						pick -= opts[oi].probability;
					}
				}
			}
		}
		if (r.states && !r.states->treadScrollMaps.empty())
			r.treadUVs.assign(r.states->treadScrollMaps.size(), std::make_pair(0.0f, 0.0f));
		if (r.states && !r.states->articulationBones.empty())
			r.articulations.resize(r.states->articulationBones.size());
	}
	r.poseFrame = s_frame;
	static bool audited = false;
	if (!audited)
	{
		audited = true;
		if (getenv("CSE_RA3_PARTICLEBONES") && getenv("CSE_RA3_PARTICLEBONES")[0] == '2')
			auditParticleBones();
	}

	const Object *obj = draw ? draw->getObject() : nullptr;
	// the drawable's conditions; a building waiting for or under construction is "unpacking"
	// (1.1: with the conditions only the drawing uses; the launch bones below are chosen without them)
	// (E161 12-06, PT6-4) and the unpack (MODELCONDITION_STRUCTURE_UNPACKING) as the data's STRUCTURE_UNPACKING: drawStateConditions
	RA3DrawStats::lap(RA3DrawStats::POSE_INIT, statsMark);
	updateStates(r, draw, d, drawStateConditions(RA3DrawableExtension::getDrawConditions(draw)));
	RA3DrawStats::lap(RA3DrawStats::POSE_STATES, statsMark);
	// Apply any CurDrawableHideModule / CurDrawableShowModule toggles requested by Lua scripts
	if (!r.pendingModuleToggles.empty())
	{
		for (const RA3DrawScripts::ModuleToggle &mt : r.pendingModuleToggles)
		{
			if (mt.tag.empty() || (r.states && _stricmp(r.states->moduleTag.c_str(), mt.tag.c_str()) == 0))
			{
				r.scriptHidden = !mt.show;
			}
			else if (draw)
			{
				for (DrawModule **dm = const_cast<Drawable *>(draw)->getDrawModules(); *dm; ++dm)
					if (RA3ModelDraw *other = dynamic_cast<RA3ModelDraw *>(*dm))
					{
						if (!other->m_runtime)
							other->m_runtime = new Runtime;
						Runtime &orun = *static_cast<Runtime *>(other->m_runtime);
						const RA3ModelDrawModuleData *od = other->getRA3ModelDrawModuleData();
						if (!orun.states && od->m_gameObject.isNotEmpty() && od->m_drawModule >= 0)
							orun.states = drawStates(idOf(od->m_gameObject), od->m_drawModule);
						if (orun.states && _stricmp(orun.states->moduleTag.c_str(), mt.tag.c_str()) == 0)
							orun.scriptHidden = !mt.show;
					}
			}
		}
		r.pendingModuleToggles.clear();
	}
	// Play any EnteringStateFX queued when entering a new AnimationState (0x0090C1B0)
	if (!r.pendingEnteringFX.empty())
	{
		if (draw && !draw->isDrawableEffectivelyHidden())
		{
			Matrix3D mtx = *draw->getTransformMatrix();
			Coord3D pos = *draw->getPosition();
			for (uint32_t efx : r.pendingEnteringFX)
				if (efx)
					SageFXListStore::playFXListById(efx, &pos, &mtx, draw->getObject(), nullptr, nullptr);
		}
		r.pendingEnteringFX.clear();
	}
	if (r.states->disguise)
		showDisguise(r, draw, obj);
	else if (draw && RA3DrawableExtension::storeReplacementTemplate(draw).isNotEmpty())
	{
		// CustomSageEngine (Soviet Playtest-20 S17: 0x0077C770 ReplaceDrawModuleBehavior / ModuleTag_RandomDraw):
		// when Orbital Refuse consumes a stored victim template from StoreTemplateIDBehavior, swap the empty
		// ModuleTag_RandomDraw model to the popped unit's default model!
		const char *orbOld = CSE_LOGIC_ENV("CSE_RA3_ORBITAL_STORE_MODEL_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(orbOld != nullptr && orbOld[0] == '1'))
		{
			const ModelState *ms = currentModelState(r);
			const bool isRandomDraw = (r.states && _stricmp(r.states->moduleTag.c_str(), "ModuleTag_RandomDraw") == 0) ||
			                          (ms == nullptr || ms->model == nullptr);
			if (isRandomDraw && TheThingFactory)
			{
				const ThingTemplate *rep = TheThingFactory->findTemplate(RA3DrawableExtension::storeReplacementTemplate(draw));
				if (const RA3Render::Model *want = defaultModelOf(rep))
				{
					if (want != r.model)
					{
						r.model = want;
						r.hiddenDirty = true;
						r.particlesDirty = true;
					}
				}
			}
		}
	}
	// (1.1) CSE_RA3_DRAWREPORT=1: the first time each kind of object's draw module is drawn, what it draws (every unit
	// and building has its model: tools/ra3/scenarios/cc3_all_*.txt)
	static const bool drawReport = getenv("CSE_RA3_DRAWREPORT") && getenv("CSE_RA3_DRAWREPORT")[0] == '1';
	if (drawReport && draw->getTemplate())
	{
		static std::set<std::string> reported;
		const std::string key = std::string(draw->getTemplate()->getName().str()) + "/" + std::to_string(d->m_drawModule);
		if (reported.insert(key).second)
		{
			fprintf(stderr, "[ra3report] %s: %s, model state %d of %u, animation state %d of %u\n", key.c_str(),
			        r.model && r.model->container ? r.model->container->name : "no model", r.modelState,
			        (unsigned)r.states->models.size(), r.animState, (unsigned)r.states->anims.size());
			fflush(stderr);
		}
	}

	// (1.3.15) CSE_RA3_STATEREPORT=1: each kind of object's draw module, every model state it comes to the first time
	static const bool stateReport = getenv("CSE_RA3_STATEREPORT") && getenv("CSE_RA3_STATEREPORT")[0] == '1';
	if (stateReport && draw->getTemplate())
	{
		static std::set<std::string> reported;
		const std::string key = std::string(draw->getTemplate()->getName().str()) + "/" + std::to_string(d->m_drawModule) + " state " +
		                        std::to_string(r.modelState);
		if (reported.insert(key).second)
		{
			fprintf(stderr, "[ra3state] %s: %s\n", key.c_str(), r.model && r.model->container ? r.model->container->name : "no model");
			fflush(stderr);
		}
	}

	RA3DrawStats::Mark statsAnimStep = RA3DrawStats::start();
	// animation clock. (V3 of the comparison with the original) CSE_RA3_LOGIC_CLOCK=1: the logic's frames, as the
	// particles' and the wrecks' -- pictures taken a logic frame apart (V2), however long each takes: with the real
	// time a building's unpacking ran up to 1.8 times as fast as the replay's frames when the pictures took 0.12 s each
	static const bool logicClock = getenv("CSE_RA3_LOGIC_CLOCK") && getenv("CSE_RA3_LOGIC_CLOCK")[0] == '1';
	Real dt;
	if (logicClock && TheGameLogic)
	{
		const UnsignedInt f = TheGameLogic->getFrame();
		dt = r.lastAnimFrame && f >= r.lastAnimFrame ? (f - r.lastAnimFrame) / (Real)LOGICFRAMES_PER_SECOND : 0.0f;
		r.lastAnimFrame = f ? f : 1;
	}
	else
	{
		const UnsignedInt nowMs = RA3Render::clientMilliseconds();
		dt = r.lastRenderTime ? (nowMs - r.lastRenderTime) / 1000.0f : 0.0f;
		r.lastRenderTime = nowMs;
		dt = dt < 0.25f ? dt : 0.25f;
	}
	// CustomSageEngine (rules 4, E260 12-14, the fourth cycle's no. 10 ANIM_PAUSE: R51-78, 90EDAE -> 51E010 -> 8EED80, E2) stopped at its frame while
	// its drawable may not animate (RA3DrawableExtension::mayAnimate with this draw's AnimationsRequirePower), on from there after; the clock's own
	// time kept as it is. CSE_RA3_ANIM_PAUSE_OLD=1 (and rules 2 / 3): it goes on, as before
	const Real rawDt = dt;
	const AnimState *asPre = currentAnimState(r);
	const AnimEntry *aePre = (asPre && r.anim >= 0 && r.anim < (int)asPre->anims.size()) ? &asPre->anims[r.anim] : nullptr;
	const uint32_t preFlags = (asPre ? asPre->flags : 0u) | (aePre ? aePre->flags : 0u);
	// CustomSageEngine (rules 4, E273 12-18, ANIM_POWER_FLAG: R52-32 = R52C-7, 51E010 -> 8EED80, E2) 8EED80 skips toggling pause when the current
	// AnimationState lacks bit 9 DO_NOT_PLAY_WHEN_UNPOWERED and the object has EMP (2) or UNDERPOWERED (6); CSE_RA3_ANIM_POWER_FLAG_OLD=1: HEAD
	static const bool animPowerFlagOld = getenv("CSE_RA3_ANIM_POWER_FLAG_OLD") && getenv("CSE_RA3_ANIM_POWER_FLAG_OLD")[0] == '1';
	if (!animPowerFlagOld && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
	{
		const bool mayAnim = !draw || !r.states || RA3DrawableExtension::mayAnimate(draw, r.states->animRequiresPower) != FALSE;
		const bool wantPaused = !mayAnim;
		if (wantPaused != r.animPaused)
		{
			const bool hasDoNotPlay = ((preFlags >> FLAG_DO_NOT_PLAY_WHEN_UNPOWERED) & 1u) != 0;
			const bool empOrLowPower = obj && (obj->isDisabledByType(DISABLED_EMP) || obj->isDisabledByType(DISABLED_UNDERPOWERED));
			if (hasDoNotPlay || !empOrLowPower)
				r.animPaused = wantPaused;
		}
		if (r.animPaused)
			dt = 0.0f;
	}
	else
	{
		const bool reqPower = (r.states && r.states->animRequiresPower) || ((preFlags >> FLAG_DO_NOT_PLAY_WHEN_UNPOWERED) & 1u) != 0;
		if (draw && r.states && !RA3DrawableExtension::mayAnimate(draw, reqPower))
			dt = 0.0f;
	}
	// 0x008F3790: <Animation Distance="D"> scales playback rate with unit movement speed (or nominal max speed under IGNORE_MOVEMENT_SPEED);
	// 0x0090D620: <Animation UseWeaponTiming="true"> scales playback rate to match weapon firing cycle
	float speedMult = r.speed;
	if (aePre && aePre->anim && aePre->anim->frameCount && obj)
	{
		const float aFrames = (float)aePre->anim->frameCount;
		const float aRate = aePre->anim->frameRate ? (float)aePre->anim->frameRate : 30.0f;
		if (aePre->distance > 0.001f)
		{
			float unitsPerSec = 0.0f;
			if ((preFlags >> FLAG_IGNORE_MOVEMENT_SPEED) & 1u)
			{
				const AIUpdateInterface *ai = obj->getAI();
				const BodyModuleInterface *body = obj->getBodyModule();
				if (ai && ai->hasCurLocomotor())
					unitsPerSec = ai->getCurLocomotorMaxSpeedForCondition(body ? body->getDamageState() : BODY_PRISTINE) * (float)LOGICFRAMES_PER_SECOND;
			}
			else
			{
				unitsPerSec = (float)queryObjectSpeedPerFrame(obj, draw) * (float)LOGICFRAMES_PER_SECOND;
			}
			speedMult = (unitsPerSec / aePre->distance) * (aFrames / aRate) * r.speed;
		}
		else if (aePre->useWeaponTiming)
		{
			const Int eSlot = engineSlotNow(d, obj, aePre->weaponTimingSlotId, aePre->weaponTimingOrdering);
			const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)(eSlot >= 0 ? eSlot : 0));
			if (w && w->getTemplate())
			{
				const Real fireFrames = (Real)std::max(1u, RA3WeaponTemplate::of(w->getTemplate()).getRA3FiringDuration());
				const float cycleSec = (float)fireFrames / (float)LOGICFRAMES_PER_SECOND;
				if (cycleSec > 0.01f)
					speedMult = (aFrames / aRate) / cycleSec;
			}
		}
	}
	r.animTime += dt * speedMult;
	const float subFrameAlpha = unpackSmoothAnimOn() ? clientSubFrameAlphaNow() : 0.0f;
	bool done = false;
	float frame = animationFrame(r, obj, done, subFrameAlpha);
	const AnimState *as = currentAnimState(r);
	// (V4, step 3) a transition played to its end (one that loops: once through; one without an animation: at once):
	// on to the state after it, whose script runs again with the transition before it
	if (r.pendingState >= 0 && as && !done)
	{
		const AnimEntry *e = r.anim >= 0 ? &as->anims[r.anim] : nullptr;
		const float rate = e && e->anim && e->anim->frameRate ? (float)e->anim->frameRate : 30.0f;
		done = !e || !e->anim || !e->anim->frameCount || r.startFrame + r.animTime * rate >= (float)e->anim->frameCount - 1;
	}
	if (done && r.pendingState >= 0)
	{
		const AnimState *trans = as;
		const int transAnimIdx = r.anim;
		const int target = r.pendingState;
		r.pendingState = -1;
		r.animState = target;
		const AnimState *st = currentAnimState(r);
		// (2026-10-29) its script (Lua) again, after the transition: what it shows and hides (not its sounds again)
		int t2 = -1;
		if (luaDrawScripts())
		{
			if (st && trans)
			{
				std::vector<SubObjectCommand> scriptTemporary;
				t2 = runStateScript(r, draw, *st, trans, transAnimIdx, 1.0f, &scriptTemporary, false);
				r.hiddenDirty = true;
			}
		}
		else
			t2 = st && trans ? transitionFor(*r.states, *st, trans->name) : -1;
		if (t2 >= 0 && t2 != target && &r.states->anims[t2] != trans)
		{
			r.pendingState = target;
			r.animState = t2;
		}
		else if (r.deferClearModel)
		{
			const ModelState *cms = currentModelState(r);
			if (!cms || !cms->model)
			{
				r.model = nullptr;
				r.hiddenDirty = true;
			}
			r.deferClearModel = false;
		}
		startAnimation(r, false);
		r.particlesDirty = true;
		as = currentAnimState(r);
		frame = animationFrame(r, obj, done, cc3TiberiumRenderOn() ? subFrameAlpha : 0.0f);
	}
	if (done && as && r.pendingState < 0 && (as->flags >> FLAG_RESTART_WHEN_COMPLETE & 1))
	{
		startAnimation(r, false);
		frame = animationFrame(r, obj, done, cc3TiberiumRenderOn() ? subFrameAlpha : 0.0f);
	}
	RA3DrawStats::lap(RA3DrawStats::POSE_ANIMSTEP, statsAnimStep);
	RA3DrawStats::Mark statsRecoil = RA3DrawStats::start();
	RA3DrawStats::Mark statsRecoilFlag = RA3DrawStats::start();
	// Check weapon shots for per-barrel recoil & WeaponMuzzleFlash (0x0090B7C0)
	// (the env test is cached: getenv costs microseconds, and this runs for every posed model every frame)
	static const bool recoilTreadFxOld = getenv("CSE_RA3_MODEL_RECOIL_TREAD_FX_OLD") != nullptr && getenv("CSE_RA3_MODEL_RECOIL_TREAD_FX_OLD")[0] == '1';
	const bool modelRecoilFix = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !recoilTreadFxOld;
	RA3DrawStats::lap(RA3DrawStats::POSE_RECOIL_FLAG, statsRecoilFlag);
	RA3DrawStats::Mark statsRecoilLoop = RA3DrawStats::start();
	if (obj && !r.recoils.empty() && TheGameLogic)
	{
		const UnsignedInt nowF = TheGameLogic->getFrame();
		const Int maxWs = modelRecoilFix ? (Int)RA3_WEAPONSLOT_COUNT : (Int)RA3ModelDrawModuleData::MAX_WEAPON_SLOTS;
		for (Int ws = 0; ws < maxWs; ++ws)
		{
			const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)ws);
			const UnsignedInt shot = w ? w->getLastShotFrame() : 0u;
			if (shot != 0 && shot != r.lastWeaponShotFrame[ws] && nowF - shot <= 2)
			{
				Int slotId = 1, ordering = 0;
				ra3Weapon((WeaponSlotType)ws, slotId, ordering);
				const Int barrel = draw ? RA3DrawableExtension::lastFiredBarrel(draw, (WeaponSlotType)ws) : 0;
				for (Runtime::RecoilSlot &rc : r.recoils)
					if (rc.slotId == slotId && rc.ordering == ordering && (rc.barrel == barrel || rc.barrel < 0 || barrel < 0) &&
					    (rc.state == 0 || !weaponFireDrawOn()))	// (8F7C50: not while it still recoils)
					{
						rc.state = 1;
						rc.vel = r.states ? r.states->recoilInitSpeed : 2.0f;
						if (!rc.muzzleSubObj.empty())
							r.hiddenDirty = true;
					}
			}
			r.lastWeaponShotFrame[ws] = shot;
		}
	}
	if (!r.recoils.empty() && rawDt > 0.0f && r.states)
	{
		const float step30 = std::min(4.0f, rawDt * 30.0f);
		for (Runtime::RecoilSlot &rc : r.recoils)
		{
			if (rc.state == 1)
			{
				rc.dist += rc.vel * step30;
				rc.vel *= powf(std::max(0.0f, r.states->recoilDamping), step30);
				if (rc.dist >= r.states->recoilMaxDist)
				{
					rc.dist = r.states->recoilMaxDist;
					rc.state = 2;
					if (!rc.muzzleSubObj.empty())
						r.hiddenDirty = true;
				}
				else if (modelRecoilFix ? (fabsf(rc.vel) < 0.01f) : (rc.vel <= r.states->recoilSettle))
				{
					rc.state = 2;
					if (!rc.muzzleSubObj.empty())
						r.hiddenDirty = true;
				}
			}
			else if (rc.state == 2)
			{
				rc.dist -= r.states->recoilSettle * step30;
				if (rc.dist <= 0.0f)
				{
					rc.dist = 0.0f;
					rc.vel = 0.0f;
					rc.state = 0;
				}
			}
		}
	}
	RA3DrawStats::lap(RA3DrawStats::POSE_RECOIL_LOOP, statsRecoilLoop);
	RA3DrawStats::lap(RA3DrawStats::POSE_RECOIL, statsRecoil);
	RA3DrawStats::Mark statsSoundFx = RA3DrawStats::start();
	if (r.hiddenDirty)
		updateHidden(r);
	// (R5.12) its animation sounds
	playAnimationSounds(r, draw, as && r.anim >= 0 ? as->anims[r.anim].anim : nullptr, frame);
	// (2026-10-30) its FX events (ModelConditionState + AnimationState)
	playFXEvents(r, draw, currentModelState(r), as, as && r.anim >= 0 ? as->anims[r.anim].anim : nullptr, frame);
	// (2026-10-29) its scripts' sounds (CurDrawablePlaySound)
	if (!r.scriptSounds.empty())
	{
		if (TheAudio && draw)
			for (const std::string &snd : r.scriptSounds)
			{
				AudioEventRTS sound(snd.c_str());
				sound.setDrawableID(draw->getID());
				TheAudio->addAudioEvent(&sound);
			}
		r.scriptSounds.clear();
	}
	RA3DrawStats::lap(RA3DrawStats::POSE_SOUNDFX, statsSoundFx);
	RA3DrawStats::lap(RA3DrawStats::POSE_ANIM, statsMark);
	// object transform -> rotation + translation (scale is ignored)
	const Matrix3D &t = m_transform;
	float rows[3][3];
	for (int i = 0; i < 3; ++i)
	{
		float len = 0;
		for (int k = 0; k < 3; ++k)
		{
			rows[i][k] = t[k][i];
			len += rows[i][k] * rows[i][k];
		}
		len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
		for (int k = 0; k < 3; ++k)
			rows[i][k] *= len;
	}
	Xform world;
	quatFromRows(rows, world.q);
	world.t[0] = t[0][3];
	world.t[1] = t[1][3];
	world.t[2] = t[2][3];
	// 0x0090F820 lines 2439-2452: NoRotate & UseFiringArcRotation
	if (r.states && (r.states->noRotate || r.states->useFiringArcRotation))
	{
		if (r.states->useFiringArcRotation && obj)
			qaxis(0, 0, 1, obj->getOrientation(), world.q);
		else
		{
			world.q[0] = world.q[1] = world.q[2] = 0.0f;
			world.q[3] = 1.0f;
		}
	}
	// 0x008F3850 lines 9219-9235 + 0x006DD920 + 0x007E2E90: ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT (bit 10)
	// interpolates constructionPercent across sub-frames via *(float *)(TheGameClient + 96) * pctRatePerLogicFrame.
	if (as && ((as->flags >> FLAG_ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT) & 1u) != 0 && obj &&
	    obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
	{
		Real pct = unpackSmoothAnimOn()
			? (Real)smoothConstructionPercentOf(obj, r.animPaused ? 0.0f : subFrameAlpha)
			: obj->getConstructionPercent();
		pct = pct < 0.0f ? 0.0f : pct > 100.0f ? 100.0f : pct;
		const float topZ = r.model ? std::max(0.0f, r.model->center[2] + r.model->extent[2])
		                           : (float)obj->getGeometryInfo().getMaxHeightAbovePosition();
		if (topZ > 0.0f)
			world.t[2] += ((float)pct * 0.01f - 1.0f) * topZ;
	}
	// (R10.10) a module drawn at a bone of another (AttachToBoneInAnotherModule: the tech buildings' flag on its pole)
	if (!r.states->attachBone.empty() && draw)
		for (const DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		{
			const WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface();
			const RA3ModelDraw *other = wi ? static_cast<const RA3ModelDraw *>(wi) : nullptr;
			Matrix3D bone;
			if (!other || other == this || !other->namedBone(r.states->attachBone.c_str(), bone))
				continue;
			float b[3][3];
			for (int i = 0; i < 3; ++i)
			{
				float len = 0;
				for (int k = 0; k < 3; ++k)
				{
					b[i][k] = bone[k][i];
					len += b[i][k] * b[i][k];
				}
				len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
				for (int k = 0; k < 3; ++k)
					b[i][k] *= len;
			}
			quatFromRows(b, world.q);
			world.t[0] = bone[0][3];
			world.t[1] = bone[1][3];
			world.t[2] = bone[2][3];
			break;
		}
	// (R10.10) the street segments lie on the ground: their meshes are a little below their place (0.3), the ground
	// over them where it is not quite flat; lifted (CSE_RA3_GROUND_LIFT, default 1)
	if (r.terrainLike)
	{
		static const float lift = getenv("CSE_RA3_GROUND_LIFT") ? (float)atof(getenv("CSE_RA3_GROUND_LIFT")) : 1.0f;
		world.t[2] += lift;
	}

	// W3DSpotlightDraw (0x008F8500, 0x008F81D0): client-only target search & beam sweep
	if (r.states && r.states->isSpotlight)
	{
		const bool canShine = obj && !obj->isEffectivelyDead() && (!draw || RA3DrawableExtension::mayAnimate(draw, true));
		if (!canShine)
		{
			r.spotlightActive = false;
			r.spotlightTarget = INVALID_ID;
		}
		else
		{
			r.spotlightRefreshLeft -= rawDt;
			if (r.spotlightRefreshLeft <= 0.0f)
			{
				r.spotlightRefreshLeft = r.states->spotlightRefreshSec;
				r.spotlightFromYaw = r.spotlightYaw;
				r.spotlightFromPitch = r.spotlightPitch;
				r.spotlightSweepElapsed = 0.0f;
				r.spotlightTarget = INVALID_ID;
				if (const AIUpdateInterface *ai = obj->getAI())
					if (const Object *vic = ai->getCurrentVictim())
						r.spotlightTarget = vic->getID();
				if (r.spotlightTarget == INVALID_ID && TheGameClient && obj->getTeam())
				{
					const Coord3D *myPos = obj->getPosition();
					const Real range = std::max(150.0f, (float)obj->getVisionRange());
					const float rSq = range * range;
					std::vector<ObjectID> candidates;
					for (Drawable *cd = TheGameClient->firstDrawable(); cd; cd = cd->getNextDrawable())
					{
						const Object *co = cd->getObject();
						if (!co || co == obj || co->isEffectivelyDead() || !co->getTeam())
							continue;
						if (obj->getRelationship(co) != ENEMIES)
							continue;
						const Coord3D *cp = co->getPosition();
						const float dx = cp->x - myPos->x, dy = cp->y - myPos->y;
						if (dx * dx + dy * dy <= rSq)
							candidates.push_back(co->getID());
					}
					if (!candidates.empty())
						r.spotlightTarget = candidates[(size_t)(r.rand01() * candidates.size()) % candidates.size()];
				}
				const bool kwAlwaysOn = r.states->spotlightAlwaysOn && CC3KWBodyFilterExtensions::prodDrawExtGateOn();
				r.spotlightActive = (r.spotlightTarget != INVALID_ID) || kwAlwaysOn;
			}
			if (r.spotlightActive && TheGameLogic)
			{
				const Object *tgt = r.spotlightTarget != INVALID_ID ? TheGameLogic->findObjectByID(r.spotlightTarget) : nullptr;
				if (!tgt || tgt->isEffectivelyDead())
				{
					if (!(r.states->spotlightAlwaysOn && CC3KWBodyFilterExtensions::prodDrawExtGateOn()))
						r.spotlightActive = false;
					r.spotlightTarget = INVALID_ID;
				}
				else
				{
					r.spotlightSweepElapsed = std::min(r.states->spotlightSweepSec, r.spotlightSweepElapsed + rawDt);
					const float u = std::min(1.0f, r.spotlightSweepElapsed / std::max(0.05f, r.states->spotlightSweepSec));
					const Coord3D *tp = tgt->getPosition();
					const float dx = tp->x - world.t[0], dy = tp->y - world.t[1], dz = tp->z - world.t[2];
					float goalYaw = atan2f(dy, dx) - obj->getOrientation();
					while (goalYaw > 3.14159265f) goalYaw -= 6.28318530f;
					while (goalYaw < -3.14159265f) goalYaw += 6.28318530f;
					const float dxy = sqrtf(dx * dx + dy * dy);
					const float goalPitch = atan2f(-dz, std::max(1.0f, dxy));
					float dYaw = goalYaw - r.spotlightFromYaw;
					while (dYaw > 3.14159265f) dYaw -= 6.28318530f;
					while (dYaw < -3.14159265f) dYaw += 6.28318530f;
					r.spotlightYaw = r.spotlightFromYaw + dYaw * u;
					r.spotlightPitch = r.spotlightFromPitch + (goalPitch - r.spotlightFromPitch) * u;
					float qy[4], qp[4], qyp[4], qw[4];
					qaxis(0, 0, 1, r.spotlightYaw, qy);
					qaxis(0, 1, 0, r.spotlightPitch, qp);
					qmul(qy, qp, qyp);
					qmul(world.q, qyp, qw);
					memcpy(world.q, qw, sizeof(world.q));
				}
			}
		}
	}

	// (2026-10-28) its state particle systems stop emitting while it is hidden or in the fog (a snapshot of it there)
	const bool moduleHidden = r.scriptHidden || (r.states && !drawStatusAllows(r.states->statusRule, obj)) ||
	                          (r.states && r.states->isSpotlight && !r.spotlightActive);
	const bool particlesHidden = m_obscured || moduleHidden || !draw || draw->isDrawableEffectivelyHidden();
	if (!r.model)
	{
		// nothing drawn in this state; its particles come from the object's origin
		RA3DrawStats::lap(RA3DrawStats::POSE_PREP, statsMark);
		r.pivots.assign(1, world);
		updateParticles(r, draw, world, particlesHidden);
		return;
	}
	const Sage::W3DAnimationData *anim = as && r.anim >= 0 ? as->anims[r.anim].anim : nullptr;
	if (anim && !RA3Render::canPlay(*r.model, anim))
		anim = nullptr;     // made for another skeleton (1.1.6: one whose pivots the model has by name is played)

	// turret, recoil, truck wheels, tank articulation
	enum { MAX_CONTROLS = 64 };
	BoneControl controls[MAX_CONTROLS];
	unsigned controlCount = 0;
	const float yawAxisY = (r.states && r.states->useYAxisForTurretRotation) ? 1.0f : 0.0f;
	const float yawAxisZ = (r.states && r.states->useYAxisForTurretRotation) ? 0.0f : 1.0f;
	// (a head of the Mecha King's: the one turret of a model of its own)
	const bool ownHead = obj && obj->getAI() && r.turretPivots.size() == 1 && RA3AIUpdateInterface::fromAI(obj->getAI()) != nullptr &&
		RA3AIUpdateInterface::fromAI(obj->getAI())->ra3TurretOnTurret(r.turretPivots[0].id);
	if (obj && obj->getAI() && RA3AIUpdateInterface::rauMultiTurretOn(obj) && (r.turretPivots.size() >= 2 || ownHead))
	{
		for (const Runtime::TurretBonePair &bp : r.turretPivots)
		{
			Real angle = 0, pitch = 0;
			if (!RA3AIUpdateInterface::fromAI(obj->getAI())->ra3GetTurretRotAndPitchBySlotId(bp.id, &angle, &pitch))
				continue;
			angle += RA3AIUpdateInterface::fromAI(obj->getAI())->ra3TurretJiggle(bp.id);
			if (bp.yawPivot >= 0 && controlCount < MAX_CONTROLS - 1)
			{
				controls[controlCount].pivot = bp.yawPivot;
				qaxis(0, yawAxisY, yawAxisZ, angle - bp.artYaw, controls[controlCount].q);
				++controlCount;
			}
			if (bp.pitchPivot >= 0 && controlCount < MAX_CONTROLS - 1)
			{
				controls[controlCount].pivot = bp.pitchPivot;
				qaxis(0, 1, 0, -(pitch - bp.artPitch), controls[controlCount].q);
				++controlCount;
			}
		}
	}
	else if (obj && obj->getAI() && (r.turretPivot >= 0 || r.pitchPivot >= 0))
	{
		Real angle = 0, pitch = 0;
		if (obj->getAI()->getTurretRotAndPitch(TURRET_MAIN, &angle, &pitch))
		{
			if (const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(obj->getAI()))
				angle += ra3Ai->ra3TurretJiggle(0);
			if (r.turretPivot >= 0 && controlCount < MAX_CONTROLS - 1)
			{
				controls[controlCount].pivot = r.turretPivot;
				qaxis(0, yawAxisY, yawAxisZ, angle, controls[controlCount].q);
				++controlCount;
			}
			if (r.pitchPivot >= 0 && controlCount < MAX_CONTROLS - 1)
			{
				controls[controlCount].pivot = r.pitchPivot;
				qaxis(0, 1, 0, -pitch, controls[controlCount].q);
				++controlCount;
			}
		}
	}

	// (the miner module) a dock's turntable (QueueDockBehavior TurnTableBoneName: an ore mine's, a refinery's), turned by
	// the logic with the miner on it (DockUpdate); at the drawn time, between the last two logic frames
	if (obj && !r.dockAsked)
	{
		r.dockAsked = true;
		r.dock = RA3QueueDockBehavior::of(obj);
	}
	if (r.dock)
	{
		AsciiString bone;
		Real angle = 0;
		const Real at = (Real)TheGameLogic->getFrame() - 1.0f + std::min(1.0f, TheFramePacer->getLogicFramePhase());
		if (r.dock->getTurnTable(bone, at, angle))
		{
			if (r.tableModel != r.model)
			{
				r.tableModel = r.model;
				r.tablePivot = r.model->pivotIndex(bone.str());
			}
			if (r.tablePivot > 0 && controlCount < MAX_CONTROLS)
			{
				controls[controlCount].pivot = r.tablePivot;
				qaxis(0, 0, 1, angle, controls[controlCount].q);
				++controlCount;
			}
		}
	}

	// Retail 1.12 TechUpgradeReceiver::update (0x00741BA0): rotate RadarDrawModule's FXLineBoneName toward active tech source
	if (obj && r.states && !r.states->moduleTag.empty() && controlCount < MAX_CONTROLS)
	{
		AsciiString radarBone;
		Real radarAngle = 0.0f;
		if (RA3TechUpgradeReceiver::stepRadarForDrawModule(obj, r.states->moduleTag.c_str(), radarBone, radarAngle))
		{
			const int rpiv = r.model->pivotIndex(radarBone.str());
			if (rpiv > 0)
			{
				controls[controlCount].pivot = rpiv;
				qaxis(0, 0, 1, radarAngle, controls[controlCount].q);
				++controlCount;
			}
		}
	}

	// 0x0090B7C0: WeaponRecoilBone local -X translation
	for (const Runtime::RecoilSlot &rc : r.recoils)
		if (rc.dist > 1e-4f && !rc.recoilBone.empty() && controlCount < MAX_CONTROLS)
		{
			const int rpiv = r.model->pivotIndex(rc.recoilBone);
			if (rpiv > 0)
			{
				controls[controlCount].pivot = rpiv;
				controls[controlCount].t[0] = -rc.dist;
				++controlCount;
			}
		}

	// W3DTruckDraw (0x00910230): 16 tire bones (spin + front steering + suspension Z) + CabBone / TrailerBone
	if (r.states && r.states->isTruck && obj)
	{
		const TWheelInfo *wi = draw ? draw->getWheelInfo() : nullptr;
		float speedPerSec = (float)queryObjectSpeedPerFrame(obj, draw) * (float)LOGICFRAMES_PER_SECOND;
		float psAdd = (draw && draw->getModelConditionFlags().test(MODELCONDITION_MOVING) && wi && fabsf(wi->m_wheelAngle) > 0.2f)
		            ? r.states->powerslideRotAdd : 0.0f;
		if (queryObjectMovingBackwards(obj))
		{
			speedPerSec = -speedPerSec;
			psAdd = -psAdd;
		}
		const float frontRotMult = (modelRecoilFix && r.states->tireRotMultFront == 1.0f)
			? r.states->tireRotMult
			: r.states->tireRotMultFront;
		if (rawDt > 0.0f)
		{
			if (modelRecoilFix && frontRotMult == 0.0f)
				r.frontWheelRot = 0.0f;
			else
				r.frontWheelRot += frontRotMult * speedPerSec * rawDt;
			if (modelRecoilFix && r.states->tireRotMult == 0.0f)
				r.rearWheelRot = 0.0f;
			else
				r.rearWheelRot += r.states->tireRotMult * (speedPerSec + psAdd) * rawDt;
			while (r.frontWheelRot > 3.14159265f) r.frontWheelRot -= 6.28318530f;
			while (r.frontWheelRot < -3.14159265f) r.frontWheelRot += 6.28318530f;
			while (r.rearWheelRot > 3.14159265f) r.rearWheelRot -= 6.28318530f;
			while (r.rearWheelRot < -3.14159265f) r.rearWheelRot += 6.28318530f;
		}
		const float steer = wi ? (float)wi->m_wheelAngle : 0.0f;
		if (!r.states->cabBone.empty())
		{
			const int cp = r.model->pivotIndex(r.states->cabBone);
			if (cp > 0 && controlCount < MAX_CONTROLS)
			{
				const float wantCab = steer * r.states->cabRotMult;
				r.cabRot += (wantCab - r.cabRot) * std::min(1.0f, r.states->rotDamping);
				controls[controlCount].pivot = cp;
				qaxis(0, 0, 1, r.cabRot, controls[controlCount].q);
				++controlCount;
			}
		}
		if (!r.states->trailerBone.empty())
		{
			const int tp = r.model->pivotIndex(r.states->trailerBone);
			if (tp > 0 && controlCount < MAX_CONTROLS)
			{
				const float wantTr = -steer * r.states->trailerRotMult;
				r.trailerRot += (wantTr - r.trailerRot) * std::min(1.0f, r.states->rotDamping);
				controls[controlCount].pivot = tp;
				qaxis(0, 0, 1, r.trailerRot, controls[controlCount].q);
				++controlCount;
			}
		}
		for (int ti = 0; ti < 16 && controlCount < MAX_CONTROLS; ++ti)
		{
			if (r.states->tireBones[ti].empty())
				continue;
			const int piv = r.model->pivotIndex(r.states->tireBones[ti]);
			if (piv <= 0)
				continue;
			const bool front = ti < 6;
			const bool left = (ti & 1) == 0;
			controls[controlCount].pivot = piv;
			if (wi)
				controls[controlCount].t[2] = front ? (left ? wi->m_frontLeftHeightOffset : wi->m_frontRightHeightOffset)
				                                    : (left ? wi->m_rearLeftHeightOffset : wi->m_rearRightHeightOffset);
			const bool canSteer = !modelRecoilFix || r.states->tireRotMult != 0.0f || frontRotMult != 0.0f;
			if (front && canSteer && fabsf(steer) > 1e-5f)
			{
				float qz[4], qy[4];
				qaxis(0, 0, 1, steer, qz);
				qaxis(0, 1, 0, r.frontWheelRot, qy);
				qmul(qz, qy, controls[controlCount].q);
			}
			else
			{
				qaxis(0, 1, 0, front ? r.frontWheelRot : r.rearWheelRot, controls[controlCount].q);
			}
			++controlCount;
		}
	}

	const ExtraDrawConfig *extraCfg = getExtraDrawConfig();
	// W3DTankDraw (0x00903A00, 0x008F8860): ArticulationBone terrain-normal pitch alignment
	const size_t articCount = r.states && !r.states->articulationBones.empty()
		? r.states->articulationBones.size()
		: (extraCfg ? extraCfg->extraArticulationBones.size() : 0u);
	if (r.states && r.states->isTank && articCount > 0 && TheTerrainLogic)
	{
		const RestPose *rp = currentModelState(r) ? restPose(currentModelState(r)->container) : nullptr;
		if (r.articulations.size() != articCount)
			r.articulations.resize(articCount);
		for (size_t ai = 0; ai < articCount && controlCount < MAX_CONTROLS; ++ai)
		{
			const std::string &boneName = !r.states->articulationBones.empty()
				? r.states->articulationBones[ai].bone
				: extraCfg->extraArticulationBones[ai].first;
			const std::string &helperName = !r.states->articulationBones.empty()
				? r.states->articulationBones[ai].helperBone
				: extraCfg->extraArticulationBones[ai].second;
			const int bp = r.model->pivotIndex(boneName);
			const int hp = rp ? rp->find(helperName) : -1;
			if (bp <= 0 || hp < 0)
				continue;
			float hw[3];
			qrot(world.q, rp->pivots[hp].t, hw);
			hw[0] += world.t[0];
			hw[1] += world.t[1];
			Coord3D nrm = {0, 0, 1};
			TheTerrainLogic->getGroundHeight(hw[0], hw[1], &nrm);
			// Project world terrain normal into object local X-Z plane (0x008F8860 lines 12811-12855, max 30 deg = sin 0.5)
			float invW[4] = {-world.q[0], -world.q[1], -world.q[2], world.q[3]};
			const float wn[3] = {nrm.x, nrm.y, nrm.z};
			float ln[3];
			qrot(invW, wn, ln);
			float targetQ[4] = {0, 0, 0, 1};
			if (ln[2] >= 0.1f)
			{
				const float xzLen = sqrtf(ln[0] * ln[0] + ln[2] * ln[2]);
				if (xzLen > 1e-4f)
				{
					float sx = ln[0] / xzLen;
					if (sx > 0.5f) sx = 0.5f;
					if (sx < -0.5f) sx = -0.5f;
					qaxis(0, 1, 0, -asinf(sx), targetQ);
				}
			}
			// Smooth slerp/nlerp toward targetQ (0x008F8860 Flt_Op)
			float &q0 = r.articulations[ai].q[0], &q1 = r.articulations[ai].q[1], &q2 = r.articulations[ai].q[2], &q3 = r.articulations[ai].q[3];
			const float alpha = std::min(1.0f, std::max(0.15f, rawDt * 10.0f));
			const float sgn = (q0 * targetQ[0] + q1 * targetQ[1] + q2 * targetQ[2] + q3 * targetQ[3]) < 0.0f ? -1.0f : 1.0f;
			q0 += (targetQ[0] * sgn - q0) * alpha;
			q1 += (targetQ[1] * sgn - q1) * alpha;
			q2 += (targetQ[2] * sgn - q2) * alpha;
			q3 += (targetQ[3] * sgn - q3) * alpha;
			const float qn = sqrtf(q0 * q0 + q1 * q1 + q2 * q2 + q3 * q3);
			if (qn > 1e-5f) { q0 /= qn; q1 /= qn; q2 /= qn; q3 /= qn; }
			controls[controlCount].pivot = bp;
			memcpy(controls[controlCount].q, r.articulations[ai].q, sizeof(controls[controlCount].q));
			++controlCount;
		}
	}

	const ModelConditionFlags &cond = draw->getModelConditionFlags();
	RA3DrawStats::lap(RA3DrawStats::POSE_PREP, statsMark);
	pose(*r.model, world, anim, frame, controls, controlCount, r.pivots);
	RA3DrawStats::lap(RA3DrawStats::POSE_COMPUTE, statsMark);
	const size_t treadCount = r.states && !r.states->treadScrollMaps.empty()
		? r.states->treadScrollMaps.size()
		: (extraCfg ? extraCfg->treads.size() : 0u);
	// W3DTruckDraw / W3DTankDraw TreadScrollingMap (0x008ED3B0 & 0x008E7B30 -> Objects*Tread vertex shader bone visibility UV offset!)
	if (r.states && treadCount > 0 && obj)
	{
		if (r.treadUVs.size() != treadCount)
			r.treadUVs.assign(treadCount, std::make_pair(0.0f, 0.0f));
		const AIUpdateInterface *ai = obj->getAI();
		const BodyModuleInterface *body = obj->getBodyModule();
		const float curSpd = (float)queryObjectSpeedPerFrame(obj, draw);
		const float maxSpd = (ai && ai->hasCurLocomotor()) ? std::max(0.001f, (float)ai->getCurLocomotorMaxSpeedForCondition(body ? body->getDamageState() : BODY_PRISTINE)) : 1.0f;
		float spdFrac = curSpd / maxSpd;
		float backSign = queryObjectMovingBackwards(obj) ? -1.0f : 1.0f;
		// (8ED3B0) one that is dragged: by which way it goes against the way it faces, not by how fast
		Coord3D drawn;
		const bool dragged = RA3WeaponStatuses::isOn(obj, "IS_BEING_DRAGGED") && RA3ObjectExtension::speedToNext(obj, drawn);
		if (dragged)
		{
			const float length = (float)drawn.length();
			const Coord3D *faces = obj->getUnitDirectionVector2D();
			spdFrac = length > 0.0f ? -(faces->x * drawn.x + faces->y * drawn.y) / length : 0.0f;
			backSign = 1.0f;
		}
		const float hx = cosf(obj->getOrientation()), hy = sinf(obj->getOrientation());
		const float hDot = r.lastHeadingVec[0] * hx + r.lastHeadingVec[1] * hy;
		const float hCross = r.lastHeadingVec[0] * hy - r.lastHeadingVec[1] * hx;
		const bool turning = !dragged && (1.0f - hDot) > 0.0001f;
		r.lastHeadingVec[0] = hx;
		r.lastHeadingVec[1] = hy;
		const float step30 = rawDt * 30.0f;
		const bool useBaseTreads = !r.states->treadScrollMaps.empty();
		for (size_t ti = 0; ti < treadCount; ++ti)
		{
			const std::string &leftTrack = useBaseTreads ? r.states->treadScrollMaps[ti].leftTrack : extraCfg->treads[ti].leftTrack;
			const std::string &rightTrack = useBaseTreads ? r.states->treadScrollMaps[ti].rightTrack : extraCfg->treads[ti].rightTrack;
			const float speedMultTread = useBaseTreads ? r.states->treadScrollMaps[ti].speedMult : extraCfg->treads[ti].speedMult;
			const float pivotSpeedFrac = useBaseTreads ? r.states->treadScrollMaps[ti].pivotSpeedFrac : extraCfg->treads[ti].pivotSpeedFrac;
			const float driveSpeedFrac = useBaseTreads ? r.states->treadScrollMaps[ti].driveSpeedFrac : extraCfg->treads[ti].driveSpeedFrac;
			float &lu = r.treadUVs[ti].first, &ru = r.treadUVs[ti].second;
			if (step30 > 0.0f)
			{
				if (turning && spdFrac < pivotSpeedFrac)
				{
					const float d = speedMultTread * (hCross >= 0.0f ? 0.75f : -0.75f) * step30;
					lu = lu + d - floorf(lu + d);
					ru = ru - d - floorf(ru - d);
				}
				else if ((dragged ? fabsf(spdFrac) : spdFrac) >= driveSpeedFrac)
				{
					const float d = speedMultTread * backSign * spdFrac * step30;
					lu = lu + d - floorf(lu + d);
					ru = ru + d - floorf(ru + d);
				}
			}
			const int lp = !leftTrack.empty() ? r.model->pivotIndex(leftTrack) : -1;
			const int rpiv = !rightTrack.empty() ? r.model->pivotIndex(rightTrack) : -1;
			if (lp >= 0 && (size_t)lp < r.pivots.size())
				r.pivots[lp].visibility = lu;
			if (rpiv >= 0 && (size_t)rpiv < r.pivots.size())
				r.pivots[rpiv].visibility = ru;
		}
	}
	leaveTrackMarks(this, r, draw, obj, world);
	// W3DTruckDraw / W3DTankDraw TreadTerrainParticles
	if (r.states && obj && !r.states->terrainParticles.empty())
		raiseTrackDust(r, draw, obj, world, particlesHidden);
	if (extraCfg && obj && (extraCfg->leftDebrisSys != nullptr || extraCfg->rightDebrisSys != nullptr))
	{
		const bool moves = !particlesHidden && (float)queryObjectSpeedPerFrame(obj, draw) * (float)LOGICFRAMES_PER_SECOND > 0.1f;
		const RA3Particles::Template *wantL = moves ? extraCfg->leftDebrisSys : nullptr, *wantR = moves ? extraCfg->rightDebrisSys : nullptr;
		auto syncTrackSys = [&](RA3Particles::SystemId &sid, const RA3Particles::Template *&curT, const RA3Particles::Template *wantT, const std::string &boneName)
		{
			if (wantT != curT || (sid && !RA3Particles::alive(sid)))
			{
				if (sid) RA3Particles::stop(sid);
				sid = 0;
				curT = wantT;
				if (wantT)
				{
					const int bp = !boneName.empty() ? r.model->pivotIndex(boneName) : -1;
					const Xform at = (bp >= 0 && (size_t)bp < r.pivots.size()) ? r.pivots[bp] : world;
					sid = RA3Particles::create(wantT, at);
				}
			}
			else if (sid)
			{
				const int bp = !boneName.empty() ? r.model->pivotIndex(boneName) : -1;
				const Xform at = (bp >= 0 && (size_t)bp < r.pivots.size()) ? r.pivots[bp] : world;
				RA3Particles::move(sid, at);
			}
		};
		const std::string &lBone = !r.states->trackMarksLeftBone.empty() ? r.states->trackMarksLeftBone
		                         : (r.states->isTruck && !r.states->tireBones[6].empty()) ? r.states->tireBones[6]
		                         : (!r.states->treadScrollMaps.empty() ? r.states->treadScrollMaps[0].leftTrack
		                         : (extraCfg && !extraCfg->treads.empty() ? extraCfg->treads[0].leftTrack : std::string()));
		const std::string &rBone = !r.states->trackMarksRightBone.empty() ? r.states->trackMarksRightBone
		                         : (r.states->isTruck && !r.states->tireBones[7].empty()) ? r.states->tireBones[7]
		                         : (!r.states->treadScrollMaps.empty() ? r.states->treadScrollMaps[0].rightTrack
		                         : (extraCfg && !extraCfg->treads.empty() ? extraCfg->treads[0].rightTrack : std::string()));
		syncTrackSys(r.terrainLeftSys, r.terrainLeftTmpl, wantL, lBone);
		syncTrackSys(r.terrainRightSys, r.terrainRightTmpl, wantR, rBone);
	}
	// (V4, step 2) a new animation blends in from the pose before it: each pivot's rotation and place between the two by
	// the share of the blend time gone
	if (r.blendLeft > 0 && r.blendFrom.size() == r.pivots.size() && r.blendTotal > 0)
	{
		// (IDA round 8, 8.9.1) in the new animation's frames: its frame rate times its speed
		const float blendRate = anim && anim->frameRate ? (float)anim->frameRate : 30.0f;
		r.blendLeft -= dt * blendRate * (r.speed > 0 ? r.speed : 1.0f);
		const float w = r.blendLeft > 0 ? 1.0f - r.blendLeft / r.blendTotal : 1.0f;
		// (IDA round 8, 8.9.2) from the animation before, going on (CSE_RA3_BLEND_FROZEN=1: from its pose when it changed)
		static const bool frozen = getenv("CSE_RA3_BLEND_FROZEN") && getenv("CSE_RA3_BLEND_FROZEN")[0] == '1';
		bool goingOn = false;
		if (!frozen && w < 1.0f && r.blendAnim && r.blendAnim->frameCount && RA3Render::canPlay(*r.model, r.blendAnim))
		{
			const float n = (float)r.blendAnim->frameCount;
			r.blendAnimFrame += dt * r.blendAnimStep;
			if (r.blendAnimLoop)
				r.blendAnimFrame -= floorf(r.blendAnimFrame / n) * n;
			else
				r.blendAnimFrame = std::min(std::max(r.blendAnimFrame, 0.0f), n - 1.0f);
			pose(*r.model, world, r.blendAnim, r.blendAnimFrame, controls, controlCount, r.blendPose);
			goingOn = r.blendPose.size() == r.pivots.size();
		}
		if (w < 1.0f)
			for (size_t i = 0; i < r.pivots.size(); ++i)
			{
				const RA3Render::Xform from = goingOn ? r.blendPose[i] : RA3Render::compose(world, r.blendFrom[i]);
				RA3Render::Xform &to = r.pivots[i];
				float dot = 0;
				for (int k = 0; k < 4; ++k)
					dot += from.q[k] * to.q[k];
				const float s = dot < 0 ? -1.0f : 1.0f;     // the shorter way
				float len = 0;
				for (int k = 0; k < 4; ++k)
				{
					to.q[k] = from.q[k] * s * (1 - w) + to.q[k] * w;
					len += to.q[k] * to.q[k];
				}
				len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
				for (int k = 0; k < 4; ++k)
					to.q[k] *= len;
				for (int k = 0; k < 3; ++k)
					to.t[k] = from.t[k] * (1 - w) + to.t[k] * w;
				static const bool skin2Old = getenv("CSE_RA3_SKIN2_PARITY_OLD") && getenv("CSE_RA3_SKIN2_PARITY_OLD")[0] == '1';
				if (!skin2Old)
					to.visibility = from.visibility * (1 - w) + to.visibility * w;
			}
	}
	r.poseModel = r.model;
	r.poseWorld = world;
	// (Phase 6, CSE_RA3_DRAW_PARITY_P6_OLD: 703200 / 71BFD0 / 7A0810 / 6E1E80, E1) hide broken BuildingDestructionBehavior piece bones
	if (RA3VisualSettings6::drawParityOn() && !r.destructionBones.empty())
	{
		for (const auto &kv : r.destructionBones)
		{
			if (!kv.second)
			{
				const int piv = r.model->pivotIndex(kv.first);
				if (piv >= 0 && (size_t)piv < r.pivots.size())
					r.pivots[piv].visibility = 0.0f;
			}
		}
	}
	// (8.9.2) what was posed, for a blend from it
	{
		const AnimEntry *pe = as && r.anim >= 0 ? &as->anims[r.anim] : nullptr;
		r.lastPoseAnim = anim;
		r.lastPoseFrame = frame;
		const float rate = anim && anim->frameRate ? (float)anim->frameRate : 30.0f;
		const bool back = pe && (pe->mode == MODE_LOOP_BACKWARDS || pe->mode == MODE_ONCE_BACKWARDS);
		r.lastPoseStep = !pe || pe->mode == MODE_MANUAL ? 0.0f : rate * (r.speed > 0 ? r.speed : 1.0f) * (back ? -1.0f : 1.0f);
		r.lastPoseLoop = pe && (pe->mode == MODE_LOOP || pe->mode == MODE_LOOP_BACKWARDS || pe->mode == MODE_LOOP_PINGPONG);
	}
	// (R10.18) a wreck's pieces flying apart (InitiallyActive="false" waits until object is damaged/dying/rubble: 0x00902DD0)
	if (r.states && r.states->dynamics)
	{
		const bool activateDyn = r.states->dynamicsInitiallyActive || r.dynamicsStarted ||
		                         !obj || obj->isEffectivelyDead() ||
		                         cond.test(MODELCONDITION_DYING) || cond.test(MODELCONDITION_RUBBLE) ||
		                         cond.test(MODELCONDITION_REALLY_DAMAGED);
		if (activateDyn)
		{
			const Vector3 at = m_transform.Get_Translation();
			Coord3D pos;
			pos.set(at.X, at.Y, at.Z);
			runDynamics(r, *r.states, pos, world);
		}
	}
	updateParticles(r, draw, world, particlesHidden);
	// (R7.8: a drawable of no object, what is being placed, in the local player's colour)
	const Player *local = obj || !ThePlayerList ? nullptr : ThePlayerList->getLocalPlayer();
	r.rgb = obj ? ((unsigned)obj->getIndicatorColor() & 0xFFFFFF)
	            : local ? ((unsigned)local->getPlayerColor() & 0xFFFFFF) : 0x2060FF;
	// (+196, 493A50, E2; the schema's default: false) a draw without OkToChangeModelColor keeps its texture's own colours: the wrecks and what is
	// left of them. CSE_RA3_MODEL_COLOR_OLD=1: in its owner's colour, as before
	static const bool s_colorsAll = getenv("CSE_RA3_MODEL_COLOR_OLD") && getenv("CSE_RA3_MODEL_COLOR_OLD")[0] == '1';
	if ((obj && !RA3Scripts::showsHouseColor(obj)) || (!s_colorsAll && !Sage::tiberiumGame() && r.states && !r.states->okToChangeModelColor))
		r.rgb |= RA3Render::NO_TEAM_COLOR;
	const Bool firing = cond.test(MODELCONDITION_FIRING_A) || cond.test(MODELCONDITION_FIRING_B) ||
	                    cond.test(MODELCONDITION_FIRING_C);
	// CSE_RA3_FLASHES=0 hides the muzzle flash meshes (to check what is drawn while firing)
	static const bool flashes = !getenv("CSE_RA3_FLASHES") || getenv("CSE_RA3_FLASHES")[0] != '0';
	r.flashes = flashes && firing != FALSE;
	// (R10.18) shrunk: drawn smaller about where it stands, a fifth of the way there a frame (it shrinks and grows back)
	{
		const float want = drawnScaleOf(obj);
		r.shrunkTo += (want - r.shrunkTo) * 0.2f;
		if (fabsf(r.shrunkTo - want) < 0.01f)
			r.shrunkTo = want;
		r.scale = r.shrunkTo;
		if (draw && RA3DrawableExtension::drawsAtItsScale())
		{
			if (want != 1.0f && draw->getInstanceScale() != 1.0f)		// (4ECC60, 4E5C10) it takes the place of the map's
				getDrawable()->setInstanceScale(1.0f);
			r.scale *= draw->getInstanceScale();
		}
		const Vector3 at = m_transform.Get_Translation();
		r.scaleOrigin[0] = at.X;
		r.scaleOrigin[1] = at.Y;
		r.scaleOrigin[2] = at.Z;
	}
	moveBoneArcs(r, draw, world);
	// (R10.18, the user's issue 24) the Athena's shield up: its dome (what hangs off the shield's bone) drawn the
	// shield's size, growing with it
	r.partScales.clear();
	if (obj && r.model)
	{
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (const RA3ShieldSphereUpdate *shield = dynamic_cast<const RA3ShieldSphereUpdate *>(*m))
			{
				const Real size = shield->getDrawnSize();
				const int pivot = size > 0.0f && shield->getShieldBone().isNotEmpty() ? r.model->pivotIndex(shield->getShieldBone().str()) : -1;
				if (pivot >= 0)
				{
					r.partScales.assign(r.model->partCount(), modelRecoilFix ? -1.0f : 1.0f);
					for (size_t i = 0; i < r.partScales.size(); ++i)
						if (r.model->partUnder(i, pivot))
							r.partScales[i] = (float)size;
				}
				break;
			}
		// CustomSageEngine (rules 4, E273 12-18 + Allied Playtest-17 #15, BLACKHOLE_SCALE: 798CE0 / 757010 -> 527650, E1 + E2)
		// scale ScaledBoneName (TORUS01) on ScalableDrawModuleId (ModuleTag_ShieldDraw) by (active ? Radius : 0) / max(1, model->sphereRadius)
		static const bool bhScaleOld = getenv("CSE_RA3_BLACKHOLE_SCALE_OLD") && getenv("CSE_RA3_BLACKHOLE_SCALE_OLD")[0] == '1';
		if (!bhScaleOld && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && r.states && !r.states->moduleTag.empty())
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (const RA3MagneticEffectUpdate *mag = dynamic_cast<const RA3MagneticEffectUpdate *>(*m))
				{
					AsciiString modId, boneName;
					Real amount = 0.0f;
					if (mag->ra3ScaledBone(modId, boneName, amount) && _stricmp(r.states->moduleTag.c_str(), modId.str()) == 0)
					{
						const int pivot = r.model->pivotIndex(boneName.str());
						if (pivot >= 0)
						{
							const float denom = std::max(1.0f, modelRecoilFix ? r.model->sphereRadius : r.model->radius);
							const float s = amount > 0.0f ? (float)(amount / denom) : (modelRecoilFix ? 0.0f : 0.0001f);
							if (r.partScales.empty())
								r.partScales.assign(r.model->partCount(), modelRecoilFix ? -1.0f : 1.0f);
							for (size_t i = 0; i < r.partScales.size(); ++i)
								if (r.model->partUnder(i, pivot))
									r.partScales[i] = s;
						}
					}
					break;
				}
		}
	}

	RA3DrawStats::lap(RA3DrawStats::POSE_POST, statsMark);
}

//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::mayShow(const Drawable *draw, const CameraClass &camera)
{
	if (!draw)
		return FALSE;
	const Matrix3D *m = draw->getTransformMatrix();
	if (!m)
		return TRUE;
	const float scale = std::max(m->Get_X_Vector().Length(), std::max(m->Get_Y_Vector().Length(), m->Get_Z_Vector().Length())) *
		(RA3DrawableExtension::drawsAtItsScale() ? std::max(1.0f, (float)draw->getInstanceScale()) : 1.0f);
	for (const DrawModule *const *dm = draw->getDrawModules(); *dm; ++dm)
	{
		const RA3ModelDraw *md = dynamic_cast<const RA3ModelDraw *>(*dm);
		if (!md)
			return TRUE;
		const Runtime *r = static_cast<const Runtime *>(md->m_runtime);
		if (!r || !r->resolved || !r->model)
			return TRUE;
		Vector3 c;
		Matrix3D::Transform_Vector(*m, Vector3(r->model->center[0], r->model->center[1], r->model->center[2]), &c);
		if (!camera.Cull_Sphere(SphereClass(c, r->model->radius * scale * 1.5f + 10.0f)))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::endFrame()
{
	// (2026-10-28) the state particle systems of the drawables not posed this frame (out of the view, hidden, in the fog)
	// go with their objects, where they were in them at the last pose, or stop emitting while those are hidden
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
	{
		Runtime *r = static_cast<Runtime *>(d->m_runtime);
		if (!r || (r->particles.empty() && r->autoParticles.empty()) || r->poseFrame == s_frame)
			continue;
		const Drawable *draw = d->getDrawable();
		const Matrix3D *m = draw ? draw->getTransformMatrix() : nullptr;
		const bool hidden = d->m_obscured || !m || draw->isDrawableEffectivelyHidden();
		moveParticles(*r, m ? worldOf(*m) : RA3Render::Xform(), hidden);
	}
	++s_frame;
	RA3Render::setSceneLinear(false);
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::beginScene()
{
	RA3Render::setSceneLinear(TheGlobalData && TheGlobalData->m_ra3Only && RA3Render::sceneCanBeLinear());
}

//-------------------------------------------------------------------------------------------------
/** The map's lights and environment textures for the models' shaders (RA3Render::Environment).
	* Red Alert 3 mode only: the lights are the map's object lights (GlobalLighting, linear colours as
	* Red Alert 3's shaders take them); with Zero Hour's lights the effects keep their own defaults. */
static void updateEnvironment()
{
	RA3Render::Environment env = RA3Render::environment();
	const RA3Terrain::MapEnvironment &me = RA3Terrain::mapEnvironment();
	static std::string s_textures = "?";
	static UnsignedInt s_generation = 0;
	SageAssetManager *mapMgr = SageAssetManager::mapManager();
	const UnsignedInt generation = mapMgr ? mapMgr->mapStreamsGeneration() : 0;
	const std::string textures = me.valid ? me.macroTexture + "|" + me.cloudTexture + "|" + me.environmentMap : std::string();
	// (found again once the map's streams have changed: the same map played again has new assets of these names)
	if (textures != s_textures || generation != s_generation)
	{
		s_textures = textures;
		s_generation = generation;
		auto find = [mapMgr](const std::string &name) -> const Sage::Asset *
		{
			if (name.empty())
				return nullptr;
			const Sage::Asset *a = mapMgr ? mapMgr->find("Texture", name.c_str()) : nullptr;
			return a ? a : SageAssetManager::findAny("Texture", name.c_str());
		};
		env.macroTexture = find(me.macroTexture);
		env.cloudTexture = find(me.cloudTexture);
		env.environmentMap = find(me.environmentMap);
		fprintf(stderr, "[ra3draw] environment: macro %s %s, cloud %s %s, cube %s %s\n", me.macroTexture.c_str(),
		        env.macroTexture ? "found" : "-", me.cloudTexture.c_str(), env.cloudTexture ? "found" : "-",
		        me.environmentMap.c_str(), env.environmentMap ? "found" : "-");
		fflush(stderr);
	}
	env.objects.count = env.terrain.count = env.terrainGamma.count = 0;
	if (TheGlobalData && TheGlobalData->m_ra3Only && TheGlobalData->m_timeOfDay >= TIME_OF_DAY_FIRST &&
	    TheGlobalData->m_timeOfDay < TIME_OF_DAY_COUNT)
	{
		W3DWorldExtension::get().buildEnvironmentLights(&env);
		// (R10.2) the lights in the log, once they change
		static float s_seen[2][12] = {};
		const RA3Render::Lights *both[2] = {&env.objects, &env.terrain};
		for (int k = 0; k < 2; ++k)
		{
			const RA3Render::Lights &l = *both[k];
			const float now[12] = {l.ambient[0], l.ambient[1], l.ambient[2], l.color[0][0], l.color[0][1], l.color[0][2],
			                       l.direction[0][0], l.direction[0][1], l.direction[0][2], l.color[1][0], l.color[1][1], l.color[1][2]};
			if (memcmp(now, s_seen[k], sizeof(now)) != 0)
			{
				memcpy(s_seen[k], now, sizeof(now));
				fprintf(stderr, "[ra3draw] %s lights (linear): ambient %.3f %.3f %.3f; sun %.3f %.3f %.3f towards %.2f %.2f %.2f; "
				        "2: %.3f %.3f %.3f; 3: %.3f %.3f %.3f\n", k ? "terrain" : "objects", l.ambient[0], l.ambient[1], l.ambient[2],
				        l.color[0][0], l.color[0][1], l.color[0][2], l.direction[0][0], l.direction[0][1], l.direction[0][2],
				        l.color[1][0], l.color[1][1], l.color[1][2], l.color[2][0], l.color[2][1], l.color[2][2]);
				fflush(stderr);
			}
		}
	}
	RA3Render::setEnvironment(env);
}

//-------------------------------------------------------------------------------------------------
/// the RA3Render view of a camera: its transform, eye, viewport and depth range
static void viewOf(CameraClass *camera, RA3Render::View &view)
{
	Matrix3D v;
	camera->Get_View_Matrix(&v);
	Matrix4x4 p;
	camera->Get_Gfx_Projection_Matrix(&p);
	const Matrix4x4 v4(v);
	const Matrix4x4 vp = p * v4;     // column vectors: clip = P * V * world
	const bool wantCamMatrices = cc3TiberiumRenderOn();
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
		{
			view.viewProj.m[i][j] = vp[j][i];
			if (wantCamMatrices)
			{
				view.viewMat.m[i][j] = v4[j][i];
				view.proj.m[i][j] = p[j][i];
			}
		}
	if (wantCamMatrices)
		view.hasCameraMatrices = true;
	const Vector3 eye = camera->Get_Position();
	view.eye[0] = eye.X;
	view.eye[1] = eye.Y;
	view.eye[2] = eye.Z;
	int width = 0, height = 0, bits = 0;
	bool windowed = true;
	WW3D::Get_Render_Target_Resolution(width, height, bits, windowed);
	Vector2 vmin, vmax;
	camera->Get_Viewport(vmin, vmax);
	view.x = (unsigned)(vmin.X * width);
	view.y = (unsigned)(vmin.Y * height);
	view.width = (unsigned)((vmax.X - vmin.X) * width);
	view.height = (unsigned)((vmax.Y - vmin.Y) * height);
	camera->Get_Zbuffer_Range(view.minZ, view.maxZ);
	// (R10.4) one time for all the passes of a frame: the outlines' marks go over the parts exactly as they were drawn
	static UnsignedInt s_timeFrame = 0;
	static float s_time = 0;
	if (s_timeFrame != s_frame || s_time == 0)
	{
		s_timeFrame = s_frame;
		s_time = RA3Render::effectTime();
	}
	view.time = s_time;
}

void RA3ModelDraw::buildRenderView(CameraClass *camera, void *outView)
{
	if (camera && outView)
		viewOf(camera, *static_cast<RA3Render::View *>(outView));
}

void RA3ModelDraw::forEachVisibleDrawable(void (*fn)(const Drawable *draw, void *userData), void *userData)
{
	if (!fn)
		return;
	const UnsignedInt frame = s_frame;
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
		if (d->m_visibleFrame == frame && !d->m_obscured && d->getDrawable() != nullptr)
			fn(d->getDrawable(), userData);
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::applyPostEffects()
{
	// CSE_RA3_GRADE=0: none (the scene's own gamma curve, to compare)
	static const bool grade = !getenv("CSE_RA3_GRADE") || getenv("CSE_RA3_GRADE")[0] != '0';
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Render::ready())
		return;
	// (R11) the scene in linear colours (beginScene) always has a grade: without the post effects the plain gamma curve
	if (!grade)
	{
		if (RA3Render::sceneLinear())
			RA3Render::setSceneGrade(nullptr, 0.0f, 0.0f, RA3Render::CURVE_GAMMA, 1.0f);
		return;
	}
	const RA3Terrain::MapPostEffects &fx = RA3Terrain::mapPostEffects();
	static std::string s_lookupName = "?";
	static const Sage::Asset *s_lookup = nullptr;
	static UnsignedInt s_lookupGeneration = 0;
	SageAssetManager *mapMgr = SageAssetManager::mapManager();
	const UnsignedInt generation = mapMgr ? mapMgr->mapStreamsGeneration() : 0;
	const std::string name = fx.valid && fx.lookupTable ? fx.lookupTexture : std::string();
	if (name != s_lookupName || generation != s_lookupGeneration)
	{
		s_lookupName = name;
		s_lookupGeneration = generation;
		s_lookup = name.empty() || !mapMgr ? nullptr : mapMgr->find("Texture", name.c_str());
		if (!s_lookup && !name.empty())
			s_lookup = SageAssetManager::findAny("Texture", name.c_str());
		fprintf(stderr, "[ra3draw] post effects: lookup table %s %s at %.2f, bloom %.2f\n", name.empty() ? "-" : name.c_str(),
		        s_lookup ? "found" : "-", fx.lookupBlend, fx.bloom ? fx.bloomIntensity : 0.0f);
		fflush(stderr);
	}
	// CSE_RA3_CURVE=resolve / linear / gamma: from linear colours to the screen's (to compare)
	static const unsigned curve = !getenv("CSE_RA3_CURVE") ? RA3Render::CURVE_RESOLVE
	                            : strcmp(getenv("CSE_RA3_CURVE"), "linear") == 0 ? RA3Render::CURVE_LINEAR
	                            : strcmp(getenv("CSE_RA3_CURVE"), "gamma") == 0 ? RA3Render::CURVE_GAMMA
	                            : RA3Render::CURVE_RESOLVE;
	// CSE_RA3_EXPOSURE=<f>: the linear colours times it first (to compare)
	static const float exposure = getenv("CSE_RA3_EXPOSURE") ? (float)atof(getenv("CSE_RA3_EXPOSURE")) : 1.0f;
	W3DWorldExtension::get().applyPostEffectsGrade(s_lookup, &fx, curve, exposure);
}

// (perf) the camera's view of the scene passes: a ghost's shadow is drawn only where the camera sees, as a live model's
// is (doDrawModule marks the visible frame): the shadow map covers the whole of the camera's ground, so otherwise every
// fogged snapshot anywhere under it draws its shadow unseen (the last opaque pass's view, at most a frame behind)
static RA3Render::View s_cameraView;
static bool s_cameraViewValid = false;

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::renderPass(CameraClass *camera, RenderPass pass)
{
	const UnsignedInt frame = s_frame;
	if (!camera || (!s_first && !RA3GhostSnapshot::anyShown()) || !RA3Render::ready())
		return;
	updateEnvironment();
	RA3Render::View view;
	viewOf(camera, view);
	s_cameraView = view;
	s_cameraViewValid = true;
	// (R10.11) CSE_RA3_VIEWREGION_LOG=1: a model in the view (its bounds at its last place) that the view's region of
	// drawables left out this frame (W3DView::getAxisAlignedViewRegion); each template once, and how many there were
	static const bool logMissed = getenv("CSE_RA3_VIEWREGION_LOG") != nullptr;
	if (logMissed && pass == RENDER_OPAQUE)
	{
		static std::set<std::string> missed;
		static unsigned total = 0;
		for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
		{
			const Runtime *r = static_cast<const Runtime *>(d->m_runtime);
			if (d->m_visibleFrame == frame || d->m_obscured || !r || !r->model || !d->getDrawable())
				continue;
			const Matrix3D &m = d->m_transform;
			const RA3Render::Model *model = r->model;
			Vector3 c;
			Matrix3D::Transform_Vector(m, Vector3(model->center[0], model->center[1], model->center[2]), &c);
			const float scale = std::max(m.Get_X_Vector().Length(), std::max(m.Get_Y_Vector().Length(), m.Get_Z_Vector().Length()));
			if (camera->Cull_Sphere(SphereClass(c, model->radius * scale)))
				continue;
			++total;
			const std::string name = d->getDrawable()->getTemplate()->getName().str();
			if (missed.insert(name).second)
			{
				fprintf(stderr, "[ra3view] missed %s at %.0f %.0f %.0f (radius %.0f; %u so far)\n", name.c_str(), c.X, c.Y, c.Z,
				        model->radius * scale, total);
				fflush(stderr);
			}
		}
		if (frame % 300 == 0)
		{
			fprintf(stderr, "[ra3view] frame %u: %u missed so far\n", frame, total);
			fflush(stderr);
		}
	}
	static int logged = 0;
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
		if (d->m_visibleFrame == frame && !d->m_obscured)
		{
			if (logged < 3)
			{
				++logged;
				fprintf(stderr, "[ra3draw] drawing %s (viewport %u %u %u %u)\n", d->getDrawable()->getTemplate()->getName().str(),
				        view.x, view.y, view.width, view.height);
				fflush(stderr);
			}
			{
				RA3DrawStats::Scope statsModel(pass == RENDER_OPAQUE ? RA3DrawStats::OPAQUE_MODELRENDER : RA3DrawStats::COUNT);
				RA3DrawStats::count(pass == RENDER_OPAQUE ? RA3DrawStats::OPAQUE_MODELRENDER : RA3DrawStats::COUNT);
				d->render(&view, pass);
			}
		}
	// (R11.4) what the player last saw in the fog
	{
		RA3DrawStats::Scope statsGhost(pass == RENDER_OPAQUE ? RA3DrawStats::PASS_GHOST : RA3DrawStats::COUNT);
		RA3GhostSnapshot::renderShown(&view, pass);
	}
}

//-------------------------------------------------------------------------------------------------
/// (R10.4) the outline a drawable has now (RA3Render::OutlineMark), as Red Alert 3's: under the mouse with the cursor
/// for an attack (red; also one after moving, out of reach), under the mouse and one's own to select (white), selected
/// (orange-yellow); none for what is hidden or dead
static unsigned outlineOf(const Drawable *draw)
{
	if (!draw || draw->isDrawableEffectivelyHidden())
		return RA3Render::OUTLINE_NONE;
	const Object *obj = draw->getObject();
	if (obj && obj->isEffectivelyDead())
		return RA3Render::OUTLINE_NONE;
	// (multi-game 1.3.4) a Command & Conquer 3 squad's member: as its squad is (nobody sees the squad itself)
	const Drawable *self = RA3HordeMemberUpdate::standIn(draw);
	if (self != draw)
		obj = self->getObject();
	if (obj)
	{
		if (const unsigned aimHighlight = RA3AimCursor::highlightOutlineFor(obj))
			return aimHighlight;
	}
	if (TheInGameUI && TheMouse && TheInGameUI->getMousedOverDrawableID() == self->getID())
	{
		const Mouse::MouseCursor cursor = TheMouse->getMouseCursor();
		if (cursor == Mouse::ATTACK_OBJECT || cursor == Mouse::FORCE_ATTACK_OBJECT || cursor == Mouse::OUTRANGE)
			return RA3Render::OUTLINE_ATTACK;
		if (!self->isSelected() && obj && RA3Scripts::hasRA3Scripts())
		{
			if (const unsigned scripted = RA3Scripts::scriptOutlineOf(obj))
				return scripted;
		}
		// (E231 12-12, UI-4: the playtest 12-09 issue 3, Q3 E3) one's own and, unless CSE_RA3_OUTLINE_NEUTRAL_OLD=1, a neutral one
		// (civilian and tech buildings, ore nodes) to select: white (RA3UIData::hoverOutlined)
		if (obj && RA3UIData::hoverOutlined(obj))
			return RA3Render::OUTLINE_HOVER;
		// (R10.11) with the cursor for an order on it (an engineer's capture, a garrison, a repair, a dock): white, as the
		// original's (a tech building in the fog under an engineer's capture cursor)
		if (cursor == Mouse::ENTER_FRIENDLY || cursor == Mouse::ENTER_AGGRESSIVELY || cursor == Mouse::CAPTUREBUILDING ||
		    cursor == Mouse::DO_REPAIR || cursor == Mouse::GET_REPAIRED || cursor == Mouse::GET_HEALED ||
		    cursor == Mouse::RESUME_CONSTRUCTION || cursor == Mouse::DOCK || cursor == Mouse::HACK)
			return RA3Render::OUTLINE_HOVER;
	}
	if (self->isSelected())
		return RA3Render::OUTLINE_SELECTED;
	if (obj && RA3Scripts::hasRA3Scripts())
	{
		if (const unsigned scripted = RA3Scripts::scriptOutlineOf(obj))
			return scripted;
	}
	return RA3Render::OUTLINE_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::renderOutlines(CameraClass *camera)
{
	const UnsignedInt frame = s_frame;
	// CSE_RA3_OUTLINES=0: none (to compare)
	static const bool outlines = !getenv("CSE_RA3_OUTLINES") || getenv("CSE_RA3_OUTLINES")[0] != '0';
	if (!outlines || !camera || (!s_first && !RA3GhostSnapshot::anyShown()) || !TheGlobalData || !TheGlobalData->m_ra3Only ||
	    !RA3Render::ready())
		return;
	struct Outlined
	{
		RA3ModelDraw *draw;
		unsigned mark;
	};
	static std::vector<Outlined> outlined;
	outlined.clear();
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
		if (d->m_visibleFrame == frame && !d->m_obscured)
			if (const unsigned mark = outlineOf(d->getDrawable()))
				outlined.push_back({d, mark});
	if (outlined.empty() && !RA3GhostSnapshot::anyShown())
		return;
	RA3Render::View view;
	viewOf(camera, view);
	RA3Render::beginOutlines(view);
	unsigned marked = 0;
	for (const Outlined &o : outlined)
	{
		RA3Render::setOutlineMark(o.mark);
		o.draw->render(&view, RENDER_OUTLINE);
		marked |= o.mark;
	}
	// (R11.4) a building in the fog, selected or under the mouse: what the player last saw of it
	marked |= RA3GhostSnapshot::renderOutlines(&view, outlineOf);
	RA3Render::endOutlines(marked);
}

//-------------------------------------------------------------------------------------------------
/// (R10.12) a vertex of the placement grid: Decal.fx's (position, the texture's place, colour with its opacity)
struct GridVertex
{
	float position[3];
	float uv[2];
	float color[4];
};

/// UIDecalGrid (SettingsCommon.xml): PrimarySettings under the building (LegalColor 0 255 0, InvalidColor 255 0 0),
/// SecondarySettings around it (155 155 155, 155 0 0), each at Opacity 0.5; by RA3PlacementGrid::Kind. Gamma colours: the
/// scene's are linear (raised to 2.2 here, as the lights are)
static const unsigned char GRID_COLORS[4][3] = {{155, 155, 155}, {155, 0, 0}, {0, 255, 0}, {255, 0, 0}};
static const float GRID_OPACITY = 0.5f;

void RA3ModelDraw::renderPlacementGrid(CameraClass *camera)
{
	// CSE_RA3_GRID=0: none (to compare)
	static const bool wanted = !getenv("CSE_RA3_GRID") || getenv("CSE_RA3_GRID")[0] != '0';
	const std::vector<RA3PlacementGrid::Cell> &cells = RA3PlacementGrid::cells();
	if (!wanted || cells.empty() || !camera || !TheGlobalData || !TheGlobalData->m_ra3Only || !TheTerrainLogic ||
	    !RA3Render::ready())
		return;
	// each cell three by three squares (about the ground's own: its heights every 10 units), on the ground or the sea
	// there; the cells along the grid's axes (turned by RA3PlacementGrid::ANGLE)
	const int STEPS = 3;
	static std::vector<GridVertex> vertices;
	static std::vector<uint16_t> indices;
	static unsigned built = ~0u;
	if (built != RA3PlacementGrid::version())
	{
		built = RA3PlacementGrid::version();
		vertices.clear();
		indices.clear();
		const float step = RA3PlacementGrid::CELL / STEPS;
		const float gc = cosf(RA3PlacementGrid::ANGLE), gs = sinf(RA3PlacementGrid::ANGLE);
		const bool useAssetGrid = RA3TacticalUIData::tacticalUIDataOn() && RA3TacticalUIData::decalGrid().valid;
		const RA3TacticalUIData::DecalGridData &dg = RA3TacticalUIData::decalGrid();
		for (const RA3PlacementGrid::Cell &c : cells)
		{
			if (vertices.size() + (STEPS + 1) * (STEPS + 1) > 65535)
				break;
			const uint16_t first = (uint16_t)vertices.size();
			float color[4];
			if (useAssetGrid)
			{
				const uint8_t *rgb = dg.secondary.legalColor;
				float opac = dg.secondary.opacity;
				if (c.kind == 1)
				{
					rgb = dg.secondary.invalidColor;
					opac = dg.secondary.opacity;
				}
				else if (c.kind == 2)
				{
					rgb = dg.primary.legalColor;
					opac = dg.primary.opacity;
				}
				else if (c.kind == 3)
				{
					rgb = dg.primary.invalidColor;
					opac = dg.primary.opacity;
				}
				else if (c.kind == 4)
				{
					rgb = dg.wallColor;
					opac = dg.wallOpacity;
				}
				for (int k = 0; k < 3; ++k)
					color[k] = powf(rgb[k] / 255.0f, 2.2f);
				color[3] = opac;
			}
			else
			{
				for (int k = 0; k < 3; ++k)
					color[k] = powf(GRID_COLORS[c.kind & 3][k] / 255.0f, 2.2f);
				color[3] = GRID_OPACITY;
			}
			// CustomSageEngine (rules 4, Allies Playtest #2, CSE_RA3_BUILD_CLOUD_BOX_ADD_OLD: 0xA89DD0 ShadowType = 3 SHADOW_ADDITIVE_DECAL, E2)
			// pre-multiply RGB by opacity for additive decal blending so grid lines never darken terrain with black fringes
			if (RA3PlacementGrid::buildCloudBoxAddOn())
			{
				for (int k = 0; k < 3; ++k)
					color[k] *= color[3];
			}
			const char *uiInputCamOld = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
			const bool fullCellUv = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!(uiInputCamOld != nullptr && uiInputCamOld[0] == '1');
			const bool halfTileUv = RA3PlacementGrid::footprintExitGridOn() && !fullCellUv;
			const float uBase = halfTileUv && (c.gj & 1) ? 0.5f : 0.0f;
			const float vBase = halfTileUv && (c.gi & 1) ? 0.5f : 0.0f;
			const float uvScale = halfTileUv ? 0.5f : 1.0f;
			for (int j = 0; j <= STEPS; ++j)
				for (int i = 0; i <= STEPS; ++i)
				{
					GridVertex v;
					const float u = c.u + i * step, w = c.v + j * step;
					const Real x = u * gc - w * gs, y = u * gs + w * gc;
					Real z = TheTerrainLogic->getGroundHeight(x, y), seaZ = 0;
					if (TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > z)
						z = seaZ;
					v.position[0] = x;
					v.position[1] = y;
					v.position[2] = z + 0.5f;
					v.uv[0] = uBase + uvScale * ((float)i / STEPS);
					v.uv[1] = vBase + uvScale * ((float)j / STEPS);
					memcpy(v.color, color, sizeof(v.color));
					vertices.push_back(v);
				}
			for (int j = 0; j < STEPS; ++j)
				for (int i = 0; i < STEPS; ++i)
				{
					const uint16_t a = (uint16_t)(first + j * (STEPS + 1) + i), b = (uint16_t)(a + 1);
					const uint16_t d = (uint16_t)(a + STEPS + 1), e = (uint16_t)(d + 1);
					const uint16_t quad[6] = {a, b, e, a, e, d};
					indices.insert(indices.end(), quad, quad + 6);
				}
		}
	}
	if (indices.empty())
		return;
	// (found again once the map's streams have changed)
	static const Sage::Asset *texture = nullptr;
	static UnsignedInt textureGeneration = ~0u;
	SageAssetManager *mapMgr = SageAssetManager::mapManager();
	const UnsignedInt generation = mapMgr ? mapMgr->mapStreamsGeneration() : 0;
	if (generation != textureGeneration)
	{
		textureGeneration = generation;
		const char *texName = "DecalBuildableSegment";
		if (RA3TacticalUIData::tacticalUIDataOn() && RA3TacticalUIData::decalGrid().valid &&
		    !RA3TacticalUIData::decalGrid().primary.validTexture.empty())
		{
			texName = RA3TacticalUIData::decalGrid().primary.validTexture.c_str();
		}
		texture = SageAssetManager::findAny("Texture", texName);
	}
	static bool logged = false;
	if (!logged)
	{
		logged = true;
		fprintf(stderr, "[ra3draw] placement grid: %u cells, texture DecalBuildableSegment %s\n", (unsigned)cells.size(),
		        texture ? "found" : "not found (white)");
		fflush(stderr);
	}
	RA3Render::View view;
	viewOf(camera, view);
	RA3Render::EffectDraw fx;
	if (!fx.begin("Decal", RA3PlacementGrid::buildCloudBoxAddOn() ? "Add" : "Alpha", view))
		return;
	fx.setMatrix("World", RA3Render::Mat::identity(), 3);
	fx.setMatrix("WorldViewProjection", view.viewProj, 4);
	const unsigned long long t = texture ? RA3Render::assetTexture(texture) : 0;
	fx.texture("BaseSampler", t ? t : RA3Render::solidTexture(0xFFFFFFFF));
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT3, offsetof(GridVertex, position)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(GridVertex, uv)},
		{"COLOR0", VK8_ATTR_FLOAT4, offsetof(GridVertex, color)},
	};
	fx.drawClient(ATTRIBUTES, 3, sizeof(GridVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
	              (unsigned)indices.size(), 2);
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 39) CSE_RA3_STATE_DECAL_OLD=1: the states' decals not drawn, as before
static bool stateDecalOn()
{
	static const bool old = getenv("CSE_RA3_STATE_DECAL_OLD") && getenv("CSE_RA3_STATE_DECAL_OLD")[0] == '1';
	return !old;
}

static bool drawSmoothDecalR3On()
{
	static const bool old = getenv("CSE_RA3_DRAW_SMOOTH_DECAL_R3_OLD") != nullptr && getenv("CSE_RA3_DRAW_SMOOTH_DECAL_R3_OLD")[0] == '1';
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !old;
}
/// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 35) CSE_RA3_AIM_CURSOR_WATER_OLD=1: the radius cursor on the ground under
/// the sea, as before
static bool aimCursorWaterOn()
{
	static const bool old = getenv("CSE_RA3_AIM_CURSOR_WATER_OLD") && getenv("CSE_RA3_AIM_CURSOR_WATER_OLD")[0] == '1';
	return !old;
}

void RA3ModelDraw::renderRadiusCursor(CameraClass *camera)
{
	// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 39; the user's Q39 screenshot, E3: a selected Allied war factory shows a
	// big ring with spanners round it in its player's colour; the data, E2: its ModuleTag_RepairDecal's SELECTED state has a
	// ShadowInfo ADDITIVE_DECAL, Decal_Rig_CO, SizeX / SizeY $REPAIR_DRONE_HOME_DECAL_SIZE, UseHouseColor, LocalPlayerOnly) the
	// decals of the models' states now (ModelState::decalType), each a square of SizeX x SizeY at the object (Offset), turned with
	// it, laid on the ground and the sea as the radius cursor is; drawn first in this pass (W3DScene draws it after the grid), for
	// the models posed this frame. Not here: MaxHeight (how high over the object the original's projector starts: ours lies on the
	// ground), OverrideLODVisibility (nothing is left out here), SunAngle and AdditionalTexture (no data has them). CSE_RA3_STATE_DECAL_OLD=1: none, as before
	if (stateDecalOn() && camera && s_first && TheTerrainLogic && RA3Render::ready())
	{
		const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		RA3Render::View decalView;
		viewOf(camera, decalView);
		const int DECAL_STEPS = 16;
		static std::vector<GridVertex> decalVertices;
		static std::vector<uint16_t> decalIndices;
		static const RA3Render::Attribute DECAL_ATTRIBUTES[] = {
			{"POSITION0", VK8_ATTR_FLOAT3, offsetof(GridVertex, position)},
			{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(GridVertex, uv)},
			{"COLOR0", VK8_ATTR_FLOAT4, offsetof(GridVertex, color)},
		};
		for (RA3ModelDraw *md = s_first; md; md = md->m_nextDraw)
		{
			if (md->m_visibleFrame != s_frame || md->m_obscured)
				continue;
			const Drawable *draw = md->getDrawable();
			const Runtime *posed = static_cast<const Runtime *>(md->m_runtime);
			if (!draw || draw->isDrawableEffectivelyHidden() || !posed || posed->poseFrame != s_frame)
				continue;
			const ModelState *ms = currentModelState(*posed);
			if (!ms || ms->decalType == 0 || ms->decalSizeX <= 0 || ms->decalSizeY <= 0)
				continue;
			const Object *obj = draw->getObject();
			const bool isTiberiumRoot = (ms->decalType == 9);
			if (isTiberiumRoot)
			{
				if (!cc3TiberiumRenderOn() || !posed->model || !ms->decalAdditionalTexture || (obj && obj->isEffectivelyDead()))
					continue;
			}
			if (ms->decalLocalOnly && (!obj || !local || obj->getControllingPlayer() != local))
				continue;
			float rgb[3] = {1.0f, 1.0f, 1.0f};
			if (ms->decalHouseColor)
			{
				const unsigned house = obj ? ((unsigned)obj->getIndicatorColor() & 0xFFFFFFu)
										   : local ? ((unsigned)local->getPlayerColor() & 0xFFFFFFu) : 0xFFFFFFu;
				rgb[0] = ((house >> 16) & 0xFF) / 255.0f;
				rgb[1] = ((house >> 8) & 0xFF) / 255.0f;
				rgb[2] = (house & 0xFF) / 255.0f;
			}
			float curDecalOpacity = ms->decalOpacity;
			if (isTiberiumRoot)
			{
				// CC3 1.9 IDA 0x005F8336 + 0x005E3E84 -> 0x0047158F -> 0x0077C123: shadow/decal opacity tracks crystal fullness.
				if (obj)
				{
					if (const RA3TiberiumCrystalBehavior *crystal = RA3TiberiumCrystalBehavior::of(obj))
					{
						const float subAlpha = unpackSmoothAnimOn() ? clientSubFrameAlphaNow() : 0.0f;
						curDecalOpacity *= crystal->visualFullnessFraction(posed->animPaused ? 0.0f : subAlpha);
					}
				}
				if (curDecalOpacity <= 0.001f)
					continue;
			}
			// Play ShadowInfo OpacityStart -> OpacityPeak -> OpacityEnd envelope on decalType 1..5 whenever FadeIn/FadeOut is configured
			// under CSE_RA3_DRAW_SMOOTH_DECAL_R3_OLD (unset); =1: decalType 4/5 only, as before (0 CRC).
			const bool playFadeEnvelope = !isTiberiumRoot && ((ms->decalType == 4 || ms->decalType == 5)
				|| (drawSmoothDecalR3On() && (ms->decalFadeIn > 0.0f || ms->decalFadeOut > 0.0f)));
			if (playFadeEnvelope)
			{
				static const bool logicClock = getenv("CSE_RA3_LOGIC_CLOCK") && getenv("CSE_RA3_LOGIC_CLOCK")[0] == '1';
				float ageSec = 0.0f;
				if (logicClock && TheGameLogic)
				{
					const UnsignedInt nowF = TheGameLogic->getFrame();
					ageSec = nowF >= posed->decalStartFrame ? (nowF - posed->decalStartFrame) / (float)LOGICFRAMES_PER_SECOND : 0.0f;
				}
				else if (posed->decalStartSec >= 0.0)
				{
					ageSec = std::max(0.0f, (float)(RA3Render::clientSeconds() - posed->decalStartSec));
				}
				if (ms->decalFadeIn > 0.0f && ageSec < ms->decalFadeIn)
				{
					const float t = ageSec / ms->decalFadeIn;
					curDecalOpacity = ms->decalOpacityStart + (ms->decalOpacity - ms->decalOpacityStart) * t;
				}
				else if (ms->decalFadeOut > 0.0f && ageSec > ms->decalFadeIn)
				{
					const float t = std::min(1.0f, (ageSec - ms->decalFadeIn) / ms->decalFadeOut);
					curDecalOpacity = ms->decalOpacity + (ms->decalOpacityEnd - ms->decalOpacity) * t;
				}
			}
			const Coord3D *pos = draw->getPosition();
			const float turn = ms->decalTurns ? draw->getOrientation() : 0.0f;
			const float dc = cosf(turn), ds = sinf(turn);
			const float hx = ms->decalSizeX / 2, hy = ms->decalSizeY / 2;
			const RA3Render::Lights &objLights = RA3Render::environment().objects;
			const float *noCloud = W3DWorldExtension::get().getTerrainNoCloudMultiplier();
			decalVertices.clear();
			decalIndices.clear();
			for (int j = 0; j <= DECAL_STEPS; ++j)
				for (int i = 0; i <= DECAL_STEPS; ++i)
				{
					GridVertex v;
					const float u = (float)i / DECAL_STEPS, w = (float)j / DECAL_STEPS;
					const float lx = ms->decalOffsetX + (u * 2 - 1) * hx, ly = ms->decalOffsetY + (w * 2 - 1) * hy;
					const Real x = pos->x + lx * dc - ly * ds, y = pos->y + lx * ds + ly * dc;
					Real z = TheTerrainLogic->getGroundHeight(x, y), seaZ = 0;
					if (TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > z)
						z = seaZ;
					v.position[0] = x;
					v.position[1] = y;
					v.position[2] = z + 0.6f;
					v.uv[0] = u;
					v.uv[1] = 1 - w;
					if (isTiberiumRoot)
					{
						// Decal.fx TiberiumVS: directional + specular (Shininess 25, ColorSpecular (0.45, 1.0, 0.70) * 0.75) on worldNormal (0,0,1)
						float lit[3] = {objLights.count ? objLights.ambient[0] : 0.3f,
						                objLights.count ? objLights.ambient[1] : 0.3f,
						                objLights.count ? objLights.ambient[2] : 0.3f};
						float ex = decalView.eye[0] - v.position[0];
						float ey = decalView.eye[1] - v.position[1];
						float ez = decalView.eye[2] - v.position[2];
						const float elen = sqrtf(ex * ex + ey * ey + ez * ez);
						if (elen > 1e-5f) { ex /= elen; ey /= elen; ez /= elen; }
						static const float kSpecCol[3] = {0.45f * 0.75f, 1.0f * 0.75f, 0.70f * 0.75f};
						for (unsigned li = 0; li < objLights.count && li < 3; ++li)
						{
							const float *ld = objLights.direction[li];
							const float ndotl = ld[2];
							if (ndotl <= 0.0f)
								continue;
							const float hxDir = ld[0] + ex, hyDir = ld[1] + ey, hzDir = ld[2] + ez;
							const float hlen = sqrtf(hxDir * hxDir + hyDir * hyDir + hzDir * hzDir);
							const float ndoth = hlen > 1e-5f ? (hzDir / hlen) : 0.0f;
							const float spec = ndoth > 0.0f ? powf(ndoth, 25.0f) : 0.0f;
							for (int k = 0; k < 3; ++k)
							{
								const float lc = objLights.color[li][k] * ((li == 0 && noCloud) ? noCloud[k] : 1.0f);
								lit[k] += lc * ndotl + lc * spec * kSpecCol[k];
							}
						}
						for (int k = 0; k < 3; ++k)
							v.color[k] = lit[k] * rgb[k];
						v.color[3] = curDecalOpacity;
					}
					else
					{
						const float addOpacity = (ms->decalType == 3 || ms->decalType == 5) ? std::max(0.0f, curDecalOpacity) : 1.0f;
						const W3DWorldExtension &world = W3DWorldExtension::get();
						for (int k = 0; k < 3; ++k)
							v.color[k] = world.decalChannelToScene(rgb[k]) * addOpacity;
						v.color[3] = curDecalOpacity;
					}
					decalVertices.push_back(v);
				}
			for (int j = 0; j < DECAL_STEPS; ++j)
				for (int i = 0; i < DECAL_STEPS; ++i)
				{
					const uint16_t a = (uint16_t)(j * (DECAL_STEPS + 1) + i), b = (uint16_t)(a + 1);
					const uint16_t d = (uint16_t)(a + DECAL_STEPS + 1), e = (uint16_t)(d + 1);
					const uint16_t quad[6] = {a, b, e, a, e, d};
					decalIndices.insert(decalIndices.end(), quad, quad + 6);
				}
			RA3Render::EffectDraw fx;
			if (isTiberiumRoot)
			{
				if (!fx.begin("CC3TiberiumRoot", "TiberiumRoot", decalView))
					continue;
				fx.setMatrix("World", RA3Render::Mat::identity(), 3);
				fx.setMatrix("WorldViewProjection", decalView.viewProj, 4);
				const unsigned long long glowTex = ms->decalTexture ? RA3Render::assetTexture(ms->decalTexture) : 0;
				const unsigned long long maskTex = ms->decalAdditionalTexture ? RA3Render::assetTexture(ms->decalAdditionalTexture) : 0;
				if (!maskTex)
					continue;
				fx.texture("GlowSampler", glowTex ? glowTex : RA3Render::solidTexture(0xFF000000u));
				fx.texture("MaskSampler", maskTex);
			}
			else
			{
				if (!fx.begin("Decal", (ms->decalType == 3 || ms->decalType == 5) ? "Add" : "Alpha", decalView))
					continue;
				fx.setMatrix("World", RA3Render::Mat::identity(), 3);
				fx.setMatrix("WorldViewProjection", decalView.viewProj, 4);
				const unsigned long long tex = ms->decalTexture ? RA3Render::assetTexture(ms->decalTexture) : 0;
				fx.texture("BaseSampler", tex ? tex : RA3Render::solidTexture(0xFFFFFFFF));
			}
			fx.drawClient(DECAL_ATTRIBUTES, 3, sizeof(GridVertex), decalVertices.data(), (unsigned)decalVertices.size(),
						  decalIndices.data(), (unsigned)decalIndices.size(), 2);
		}
	}
	// CustomSageEngine (rules 4, E273 12-18, BUILD_RANGE_FRAME: R52-30 + R51-36, ACDC70 / B109E0 / AA2FC0 + AAF820 / AAF710 / AAAF20, E1 + E2)
	// union outer contour of ProjectedBuildabilityInfo circles (mode 0: BuildTexture) and defense / invisibility circles (mode 1: DefenseTexture)
	if (camera && TheTerrainLogic && RA3Render::ready())
	{
		const bool boxAddOn = RA3PlacementGrid::buildCloudBoxAddOn();
		std::vector<RA3PlacementGrid::RangeCircle> circles;
		RA3PlacementGrid::rangeCircles(circles);
		std::vector<RA3PlacementGrid::RangeBox> boxes;
		float boxGridTx = 0.0f;
		if (boxAddOn)
			RA3PlacementGrid::rangeBoxes(boxes, boxGridTx);
		if (!circles.empty() || !boxes.empty())
		{
			static const Sage::Asset *cloudTex[2] = {nullptr, nullptr};
			static UnsignedInt cloudGen = ~0u;
			SageAssetManager *mapMgr = SageAssetManager::mapManager();
			const UnsignedInt gen = mapMgr ? mapMgr->mapStreamsGeneration() : 0;
			if (gen != cloudGen)
			{
				cloudGen = gen;
				cloudTex[0] = cloudTex[1] = nullptr;
				if (TheSageAssetManager)
				{
					Sage::ScopedGame sg(TheSageAssetManager->game());
					Sage::AssetDatabase &db = TheSageAssetManager->database();
					if (const Sage::Asset *dc = TheSageAssetManager->find("UIDecalCloud", "UIDecalCloud"))
						if (const Sage::Asset *full = db.find(dc->typeId, dc->instanceId))
							if (db.ensureData(full))
							{
								const Sage::TokenObject root = Sage::TokenObject::root(*full);
								const char *fields[2] = {"BuildTexture", "DefenseTexture"};
								for (int m = 0; m < 2; ++m)
									if (const uint32_t off = root.offset(fields[m]))
										cloudTex[m] = full->reference(off);
							}
				}
				if (!cloudTex[0])
					cloudTex[0] = SageAssetManager::findAny("Texture", "DecalCloudSegment");
				if (!cloudTex[1])
					cloudTex[1] = cloudTex[0];
			}
			const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
			RGBColor house;
			house.setFromInt(me ? me->getPlayerColor() : 0xffffffff);
			const W3DWorldExtension &world = W3DWorldExtension::get();
			const bool cc3CloudColor = !world.drawsPlacementGrid();
			float col[4] = {
				cc3CloudColor ? world.decalChannelToScene(house.red) : powf(house.red, 2.2f),
				cc3CloudColor ? world.decalChannelToScene(house.green) : powf(house.green, 2.2f),
				cc3CloudColor ? world.decalChannelToScene(house.blue) : powf(house.blue, 2.2f),
				0.85f
			};
			const bool cloudAdd = boxAddOn || cc3CloudColor;
			if (cloudAdd)
			{
				for (int k = 0; k < 3; ++k)
					col[k] *= col[3];
			}
			Region3D mapExt;
			TheTerrainLogic->getExtent(&mapExt);
			RA3Render::View cloudView;
			viewOf(camera, cloudView);
			static const RA3Render::Attribute CLOUD_ATTRS[] = {
				{"POSITION0", VK8_ATTR_FLOAT3, offsetof(GridVertex, position)},
				{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(GridVertex, uv)},
				{"COLOR0", VK8_ATTR_FLOAT4, offsetof(GridVertex, color)},
			};
			const float kTwoPi = 6.2831853f;
			const float HALF_WIDTH = 4.5f;
			static std::vector<GridVertex> cVerts;
			static std::vector<uint16_t> cIdx;
			const bool defenseRingFix = RA3UIData::overlayPipsTypeIconOn();
			for (int mode = 0; mode < 2; ++mode)
			{
				// CustomSageEngine (Allied Playtest-17 #6, CSE_RA3_OVERLAY_PIPS_TYPEICON_OLD: 0x00AAAF20 line 1828 & 1873, E1 + E2)
				// mode 1 DefenseTexture skips houseColor tint (`if (this[5] != 1) setColor(houseColor)`) so defense rings stay bright white.
				float modeCol[4] = {col[0], col[1], col[2], col[3]};
				if (defenseRingFix && mode == 1)
				{
					modeCol[0] = modeCol[1] = modeCol[2] = 1.0f;
					modeCol[3] = 1.0f;
				}
				cVerts.clear();
				cIdx.clear();
				if (boxAddOn && mode == 0)
				{
					// CustomSageEngine (rules 4, Allies Playtest #2, CSE_RA3_BUILD_CLOUD_BOX_ADD_OLD: 0xB109E0 -> 0xAB4070 [vt 0xC7E88C] ->
					// 0xAAF820 -> 0xAAB2E0, E2): mode 0 BuildTexture is the outer union contour of ProjectedBuildabilityInfo 30-unit
					// 45-degree placement-grid rectangles, rendered as 30x30 inward-fading additive DecalCloudSegment quads.
					auto gridToWorld = [boxGridTx](float qx, float qy, float &wx, float &wy)
					{
						static const float kSqrtHalf = 0.70710677f;
						const float u = qx - boxGridTx;
						wx = kSqrtHalf * (u + qy);
						wy = kSqrtHalf * (qy - u);
					};
					auto coveredByAny = [&boxes](int ci, int cj) -> bool
					{
						for (const auto &b : boxes)
							if (ci >= b.ilo && ci < b.ihi && cj >= b.jlo && cj < b.jhi)
								return true;
						return false;
					};
					auto emitBoxSeg = [&](float p0x, float p0y, float p1x, float p1y, float baseZ, float heightVar)
					{
						if (cVerts.size() + 4 > 65535)
							return;
						const float mx = 0.5f * (p0x + p1x), my = 0.5f * (p0y + p1y);
						float tx = p1x - p0x, ty = p1y - p0y;
						const float len = sqrtf(tx * tx + ty * ty);
						if (len < 1e-3f)
							return;
						tx /= len;
						ty /= len;
						const float nx = -ty, ny = tx; // inward normal (CCW p0 -> p1)
						const float cx = mx + nx * (0.5f * len), cy = my + ny * (0.5f * len);
						if (cx <= mapExt.lo.x || cx >= mapExt.hi.x || cy <= mapExt.lo.y || cy >= mapExt.hi.y)
							return;
						Real cgz = TheTerrainLogic->getGroundHeight(cx, cy), csea = 0;
						if (TheTerrainLogic->isUnderwater(cx, cy, &csea) && csea > cgz)
							cgz = csea;
						if (heightVar >= 0.0f && fabsf(cgz - baseZ) > heightVar)
							return;
						const float halfLen = 0.5f * len * 1.05f;
						const float inWidth = len;
						const uint16_t base = (uint16_t)cVerts.size();
						const float corners[4][4] = {
							{mx - tx * halfLen, my - ty * halfLen, 0.0f, 0.0f},
							{mx + tx * halfLen, my + ty * halfLen, 1.0f, 0.0f},
							{mx + tx * halfLen + nx * inWidth, my + ty * halfLen + ny * inWidth, 1.0f, 1.0f},
							{mx - tx * halfLen + nx * inWidth, my - ty * halfLen + ny * inWidth, 0.0f, 1.0f},
						};
						for (int q = 0; q < 4; ++q)
						{
							GridVertex gv;
							Real gz = TheTerrainLogic->getGroundHeight(corners[q][0], corners[q][1]), seaZ = 0;
							if (TheTerrainLogic->isUnderwater(corners[q][0], corners[q][1], &seaZ) && seaZ > gz)
								gz = seaZ;
							gv.position[0] = corners[q][0];
							gv.position[1] = corners[q][1];
							gv.position[2] = gz + 0.7f;
							gv.uv[0] = corners[q][2];
							gv.uv[1] = corners[q][3];
							memcpy(gv.color, col, sizeof(gv.color));
							cVerts.push_back(gv);
						}
						const uint16_t quad[6] = {base, (uint16_t)(base + 1), (uint16_t)(base + 2), base, (uint16_t)(base + 2), (uint16_t)(base + 3)};
						cIdx.insert(cIdx.end(), quad, quad + 6);
					};
					struct EdgeKey
					{
						int side, i, j;
						bool operator<(const EdgeKey &o) const
						{
							if (side != o.side) return side < o.side;
							if (i != o.i) return i < o.i;
							return j < o.j;
						}
						bool operator==(const EdgeKey &o) const { return side == o.side && i == o.i && j == o.j; }
					};
					std::vector<EdgeKey> emitted;
					auto takeEdge = [&emitted](int side, int i, int j) -> bool
					{
						EdgeKey k{side, i, j};
						for (const auto &e : emitted)
							if (e == k)
								return false;
						emitted.push_back(k);
						return true;
					};
					for (const auto &b : boxes)
					{
						for (int i = b.ilo; i < b.ihi; ++i)
						{
							if (!coveredByAny(i, b.jlo - 1) && takeEdge(0, i, b.jlo))
							{
								float x0, y0, x1, y1;
								gridToWorld(30.0f * i, 30.0f * b.jlo, x0, y0);
								gridToWorld(30.0f * (i + 1), 30.0f * b.jlo, x1, y1);
								emitBoxSeg(x0, y0, x1, y1, b.baseZ, b.heightVar);
							}
							if (!coveredByAny(i, b.jhi) && takeEdge(2, i, b.jhi))
							{
								float x0, y0, x1, y1;
								gridToWorld(30.0f * (i + 1), 30.0f * b.jhi, x0, y0);
								gridToWorld(30.0f * i, 30.0f * b.jhi, x1, y1);
								emitBoxSeg(x0, y0, x1, y1, b.baseZ, b.heightVar);
							}
						}
						for (int j = b.jlo; j < b.jhi; ++j)
						{
							if (!coveredByAny(b.ihi, j) && takeEdge(1, b.ihi, j))
							{
								float x0, y0, x1, y1;
								gridToWorld(30.0f * b.ihi, 30.0f * j, x0, y0);
								gridToWorld(30.0f * b.ihi, 30.0f * (j + 1), x1, y1);
								emitBoxSeg(x0, y0, x1, y1, b.baseZ, b.heightVar);
							}
							if (!coveredByAny(b.ilo - 1, j) && takeEdge(3, b.ilo, j))
							{
								float x0, y0, x1, y1;
								gridToWorld(30.0f * b.ilo, 30.0f * (j + 1), x0, y0);
								gridToWorld(30.0f * b.ilo, 30.0f * j, x1, y1);
								emitBoxSeg(x0, y0, x1, y1, b.baseZ, b.heightVar);
							}
						}
					}
				}
				else
				for (size_t ci = 0; ci < circles.size(); ++ci)
				{
					const auto &c = circles[ci];
					if (c.mode != mode || c.r <= 1.0f)
						continue;
					bool coveredAll = false;
					std::vector<std::pair<float, float>> blocked;
					for (size_t cj = 0; cj < circles.size(); ++cj)
					{
						if (cj == ci || circles[cj].mode != mode)
							continue;
						const auto &o = circles[cj];
						const float dx = o.x - c.x, dy = o.y - c.y;
						const float d = sqrtf(dx * dx + dy * dy);
						if (d + c.r <= o.r + 0.05f)
						{
							if (o.r > c.r + 0.05f || cj < ci)
							{
								coveredAll = true;
								break;
							}
						}
						if (d >= c.r + o.r - 0.05f || d + o.r <= c.r + 0.05f || d < 0.001f)
							continue;
						const float cosA = std::max(-1.0f, std::min(1.0f, (c.r * c.r + d * d - o.r * o.r) / (2.0f * c.r * d)));
						const float half = acosf(cosA);
						float mid = atan2f(dy, dx);
						if (mid < 0.0f)
							mid += kTwoPi;
						const float a0 = mid - half, a1 = mid + half;
						if (a0 < 0.0f)
						{
							blocked.push_back({a0 + kTwoPi, kTwoPi});
							blocked.push_back({0.0f, a1});
						}
						else if (a1 > kTwoPi)
						{
							blocked.push_back({a0, kTwoPi});
							blocked.push_back({0.0f, a1 - kTwoPi});
						}
						else
						{
							blocked.push_back({a0, a1});
						}
					}
					if (coveredAll)
						continue;
					std::sort(blocked.begin(), blocked.end());
					std::vector<std::pair<float, float>> merged;
					for (const auto &iv : blocked)
					{
						if (merged.empty() || iv.first > merged.back().second + 1e-4f)
							merged.push_back(iv);
						else
							merged.back().second = std::max(merged.back().second, iv.second);
					}
					std::vector<std::pair<float, float>> exposed;
					float cur = 0.0f;
					for (const auto &iv : merged)
					{
						if (iv.first > cur + 1e-3f)
							exposed.push_back({cur, iv.first});
						cur = std::max(cur, iv.second);
					}
					if (kTwoPi > cur + 1e-3f)
						exposed.push_back({cur, kTwoPi});
					for (const auto &arc : exposed)
					{
						const float span = arc.second - arc.first;
						if (span <= 1e-3f)
							continue;
						int segs = std::max(1, (int)floorf(span / (kTwoPi * 0.03125f) + 0.5f));
						const float dTheta0 = span / segs;
						const float chord0 = 2.0f * c.r * sinf(0.5f * dTheta0);
						if (chord0 < 20.0f)
							segs = std::max(1, (int)floorf(span * c.r / 10.0f + 0.5f));
						else if (chord0 > 60.0f)
							segs = std::max(1, (int)floorf(span * c.r / 30.0f + 0.5f));
						const float dtArc = span / segs;
						for (int s = 0; s < segs; ++s)
						{
							if (cVerts.size() + 4 > 65535)
								break;
							const float t0 = arc.first + s * dtArc, t1 = t0 + dtArc;
							const float p0x = c.x + c.r * cosf(t0), p0y = c.y + c.r * sinf(t0);
							const float p1x = c.x + c.r * cosf(t1), p1y = c.y + c.r * sinf(t1);
							const float mx = 0.5f * (p0x + p1x), my = 0.5f * (p0y + p1y);
							float tx = p1x - p0x, ty = p1y - p0y;
							const float len = sqrtf(tx * tx + ty * ty);
							if (len < 1e-3f)
								continue;
							tx /= len;
							ty /= len;
							const float nx = -ty, ny = tx;
							const float halfLen = 0.5f * len * 1.1851852f;
							// (0x00AAAF20 lines 1840-1854, E1 + E2): square decal of size (len * 1.1851852)^2 centered at (r - 0.5 * len)
							const float outOff = defenseRingFix ? (halfLen - 0.5f * len) : HALF_WIDTH;
							const float inOff = defenseRingFix ? (halfLen + 0.5f * len) : HALF_WIDTH;
							const uint16_t base = (uint16_t)cVerts.size();
							const float corners[4][4] = {
								{mx - tx * halfLen - nx * outOff, my - ty * halfLen - ny * outOff, 0.0f, 0.0f},
								{mx + tx * halfLen - nx * outOff, my + ty * halfLen - ny * outOff, 1.0f, 0.0f},
								{mx + tx * halfLen + nx * inOff, my + ty * halfLen + ny * inOff, 1.0f, 1.0f},
								{mx - tx * halfLen + nx * inOff, my - ty * halfLen + ny * inOff, 0.0f, 1.0f},
							};
							for (int q = 0; q < 4; ++q)
							{
								GridVertex gv;
								Real gz = TheTerrainLogic->getGroundHeight(corners[q][0], corners[q][1]), seaZ = 0;
								if (TheTerrainLogic->isUnderwater(corners[q][0], corners[q][1], &seaZ) && seaZ > gz)
									gz = seaZ;
								gv.position[0] = corners[q][0];
								gv.position[1] = corners[q][1];
								gv.position[2] = gz + 0.7f;
								gv.uv[0] = corners[q][2];
								gv.uv[1] = corners[q][3];
								memcpy(gv.color, modeCol, sizeof(gv.color));
								cVerts.push_back(gv);
							}
							const uint16_t quad[6] = {base, (uint16_t)(base + 1), (uint16_t)(base + 2), base, (uint16_t)(base + 2), (uint16_t)(base + 3)};
							cIdx.insert(cIdx.end(), quad, quad + 6);
						}
					}
				}
				if (cIdx.empty())
					continue;
				RA3Render::EffectDraw fx;
				if (!fx.begin("Decal", cloudAdd ? "Add" : "Alpha", cloudView))
					continue;
				fx.setMatrix("World", RA3Render::Mat::identity(), 3);
				fx.setMatrix("WorldViewProjection", cloudView.viewProj, 4);
				const unsigned long long tex = cloudTex[mode] ? RA3Render::assetTexture(cloudTex[mode]) : 0;
				fx.texture("BaseSampler", tex ? tex : RA3Render::solidTexture(0xFFFFFFFF));
				fx.drawClient(CLOUD_ATTRS, 3, sizeof(GridVertex), cVerts.data(), (unsigned)cVerts.size(), cIdx.data(), (unsigned)cIdx.size(), 2);
			}
		}
	}
	// CustomSageEngine (rules 4, Allied Playtest-17 #14: ConnectionLineManager 0x5F7260 -> 0x5F3D40 + FX_TechStream, E1 + E2)
	// Draw TechUpgrade -> TechUpgradeReceiver connection stream between FXLineBoneName (fx_bone_upgrade_dish) bones.
	static const bool connectionLineOld = getenv("CSE_RA3_MODEL_RECOIL_TREAD_FX_OLD") != nullptr &&
	                                      getenv("CSE_RA3_MODEL_RECOIL_TREAD_FX_OLD")[0] == '1';
	if (camera && TheGameLogic && ThePlayerList && RA3Render::ready() && TheGlobalData && TheGlobalData->m_ra3Only &&
	    RA3Pathfinder::ra3Rules4Game() && !connectionLineOld)
	{
		std::vector<RA3TechUpgradeReceiver::TechConnectionLine> techLines;
		RA3TechUpgradeReceiver::collectActiveConnectionLines(techLines);
		RA3TemporaryOwnerSpecialPower::addConnectionLines(techLines);	// (mind control: 7CB280 -> 5B7440)
		if (!techLines.empty())
		{
			auto resolveTechBone = [](const Object *obj, const AsciiString &boneName, Coord3D &out)
			{
				const Drawable *draw = obj ? obj->getDrawable() : nullptr;
				if (draw && boneName.isNotEmpty())
				{
					const Matrix3D *dmtx = draw->getTransformMatrix();
					for (const DrawModule *const *dm = draw->getDrawModules(); dm && *dm; ++dm)
					{
						const RA3ModelDraw *md = dynamic_cast<const RA3ModelDraw *>(*dm);
						if (!md)
							continue;
						const char *techLineOld = CSE_LOGIC_ENV("CSE_RA3_TECH_ROTATED_RANGE_LINES_OLD");
						const bool fixTechBoneSpace = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
							!(techLineOld != nullptr && techLineOld[0] == '1');
						if (fixTechBoneSpace)
						{
							Matrix3D bm;
							if (md->namedBone(boneName.str(), bm))
							{
								const Vector3 wp = bm.Get_Translation();
								out.set(wp.X, wp.Y, wp.Z);
								return;
							}
							continue;
						}
						const Runtime *rt = static_cast<const Runtime *>(md->m_runtime);
						if (rt && rt->model && !rt->pivots.empty())
						{
							const int piv = rt->model->pivotIndex(boneName.str());
							if (piv >= 0 && (size_t)piv < rt->pivots.size())
							{
								const RA3Render::Xform &xf = rt->pivots[piv];
								Vector3 wp;
								Matrix3D::Transform_Vector(md->m_transform, Vector3(xf.t[0], xf.t[1], xf.t[2]), &wp);
								out.set(wp.X, wp.Y, wp.Z);
								return;
							}
						}
						const RA3ModelDrawModuleData *mdd = md->getRA3ModelDrawModuleData();
						if (dmtx && mdd && mdd->m_gameObject.isNotEmpty() && mdd->m_drawModule >= 0)
						{
							Sage::ScopedGame sg(gameForDrawTag(mdd->m_gameObject));
							const DrawStates *ds = drawStates(idOf(mdd->m_gameObject), mdd->m_drawModule);
							const int st = ds ? bestState(ds->models, stateConditions(draw->getModelConditionFlags())) : -1;
							const RestPose *rp = (st >= 0 && ds) ? restPose(ds->models[st].container) : nullptr;
							const int piv = rp ? rp->find(boneName.str()) : -1;
							if (rp && piv >= 0)
							{
								Vector3 wp;
								Matrix3D::Transform_Vector(*dmtx, Vector3(rp->pivots[piv].t[0], rp->pivots[piv].t[1], rp->pivots[piv].t[2]), &wp);
								out.set(wp.X, wp.Y, wp.Z);
								return;
							}
						}
					}
				}
				out = *obj->getPosition();
				out.z += 0.5f * obj->getGeometryInfo().getMaxHeightAbovePosition();
			};
			RA3Render::View lineView;
			viewOf(camera, lineView);
			SageAssetManager *mgr = SageAssetManager::active();
			// (5D8DE0: the ConnectionLineManager asset's shader) its LineTexture; CSE_RA3_CONNLINE_TEXTURE_OLD=1: FX_TechStream
			// (perf) getenv is slow on Windows: read once; env vars are start-up settings
			static const char *lineTexOld = getenv("CSE_RA3_CONNLINE_TEXTURE_OLD");
			const std::string &lineTexture = RA3TacticalUIData::connectionLineManager().lineTexture;
			const Sage::Asset *streamAsset = mgr && !lineTexture.empty() && !(lineTexOld && lineTexOld[0] == '1') ?
				mgr->find("Texture", lineTexture.c_str()) : nullptr;
			if (!streamAsset)
				streamAsset = mgr ? mgr->find("Texture", "FX_TechStream") : nullptr;
			if (!streamAsset)
				streamAsset = SageAssetManager::findAny(Sage::hash("Texture"), Sage::hash("FX_TechStream"));
			const unsigned long long streamTex = streamAsset ? RA3Render::assetTexture(streamAsset) : 0;
			const Player *localP = ThePlayerList->getLocalPlayer();
			const Int localIdx = localP ? localP->getPlayerIndex() : 0;
			const float sec = (float)RA3Render::clientSeconds();
			static std::vector<GridVertex> lVerts;
			static std::vector<uint16_t> lIdx;
			lVerts.clear();
			lIdx.clear();
			for (const auto &tl : techLines)
			{
				const Object *src = TheGameLogic->findObjectByID(tl.sourceID);
				const Object *dst = TheGameLogic->findObjectByID(tl.receiverID);
				if (!src || !dst || src->isEffectivelyDead() || dst->isEffectivelyDead())
					continue;
				if (src->testStatus(OBJECT_STATUS_STEALTHED) && !src->testStatus(OBJECT_STATUS_DETECTED) &&
				    src->getControllingPlayer() != localP)
					continue;
				if (ThePartitionManager && localP &&
				    src->getShroudedStatus(localIdx) >= OBJECTSHROUD_FOGGED &&
				    dst->getShroudedStatus(localIdx) >= OBJECTSHROUD_FOGGED)
					continue;
				Coord3D p0, p2;
				resolveTechBone(src, tl.sourceBone, p0);
				resolveTechBone(dst, tl.receiverBone, p2);
				const float dx = p2.x - p0.x, dy = p2.y - p0.y, dz = p2.z - p0.z;
				const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
				const char *techShaderOldEnv = CSE_LOGIC_ENV("CSE_RA3_TECH_LINE_SHADER_OLD");
				const bool techShaderNew = !(techShaderOldEnv && techShaderOldEnv[0] == '1');
				const size_t vertsNeeded = techShaderNew ? 100u : 50u;
				if (dist < 1.0f || lVerts.size() + vertsNeeded > 65535)
					continue;
				// 0x5F3D40 lines 1659-1675: quadratic Bezier control point P1 = 0.5*(P0 + P2) + (0, 0, 0.1 * dist)
				const float p1x = 0.5f * (p0.x + p2.x);
				const float p1y = 0.5f * (p0.y + p2.y);
				const float p1z = 0.5f * (p0.z + p2.z) + 0.1f * dist;
				const Color hc = src->getIndicatorColor();
				const int SEGS = 24;
				if (techShaderNew)
				{
					// Retail ConnectionLine.fx + 0x5F3D40:
					// LineWidth = 10.0f (HALF_W = 5.0f), UVWorldSize = 150.0f, TextureScrollSpeed = 4.0f,
					// U = 0..1 across width, V = t * (LineLength / 150.0f) along length with AddressU/V = Wrap,
					// dual scrolling additive layers: uv0 (-Time * 4.0) + uv1 (-Time * 0.2 * 4.0), pure HouseColor.
					const float col[4] = {
						((hc >> 16) & 0xFF) / 255.0f,
						((hc >> 8) & 0xFF) / 255.0f,
						(hc & 0xFF) / 255.0f,
						1.0f
					};
					float arcLen = 0.0f;
					float prevX = p0.x, prevY = p0.y, prevZ = p0.z;
					for (int s = 1; s <= SEGS; ++s)
					{
						const float t = (float)s / (float)SEGS;
						const float omt = 1.0f - t;
						const float px = omt * omt * p0.x + 2.0f * omt * t * p1x + t * t * p2.x;
						const float py = omt * omt * p0.y + 2.0f * omt * t * p1y + t * t * p2.y;
						const float pz = omt * omt * p0.z + 2.0f * omt * t * p1z + t * t * p2.z;
						const float sdx = px - prevX, sdy = py - prevY, sdz = pz - prevZ;
						arcLen += sqrtf(sdx * sdx + sdy * sdy + sdz * sdz);
						prevX = px; prevY = py; prevZ = pz;
					}
					const float HALF_W = 5.0f;
					const float vTiles = std::max(0.1f, arcLen / 150.0f);
					const float scrolls[2] = { -sec * 4.0f, -sec * 0.8f };
					for (int layer = 0; layer < 2; ++layer)
					{
						const uint16_t base = (uint16_t)lVerts.size();
						for (int s = 0; s <= SEGS; ++s)
						{
							const float t = (float)s / (float)SEGS;
							const float omt = 1.0f - t;
							const float px = omt * omt * p0.x + 2.0f * omt * t * p1x + t * t * p2.x;
							const float py = omt * omt * p0.y + 2.0f * omt * t * p1y + t * t * p2.y;
							const float pz = omt * omt * p0.z + 2.0f * omt * t * p1z + t * t * p2.z;
							float tx = 2.0f * omt * (p1x - p0.x) + 2.0f * t * (p2.x - p1x);
							float ty = 2.0f * omt * (p1y - p0.y) + 2.0f * t * (p2.y - p1y);
							float tz = 2.0f * omt * (p1z - p0.z) + 2.0f * t * (p2.z - p1z);
							const float tLen = sqrtf(tx * tx + ty * ty + tz * tz);
							if (tLen > 1e-4f) { tx /= tLen; ty /= tLen; tz /= tLen; }
							const float vx = lineView.eye[0] - px, vy = lineView.eye[1] - py, vz = lineView.eye[2] - pz;
							float sx = ty * vz - tz * vy, sy = tz * vx - tx * vz, sz = tx * vy - ty * vx;
							const float sLen = sqrtf(sx * sx + sy * sy + sz * sz);
							if (sLen > 1e-4f) { sx /= sLen; sy /= sLen; sz /= sLen; }
							else { sx = -ty; sy = tx; sz = 0.0f; }
							const float vCoord = t * vTiles + scrolls[layer];
							for (int side = 0; side < 2; ++side)
							{
								GridVertex gv;
								const float sgn = side == 0 ? -HALF_W : HALF_W;
								gv.position[0] = px + sx * sgn;
								gv.position[1] = py + sy * sgn;
								gv.position[2] = pz + sz * sgn;
								gv.uv[0] = (float)side;
								gv.uv[1] = vCoord;
								memcpy(gv.color, col, sizeof(col));
								lVerts.push_back(gv);
							}
							if (s < SEGS)
							{
								const uint16_t i0 = (uint16_t)(base + s * 2);
								const uint16_t quad[6] = {i0, (uint16_t)(i0 + 2), (uint16_t)(i0 + 3), i0, (uint16_t)(i0 + 3), (uint16_t)(i0 + 1)};
								lIdx.insert(lIdx.end(), quad, quad + 6);
							}
						}
					}
				}
				else
				{
					const float col[4] = {
						std::min(1.0f, ((hc >> 16) & 0xFF) / 255.0f * 0.85f + 0.25f),
						std::min(1.0f, ((hc >> 8) & 0xFF) / 255.0f * 0.85f + 0.35f),
						std::min(1.0f, (hc & 0xFF) / 255.0f * 0.85f + 0.35f),
						0.9f
					};
					const float HALF_W = 2.2f;
					const float uvTiles = std::max(1.0f, dist / 45.0f);
					const float scroll = -sec * 1.6f;
					const uint16_t base = (uint16_t)lVerts.size();
					for (int s = 0; s <= SEGS; ++s)
					{
						const float t = (float)s / (float)SEGS;
						const float omt = 1.0f - t;
						const float px = omt * omt * p0.x + 2.0f * omt * t * p1x + t * t * p2.x;
						const float py = omt * omt * p0.y + 2.0f * omt * t * p1y + t * t * p2.y;
						const float pz = omt * omt * p0.z + 2.0f * omt * t * p1z + t * t * p2.z;
						float tx = 2.0f * omt * (p1x - p0.x) + 2.0f * t * (p2.x - p1x);
						float ty = 2.0f * omt * (p1y - p0.y) + 2.0f * t * (p2.y - p1y);
						float tz = 2.0f * omt * (p1z - p0.z) + 2.0f * t * (p2.z - p1z);
						const float tLen = sqrtf(tx * tx + ty * ty + tz * tz);
						if (tLen > 1e-4f) { tx /= tLen; ty /= tLen; tz /= tLen; }
						const float vx = lineView.eye[0] - px, vy = lineView.eye[1] - py, vz = lineView.eye[2] - pz;
						float sx = ty * vz - tz * vy, sy = tz * vx - tx * vz, sz = tx * vy - ty * vx;
						const float sLen = sqrtf(sx * sx + sy * sy + sz * sz);
						if (sLen > 1e-4f) { sx /= sLen; sy /= sLen; sz /= sLen; }
						else { sx = -ty; sy = tx; sz = 0.0f; }
						const float u = t * uvTiles + scroll;
						for (int side = 0; side < 2; ++side)
						{
							GridVertex gv;
							const float sgn = side == 0 ? -HALF_W : HALF_W;
							gv.position[0] = px + sx * sgn;
							gv.position[1] = py + sy * sgn;
							gv.position[2] = pz + sz * sgn;
							gv.uv[0] = u;
							gv.uv[1] = (float)side;
							memcpy(gv.color, col, sizeof(col));
							lVerts.push_back(gv);
						}
						if (s < SEGS)
						{
							const uint16_t i0 = (uint16_t)(base + s * 2);
							const uint16_t quad[6] = {i0, (uint16_t)(i0 + 2), (uint16_t)(i0 + 3), i0, (uint16_t)(i0 + 3), (uint16_t)(i0 + 1)};
							lIdx.insert(lIdx.end(), quad, quad + 6);
						}
					}
				}
			}
			if (!lIdx.empty())
			{
				static const RA3Render::Attribute TECH_ATTRS[] = {
					{"POSITION0", VK8_ATTR_FLOAT3, offsetof(GridVertex, position)},
					{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(GridVertex, uv)},
					{"COLOR0", VK8_ATTR_FLOAT4, offsetof(GridVertex, color)},
				};
				const char *techShaderOldEnv = CSE_LOGIC_ENV("CSE_RA3_TECH_LINE_SHADER_OLD");
				const bool techShaderNew = !(techShaderOldEnv && techShaderOldEnv[0] == '1');
				RA3Render::EffectDraw fx;
				if (techShaderNew && fx.begin("LineRenderers", "Additive", lineView))
				{
					fx.setMatrix("Projection", lineView.viewProj, 4);
					fx.texture("Texture0", streamTex ? streamTex : RA3Render::solidTexture(0xFFFFFFFF));
					fx.drawClient(TECH_ATTRS, 3, sizeof(GridVertex), lVerts.data(), (unsigned)lVerts.size(), lIdx.data(), (unsigned)lIdx.size(), 2);
				}
				else if (fx.begin("Decal", "Add", lineView))
				{
					fx.setMatrix("World", RA3Render::Mat::identity(), 3);
					fx.setMatrix("WorldViewProjection", lineView.viewProj, 4);
					fx.texture("BaseSampler", streamTex ? streamTex : RA3Render::solidTexture(0xFFFFFFFF));
					fx.drawClient(TECH_ATTRS, 3, sizeof(GridVertex), lVerts.data(), (unsigned)lVerts.size(), lIdx.data(), (unsigned)lIdx.size(), 2);
				}
			}
		}
	}
	const std::vector<RA3UIData::DecalComponent> &parts = RA3AimCursor::components();
	const float radius = RA3AimCursor::radius();
	if (parts.empty() || radius <= 0 || !camera || !TheTacticalView || !TheMouse || !TheTerrainLogic || !RA3Render::ready())
		return;
	// where the mouse points on the ground
	const MouseIO *io = TheMouse->getMouseStatus();
	Coord3D at;
	if (!io || !TheTacticalView->screenToTerrain(&io->pos, &at))
		return;
	// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 35; the user's report of the original, E3: on the sea the circle follows
	// the mouse) where the sea is over the ground the point is on the sea, where the view's ray crosses it (as game.pick's, R7.8 (2),
	// where the power is aimed); before, the sea bed under the mouse, the circle away from it. CSE_RA3_AIM_CURSOR_WATER_OLD=1: the bed
	if (aimCursorWaterOn())
	{
		Real seaZ = 0, there = 0;
		Coord3D s;
		if (TheTerrainLogic->isUnderwater(at.x, at.y, &seaZ) && seaZ > at.z &&
			TheTacticalView->screenToWorldAtZ(&io->pos, &s, seaZ) != PlaneClass::NO_INTERSECTION &&
			TheTerrainLogic->isUnderwater(s.x, s.y, &there) && there > TheTerrainLogic->getGroundHeight(s.x, s.y))
		{
			at = s;
			at.z = there;
		}
	}
	const float seconds = (float)RA3Render::clientSeconds();
	RA3Render::View view;
	viewOf(camera, view);
	// each part a disc of squares lying on the ground (STEPS x STEPS), its texture over it
	const int STEPS = 12;
	static std::vector<GridVertex> vertices;
	static std::vector<uint16_t> indices;
	for (const RA3UIData::DecalComponent &p : parts)
	{
		const float pulse = p.opacityPulses > 0 ? 0.5f + 0.5f * sinf(seconds * p.opacityPulses * 6.2831853f) : 1.0f;
		const float opacity = p.opacityMin + (p.opacityMax - p.opacityMin) * pulse;
		const float grow = p.radiusPulses > 0 ? 0.5f + 0.5f * sinf(seconds * p.radiusPulses * 6.2831853f) : 1.0f;
		const float r = radius * (p.radiusMin + (p.radiusMax - p.radiusMin) * grow);
		const float turn = p.rotationPerSecond * seconds * 0.0174532925f;
		const float c = cosf(turn), s = sinf(turn);
		vertices.clear();
		indices.clear();
		for (int j = 0; j <= STEPS; ++j)
			for (int i = 0; i <= STEPS; ++i)
			{
				GridVertex v;
				const float u = (float)i / STEPS, w = (float)j / STEPS;
				const float dx = (u * 2 - 1) * r, dy = (w * 2 - 1) * r;
				const Real x = at.x + dx * c - dy * s, y = at.y + dx * s + dy * c;
				Real z = TheTerrainLogic->getGroundHeight(x, y), seaZ = 0;
				if (TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > z)
					z = seaZ;
				v.position[0] = x;
				v.position[1] = y;
				v.position[2] = z + 0.6f;
				v.uv[0] = u;
				v.uv[1] = 1 - w;
				const W3DWorldExtension &world = W3DWorldExtension::get();
				for (int k = 0; k < 3; ++k)
					v.color[k] = world.decalChannelToScene(p.color[k]);
				v.color[3] = p.color[3] * opacity;
				vertices.push_back(v);
			}
		for (int j = 0; j < STEPS; ++j)
			for (int i = 0; i < STEPS; ++i)
			{
				const uint16_t a = (uint16_t)(j * (STEPS + 1) + i), b = (uint16_t)(a + 1);
				const uint16_t d = (uint16_t)(a + STEPS + 1), e = (uint16_t)(d + 1);
				const uint16_t quad[6] = {a, b, e, a, e, d};
				indices.insert(indices.end(), quad, quad + 6);
			}
		RA3Render::EffectDraw fx;
		if (!fx.begin("Decal", p.additive ? "Add" : "Alpha", view))
			continue;
		fx.setMatrix("World", RA3Render::Mat::identity(), 3);
		fx.setMatrix("WorldViewProjection", view.viewProj, 4);
		const unsigned long long t = RA3Render::assetTexture(p.texture);
		fx.texture("BaseSampler", t ? t : RA3Render::solidTexture(0xFFFFFFFF));
		static const RA3Render::Attribute ATTRIBUTES[] = {
			{"POSITION0", VK8_ATTR_FLOAT3, offsetof(GridVertex, position)},
			{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(GridVertex, uv)},
			{"COLOR0", VK8_ATTR_FLOAT4, offsetof(GridVertex, color)},
		};
		fx.drawClient(ATTRIBUTES, 3, sizeof(GridVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
		              (unsigned)indices.size(), 2);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::renderReflection(const void *view)
{
	const UnsignedInt frame = s_frame;
	// CSE_RA3_REFLECT_OBJECTS=0: the terrain only (as before)
	static const bool on = !getenv("CSE_RA3_REFLECT_OBJECTS") || getenv("CSE_RA3_REFLECT_OBJECTS")[0] != '0';
	if (!on || !view || (!s_first && !RA3GhostSnapshot::anyShown()) || !RA3Render::ready())
		return;
	for (const RenderPass pass : {RENDER_OPAQUE, RENDER_BLENDED})
	{
		for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
		{
			if (d->m_visibleFrame != frame || d->m_obscured)
				continue;
			const Drawable *draw = d->getDrawable();
			if (!draw || draw->isDrawableEffectivelyHidden() || draw->getTemplate()->isKindOf(KINDOF_SHRUBBERY))
				continue;
			// (perf) what the mirror shows only shows on water the camera sees: skip what never does
			// (RA3WaterRender::draw set the plane and the camera up just before this)
			if (const Runtime *r = static_cast<const Runtime *>(d->m_runtime); r && r->model)
			{
				Vector3 c;
				Matrix3D::Transform_Vector(d->m_transform,
				                           Vector3(r->model->center[0], r->model->center[1], r->model->center[2]), &c);
				const float scale = std::max(d->m_transform.Get_X_Vector().Length(),
				                             std::max(d->m_transform.Get_Y_Vector().Length(), d->m_transform.Get_Z_Vector().Length()));
				const float probe[3] = {c.X, c.Y, c.Z};
				if (!RA3WaterRender::reflectionHitsVisibleWater(probe, r->model->radius * scale * 1.25f + 10.0f))
					continue;
			}
			d->render(view, pass);
		}
		RA3GhostSnapshot::renderShown(view, pass);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::renderShadowCasters(const void *view)
{
	const UnsignedInt frame = s_frame;
	if (!view || (!s_first && !RA3GhostSnapshot::anyShown()) || !RA3Render::ready())
		return;
	// (the first render of a frame poses the model: the opaque pass after this reuses the pose)
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
		if (d->m_visibleFrame == frame && !d->m_obscured && d->m_castsShadow)
		{
			RA3DrawStats::Scope statsModel(RA3DrawStats::SHADOW_MODELRENDER);
			RA3DrawStats::count(RA3DrawStats::SHADOW_MODELRENDER);
			d->render(view, RENDER_SHADOW);
		}
	// (R11.4) and what the player last saw in the fog
	{
		RA3DrawStats::Scope statsGhost(RA3DrawStats::SHADOW_GHOST);
		RA3GhostSnapshot::renderShown(view, RENDER_SHADOW);
	}
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E260 12-14, DRAW_PICKABLE) a game of rules 4 with CSE_RA3_DRAW_PICKABLE_OLD unset (the client's)
static Bool ra3DrawPickableOn()
{
	static const char *v = getenv("CSE_RA3_DRAW_PICKABLE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// (R10.1) the pick types a drawable answers to: what W3DModelDraw makes a W3D model's collision type (its KindOf, in that
/// order; selectable as it is now, setSelectable; nothing for the dead and rubble, but bridges)
static UnsignedInt pickTypes(const Drawable *draw, const Object *obj)
{
	const char *riftColOld = CSE_LOGIC_ENV("CSE_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    !(riftColOld != nullptr && riftColOld[0] == '1') &&
	    obj->getStatusBits().test(OBJECT_STATUS_NO_COLLISIONS) && obj->getStatusBits().test(OBJECT_STATUS_MASKED))
		return 0;
	// (R10.14, the user's issue 25) disguised (a Mirage tank as a tree: its drawable is the tree's, StealthUpdate), its
	// own player still picks it as what it is: by its own template's KindOf (the others, as what it looks like)
	const ThingTemplate *t = getSelectionTemplate(draw);   // GameClient/SelectionInfo.h
	UnsignedInt type = 0;
	if (obj->isSelectable())
		type = PICK_TYPE_SELECTABLE;
	if (t->isKindOf(KINDOF_SHRUBBERY))
		type = PICK_TYPE_SHRUBBERY;
	if (t->isKindOf(KINDOF_MINE))
		type = PICK_TYPE_MINES;
	if (t->isKindOf(KINDOF_FORCEATTACKABLE))
		type = PICK_TYPE_FORCEATTACKABLE;
	if (t->isKindOf(KINDOF_CLICK_THROUGH))
		type = 0;
	if (!obj->isKindOf(KINDOF_BRIDGE) && !obj->isKindOf(KINDOF_BRIDGE_TOWER) &&
	    (obj->isEffectivelyDead() || (obj->isKindOf(KINDOF_STRUCTURE) && draw->getModelConditionFlags().test(MODELCONDITION_RUBBLE))))
		type = 0;
	return type;
}

//-------------------------------------------------------------------------------------------------
// What is picked by 1.12's bits (8EF5B0, 5E5E60, E1). CSE_RA3_PICK_BITS_OLD=1: by the engine's pick types and Zero Hour's KindOfs
//-------------------------------------------------------------------------------------------------
static Bool ra3PickBitsOn()
{
	static const char *v = getenv("CSE_RA3_PICK_BITS_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(v != nullptr && v[0] == '1');
}

enum RA3PickBit : UnsignedInt
{
	RA3PICK_THING = 0x02,			///< SELECTABLE, TARGETABLE or WALK_ON_TOP_OF_WALL
	RA3PICK_SHRUBBERY = 0x04,
	RA3PICK_ENEMY = 0x08,
	RA3PICK_FORCEATTACKABLE = 0x10,
	RA3PICK_SCRIPTED = 0x20,		///< the scripts made it a target
	RA3PICK_SMALL = 0x40,			///< MONSTER, DEPLOYED_MINE, a HARVESTER without its pilot
	RA3PICK_OWN = 0x80,
	RA3PICK_ROCK = 0x100
};

static Bool ra3KindIs(const ThingTemplate *t, Int bit) { return bit >= 0 && RA3GameObjectTemplate::of(t).hasKindOfBit(bit); }

static Int ra3KindBit(const char *name)
{
	for (const Sage::EnumName *e = Sage::KindOfNames; e && e->name; ++e)
		if (strcmp(e->name, name) == 0)
			return e->value;
	return -1;
}

static Bool ra3PickTypesOn()
{
	static const char *v = getenv("CSE_RA3_PICK_TYPES_OLD");
	return Sage::isRedAlert3Family() && !(v != nullptr && v[0] == '1');
}

/** 8EF5B0. (Not here: KeepSelectableWhenDead, that no data has;
	* a module that is not to be picked is left out by pick()) */
static UnsignedInt ra3PickBits(const Drawable *draw, const Object *obj)
{
	static const Int selectable = ra3KindBit("SELECTABLE"), targetable = ra3KindBit("TARGETABLE"), wallTop = ra3KindBit("WALK_ON_TOP_OF_WALL"),
		shrubbery = ra3KindBit("SHRUBBERY"), rock = ra3KindBit("ROCK"), rockVendor = ra3KindBit("ROCK_VENDOR"), monster = ra3KindBit("MONSTER"),
		mine = ra3KindBit("DEPLOYED_MINE"), harvester = ra3KindBit("HARVESTER"), forceAttackable = ra3KindBit("FORCEATTACKABLE"),
		clickThrough = ra3KindBit("CLICK_THROUGH"), bridge = ra3KindBit("BRIDGE"), structure = ra3KindBit("STRUCTURE");
	if (obj->getStatusBits().test(OBJECT_STATUS_NO_COLLISIONS) && obj->getStatusBits().test(OBJECT_STATUS_MASKED))		// (the Chronal Rift's)
		return 0;
	const ThingTemplate *t = getSelectionTemplate(draw), *own = obj->getTemplate();
	const Bool thing = ra3PickTypesOn() ? RA3ObjectExtension::canBeClicked(obj) : ra3KindIs(t, selectable) || ra3KindIs(t, targetable) || ra3KindIs(t, wallTop);
	UnsignedInt bits = thing ? RA3PICK_THING : 0;
	if (ra3KindIs(t, shrubbery))
		bits = RA3PICK_SHRUBBERY;
	else if (ra3KindIs(t, rock) || ra3KindIs(t, rockVendor))
		bits = RA3PICK_ROCK;
	if (bits & RA3PICK_THING)
	{
		if (ra3KindIs(t, monster) || ra3KindIs(t, mine) || (ra3KindIs(t, harvester) && obj->isDisabledByType(DISABLED_UNMANNED)))
			bits |= RA3PICK_SMALL;
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (obj->isLocallyControlled())
			bits |= RA3PICK_OWN;
		else if (me && obj->getTeam() && me->getRelationship(obj->getTeam()) == ENEMIES && !ra3KindIs(own, wallTop))
			bits |= RA3PICK_ENEMY;
	}
	if (ra3KindIs(t, forceAttackable))
		bits = RA3PICK_FORCEATTACKABLE;
	if (ra3KindIs(t, clickThrough))
		bits = 0;
	if (ra3PickTypesOn() && obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_TARGETABLE))
		bits = RA3PICK_SCRIPTED;
	if (!ra3KindIs(own, bridge) && (obj->isEffectivelyDead() || (ra3KindIs(own, structure) && draw->getModelConditionFlags().test(MODELCONDITION_RUBBLE))))
		bits = 0;
	return bits;
}

/// (ABFD00: 0xA2, and what the command asks for) the bits an engine's pick asks for
static UnsignedInt ra3PickAsked(UnsignedInt pickType)
{
	return ((pickType & PICK_TYPE_SELECTABLE) ? 0xA2u : 0u) | (pickType & (PICK_TYPE_SHRUBBERY | PICK_TYPE_FORCEATTACKABLE));
}

/// (5E5E60) which of what is hit goes first: 0 one's own small thing, 1 one's own, 2 a small thing, 3 an enemy's, 4 the rest asked for; 5: none
static Int ra3PickOrder(UnsignedInt bits, UnsignedInt asked)
{
	if ((asked & 0x80) && (bits & 0xC2) == 0xC2)
		return 0;
	if ((asked & 0x80) && (bits & 0x82) == 0x82)
		return 1;
	if ((bits & 0x42) == 0x42)
		return 2;
	if ((bits & 0x0A) == 0x0A)
		return 3;
	return (bits & asked) != 0 ? 4 : 5;
}

/// (533050, E1) a bridge's middle piece or end cap stands for the bridge, while that is alive
static Drawable *ra3WholeBridge(Drawable *draw)
{
	static const Int s_segment = RA3GameObjectTemplate::kindOfBit("BRIDGE_SEGMENT"), s_endCap = RA3GameObjectTemplate::kindOfBit("BRIDGE_ENDCAP");
	static const char *old = getenv("CSE_RA3_PICK_BRIDGE_OLD");
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1') || !obj || !(ra3KindIs(obj->getTemplate(), s_segment) || ra3KindIs(obj->getTemplate(), s_endCap)))
		return draw;
	const Object *shell = RA3BridgeBuilderBehavior::shellOf(obj);
	return shell && !shell->isEffectivelyDead() && shell->getDrawable() ? shell->getDrawable() : draw;
}

/// (5E5E60: CE1A98, CE1A94) what moves faster than 1 a frame stays picked for seven looks that meet nothing: a plane is not lost at once
static Drawable *ra3PickLingers(Drawable *best)
{
	static DrawableID s_last = INVALID_DRAWABLE_ID;
	static Int s_left = 0;
	if (best != nullptr)
	{
		const Object *obj = best->getObject();
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
		const RA3Mover *mover = ai ? ai->getRA3Mover() : nullptr;
		const PhysicsBehavior *physics = obj ? obj->getPhysics() : nullptr;
		const Real speed = mover ? mover->getLoco().speed : physics ? physics->getVelocityMagnitude() : 0.0f;
		s_last = best->getID();
		s_left = speed > 1.0f ? 7 : 0;
		return best;
	}
	Drawable *last = s_left > 0 ? TheGameClient->findDrawableByID(s_last) : nullptr;
	s_left = last != nullptr ? s_left - 1 : 0;
	return last;
}

//-------------------------------------------------------------------------------------------------
/// (R10.9) where a segment (start + t dir, t 0..1) first meets a box (centre c, half sizes e) in the space of a drawable's
/// transform (its rotation and position, as the model is drawn: scale ignored); false: it does not
static bool segmentHitsBox(const Matrix3D &m, const float c[3], const float e[3], const Vector3 &start, const Vector3 &dir,
                           Real &t)
{
	// the segment in the box's space: each axis of the rotation (a column, normalised) . (p - position)
	float o[3], d[3];
	const float p[3] = {start.X - m[0][3], start.Y - m[1][3], start.Z - m[2][3]};
	const float v[3] = {dir.X, dir.Y, dir.Z};
	for (int i = 0; i < 3; ++i)
	{
		float axis[3] = {m[0][i], m[1][i], m[2][i]};
		const float len = sqrtf(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
		const float inv = len > 0 ? 1.0f / len : 1.0f;
		o[i] = (axis[0] * p[0] + axis[1] * p[1] + axis[2] * p[2]) * inv - c[i];
		d[i] = (axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2]) * inv;
	}
	float t0 = 0, t1 = 1;
	for (int i = 0; i < 3; ++i)
	{
		if (fabsf(d[i]) < 1e-9f)
		{
			if (o[i] < -e[i] || o[i] > e[i])
				return false;
			continue;
		}
		float a = (-e[i] - o[i]) / d[i], b = (e[i] - o[i]) / d[i];
		if (a > b)
		{
			const float s = a;
			a = b;
			b = s;
		}
		t0 = a > t0 ? a : t0;
		t1 = b < t1 ? b : t1;
		if (t0 > t1)
			return false;
	}
	t = t0;
	return true;
}

/// (9A2270, 939700 with 8F3850's matrix, E2) the box as large as the model is drawn, and where it then is
static bool segmentHitsSizedBox(const Matrix3D &m, const float c[3], const float e[3], float scale, const float origin[3],
                                const Vector3 &start, const Vector3 &dir, Real &t)
{
	if (scale == 1.0f || !RA3DrawableExtension::drawsAtItsScale())
		return segmentHitsBox(m, c, e, start, dir, t);
	const float centre[3] = {c[0] * scale, c[1] * scale, c[2] * scale}, extent[3] = {e[0] * scale, e[1] * scale, e[2] * scale};
	const Vector3 at = m.Get_Translation();
	Matrix3D placed = m;
	placed.Set_Translation(Vector3(origin[0] + (at.X - origin[0]) * scale, origin[1] + (at.Y - origin[1]) * scale, origin[2] + (at.Z - origin[2]) * scale));
	return segmentHitsBox(placed, centre, extent, start, dir, t);
}

//-------------------------------------------------------------------------------------------------
/// What a ray from the view meets first. (R10.9) Each drawable is the box of its model's rest pose where it is drawn
/// (without a model: its geometry's bounding sphere); and a unit met by the ray wins over a structure in front of it:
/// a structure's footprint is wide (Red Alert 3's geometry: a box 5 units high, its bounding sphere as wide as the
/// building and as high), and with spheres a peacekeeper by the barracks' corner was picked as the barracks
/// (R11.4) a drawable a pick of that type may hit where its snapshot is shown in the fog
static Bool ghostPickable(Drawable *draw, UnsignedInt pickType)
{
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (obj && ra3PickBitsOn())
		return ra3PickOrder(ra3PickBits(draw, obj), ra3PickAsked(pickType)) < 5;
	return obj && (pickTypes(draw, obj) & pickType) != 0;
}

/// CustomSageEngine (rules 4, E272 12-18, PICK_COLBOX: R52-34 = R52C-10 / -12, pkt52 9AE2C0 -> 9A3190 -> 9A2270 & 5E5E60 / 8EF5B0, E2)
static Bool ra3PickColBoxOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	// (perf) getenv is slow on Windows: read once; env vars are start-up settings
	static const char *v = getenv("CSE_RA3_PICK_COLBOX_OLD");
	return !(v != nullptr && v[0] == '1');
}

/// (E272, PICK_COLBOX: 8EF5B0 + 5E5E60, pkt52 E2) 5E5E60's class priority when PICK_TYPE_SELECTABLE is asked:
///   0 = own selectable monster / deployed mine / unmanned harvester (0xC2)
///   1 = own selectable (0x82)
///   2 = other's selectable monster / deployed mine / unmanned harvester (0x42)
///   3 = selectable enemy (0x0A)
///   4 = any other matching hit
static Int ra3PickClassRank(const Drawable *draw, const Object *obj, UnsignedInt pickType)
{
	if (draw && obj && ra3PickBitsOn())
		return ra3PickOrder(ra3PickBits(draw, obj), ra3PickAsked(pickType));
	if ((pickType & PICK_TYPE_SELECTABLE) == 0 || !draw || !obj || (pickTypes(draw, obj) & PICK_TYPE_SELECTABLE) == 0)
		return 4;
	const ThingTemplate *t = getSelectionTemplate(draw);
	int bitMonster = -1, bitDepMine = -1;
	for (const Sage::EnumName *e = Sage::KindOfNames; e && e->name; ++e)
	{
		if (strcmp(e->name, "MONSTER") == 0)
			bitMonster = e->value;
		else if (strcmp(e->name, "DEPLOYED_MINE") == 0)
			bitDepMine = e->value;
	}
	const Bool special40 = (t && ((bitMonster >= 0 && RA3GameObjectTemplate::of(t).hasKindOfBit(bitMonster)) ||
	                              (bitDepMine >= 0 && RA3GameObjectTemplate::of(t).hasKindOfBit(bitDepMine)) ||
	                              (t->isKindOf(KINDOF_HARVESTER) && obj->isDisabledByType(DISABLED_UNMANNED))));
	if (obj->isLocallyControlled())
		return special40 ? 0 : 1;
	if (special40)
		return 2;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (me && obj->getTeam() && me->getRelationship(obj->getTeam()) == ENEMIES)
		return 3;
	return 4;
}

Drawable *RA3ModelDraw::pick(const Vector3 &start, const Vector3 &end, Real *fraction, UnsignedInt pickType)
{
	const Bool colBoxOnly = ra3PickColBoxOn();
	Drawable *best = nullptr, *bestUnit = nullptr;
	Real bestT = 2, bestUnitT = 2;
	Int bestRank = 5;
	const Vector3 dir = end - start;
	const Real dd = dir * dir;
	if (dd <= 0)
		return nullptr;
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
	{
		if (d->m_visibleFrame + 2 < s_frame || d->m_obscured)
			continue;
		Drawable *draw = d->getDrawable();
		const Object *obj = draw ? draw->getObject() : nullptr;
		if (!draw || !obj || draw->isDrawableEffectivelyHidden() || !ghostPickable(draw, pickType))
			continue;
		const Runtime *rt = static_cast<const Runtime *>(d->m_runtime);
		// CustomSageEngine (rules 4, E260 12-14, the fourth cycle's no. 10 DRAW_PICKABLE: R51-89, 8EF5B0 ends with "UseFiringArcRotation or not
		// Selectable -> 0" and 8E9980 (setSelectable) the same, E2: the airfields' parking draws, Selectable false) such a draw module is
		// not picked (the object's other draws still are). The Mirage tank's field draw is pickable in the original too (E2): as it is.
		// CSE_RA3_DRAW_PICKABLE_OLD=1 (and rules 2 / 3): every draw, as before
		if (rt && rt->states && rt->states->unpickable && ra3DrawPickableOn())
			continue;
		const RA3Render::Model *model = rt ? rt->model : nullptr;
		Real t = 2;
		if (colBoxOnly)
		{
			// (E272, PICK_COLBOX: 9A3190 -> 9A2270 -> 939700, E2) only W3DCollisionBox sub-objects participate; a model without one
			// (Mirage EXCloakingField, airfield doors/lights/FX, or a modelless drawable) never blocks a click
			const size_t nBox = model ? model->collisionBoxCount() : 0;
			if (nBox == 0)
				continue;
			Bool anyHit = FALSE;
			for (size_t bi = 0; bi < nBox; ++bi)
			{
				const RA3Render::Model::CollisionBox *cb = model->collisionBox(bi);
				if (!cb)
					continue;
				Matrix3D boxMtx = d->m_transform;
				if (rt && cb->bone < rt->pivots.size())
					boxMtx = toMatrix3D(rt->pivots[cb->bone]);
				Real bt = 2;
				if (segmentHitsSizedBox(boxMtx, cb->center, cb->extent, rt ? rt->scale : 1.0f, rt ? rt->scaleOrigin : cb->center, start, dir, bt) && bt < t)
				{
					t = bt;
					anyHit = TRUE;
				}
			}
			if (!anyHit)
				continue;
			const Int rank = ra3PickClassRank(draw, obj, pickType);
			if (rank < bestRank || (rank == bestRank && t < bestT))
			{
				bestRank = rank;
				bestT = t;
				best = draw;
			}
			continue;
		}
		if (model)
		{
			if (!segmentHitsSizedBox(d->m_transform, model->center, model->extent, rt->scale, rt->scaleOrigin, start, dir, t))
				continue;
		}
		else
		{
			const GeometryInfo &g = obj->getGeometryInfo();
			const Coord3D *pos = obj->getPosition();
			const Real height = g.getMaxHeightAbovePosition();
			const Vector3 c(pos->x, pos->y, pos->z + height / 2);
			Real r = g.getBoundingSphereRadius();
			if (r < 1)
				r = 1;
			// |start + t dir - c| = r
			const Vector3 oc = start - c;
			const Real b = oc * dir, cc = oc * oc - r * r;
			const Real disc = b * b - dd * cc;
			if (disc < 0)
				continue;
			t = (-b - sqrtf(disc)) / dd;
			if (t < 0 || t > 1)
				continue;
		}
		if (t < bestT)
		{
			bestT = t;
			best = draw;
		}
		if (!obj->isKindOf(KINDOF_STRUCTURE) && t < bestUnitT)
		{
			bestUnitT = t;
			bestUnit = draw;
		}
	}
	// (R11.4) a building in the fog is picked where the player last saw it (its drawable is not drawn; it may have
	// changed since)
	{
		Real ghostT = colBoxOnly ? 2.0f : bestT;
		if (Drawable *ghost = RA3GhostSnapshot::pick(start, dir, ghostT, ghostPickable, pickType))
		{
			if (!colBoxOnly)
			{
				best = ghost;
				bestT = ghostT;
			}
			else
			{
				const Object *gObj = ghost->getObject();
				const Int gRank = ra3PickClassRank(ghost, gObj, pickType);
				if (gRank < bestRank || (gRank == bestRank && ghostT < bestT))
				{
					bestRank = gRank;
					bestT = ghostT;
					best = ghost;
				}
			}
		}
	}
	if (!colBoxOnly && bestUnit)
	{
		best = bestUnit;
		bestT = bestUnitT;
	}
	if (colBoxOnly && (pickType & PICK_TYPE_SELECTABLE) != 0 && ra3PickBitsOn())
	{
		Drawable *const met = ra3WholeBridge(best);
		best = ra3PickLingers(met);
		if (best != met)
			bestT = 1.0f;
	}
	if (best && fraction)
		*fraction = bestT;
	return best;
}

//-------------------------------------------------------------------------------------------------
/// (R10.16) the game's weapon slot (WeaponSetUpdate: its slot ID and the weapon's Ordering) of one of a GameObject's
/// weapons, by the engine's weapon (RA3_<WeaponTemplate>); false: none of its slots has it. Per object kind and weapon once
static bool ra3SlotOfWeapon(uint32_t gameObjectId, const WeaponTemplate *wt, Int &slotId, Int &ordering)
{
	static std::map<std::pair<uint32_t, const WeaponTemplate *>, std::pair<Int, Int>> known[2];
	const int slotIdx = SageAssetManager::activeIsRau() ? 1 : 0;
	SageAssetManager *mgr = SageAssetManager::active();
	const auto key = std::make_pair(gameObjectId, wt);
	auto it = known[slotIdx].find(key);
	if (it == known[slotIdx].end())
	{
		std::pair<Int, Int> found(-1, -1);
		const std::string name = Sage::stripDefinitionPrefix(wt ? wt->getName().str() : "");
		const uint32_t want = Sage::instanceHash(name.c_str());
		const Sage::Asset *go = mgr ? mgr->find(Sage::hash("GameObject"), gameObjectId) : nullptr;
		auto refId = [](const Sage::TokenObject &m, const char *field, const char *type) -> uint32_t
		{
			const uint32_t off = m.offset(field);
			if (!off || !m.asset())
				return 0;
			const uint32_t v = m.u32At(off);
			const Sage::Asset &a = *m.asset();
			if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
				return a.refs[v - 1].instanceId;
			return v;
		};
		if (go && go->data && wt)
			for (const Sage::TokenObject &m : Sage::TokenObject::root(*go).list("Behaviors"))
			{
				if (!m.isType("WeaponSetUpdate"))
					continue;
				for (const char *kind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
					for (const Sage::TokenObject &slot : m.list(kind))
						for (const Sage::TokenObject &w : slot.list("Weapon"))
							if (found.first < 0 && refId(w, "Template", "WeaponTemplate") == want)
								found = std::make_pair((Int)slot.getU32("ID"), (Int)w.getInt("Ordering"));
			}
		it = known[slotIdx].emplace(key, found).first;
	}
	slotId = it->second.first;
	ordering = it->second.second;
	return slotId >= 0;
}

//-------------------------------------------------------------------------------------------------
/// (rules 4, E148 12-04, DRW-2: 6F7CE0 / 723E10 / 8805C0) whether a GameObject's weapon slot of that ID is a turret's
/// (WeaponSlotTurret, WeaponSlotHierarchicalTurret: it has a TurretAI), not a hardpoint's. Per object kind and slot once
static bool ra3SlotIsTurret(uint32_t gameObjectId, Int slotId)
{
	static std::map<std::pair<uint32_t, Int>, bool> known[2];
	const int slotIdx = SageAssetManager::activeIsRau() ? 1 : 0;
	SageAssetManager *mgr = SageAssetManager::active();
	const auto key = std::make_pair(gameObjectId, slotId);
	auto it = known[slotIdx].find(key);
	if (it != known[slotIdx].end())
		return it->second;
	bool turret = false;
	const Sage::Asset *go = mgr ? mgr->find(Sage::hash("GameObject"), gameObjectId) : nullptr;
	if (go && go->data)
		for (const Sage::TokenObject &m : Sage::TokenObject::root(*go).list("Behaviors"))
		{
			if (!m.isType("WeaponSetUpdate"))
				continue;
			for (const char *kind : {"WeaponSlotTurret", "WeaponSlotHierarchicalTurret"})
				for (const Sage::TokenObject &slot : m.list(kind))
					if ((Int)slot.getU32("ID") == slotId)
						turret = true;
		}
	known[slotIdx][key] = turret;
	return turret;
}

static bool rauOrderingInSlot(uint32_t gameObjectId, Int wantSlotId, const WeaponTemplate *wt, Int &ordering);

Int RA3ModelDraw::engineSlotNow(const RA3ModelDrawModuleData *d, const Object *obj, Int slotId, Int ordering)
{
	if (!d || !obj || d->m_gameObject.isEmpty())
		return -1;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const char *sickleOld = CSE_LOGIC_ENV("CSE_RA3_SICKLE_MULTITURRET_OLD");
	const bool exactSlotId = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(sickleOld != nullptr && sickleOld[0] == '1');
	if (exactSlotId && slotId > 0)
	{
		// CustomSageEngine (Soviet Playtest-20 S4): when multiple slots share the same WeaponTemplate (e.g. Sickle slots 1, 2, 3 all use
		// SovietAntiInfantryVehicleChaingun), ra3SlotOfWeapon collapsed all 3 onto slotId=1 so turrets 2 and 3 never fired FX/tracers!
		for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
		{
			const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)s);
			if (w && RA3WeaponSet::of(obj).getRA3SlotIdOf((WeaponSlotType)s) == slotId)
			{
				Int ord = -1;
				if (ordering < 0 || (rauOrderingInSlot(idOf(d->m_gameObject), slotId, w->getTemplate(), ord) && ord == ordering))
					return s;
			}
		}
	}
	for (Int s = 0; s < RA3ModelDrawModuleData::MAX_WEAPON_SLOTS; ++s)
	{
		const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)s);
		Int id = -1, ord = -1;
		if (w && ra3SlotOfWeapon(idOf(d->m_gameObject), w->getTemplate(), id, ord) && id == slotId && (ordering < 0 || ord == ordering))
			return s;
	}
	return -1;
}

static bool rauOrderingInSlot(uint32_t gameObjectId, Int wantSlotId, const WeaponTemplate *wt, Int &ordering)
{
	if (wantSlotId <= 0 || !wt)
		return false;
	static std::map<std::tuple<uint32_t, Int, const WeaponTemplate *>, Int> known[2];
	const int slotIdx = SageAssetManager::activeIsRau() ? 1 : 0;
	SageAssetManager *mgr = SageAssetManager::active();
	const auto key = std::make_tuple(gameObjectId, wantSlotId, wt);
	auto it = known[slotIdx].find(key);
	if (it == known[slotIdx].end())
	{
		Int found = -1;
		const std::string name = Sage::stripDefinitionPrefix(wt->getName().str());
		const uint32_t want = Sage::instanceHash(name.c_str());
		const Sage::Asset *go = mgr ? mgr->find(Sage::hash("GameObject"), gameObjectId) : nullptr;
		auto refId = [](const Sage::TokenObject &m, const char *field, const char *type) -> uint32_t
		{
			const uint32_t off = m.offset(field);
			if (!off || !m.asset())
				return 0;
			const uint32_t v = m.u32At(off);
			const Sage::Asset &a = *m.asset();
			if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
				return a.refs[v - 1].instanceId;
			return v;
		};
		if (go && go->data)
			for (const Sage::TokenObject &m : Sage::TokenObject::root(*go).list("Behaviors"))
			{
				if (!m.isType("WeaponSetUpdate"))
					continue;
				for (const char *kind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
					for (const Sage::TokenObject &slot : m.list(kind))
						if ((Int)slot.getU32("ID") == wantSlotId)
							for (const Sage::TokenObject &w : slot.list("Weapon"))
								if (found < 0 && refId(w, "Template", "WeaponTemplate") == want)
									found = (Int)w.getInt("Ordering");
			}
		it = known[slotIdx].emplace(key, found).first;
	}
	ordering = it->second;
	return ordering >= 0;
}

void RA3ModelDraw::ra3Weapon(WeaponSlotType wslot, Int &slotId, Int &ordering) const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	// (R10.16, the user's issue 20) the weapon in that engine slot now, where the game's weapon set has it: a weapon set
	// of another status puts another weapon in an engine slot (the Guardian tank's painter, the game's SECONDARY_WEAPON,
	// is the engine's PRIMARY while it paints: from its FX_Laser bone, not the cannon's muzzle)
	// CSE_RA3_WEAPONBONES_OLD=1: the bones as before R10.16 (the engine slot's weapon of the default set; a state with
	// no turret of its own has none), to compare
	const bool before = CSE_LOGIC_ENV("CSE_RA3_WEAPONBONES_OLD") && CSE_LOGIC_ENV("CSE_RA3_WEAPONBONES_OLD")[0] == '1';
	const Object *obj = getDrawable() && !before ? getDrawable()->getObject() : nullptr;
	// (2026-10-29, the user's issue) a special ability's weapon this object is firing now: from the game's slot the ability
	// names (RA3DrawableExtension::firingSlot: the carrier's EMP missile from slot 2, RunwayTakeOff)
	const Int *firing = RA3DrawableExtension::firingSlot();
	if (obj && firing[0] >= 0 && (ObjectID)firing[2] == obj->getID())
	{
		slotId = firing[0];
		ordering = firing[1];
		return;
	}
	if (obj && TheGlobalData->m_ra3Only && d->m_gameObject.isNotEmpty())
		if (const Weapon *w = obj->getWeaponInWeaponSlot(wslot))
		{
			const Int wantSlotId = RA3AIUpdateInterface::rauMultiTurretOn(obj) ? RA3WeaponSet::of(obj).getRA3SlotIdOf(wslot) : -1;
			if (wantSlotId > 0 && rauOrderingInSlot(idOf(d->m_gameObject), wantSlotId, w->getTemplate(), ordering))
			{
				slotId = wantSlotId;
				return;
			}
			if (ra3SlotOfWeapon(idOf(d->m_gameObject), w->getTemplate(), slotId, ordering))
				return;
		}
	if ((Int)wslot >= 0 && (Int)wslot < d->m_weaponSlotCount)
	{
		slotId = d->m_weaponSlotId[wslot];
		ordering = d->m_weaponOrdering[wslot];
		return;
	}
	// (without WeaponSlots: the engine slot's weapon in RA3 slot 1)
	slotId = 1;
	ordering = (Int)wslot;
}

//-------------------------------------------------------------------------------------------------
/** Where a weapon's projectiles start: its WeaponLaunchBone in the rest pose of the model of the state
	* for these conditions, in the object's space; and the turret's pivots, which the logic turns it about.
	* Read by the logic, so nothing here depends on what the client draws. */
//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::getProjectileLaunchOffset(const ModelConditionFlags& condition, WeaponSlotType wslot, Int specificBarrelToUse,
	Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const
{
	if (turretRotPos)
		turretRotPos->zero();
	if (turretPitchPos)
		turretPitchPos->zero();
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	if (d->m_gameObject.isEmpty() || d->m_drawModule < 0)
		return FALSE;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	if (!ds || ds->isProp)
		return FALSE;
	const int st = bestState(ds->models, stateConditions(condition));
	if (st < 0)
		return FALSE;
	const ModelState &ms = ds->models[st];
	// (rules 4, E148 12-04, DRW-1) the launch bones in the logic's pose (the rest pose: CSE_RA3_PRISTINEFRAME_OLD=1)
	const RestPose *rp = logicPose(*ds, ms, logicAnimConditions(getDrawable(), condition));
	if (!rp)
		return FALSE;
	if (tur != TURRET_INVALID)
	{
		const int turret = rp->find(ms.turret), pitch = rp->find(ms.pitch);
		if (turret >= 0 && turretRotPos)
		{
			turretRotPos->x = rp->pivots[turret].t[0];
			turretRotPos->y = rp->pivots[turret].t[1];
			turretRotPos->z = rp->pivots[turret].t[2];
		}
		if (pitch >= 0 && turretPitchPos)
		{
			turretPitchPos->x = rp->pivots[pitch].t[0];
			turretPitchPos->y = rp->pivots[pitch].t[1];
			turretPitchPos->z = rp->pivots[pitch].t[2];
		}
	}
	Int slotId = 1, ordering = 0;
	ra3Weapon(wslot, slotId, ordering);
	// (rules 4, E148 12-04, DRW-3: 8F40F0) the original's table, cell by cell (CSE_RA3_LAUNCHBONE_SLOT_OLD=1: the lists as before)
	if (ra3LaunchSlotOn())
	{
		Matrix3D m(true);
		std::string used;
		const int got = tableBone(ms.launchTable, slotId, ordering, specificBarrelToUse, *rp, m, &used);
		if (got < 0)
			return FALSE;
		if (launchPos)
			*launchPos = m;
		if (got > 0)
			logPristine(*ds, st, ms, logicAnimConditions(getDrawable(), condition), used);
		return TRUE;
	}
	std::vector<int> pivots;
	weaponPivots(ms.launchBones, slotId, ordering, *rp, pivots);
	if (pivots.empty())
		return FALSE;
	if (specificBarrelToUse < 0 || specificBarrelToUse >= (Int)pivots.size())
		specificBarrelToUse = 0;
	const RA3Render::Xform &bone = rp->pivots[pivots[specificBarrelToUse]];
	{
		// (rules 4, E148 12-04, DRW-1) CSE_RA3_PRISTINE_LOG=1
		logPristine(*ds, st, ms, logicAnimConditions(getDrawable(), condition), Sage::hashName(rp->names[pivots[specificBarrelToUse]]).c_str());
	}
	if (launchPos)
		*launchPos = toMatrix3D(bone);
	// CSE_RA3_BONES=1: each weapon's launch bone in the log (once per state, slot and barrel)
	static const bool logBones = getenv("CSE_RA3_BONES") && getenv("CSE_RA3_BONES")[0] == '1';
	if (logBones)
	{
		static std::set<std::string> s_logged;
		char key[256];
		snprintf(key, sizeof(key), "%s state %d slot %d barrel %d", ds->name.c_str(), st, (int)wslot, specificBarrelToUse);
		if (s_logged.insert(key).second)
		{
			fprintf(stderr, "[ra3draw] launch %s: RA3 slot %d weapon %d, %d barrels, at %.1f %.1f %.1f\n", key, slotId, ordering,
			        (int)pivots.size(), bone.t[0], bone.t[1], bone.t[2]);
			fflush(stderr);
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (R5.8) Bones <prefix>01, <prefix>02... (up to the first one missing; <prefix> alone for startIndex 0) in the rest
	* pose of the model of the state for these conditions, in the object's space: where a garrison's passengers fire
	* from (BONEGARRISON01...). Read by the logic, like the launch bones. */
//-------------------------------------------------------------------------------------------------
Int RA3ModelDraw::getRestBonePositions(const ModelConditionFlags& condition, const char* boneNamePrefix, Int startIndex,
	Coord3D* positions, Matrix3D* transforms, Int maxBones) const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	if (!boneNamePrefix || d->m_gameObject.isEmpty() || d->m_drawModule < 0 || maxBones <= 0)
		return 0;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	if (!ds || ds->isProp)
		return 0;
	const int st = bestState(ds->models, stateConditions(condition));
	// CustomSageEngine (rules 4, E154 12-05, the package 10 A1: DRWD-2 / DRWP2; 8EDC30 / 9A4310, E1; R46T-9 / -10, E3) in the logic's pose, as
	// the launch bones since 4A (logicPose: the first matching animation state's first animation at its FrameForPristineBonePositions;
	// a building just put down: its rising animation's frame 0, under the ground, as the original's B-3). CSE_RA3_RESTBONE_FRAME_OLD=1:
	// the rest pose, as before
	const ModelConditionFlags animNow = logicAnimConditions(getDrawable(), condition);
	const RestPose *rp = st >= 0 ? (ra3RestBoneFrameOn() ? logicPose(*ds, ds->models[st], animNow) : restPose(ds->models[st].container))
								 : nullptr;
	const bool publicOnly = ra3PublicBonesOn();	// (rules 4, E154 12-05, the package 10 A3: DRW-4)
	if (!rp)
		return 0;
	Int count = 0;
	const Int last = startIndex == 0 ? 0 : 99;
	for (Int i = startIndex; i <= last && count < maxBones; ++i)
	{
		char name[256];
		if (i == 0)
			snprintf(name, sizeof(name), "%s", boneNamePrefix);
		else
			snprintf(name, sizeof(name), "%s%02d", boneNamePrefix, i);
		const int pivot = rp->find(name);
		// (rules 4, E154 12-05, the package 10 A3: DRW-4; 9003F0, E1) a bone that is not public is not found (CSE_RA3_PUBLIC_LOG=1)
		const bool hidden = pivot >= 0 && !isPublicBone(ds->models[st], name);
		if (hidden)
			logHidden(*ds, st, name, publicOnly);
		if (pivot < 0 || (hidden && publicOnly))
			break;
		logPristine(*ds, st, ds->models[st], animNow, name);	// (rules 4, E154 12-05, A1) CSE_RA3_PRISTINE_LOG=1
		const Matrix3D m = toMatrix3D(rp->pivots[pivot]);
		if (transforms)
			transforms[count] = m;
		if (positions)
		{
			const Vector3 t = m.Get_Translation();
			positions[count].set(t.X, t.Y, t.Z);
		}
		++count;
	}
	// CSE_RA3_BONES=1: the fire points found (once per state and prefix)
	static const bool logBones = getenv("CSE_RA3_BONES") && getenv("CSE_RA3_BONES")[0] == '1';
	if (logBones)
	{
		static std::set<std::string> s_logged;
		char key[256];
		snprintf(key, sizeof(key), "%s state %d %s", ds->name.c_str(), st, boneNamePrefix);
		if (s_logged.insert(key).second)
		{
			fprintf(stderr, "[ra3draw] bones %s: %d\n", key, (int)count);
			fflush(stderr);
		}
	}
	return count;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E154 12-05, the package 10 A2: DRW-9) see WeaponBoneDrawInterface */
//-------------------------------------------------------------------------------------------------
Int RA3ModelDraw::getDrawIndex() const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	return d->m_gameObject.isEmpty() ? -1 : d->m_drawModule;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200, E1) as getRestBonePositions, the state and the animation state
	* picked by the conditions as given (all-zero: the defaults), in the logic's pose (DRW-1; the rest pose with
	* CSE_RA3_PRISTINEFRAME_OLD=1); the public names as A3 */
//-------------------------------------------------------------------------------------------------
Int RA3ModelDraw::getRestBonePositionsFor(const ModelConditionFlags& condition, const char* boneNamePrefix, Int startIndex,
	Coord3D* positions, Matrix3D* transforms, Int maxBones) const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	if (!boneNamePrefix || d->m_gameObject.isEmpty() || d->m_drawModule < 0 || maxBones <= 0)
		return 0;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	if (!ds || ds->isProp)
		return 0;
	const ModelConditionFlags now = stateConditions(condition);
	const int st = bestState(ds->models, now);
	const RestPose *rp = st >= 0 ? logicPose(*ds, ds->models[st], now) : nullptr;
	if (!rp)
		return 0;
	const bool publicOnly = ra3PublicBonesOn();
	Int count = 0;
	const Int last = startIndex == 0 ? 0 : 99;
	for (Int i = startIndex; i <= last && count < maxBones; ++i)
	{
		char name[256];
		if (i == 0)
			snprintf(name, sizeof(name), "%s", boneNamePrefix);
		else
			snprintf(name, sizeof(name), "%s%02d", boneNamePrefix, i);
		const int pivot = rp->find(name);
		const bool hidden = pivot >= 0 && !isPublicBone(ds->models[st], name);
		if (hidden)
			logHidden(*ds, st, name, publicOnly);
		if (pivot < 0 || (hidden && publicOnly))
			break;
		logPristine(*ds, st, ds->models[st], now, name);
		const Matrix3D m = toMatrix3D(rp->pivots[pivot]);
		if (transforms)
			transforms[count] = m;
		if (positions)
		{
			const Vector3 t = m.Get_Translation();
			positions[count].set(t.X, t.Y, t.Z);
		}
		++count;
	}
	return count;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E154 12-05, the package 10 A3: DRW-4) see WeaponBoneDrawInterface */
//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::chainsModules() const
{
	return ra3PublicBonesOn() ? TRUE : FALSE;
}

//-------------------------------------------------------------------------------------------------
/** How many barrels a weapon has: its launch bones in the state now (0: none, the object's origin). */
//-------------------------------------------------------------------------------------------------
Int RA3ModelDraw::getBarrelCount(WeaponSlotType wslot) const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	const Drawable *draw = getDrawable();
	if (!draw || d->m_gameObject.isEmpty() || d->m_drawModule < 0)
		return 0;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	if (!ds || ds->isProp)
		return 0;
	const int st = bestState(ds->models, stateConditions(draw->getModelConditionFlags()));
	const RestPose *rp = st >= 0 ? restPose(ds->models[st].container) : nullptr;
	if (!rp)
		return 0;
	Int slotId = 1, ordering = 0;
	ra3Weapon(wslot, slotId, ordering);
	// (rules 4, E148 12-04, DRW-3 / DRW-6: 90A790 / 8F7A40) CSE_RA3_LAUNCHBONE_SLOT_OLD=1: the launch bones' count as before
	if (ra3LaunchSlotOn())
		return tableBarrels(ds->models[st], slotId, ordering, *rp);
	std::vector<int> pivots;
	weaponPivots(ds->models[st].launchBones, slotId, ordering, *rp, pivots);
	return (Int)pivots.size();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E148 12-04, DRW-2: 8F40F0 8F425C, 6F7CE0 / 723E10; r45_result_B 2-(a), t24 E3): whether this module gives
	* the weapon's launch bone (its state's table, or its list: CSE_RA3_LAUNCHBONE_SLOT_OLD=1) and turns it: its state has a Turret
	* entry whose TurretID is the weapon's slot ID, and that slot of the WeaponSetUpdate is a turret's (WeaponSlotTurret,
	* WeaponSlotHierarchicalTurret: a TurretAI; a hardpoint has none). The turret bone in the logic's pose (DRW-1). */
//-------------------------------------------------------------------------------------------------
Int RA3ModelDraw::getLaunchTurretPivot(const ModelConditionFlags& condition, WeaponSlotType wslot, Coord3D* turretPos) const
{
	if (turretPos)
		turretPos->zero();
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	if (d->m_gameObject.isEmpty() || d->m_drawModule < 0)
		return -1;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	if (!ds || ds->isProp)
		return -1;
	const ModelConditionFlags now = stateConditions(condition);
	const int st = bestState(ds->models, now);
	if (st < 0)
		return -1;
	const ModelState &ms = ds->models[st];
	const RestPose *rp = logicPose(*ds, ms, logicAnimConditions(getDrawable(), condition));
	if (!rp)
		return -1;
	Int slotId = 1, ordering = 0;
	ra3Weapon(wslot, slotId, ordering);
	if (ra3LaunchSlotOn())
	{
		Matrix3D m(true);
		if (tableBone(ms.launchTable, slotId, ordering, 0, *rp, m) < 0)
			return -1;
	}
	else
	{
		std::vector<int> pivots;
		weaponPivots(ms.launchBones, slotId, ordering, *rp, pivots);
		if (pivots.empty())
			return -1;
	}
	// CustomSageEngine (rules 4, E243 12-13, V1 TURRET_MERGE) the original's merged table (CSE_RA3_TURRET_MERGE_OLD=1: the state's own, as before)
	for (const std::pair<Int, std::string> &t : (ms.hasMerged && ra3TurretMergeOn() ? ms.turretsMerged : ms.turrets))
		if (t.first == slotId)
		{
			if (!ra3SlotIsTurret(idOf(d->m_gameObject), slotId))
				return 0;
			const int p = rp->find(t.second);
			if (p >= 0 && turretPos)
			{
				turretPos->x = rp->pivots[p].t[0];
				turretPos->y = rp->pivots[p].t[1];
				turretPos->z = rp->pivots[p].t[2];
			}
			return 1;
		}
	return 0;
}

//-------------------------------------------------------------------------------------------------
/** A weapon's bone in the world now: its WeaponFireFXBone (else its launch bone) where the model was last
	* drawn (with its turret and animation), or its rest pose on the drawable when it has not been drawn. */
//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::weaponBone(WeaponSlotType wslot, Int barrel, Matrix3D &out) const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	const Drawable *draw = getDrawable();
	if (!draw || d->m_gameObject.isEmpty() || d->m_drawModule < 0)
		return FALSE;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	const int st = ds ? bestState(ds->models, stateConditions(draw->getModelConditionFlags())) : -1;
	const RestPose *rp = st >= 0 ? restPose(ds->models[st].container) : nullptr;
	if (!rp)
		return FALSE;
	const ModelState &ms = ds->models[st];
	Int slotId = 1, ordering = 0;
	ra3Weapon(wslot, slotId, ordering);
	std::vector<int> pivots;
	weaponPivots(ms.fireFXBones, slotId, ordering, *rp, pivots);
	if (pivots.empty())
		weaponPivots(ms.launchBones, slotId, ordering, *rp, pivots);
	if (pivots.empty())
		return FALSE;
	pivotWorld(ms.container, pivots[barrel >= 0 && barrel < (Int)pivots.size() ? barrel : 0], out);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::namedBone(const char *bone, Matrix3D &out) const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	const Drawable *draw = getDrawable();
	if (!draw || !bone || !bone[0] || d->m_gameObject.isEmpty() || d->m_drawModule < 0)
		return FALSE;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	const int st = ds ? bestState(ds->models, stateConditions(draw->getModelConditionFlags())) : -1;
	const RestPose *rp = st >= 0 ? restPose(ds->models[st].container) : nullptr;
	const int pivot = rp ? rp->find(bone) : -1;
	if (pivot < 0)
		return FALSE;
	const Runtime *r = static_cast<const Runtime *>(m_runtime);
	if (r && r->poseFrame + 2 >= s_frame && r->model && r->model->container &&
	    r->model->container->instanceId == ds->models[st].container && pivot < (int)r->pivots.size())
		out = toMatrix3D(r->pivots[pivot]);
	else
		out.mul(*draw->getTransformMatrix(), toMatrix3D(rp->pivots[pivot]));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::fireFXBone(WeaponSlotType wslot, Int barrel, Matrix3D &out) const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	const Drawable *draw = getDrawable();
	if (!draw || d->m_gameObject.isEmpty() || d->m_drawModule < 0)
		return FALSE;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	const int st = ds ? bestState(ds->models, stateConditions(draw->getModelConditionFlags())) : -1;
	const RestPose *rp = st >= 0 ? restPose(ds->models[st].container) : nullptr;
	if (!rp)
		return FALSE;
	Int slotId = 1, ordering = 0;
	ra3Weapon(wslot, slotId, ordering);
	const int pivot = fireFXPivot(ds->models[st], slotId, ordering, barrel, *rp);
	if (pivot < 0)
		return FALSE;
	if (draw->isDrawableEffectivelyHidden() && draw->getObject())
		out = *draw->getObject()->getTransformMatrix();
	else
		pivotWorld(ds->models[st].container, pivot, out);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** where a bone of the model is now: as it was last drawn, or its rest pose on the drawable when it has not been */
void RA3ModelDraw::pivotWorld(UnsignedInt container, Int pivot, Matrix3D &out) const
{
	const Drawable *draw = getDrawable();
	const Runtime *r = static_cast<const Runtime *>(m_runtime);
	if (r && r->poseFrame + 2 >= s_frame && r->model && r->model->container && r->model->container->instanceId == container &&
	    pivot < (int)r->pivots.size())
	{
		out = toMatrix3D(r->pivots[pivot]);
		// (R10.18) where it is drawn when shrunk
		if (r->scale != 1.0f)
		{
			const Vector3 p = out.Get_Translation();
			out.Set_Translation(Vector3(r->scaleOrigin[0] + (p.X - r->scaleOrigin[0]) * r->scale,
			                            r->scaleOrigin[1] + (p.Y - r->scaleOrigin[1]) * r->scale,
			                            r->scaleOrigin[2] + (p.Z - r->scaleOrigin[2]) * r->scale));
		}
	}
	else
	{
		const RestPose *rp = restPose(container);
		out.mul(*draw->getTransformMatrix(), toMatrix3D(rp->pivots[pivot]));
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::weaponBoneWorld(const Drawable *draw, WeaponSlotType wslot, Int barrel, Matrix3D &out)
{
	if (draw)
		for (const DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (const WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
				if (static_cast<const RA3ModelDraw *>(wi)->weaponBone(wslot, barrel, out))
					return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (8F43E0, E1) the cell of its slot ID and WeaponSlotType in the state's table, that bone or its numbered one of the barrel, as the model stands */
Bool RA3ModelDraw::launchBone(WeaponSlotType wslot, Int barrel, Matrix3D &out) const
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	const Drawable *draw = getDrawable();
	if (!draw || d->m_gameObject.isEmpty() || d->m_drawModule < 0)
		return FALSE;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	const int st = ds ? bestState(ds->models, stateConditions(draw->getModelConditionFlags())) : -1;
	const RestPose *rp = st >= 0 ? restPose(ds->models[st].container) : nullptr;
	if (!rp)
		return FALSE;
	Int slotId = 1, ordering = 0;
	ra3Weapon(wslot, slotId, ordering);
	Matrix3D rest(true);
	std::string used;
	if (tableBone(ds->models[st].launchTable, slotId, ordering, barrel, *rp, rest, &used) <= 0)
		return FALSE;
	pivotWorld(ds->models[st].container, rp->find(used), out);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::launchBoneWorld(const Drawable *draw, WeaponSlotType wslot, Int barrel, Matrix3D &out)
{
	if (draw)
		for (const DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (const WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
				if (static_cast<const RA3ModelDraw *>(wi)->launchBone(wslot, barrel, out))
					return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::boneWorld(const Drawable *draw, const char *bone, Matrix3D &out)
{
	if (draw)
		for (const DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
			if (const WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
				if (static_cast<const RA3ModelDraw *>(wi)->namedBone(bone, out))
					return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (R6.5) a part of the drawable's RA3 model shown or hidden for good (Drawable::showSubObject: SubObjectsUpgrade) */
//-------------------------------------------------------------------------------------------------
extern Drawable *(*TheRA3PickQuery)(const Coord3D *start, const Coord3D *end, UnsignedInt pickType);

Drawable *RA3ModelDraw::scenarioPick(const Coord3D *start, const Coord3D *end, UnsignedInt pickType)
{
	if (!start || !end)
		return nullptr;
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
	{
		Drawable *draw = d->getDrawable();
		if (!draw || draw->isDrawableEffectivelyHidden())
			continue;
		if (const Matrix3D *mtx = draw->getTransformMatrix())
			d->doDrawModule(mtx);
		d->poseNow();
	}
	Real frac = 1.0f;
	return RA3ModelDraw::pick(Vector3(start->x, start->y, start->z), Vector3(end->x, end->y, end->z), &frac, pickType);
}

namespace
{
Drawable *scenarioPickRA3(const Coord3D *start, const Coord3D *end, UnsignedInt pickType)
{
	return RA3ModelDraw::scenarioPick(start, end, pickType);
}

void showSubObjectRA3(Drawable *draw, const AsciiString &name, Bool show)
{
	if (!draw || name.isEmpty())
		return;
	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
			static_cast<RA3ModelDraw *>(wi)->showPart(name.str(), show);
}

void onConstructionCompleteRA3(Drawable *draw)
{
	if (!draw)
		return;
	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
			static_cast<RA3ModelDraw *>(wi)->onConstructionComplete();
}

/// (E153 12-05, package 9B Lua: LUA-3) the first RA3 model's answer (1 shown, 0 hidden, -1 never set)
Int subObjectShownRA3(const Drawable *draw, const AsciiString &name)
{
	if (!draw || name.isEmpty())
		return -1;
	for (const DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (const WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
		{
			const Int ans = static_cast<const RA3ModelDraw *>(wi)->partShown(name.str());
			if (ans >= 0)
				return ans;
		}
	return -1;
}

void destructionVisualRA3(Drawable *draw, Int drawIndex, const char *name, Bool isBone, Bool show)
{
	if (!draw || !name || !name[0])
		return;
	RA3ModelDraw *target = nullptr;
	RA3ModelDraw *fallback = nullptr;
	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
		{
			RA3ModelDraw *md = static_cast<RA3ModelDraw *>(wi);
			if (!fallback)
				fallback = md;
			if (drawIndex >= 0 && md->getDrawIndex() == drawIndex)
			{
				target = md;
				break;
			}
		}
	if (!target)
		target = fallback;
	if (!target)
		return;
	if (isBone)
	{
		target->setDestructionBone(name, show);
	}
	else if (target->hasSubObject(name))
	{
		// 0x6E1C40 -> 0x99E450: only toggles FillerMesh if the model actually contains that sub-object (v8 >= 0).
		target->showPart(name, show);
	}
}

/// (0x00777400, E1) the velocity to the first of its draw modules that is a wreck's (W3DDynamicsDraw, 0x00908110)
void dynamicsFlingRA3(Drawable *draw, const Coord3D &velocity)
{
	if (!draw || !dynamicsAsOriginal())
		return;
	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
			if (static_cast<RA3ModelDraw *>(wi)->flingPieces(velocity))
				return;
}

Int destructionBoneQueryRA3(const Drawable *draw, Int drawIndex, const char *boneName)
{
	if (!draw || !boneName || !boneName[0])
		return -1;
	const RA3ModelDraw *fallback = nullptr;
	for (const DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (const WeaponBoneDrawInterface *wi = (*dm)->getWeaponBoneDrawInterface())
		{
			const RA3ModelDraw *md = static_cast<const RA3ModelDraw *>(wi);
			if (!fallback)
				fallback = md;
			if (drawIndex >= 0 && md->getDrawIndex() == drawIndex)
				return md->destructionBoneShown(boneName);
		}
	return fallback ? fallback->destructionBoneShown(boneName) : -1;
}

Bool dynamicsQueryRA3(const char *gameObjectName, Int drawIndex, Int *outDrawPrio, Int *outLodPrio, Int *outBoneContactTag, Int *outUpdateContactTag, Int *outUpdateDrawPrio)
{
	if (!gameObjectName || !gameObjectName[0])
		return FALSE;
	Sage::ScopedGame sg(Sage::Game::RedAlert3);
	const DrawStates *ds = drawStates(Sage::instanceHash(gameObjectName), drawIndex >= 0 ? drawIndex : 0);
	if (!ds)
		return FALSE;
	if (outDrawPrio)
		*outDrawPrio = ds->dynamicsDrawPriority;
	if (outLodPrio)
		*outLodPrio = ds->dynamicsLodPriority;
	if (outBoneContactTag)
		*outBoneContactTag = ds->dynamicsBones.empty() ? 0 : ds->dynamicsBones[0].contactTag;
	if (outUpdateContactTag)
		*outUpdateContactTag = ds->hasDynamicsUpdate ? ds->dynamicsUpdateContactTag : -1;
	if (outUpdateDrawPrio)
		*outUpdateDrawPrio = ds->hasDynamicsUpdate ? ds->dynamicsUpdateDrawPriority : -1;
	return TRUE;
}

struct InstallSubObjectShower
{
	InstallSubObjectShower()
	{
		RA3DrawableExtension::s_subObjectShower = &showSubObjectRA3;
		RA3DrawableExtension::s_subObjectQuery = &subObjectShownRA3;
		TheRA3PickQuery = &scenarioPickRA3;
		RA3DrawableExtension::s_destructionVisual = &destructionVisualRA3;
		RA3DrawableExtension::s_destructionBoneQuery = &destructionBoneQueryRA3;
		RA3DrawableExtension::s_dynamicsFling = &dynamicsFlingRA3;
		RA3DrawableExtension::s_dynamicsQuery = &dynamicsQueryRA3;
		RA3DrawableExtension::s_constructionComplete = &onConstructionCompleteRA3;
	}
} s_installSubObjectShower;
} // namespace
//-------------------------------------------------------------------------------------------------
/** (E153 12-05, package 9B Lua: LUA-3) a part shown or hidden for good (the permanent table, by its name in upper case) */
Int RA3ModelDraw::partShown(const char *name) const
{
	if (!name || !m_runtime)
		return -1;
	const Runtime &r = *static_cast<const Runtime *>(m_runtime);
	auto it = r.permanent.find(Sage::upperCase(name));
	return it == r.permanent.end() ? -1 : (it->second ? 1 : 0);
}


void RA3ModelDraw::showPart(const char *name, Bool show)
{
	if (!name)
		return;
	// (R10.10) before its first drawing too (the object scripts' OnCreated: the drawable just made)
	if (!m_runtime)
		m_runtime = new Runtime;
	Runtime &r = *static_cast<Runtime *>(m_runtime);
	// (2026-10-29) by the name in upper case, as the scripts' (the parts' names are compared without case: one entry a part)
	r.permanent[Sage::upperCase(name)] = show != FALSE;
	r.hiddenDirty = true;
	// CSE_RA3_SUBOBJECTS=1: every part shown or hidden so in the log
	static const bool log = getenv("CSE_RA3_SUBOBJECTS") && getenv("CSE_RA3_SUBOBJECTS")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3draw] %s: %s %s\n", r.states ? r.states->name.c_str() : "?", show ? "show" : "hide", name);
}

Bool RA3ModelDraw::flingPieces(const Coord3D &velocity)
{
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	const DrawStates *ds = d ? drawStates(idOf(d->m_gameObject), d->m_drawModule) : nullptr;
	if (!ds || !ds->dynamics)
		return FALSE;
	if (!m_runtime)
		m_runtime = new Runtime;
	Runtime &r = *static_cast<Runtime *>(m_runtime);
	if (!r.dynamicsStarted && !r.dynamicsFrameKnown)
	{
		r.dynamicsFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
		r.dynamicsFrameKnown = true;
	}
	r.dynamicsFlings.push_back(velocity);
	return TRUE;
}

void RA3ModelDraw::setDestructionBone(const char *boneName, Bool show)
{
	if (!boneName || !boneName[0])
		return;
	if (!m_runtime)
		m_runtime = new Runtime;
	Runtime &r = *static_cast<Runtime *>(m_runtime);
	r.destructionBones[Sage::upperCase(boneName)] = show != FALSE;
}

Int RA3ModelDraw::destructionBoneShown(const char *boneName) const
{
	if (!boneName || !boneName[0] || !m_runtime)
		return -1;
	const Runtime &r = *static_cast<const Runtime *>(m_runtime);
	auto it = r.destructionBones.find(Sage::upperCase(boneName));
	return it == r.destructionBones.end() ? -1 : (it->second ? 1 : 0);
}

Bool RA3ModelDraw::hasSubObject(const char *name) const
{
	if (!name || !name[0])
		return FALSE;
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	if (!d || d->m_gameObject.isEmpty() || d->m_drawModule < 0)
		return FALSE;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const DrawStates *ds = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	if (!ds)
		return FALSE;
	for (const ModelState &ms : ds->models)
	{
		if (!ms.model)
			continue;
		for (size_t pi = 0; pi < ms.model->partCount(); ++pi)
			if (ms.model->partIs(pi, name))
				return TRUE;
	}
	return FALSE;
}

void RA3ModelDraw::onConstructionComplete()
{
	if (!CC3KWBodyFilterExtensions::prodDrawExtGateOn())
		return;
	if (!m_runtime)
		m_runtime = new Runtime;
	Runtime &r = *static_cast<Runtime *>(m_runtime);
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	if (!d)
		return;
	Sage::ScopedGame sg(gameForDrawTag(d->m_gameObject));
	const Drawable *draw = getDrawable();
	if (!r.resolved && d->m_gameObject.isNotEmpty() && d->m_drawModule >= 0)
	{
		r.resolved = true;
		r.states = drawStates(idOf(d->m_gameObject), d->m_drawModule);
	}
	if (!r.states)
		return;
	updateStates(r, draw, d, drawStateConditions(RA3DrawableExtension::getDrawConditions(draw)));
	if (!r.states->setAnimsToLastFrameOnConstructionComplete)
		return;
	const AnimState *as = currentAnimState(r);
	const AnimEntry *e = (as && r.anim >= 0 && r.anim < (int)as->anims.size()) ? &as->anims[r.anim] : nullptr;
	if (e && e->anim && e->anim->frameCount > 1)
	{
		r.startFrame = (float)(e->anim->frameCount - 1);
		r.animTime = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
/** 8F7C50 (E1): a shot's FireFX at its barrel's WeaponFireFXBone as it is posed (of a hidden module: where its object is). FALSE: this
	* module has no such bone, the next one is asked, and none: the weapon plays it at the object's place. (The barrel's recoil and muzzle flash
	* begin in the pose step: updateAnimation's look at the last shot) */
//-------------------------------------------------------------------------------------------------
Bool RA3ModelDraw::handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const SageFXList* fxl, Real weaponSpeed,
	const Coord3D* victimPos, Real damageRadius)
{
	Matrix3D where;
	if (!fxl)
		return FALSE;
	if (weaponFireDrawOn() ? !fireFXBone(wslot, specificBarrelToUse, where) : !weaponBone(wslot, specificBarrelToUse, where))
		return FALSE;
	Coord3D pos;
	pos.x = where.Get_X_Translation();
	pos.y = where.Get_Y_Translation();
	pos.z = where.Get_Z_Translation();
	SageFXList::doFXPos(fxl, &pos, &where, weaponSpeed, victimPos, damageRadius);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::crc( Xfer *xfer )
{
	DrawModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	DrawModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::loadPostProcess()
{
	DrawModule::loadPostProcess();
}

/// names with a yes or no each
static void xferNamedMarks(Xfer *xfer, std::map<std::string, bool> &marks)
{
	UnsignedInt count = static_cast<UnsignedInt>(marks.size());
	xfer->xferUnsignedInt(&count);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		marks.clear();
		for (UnsignedInt i = 0; i < count; ++i)
		{
			AsciiString name;
			Bool mark = FALSE;
			xfer->xferAsciiString(&name);
			xfer->xferBool(&mark);
			marks[name.str()] = mark != FALSE;
		}
		return;
	}
	for (const auto &one : marks)
	{
		AsciiString name(one.first.c_str());
		Bool mark = one.second;
		xfer->xferAsciiString(&name);
		xfer->xferBool(&mark);
	}
}

/** 0x90DF70: whether it plays an animation and how much of it is over (0 .. 1 of its frames), at what speed (+192); whether it casts a shadow (+106);
	* the parts shown or hidden while its state lasts (+136) and for good (+152). What it plays is found anew from its conditions, and begins there
	* (0x90D620); its state's script is run again on top of the parts. Here also: hidden by a script, a building's pieces */
void RA3ModelDraw::xferLook(Xfer *xfer)
{
	if (!m_runtime)
		m_runtime = new Runtime;
	Runtime &r = *static_cast<Runtime *>(m_runtime);
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	const AnimState *state = currentAnimState(r);
	const Sage::W3DAnimationData *playing = state && r.anim >= 0 && r.anim < (int)state->anims.size() ? state->anims[r.anim].anim : nullptr;
	Bool plays = playing && playing->frameCount > 1;
	Real over = 0.0f, speed = r.speed;
	if (r.resumeAt >= 0)		// (loaded and not drawn yet)
	{
		plays = TRUE;
		over = r.resumeAt;
		speed = r.resumeSpeed;
	}
	else if (plays)
	{
		bool done = false;
		const Drawable *draw = getDrawable();
		over = animationFrame(r, draw ? draw->getObject() : nullptr, done) / static_cast<Real>(playing->frameCount - 1);
	}
	xfer->xferBool(&plays);
	if (plays)
	{
		xfer->xferReal(&over);
		xfer->xferReal(&speed);
	}
	xfer->xferBool(&m_castsShadow);
	Bool hidden = r.scriptHidden;
	xfer->xferBool(&hidden);
	xferNamedMarks(xfer, r.stateSubObjects);
	xferNamedMarks(xfer, r.permanent);
	xferNamedMarks(xfer, r.destructionBones);
	if (!loading)
		return;
	r.scriptHidden = hidden != FALSE;
	r.resumeAt = plays ? std::min(std::max(over, 0.0f), 1.0f) : -1.0f;
	r.resumeSpeed = speed;
	r.resumeParts = true;
	r.hiddenDirty = true;
}

//-------------------------------------------------------------------------------------------------
// (R11.4) RA3GhostSnapshot: what a player last saw of a drawable's Red Alert 3 models
//-------------------------------------------------------------------------------------------------

/// one draw module's model as it was drawn
struct RA3GhostSnapshot::Piece
{
	const RA3Render::Model *model = nullptr;
	RA3Render::Pose pivots;
	unsigned rgb = 0;
	std::vector<uint8_t> hidden;
	std::vector<RA3Render::TextureSwap> textures;
	std::vector<float> partScales;
	const RA3Render::ShaderOverride *shaderOverride = nullptr;
	const RA3Render::Material *material = nullptr;
	float opacity = 1.0f;
	float tint[3] = {1.0f, 1.0f, 1.0f};
	float scale = 1.0f;
	float scaleOrigin[3] = {0, 0, 0};
	Matrix3D transform;
	bool castsShadow = true;
};

RA3GhostSnapshot *RA3GhostSnapshot::s_shown = nullptr;

namespace
{
std::map<ObjectID, const RA3GhostSnapshot *> &shownByObject()
{
	static std::map<ObjectID, const RA3GhostSnapshot *> m;
	return m;
}
}

RA3GhostSnapshot::RA3GhostSnapshot()
	: m_pieces(nullptr), m_drawable(INVALID_DRAWABLE_ID), m_object(INVALID_ID),
	  m_shown(FALSE), m_prevShown(nullptr), m_nextShown(nullptr)
{
}

RA3GhostSnapshot::~RA3GhostSnapshot()
{
	setShown(FALSE);
	delete m_pieces;
}

RA3GhostSnapshot *RA3GhostSnapshot::capture(Drawable *draw, Int playerIndex)
{
	if (!draw || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Render::ready())
		return nullptr;
	std::unique_ptr<std::vector<Piece>> pieces(new std::vector<Piece>);
	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
	{
		RA3ModelDraw *md = dynamic_cast<RA3ModelDraw *>(*dm);
		if (!md)
			continue;
		// posed now, where the drawable is now (one never drawn yet has not had its place)
		if (md->m_visibleFrame == 0 && draw->getTransformMatrix())
			md->m_transform = *draw->getTransformMatrix();
		md->poseNow();
		const Runtime &r = *static_cast<const Runtime *>(md->m_runtime);
		if (!r.model)
			continue;
		Piece p;
		p.model = r.model;
		p.pivots = r.pivots;
		p.rgb = r.rgb;
		p.hidden = r.hidden;
		if (const ModelState *ms = currentModelState(r))
		{
			p.textures = ms->textures;
			p.material = ms->material;
		}
		p.partScales = r.partScales;
		RA3Render::DrawOptions look;
		lookOf(draw, r.states, look);
		p.shaderOverride = look.shaderOverride;
		p.opacity = look.opacity;
		for (int k = 0; k < 3; ++k)
			p.tint[k] = look.tint[k];
		p.scale = r.scale;
		for (int k = 0; k < 3; ++k)
			p.scaleOrigin[k] = r.scaleOrigin[k];
		p.transform = md->m_transform;
		p.castsShadow = md->m_castsShadow != FALSE;
		pieces->push_back(std::move(p));
	}
	if (pieces->empty())
		return nullptr;
	RA3GhostSnapshot *s = new RA3GhostSnapshot;
	s->m_pieces = pieces.release();
	s->m_drawable = draw->getID();
	const Object *obj = draw->getObject();
	s->m_object = obj ? obj->getID() : INVALID_ID;
	GhostClientInfo &info = s->m_info;
	info.color = obj ? ((UnsignedInt)obj->getIndicatorColor() & 0xFFFFFF) : 0xFFFFFF;
	const Player *viewer = ThePlayerList ? ThePlayerList->getNthPlayer(playerIndex) : nullptr;
	info.neutral = !obj || !viewer || viewer->getRelationship(obj->getTeam()) == NEUTRAL;
	// (R11.4) what the interface shows of it in the fog: its team and player then, its health, how far it was built
	if (obj)
	{
		info.team = obj->getTeam() ? (UnsignedInt)obj->getTeam()->getID() : 0;
		info.owner = obj->getControllingPlayer() ? obj->getControllingPlayer()->getPlayerIndex() : -1;
		if (const BodyModuleInterface *body = obj->getBodyModule())
		{
			info.health = body->getHealth();
			info.maxHealth = body->getMaxHealth();
		}
		info.place = *obj->getPosition();
		info.kind = obj->getTemplate();
		info.garrisoned = draw->getModelConditionFlags().test(MODELCONDITION_GARRISONED);
		info.open = !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD);
		for (const char *shut : {"NOT_IN_WORLD", "DEPLOYED", "IN_STASIS", "UNPACKING"})
			info.open = info.open && !RA3WeaponStatuses::isOn(obj, shut);
		info.antiMask[0] = RA3WeaponSet::victimAntiMask(obj, FALSE);
		info.antiMask[1] = RA3WeaponSet::victimAntiMask(obj, TRUE);
		info.underConstruction = obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
		info.constructed = info.underConstruction ? obj->getConstructionPercent() : 100.0f;
	}
	return s;
}

void RA3GhostSnapshot::setShown(Bool shown)
{
	if (shown == m_shown)
		return;
	m_shown = shown;
	if (shown)
	{
		m_prevShown = nullptr;
		m_nextShown = s_shown;
		if (s_shown)
			s_shown->m_prevShown = this;
		s_shown = this;
		if (m_object != INVALID_ID)
			shownByObject()[m_object] = this;
	}
	else
	{
		if (m_prevShown)
			m_prevShown->m_nextShown = m_nextShown;
		else if (s_shown == this)
			s_shown = m_nextShown;
		if (m_nextShown)
			m_nextShown->m_prevShown = m_prevShown;
		m_prevShown = m_nextShown = nullptr;
		auto it = shownByObject().find(m_object);
		if (it != shownByObject().end() && it->second == this)
			shownByObject().erase(it);
	}
}

const RA3GhostSnapshot *RA3GhostSnapshot::shownFor(ObjectID object)
{
	auto it = shownByObject().find(object);
	return it == shownByObject().end() ? nullptr : it->second;
}

void RA3GhostSnapshot::drawPieces(const void *viewPtr, Int pass) const
{
	const RA3Render::View &view = *static_cast<const RA3Render::View *>(viewPtr);
	const RA3Render::Pass parts = pass == RA3ModelDraw::RENDER_OPAQUE ? RA3Render::OPAQUE_PARTS
	                            : pass == RA3ModelDraw::RENDER_SHADOW ? RA3Render::SHADOW_CASTERS
	                            : pass == RA3ModelDraw::RENDER_OUTLINE ? RA3Render::OUTLINE_MARKS : RA3Render::BLENDED_PARTS;
	for (const Piece &p : *m_pieces)
	{
		if (!p.model || (pass == RA3ModelDraw::RENDER_SHADOW && !p.castsShadow))
			continue;
		// (perf) a shadow only shows where the camera sees: as a live model's shadow is limited to its visible frame
		// (doDrawModule), a ghost's is limited to the camera's frustum (the scene pass's view, at most a frame behind);
		// the shadow map itself covers the whole of the camera's ground, which fogged snapshots far outside the view sit in
		if (pass == RA3ModelDraw::RENDER_SHADOW && (!s_cameraViewValid || !modelInView(s_cameraView, *p.model, p.transform, false)))
			continue;
		if (!modelInView(view, *p.model, p.transform, pass == RA3ModelDraw::RENDER_SHADOW))
			continue;
		RA3Render::DrawOptions options;
		options.hiddenParts = &p.hidden;
		options.textures = p.textures.empty() ? nullptr : &p.textures;
		options.partScales = p.partScales.empty() ? nullptr : &p.partScales;
		options.shaderOverride = p.shaderOverride;
		options.material = p.material;
		options.opacity = p.opacity;
		for (int k = 0; k < 3; ++k)
			options.tint[k] = p.tint[k];
		RA3DrawStats::count(pass == RA3ModelDraw::RENDER_SHADOW ? RA3DrawStats::SHADOW_GHOST
		                   : pass == RA3ModelDraw::RENDER_OPAQUE ? RA3DrawStats::PASS_GHOST : RA3DrawStats::COUNT);
		if (p.scale != 1.0f)
			RA3Render::draw(*p.model, p.pivots, scaledView(view, p.scale, p.scaleOrigin), p.rgb, false, parts, &options);
		else
			RA3Render::draw(*p.model, p.pivots, view, p.rgb, false, parts, &options);
	}
}

void RA3GhostSnapshot::renderShown(const void *viewPtr, Int pass)
{
	if (!viewPtr)
		return;
	for (const RA3GhostSnapshot *s = s_shown; s; s = s->m_nextShown)
		s->drawPieces(viewPtr, pass);
}

UnsignedInt RA3GhostSnapshot::renderOutlines(const void *viewPtr, UnsignedInt (*outline)(const Drawable *))
{
	UnsignedInt marked = 0;
	for (const RA3GhostSnapshot *s = s_shown; s; s = s->m_nextShown)
	{
		const Drawable *draw = TheGameClient ? TheGameClient->findDrawableByID(s->m_drawable) : nullptr;
		const UnsignedInt mark = draw ? outline(draw) : (UnsignedInt)RA3Render::OUTLINE_NONE;
		if (mark == RA3Render::OUTLINE_NONE)
			continue;
		RA3Render::setOutlineMark(mark);
		s->drawPieces(viewPtr, RA3ModelDraw::RENDER_OUTLINE);
		marked |= mark;
	}
	return marked;
}

Bool RA3GhostSnapshot::pickGone(const Vector3 &start, const Vector3 &dir, ObjectID &object, GhostClientInfo &seen)
{
	Real nearest = 1.0f;
	Bool found = FALSE;
	for (const RA3GhostSnapshot *s = s_shown; s; s = s->m_nextShown)
	{
		if (s->m_object == INVALID_ID || TheGameLogic->findObjectByID(s->m_object) != nullptr)
			continue;
		for (const Piece &p : *s->m_pieces)
		{
			Real hit = 2;
			if (p.model && segmentHitsSizedBox(p.transform, p.model->center, p.model->extent, p.scale, p.scaleOrigin, start, dir, hit) && hit <= nearest)
			{
				nearest = hit;
				object = s->m_object;
				seen = s->m_info;
				found = TRUE;
			}
		}
	}
	return found;
}

Drawable *RA3GhostSnapshot::pick(const Vector3 &start, const Vector3 &dir, Real &t, Bool (*pickable)(Drawable *, UnsignedInt),
                                 UnsignedInt pickType)
{
	Drawable *best = nullptr;
	for (const RA3GhostSnapshot *s = s_shown; s; s = s->m_nextShown)
	{
		Drawable *draw = TheGameClient ? TheGameClient->findDrawableByID(s->m_drawable) : nullptr;
		if (!draw || !pickable(draw, pickType))
			continue;
		for (const Piece &p : *s->m_pieces)
		{
			Real hit = 2;
			if (p.model && segmentHitsSizedBox(p.transform, p.model->center, p.model->extent, p.scale, p.scaleOrigin, start, dir, hit) && hit < t)
			{
				t = hit;
				best = draw;
			}
		}
	}
	return best;
}
