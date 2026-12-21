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

// Drawable.cpp ///////////////////////////////////////////////////////////////////////////////////
// "Drawables" - graphical GameClient entities bound to GameLogic objects
// Author: Michael S. Booth, March 2001
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventInfo.h"
#include "Common/DynamicAudioEventInfo.h"
#include "Common/AudioSettings.h"
#include "Common/BitFlagsIO.h"
#include "Common/BuildAssistant.h"
#include "Common/ClientUpdateModule.h"
#include "Common/DrawModule.h"
#include "Common/FramePacer.h"
#include "Common/GameAudio.h"
#include "Common/GameLOD.h"
#include "Common/GameState.h"
#include "Common/RA3Game.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/SageGame.h"
#include "Common/ModuleFactory.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"		// for logic frame count
#include "GameLogic/Object.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/AIPathfind.h"	// (E194 12-07, PT7-1) Pathfinder::ra3Rules4Game
#include "Common/LogicSwitch.h"
#include "GameClient/FXList.h"	// OpenCNC (E243 12-13, V1 CREATE_FX) FXList::doFXObj
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3Horde.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"	// (rules 4, E92 11-30, AM-5: a top speed of 0)
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/StickyBombUpdate.h"
#include "GameLogic/Module/BattlePlanUpdate.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"

#include "GameClient/Anim2D.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3HotKeys.h"
#include "GameClient/RA3UIData.h"	// (E182 12-07, the interface package: the overhead rows, the ammo pips)
#include "GameClient/DrawGroupInfo.h"
#include "GameClient/GameClient.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Image.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/LanguageFilter.h"
#include "GameClient/Shadow.h"
#include "GameClient/GameText.h"

#include "WW3D2/ww3d.h"

#define VERY_TRANSPARENT_MATERIAL_PASS_OPACITY (0.001f)
#define MATERIAL_PASS_OPACITY_FADE_SCALAR (0.8f)

static const char *const TheDrawableIconNames[] =
{
	"DefaultHeal",
	"StructureHeal",
	"VehicleHeal",
#ifdef ALLOW_DEMORALIZE
	"Demoralized",
#else
	"Demoralized_OBSOLETE",
#endif
	"BombTimed",
	"BombRemote",
	"Disabled",
	"BattlePlanIcon_Bombard",
	"BattlePlanIcon_HoldTheLine",
	"BattlePlanIcon_SeekAndDestroy",
  "Emoticon",
	"Enthusiastic",//a red cross? // soon to replace?
	"Subliminal",  //with the gold border! replace?
	"CarBomb",
	nullptr
};
static_assert(ARRAY_SIZE(TheDrawableIconNames) == MAX_ICONS + 1, "Incorrect array size");


/**
 * Returns a special DynamicAudioEventInfo which can be used to mark a sound as "no sound".
 * E.g. if m_customSoundAmbientInfo equals the value returned from this function, we
 * know it really means don't allow an ambient sound to be attached.
 *
 * OK, so it's a bit of a hack, but it saves memory in every Drawable
 */
class DynamicAudioEventInfoStatic : public DynamicAudioEventInfo
{};
static DynamicAudioEventInfoStatic s_noSoundMarker;

static DynamicAudioEventInfo* getNoSoundMarker()
{
	return &s_noSoundMarker;
}



// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DrawableIconInfo::DrawableIconInfo()
{
	for (int i = 0; i < MAX_ICONS; ++i)
	{
		m_icon[i] = nullptr;
		m_keepTillFrame[i] = 0;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DrawableIconInfo::~DrawableIconInfo()
{
	clear();
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void DrawableIconInfo::clear()
{
	for (int i = 0; i < MAX_ICONS; ++i)
	{
		deleteInstance(m_icon[i]);
		m_icon[i] = nullptr;
		m_keepTillFrame[i] = 0;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void DrawableIconInfo::killIcon(DrawableIconType t)
{
	if (m_icon[t])
	{
		deleteInstance(m_icon[t]);
		m_icon[t] = nullptr;
		m_keepTillFrame[t] = 0;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DrawableLocoInfo::DrawableLocoInfo()
{
	m_pitch = 0.0f;
	m_pitchRate = 0.0f;
	m_roll = 0.0f;
	m_rollRate = 0.0f;
	m_yaw = 0.0f;
	m_accelerationPitch = 0.0f;
	m_accelerationPitchRate = 0.0f;
	m_accelerationRoll = 0.0f;
	m_accelerationRollRate = 0.0f;
	m_overlapZVel = 0.0f;
	m_overlapZ = 0.0f;
	m_wobble = 1.0f;

	m_wheelInfo.m_frontLeftHeightOffset = 0;
	m_wheelInfo.m_frontRightHeightOffset = 0;
	m_wheelInfo.m_rearLeftHeightOffset = 0;
	m_wheelInfo.m_rearRightHeightOffset = 0;
	m_wheelInfo.m_framesAirborneCounter = 0;
	m_wheelInfo.m_framesAirborne = 0;
	m_wheelInfo.m_wheelAngle = 0;

  m_yawModulator = 0.0f;
  m_pitchModulator = 0.0f;
	m_rollModulator = 0.0f;
	m_ra3BankPos[0].zero();	// (E181 12-06, GGC_RA3_AIR_BANK_OLD)
	m_ra3BankPos[1].zero();
	m_ra3BankPos[2].zero();
	m_ra3BankFrame = 0;
	m_ra3BankCount = 0;
	m_ra3PrevMoverSpeed = 0.0f;
	m_ra3MoverAccel = 0.0f;
	m_ra3PrevMoverFrame = ~0u;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DrawableLocoInfo::~DrawableLocoInfo()
{
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static const char *drawableIconIndexToName( DrawableIconType iconIndex )
{

	DEBUG_ASSERTCRASH( iconIndex >= ICON_FIRST && iconIndex < MAX_ICONS,
										 ("drawableIconIndexToName - Illegal index '%d'", iconIndex) );

	return TheDrawableIconNames[ iconIndex ];

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static DrawableIconType drawableIconNameToIndex( const char *iconName )
{

	DEBUG_ASSERTCRASH( iconName != nullptr, ("drawableIconNameToIndex - Illegal name") );

	for( Int i = ICON_FIRST; i < MAX_ICONS; ++i )
		if( stricmp( TheDrawableIconNames[ i ], iconName ) == 0 )
			return (DrawableIconType)i;

	return ICON_INVALID;

}

// ------------------------------------------------------------------------------------------------
// constants
#define HEALING_ICON_DISPLAY_TIME ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 3))
const UnsignedInt DEFAULT_HEAL_ICON_WIDTH		= 32;
const UnsignedInt DEFAULT_HEAL_ICON_HEIGHT	= 32;
const RGBColor SICKLY_GREEN_POISONED_COLOR	= {-1.0f,  1.0f, -1.0f};
const RGBColor DARK_GRAY_DISABLED_COLOR			= {-0.5f, -0.5f, -0.5f};
const RGBColor RED_IRRADIATED_COLOR					= { 1.0f, -1.0f, -1.0f};
const RGBColor SUBDUAL_DAMAGE_COLOR					= {-0.2f, -0.2f,  0.8f};
const RGBColor FRENZY_COLOR									= { 0.2f, -0.2f, -0.2f};
const RGBColor FRENZY_COLOR_INFANTRY				= { 0.0f, -0.7f, -0.7f};
// OpenCNC (Red Alert 3, 2026-10-29): Red Alert 3's tints multiply the colour (its shaders' TintColor; its envelope rests at
// 1 1 1), ours add to it from 0: these are its colours less one (RA3ModelDraw's lookOf adds the one back). Disabled (an EMP,
// unpowered) a quarter as bright (0.25 0.25 0.25 at 0xCAD734), a sniped pilot's vehicle 0.8 (0xCAD758), each over 30 frames
const RGBColor RA3_DISABLED_COLOR						= {-0.75f, -0.75f, -0.75f};
const RGBColor RA3_UNMANNED_COLOR						= {-0.2f, -0.2f, -0.2f};
const Int MAX_ENABLED_MODULES								= 16;

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------

/*static*/ Bool							Drawable::s_staticImagesInited = false;
/*static*/ const Image*			Drawable::s_veterancyImage[LEVEL_COUNT]	= { nullptr };
/*static*/ const Image*			Drawable::s_fullAmmo = nullptr;
/*static*/ const Image*			Drawable::s_emptyAmmo = nullptr;
/*static*/ const Image*			Drawable::s_fullContainer = nullptr;
/*static*/ const Image*			Drawable::s_emptyContainer = nullptr;
/*static*/ Anim2DTemplate**	Drawable::s_animationTemplates = nullptr;
#ifdef DIRTY_CONDITION_FLAGS
/*static*/ Int							Drawable::s_modelLockCount = 0;
#endif

// ------------------------------------------------------------------------------------------------
/*static*/ void Drawable::initStaticImages()
{
	if (s_staticImagesInited)
		return;

	s_veterancyImage[0] = nullptr;
 	s_veterancyImage[1] = TheMappedImageCollection->findImageByName("SCVeter1");
	s_veterancyImage[2] = TheMappedImageCollection->findImageByName("SCVeter2");
	s_veterancyImage[3] = TheMappedImageCollection->findImageByName("SCVeter3");

	s_fullAmmo	= TheMappedImageCollection->findImageByName("SCPAmmoFull");
	s_emptyAmmo	= TheMappedImageCollection->findImageByName("SCPAmmoEmpty");
	s_fullContainer	= TheMappedImageCollection->findImageByName("SCPPipFull");
	s_emptyContainer	= TheMappedImageCollection->findImageByName("SCPPipEmpty");

	s_animationTemplates = NEW Anim2DTemplate* [ MAX_ICONS ];

	s_animationTemplates[ICON_DEFAULT_HEAL]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_DEFAULT_HEAL]);
	s_animationTemplates[ICON_STRUCTURE_HEAL]		= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_STRUCTURE_HEAL]);
	s_animationTemplates[ICON_VEHICLE_HEAL]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_VEHICLE_HEAL]);
#ifdef ALLOW_DEMORALIZE
	s_animationTemplates[ICON_DEMORALIZED]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_DEMORALIZED]);
#endif
	s_animationTemplates[ICON_BOMB_TIMED]				= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BOMB_TIMED]);
	s_animationTemplates[ICON_BOMB_REMOTE]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BOMB_REMOTE]);
	s_animationTemplates[ICON_DISABLED]					= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_DISABLED]);
	s_animationTemplates[ICON_BATTLEPLAN_BOMBARD]						= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BATTLEPLAN_BOMBARD]);
	s_animationTemplates[ICON_BATTLEPLAN_HOLDTHELINE]				= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BATTLEPLAN_HOLDTHELINE]);
	s_animationTemplates[ICON_BATTLEPLAN_SEARCHANDDESTROY]	= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BATTLEPLAN_SEARCHANDDESTROY]);
	s_animationTemplates[ICON_EMOTICON]					= nullptr; //Emoticons can be anything, so we'll need to handle it dynamically.
	s_animationTemplates[ICON_ENTHUSIASTIC]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_ENTHUSIASTIC]);
	s_animationTemplates[ICON_ENTHUSIASTIC_SUBLIMINAL]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_ENTHUSIASTIC_SUBLIMINAL]);
	s_animationTemplates[ICON_CARBOMB]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_CARBOMB]);

	s_staticImagesInited = true;

}

//-------------------------------------------------------------------------------------------------
/*static*/ void Drawable::killStaticImages()
{
	delete[] s_animationTemplates;
	s_animationTemplates = nullptr;
}

//-------------------------------------------------------------------------------------------------
void Drawable::saturateRGB(RGBColor& color, Real factor)
{
	color.red *= factor;
	color.green *= factor;
	color.blue *= factor;

	Real halfFactor = factor * 0.5f;

	color.red -= halfFactor;
	color.green -= halfFactor;
	color.blue -= halfFactor;

}


//--- A MACRO TO APPLY TO TheTacticalView->getZoom() ------ To Clamp the return to a visually pleasing size
//--- so that icons, emoticons, health bars, pips, etc, look reasonably solid and don't shimmer or tweed
//#define CLAMP_ICON_ZOOM_FACTOR(n) (MAX(0.80f, MIN(1.00f, n)))
#define CLAMP_ICON_ZOOM_FACTOR(n) (n)//nothing


//-------------------------------------------------------------------------------------------------
/** Drawables are lightweight, graphical entities which live on the GameClient,
 * and are usually bound to GameLogic objects.  In other words, they are the
 * graphical side of a logical object, whereas GameLogic objects encapsulate
 * behaviors and physics.  */
//-------------------------------------------------------------------------------------------------
Drawable::Drawable( const ThingTemplate *thingTemplate, DrawableStatusBits statusBits )
				: Thing( thingTemplate )
{

	// assign status bits before anything else can be done
	m_status = statusBits;

	m_nextDrawable = nullptr;
	m_prevDrawable = nullptr;

  m_customSoundAmbientInfo = nullptr;

	// register drawable with the GameClient ... do this first before we start doing anything
	// complex that uses any of the drawable data so that we have and ID!!  It's ok to initialize
	// members of the drawable before this registration happens
	//
	TheGameClient->registerDrawable( this );

	Int i;

	m_flashColor = 0;
	m_selected = '\0';

	m_expirationDate = 0;  // 0 == never expires

	m_lastConstructDisplayed = -1.0f;
	//Fix for the building percent
	m_constructDisplayString = TheDisplayStringManager->newDisplayString();
	m_constructDisplayString->setFont(TheFontLibrary->getFont(TheInGameUI->getDrawableCaptionFontName(),
																TheGlobalLanguageData->adjustFontSize(TheInGameUI->getDrawableCaptionPointSize()),
																TheInGameUI->isDrawableCaptionBold() ));

	m_ambientSound = nullptr;
  m_ambientSoundEnabled = true;
  m_ambientSoundEnabledFromScript = true;

	m_decalOpacityFadeTarget = 0;
	m_decalOpacityFadeRate = 0;
	m_decalOpacity = 0;

	m_explicitOpacity = 1.0f;
	m_stealthOpacity = 1.0f;
	m_effectiveStealthOpacity = 1.0f;
	m_ra3TimedOpacity = 1.0f;
	m_ra3TimedOpacityUntil = 0;
	m_ra3TimedModelCondition = MODELCONDITION_INVALID;
	m_ra3TimedModelConditionUntil = 0;
	m_ra3CreateFXState = 0;	// OpenCNC (E243 12-13, V1 CREATE_FX)
	m_ra3RiftShader = nullptr;	// OpenCNC (E260 12-14, RIFT_SHADER)
	m_ra3NextVoiceSelectUnderFireFrame = 0;
	m_terrainDecalType = TERRAIN_DECAL_NONE;

  m_fadeMode = FADING_NONE;
	m_timeElapsedFade = 0;
	m_timeToFade = 0;

	m_shroudClearFrame = InvalidShroudClearFrame;

	for (i = 0; i < NUM_DRAWABLE_MODULE_TYPES; ++i)
		m_modules[i] = nullptr;

	m_stealthLook = STEALTHLOOK_NONE;

	m_flashCount = 0;

	m_locoInfo = nullptr;
	m_physicsXform = nullptr;

	// sanity
	if( TheGameClient == nullptr || thingTemplate == nullptr )
	{

		assert( 0 );
		return;

	}

	m_instance.Make_Identity();
	m_instanceIsIdentity = true;

	m_instanceScale = thingTemplate->getAssetScale();
	if (TheGlobalData && TheGlobalData->m_ra3Only)
	{
		const Real scaleFuzziness = thingTemplate->getInstanceScaleFuzziness();
		if (scaleFuzziness > 0.0f)
			m_instanceScale *= (1.0f + GameClientRandomValueReal(-scaleFuzziness, scaleFuzziness));
	}

	// initially not bound to an object
	m_object = nullptr;

	// tintStatusTracking
	m_tintStatus = 0;
	m_prevTintStatus = 0;

#ifdef DIRTY_CONDITION_FLAGS
	m_isModelDirty = true;
#endif

	m_hidden = false;
	m_hiddenByStealth = false;
	m_secondMaterialPassOpacity = 0.0f;
	m_drawableFullyObscuredByShroud = false;
	m_interpPrevTransform.Make_Identity();
	m_interpCurTransform.Make_Identity();
	m_interpFrame = ~0u;

  m_receivesDynamicLights = TRUE; // a good default... overridden by one of my draw modules if at all

	// allocate any modules we need to, we should keep
	// this at or near the end of the drawable construction so that we have
	// all the valid data about the thing when we create the module
	//

	//Filter out drawable modules which have been disabled because of game LOD.
	Int modIdx;
	Module** m;

	const ModuleInfo& drawMI = thingTemplate->getDrawModuleInfo();
	m_modules[MODULETYPE_DRAW - FIRST_DRAWABLE_MODULE_TYPE] = MSGNEW("ModulePtrs") Module*[drawMI.getCount()+1];	// pool[]ify
	m = m_modules[MODULETYPE_DRAW - FIRST_DRAWABLE_MODULE_TYPE];
	for (modIdx = 0; modIdx < drawMI.getCount(); ++modIdx)
	{
		const ModuleData* newModData = drawMI.getNthData(modIdx);
		if (TheGlobalData->m_useDrawModuleLOD &&
				newModData->getMinimumRequiredGameLOD() > TheGameLODManager->getStaticLODLevel())
			continue;
		*m++ = TheModuleFactory->newModule(this, drawMI.getNthName(modIdx), newModData, MODULETYPE_DRAW);
	}
	*m = nullptr;

	const ModuleInfo& cuMI = thingTemplate->getClientUpdateModuleInfo();
	if (cuMI.getCount())
	{
		// since most things don't have CU modules, we allow this to be null!
		m_modules[MODULETYPE_CLIENT_UPDATE - FIRST_DRAWABLE_MODULE_TYPE] = MSGNEW("ModulePtrs") Module*[cuMI.getCount()+1];	// pool[]ify
		m = m_modules[MODULETYPE_CLIENT_UPDATE - FIRST_DRAWABLE_MODULE_TYPE];
		for (modIdx = 0; modIdx < cuMI.getCount(); ++modIdx)
		{
			const ModuleData* newModData = cuMI.getNthData(modIdx);

	/// @todo srj -- this is evil, we shouldn't look at the module name directly!
			if (thingTemplate->isKindOf(KINDOF_SHRUBBERY) &&
					!TheGlobalData->m_useTreeSway &&
					cuMI.getNthName(modIdx).compareNoCase("SwayClientUpdate") == 0)
				continue;

			*m++ = TheModuleFactory->newModule(this, cuMI.getNthName(modIdx), newModData, MODULETYPE_CLIENT_UPDATE);
		}
		*m = nullptr;
	}

	/// allow for inter-Module resolution
	for (i = 0; i < NUM_DRAWABLE_MODULE_TYPES; ++i)
	{
		for (Module** m = m_modules[i]; m && *m; ++m)
			(*m)->onObjectCreated();
	}

	const Bool shadowsEnabled = getShadowsEnabled();

	// TheSuperHackers @fix xezon 14/09/2025 Match the shadow states of all draw modules with this drawable.
	for (DrawModule** dm = (DrawModule**)getModuleList(MODULETYPE_DRAW); *dm; ++dm)
	{
		(*dm)->setShadowsEnabled(shadowsEnabled);
	}

	m_groupNumber = nullptr;
	m_captionDisplayString = nullptr;
	m_drawableInfo.m_drawable = this;
	m_drawableInfo.m_ghostObject = nullptr;

	m_iconInfo = nullptr;								// lazily allocate!
	m_selectionFlashEnvelope = nullptr;	// lazily allocate!
	m_colorTintEnvelope = nullptr;				// lazily allocate!

	initStaticImages();

  // If we are inside GameLogic::startNewGame(), then starting the ambient sound
  // will be taken care of by Drawable::onLevelStart(). It's important that we
  // wait until Drawable::onLevelStart(), because we may have a customized ambient
  // sound which we'll only learn about after the constructor is finished. The
  // map maker may also have disabled the ambient sound; again, we only learn that
  // after the constructor is done.
  // By the same token, when loading from save, we may learn that the ambient sound
  // is enabled or disabled in xfer(), and we may learn we have a customized sound there,
  // so don't start the ambient sound yet.
  // This is all really traceable to the fact that stopAmbientSound() won't stop a sound which
  // is in the middle of playing; it will only stop it when the current wavefile is finished.
  // So we have to be very careful of called startAmbientSound() because we can't "take it back" later.
  if ( TheGameLogic != nullptr && !TheGameLogic->isLoadingMap() && TheGameState != nullptr && !TheGameState->isInLoadGame() )
  {
  	startAmbientSound();
  }

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Drawable::~Drawable()
{
	Int i;

	if( m_constructDisplayString )
		TheDisplayStringManager->freeDisplayString( m_constructDisplayString );
	m_constructDisplayString = nullptr;

	if ( m_captionDisplayString )
		TheDisplayStringManager->freeDisplayString( m_captionDisplayString );
	m_captionDisplayString = nullptr;

	m_groupNumber = nullptr;

	// delete any modules callbacks
	for (i = 0; i < NUM_DRAWABLE_MODULE_TYPES; ++i)
	{
		for (Module** m = m_modules[i]; m && *m; ++m)
		{
			deleteInstance(*m);
			*m = nullptr;	// in case other modules call findModule from their dtor!
		}
		delete [] m_modules[i];
		m_modules[i] = nullptr;
	}

	stopAmbientSound();

	m_ambientSound.Clear();

  clearCustomSoundAmbient( false );

	/// @todo this is nasty, we need a real general effects system
	// remove any entries that might be present from the ray effect system
	TheGameClient->removeFromRayEffects( this );

	// reset object to nullptr so we never mistaken grab "dead" objects
	m_object = nullptr;

	// delete any icons present
	deleteInstance(m_iconInfo);
	m_iconInfo = nullptr;

	deleteInstance(m_selectionFlashEnvelope);
	m_selectionFlashEnvelope = nullptr;

	deleteInstance(m_colorTintEnvelope);
	m_colorTintEnvelope = nullptr;

	deleteInstance(m_locoInfo);
	m_locoInfo = nullptr;

	delete m_physicsXform;
}

//-------------------------------------------------------------------------------------------------
/** Run from GameClient::destroyDrawable */
//-------------------------------------------------------------------------------------------------
void Drawable::onDestroy()
{

	//
	// run the onDelete on all modules present so they each have an opportunity to cleanup
	// anything they need to ... including talking to any other modules
	//
	for( Int i = 0; i < NUM_DRAWABLE_MODULE_TYPES; i++ )
	{

		for( Module** m = m_modules[ i ]; m && *m; ++m )
			(*m)->onDelete();

	}

}

//-------------------------------------------------------------------------------------------------
Bool Drawable::isVisible()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		if ((*dm)->isVisible())
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::getShouldAnimate( Bool considerPower ) const
{
	const Object *obj = getObject();

	if (obj)
	{
		if (considerPower && obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED))
			return FALSE;

		if (obj->isDisabled())
		{
			if(
         ! obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD )  &&
        // mal sez: helicopters just look goofy if they stop animating, so keep animating them, anyway

        (  obj->isDisabledByType( DISABLED_HACKED ) ||
				obj->isDisabledByType( DISABLED_PARALYZED ) ||
				obj->isDisabledByType( DISABLED_EMP ) ||
				obj->isDisabledByType( DISABLED_SUBDUED ) ||
				// srj sez: unmanned things also should not animate. (eg, gattling tanks,
				// which have a slight barrel animation even when at rest). if this causes
				// a problem, we will need to fix gattling tanks in another way.
				obj->isDisabledByType( DISABLED_UNMANNED ) )

				)
				return FALSE;

			if (considerPower && obj->isDisabledByType(DISABLED_UNDERPOWERED))
			{
				// We only pause animations if this draw module says so
				// By checking for the others first, we prevent underpower from allowing a True on an addition disable type
				return FALSE;
			}
		}
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 ANIM_PAUSE: R51-78 = r51_result_C-cont2, 51E010 / 90EDAE / 8EED80, E2; the
	user's 12-13 playtest no. 28: a unit frozen full stops its animation) see Drawable.h. 8EED80 keeps the frame it stops at and goes on from
	it (RA3ModelDraw: its clock not advanced meanwhile). GGC_RA3_ANIM_PAUSE_OLD=1 (and rules 2 / 3): TRUE, as before (Red Alert 3's draws
	never stopped) */
//-------------------------------------------------------------------------------------------------
Bool Drawable::ra3MayAnimate( Bool requirePower ) const
{
	static const Bool old = getenv("GGC_RA3_ANIM_PAUSE_OLD") && getenv("GGC_RA3_ANIM_PAUSE_OLD")[0] == '1';
	const Object *obj = getObject();
	if (old || obj == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() || !obj->isDisabled())
		return TRUE;
	static const Bool pantOld = getenv("GGC_RA3_PANT_ANIM_OLD") && getenv("GGC_RA3_PANT_ANIM_OLD")[0] == '1';
	if (!pantOld && m_conditionState.anyIntersectionWith(MAKE_MODELCONDITION_MASK5(
		MODELCONDITION_PACKING_TYPE_1,
		MODELCONDITION_STUNNED_FLAILING,
		MODELCONDITION_IMPENDING_DOOM,
		MODELCONDITION_BUILD_VARIATION_ONE,
		MODELCONDITION_BUILD_VARIATION_TWO)))
		return TRUE;
	if (obj->isDisabledByType(DISABLED_EMP) || obj->isDisabledByType(DISABLED_PARALYZED) || obj->isDisabledByType(DISABLED_UNMANNED))
		return FALSE;
	return !(requirePower && obj->isDisabledByType(DISABLED_UNDERPOWERED));
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 HEAL_ICON: R51-35 = r51_result_C-cont2, 527900-527B38, E2; the user's 12-09
	playtest no. 41) see Drawable.h. The client's look only */
//-------------------------------------------------------------------------------------------------
Bool Drawable::ra3HealIconWanted() const
{
	static const Bool old = getenv("GGC_RA3_HEAL_ICON_OLD") && getenv("GGC_RA3_HEAL_ICON_OLD")[0] == '1';
	const Object *obj = getObject();
	if (old || obj == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() || TheGameLogic == nullptr)
		return FALSE;
	// 527900: the template's KindOf 9 STRUCTURE or 43 NO_HEAL_ICON, or reckoned dead (+0x471 bit 0): none
	if (obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_NO_HEAL_ICON) || obj->isEffectivelyDead())
		return FALSE;
	// 8498C0(the local player, it) == 2: its own or an ally's (E1: the value 2 as the relationship's ALLIES, the owner's own in it)
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (me && obj->getControllingPlayer() != me && (obj->getTeam() == nullptr || me->getRelationship(obj->getTeam()) != ALLIES))
		return FALSE;
	const BodyModuleInterface *body = obj->getBodyModule();
	if (body == nullptr || body->getHealth() >= body->getMaxHealth())
		return FALSE;
	// now - the body's last healing <= round(HealingIconDisplayTime x [CDBC58] + 0.5) ([CDBC58] the frame rate: 15, E0)
	const UnsignedInt *healed = body->getLastHealingTimestamp();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real secs = RA3UIData::overlayIcons().healingIconDisplayTime;
	const UnsignedInt n = static_cast<UnsignedInt>(static_cast<Int>(secs * LOGICFRAMES_PER_SECOND + 0.5f));
	return healed != nullptr && *healed <= now && now - *healed <= n;
}

//-------------------------------------------------------------------------------------------------
// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
Bool Drawable::clientOnly_getFirstRenderObjInfo(Coord3D* pos, Real* boundingSphereRadius, Matrix3D* transform)
{
	DrawModule** dm = getDrawModules();
	const ObjectDrawInterface* di = (dm && *dm) ? (*dm)->getObjectDrawInterface() : nullptr;
	if (di)
	{
		return di->clientOnly_getRenderObjInfo(pos, boundingSphereRadius, transform);
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::getProjectileLaunchOffset(WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const
{
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di && di->getProjectileLaunchOffset(m_conditionState, wslot, specificBarrelToUse, launchPos, tur, turretRotPos, turretPitchPos))
			return true;
	}
	// OpenCNC: Red Alert 3 models
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const WeaponBoneDrawInterface* wi = (*dm)->getWeaponBoneDrawInterface();
		if (wi && wi->getProjectileLaunchOffset(m_conditionState, wslot, specificBarrelToUse, launchPos, tur, turretRotPos, turretPitchPos))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E148 12-04, DRW-2): see Drawable.h */
//-------------------------------------------------------------------------------------------------
Int Drawable::ra3LaunchTurretPivot(WeaponSlotType wslot, Coord3D* turretPos) const
{
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const WeaponBoneDrawInterface* wi = (*dm)->getWeaponBoneDrawInterface();
		const Int r = wi ? wi->getLaunchTurretPivot(m_conditionState, wslot, turretPos) : -1;
		if (r >= 0)
			return r;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
void Drawable::setAnimationLoopDuration(UnsignedInt numFrames)
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->setAnimationLoopDuration(numFrames);
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::setAnimationCompletionTime(UnsignedInt numFrames)
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->setAnimationCompletionTime(numFrames);
	}
}

//Kris: Manually set a drawable's current animation to specific frame.
//-------------------------------------------------------------------------------------------------
void Drawable::setAnimationFrame( int frame )
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->setAnimationFrame( frame );
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::updateSubObjects()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->updateSubObjects();
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::showSubObject( const AsciiString& name, Bool show )
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
		{
			di->showSubObject( name, show );
		}
	}
	// OpenCNC (Red Alert 3, R6.5): the Red Alert 3 model's parts (SubObjectsUpgrade: a factory's tech level)
	if (TheRA3SubObjectShower)
		TheRA3SubObjectShower( this, name, show );
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3): set by the code that draws Red Alert 3's models (RA3ModelDraw); null: none */
//-------------------------------------------------------------------------------------------------
RA3SubObjectShower TheRA3SubObjectShower = nullptr;
RA3SubObjectQuery TheRA3SubObjectQuery = nullptr;	// (E153 12-05, package 9B: LUA-3)
RA3DestructionVisualHook TheRA3DestructionVisual = nullptr;
RA3DestructionBoneQuery TheRA3DestructionBoneQuery = nullptr;
RA3DynamicsQueryHook TheRA3DynamicsQuery = nullptr;

#ifdef ALLOW_ANIM_INQUIRIES
// srj sez: not sure if this is a good idea, for net sync reasons...
//-------------------------------------------------------------------------------------------------
/**
	This call asks, "In the current animation (if any) how far along are you, from 0.0f to 1.0f".
*/
Real Drawable::getAnimationScrubScalar() const // lorenzen
{
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
		{
			return di->getAnimationScrubScalar();
		}
	}

	return 0.0f;

}
#endif

//-------------------------------------------------------------------------------------------------
Int Drawable::getPristineBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const
{
	Int count = 0;
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		if (maxBones <= 0)
			break;

		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		// (OpenCNC, R5.8) a Red Alert 3 model's: its first draw module with them (the others draw parts of it)
		const WeaponBoneDrawInterface* wi = di ? nullptr : (*dm)->getWeaponBoneDrawInterface();
		if (wi)
		{
			const Int subcount = wi->getRestBonePositions(m_conditionState, boneNamePrefix, startIndex, positions, transforms, maxBones);
			if (subcount > 0)
			{
				// OpenCNC (rules 4, E154 12-05, the package 10 A3: DRW-4; 9000E0, E1) a <prefix>01... query joins every draw module's,
				// as the original's (GGC_RA3_PUBLIC_BONES_OLD=1: the first module with them, as before)
				if (startIndex < 1 || !wi->ra3ChainsModules())
					return count + subcount;
				count += subcount;
				if (positions)
					positions += subcount;
				if (transforms)
					transforms += subcount;
				maxBones -= subcount;
				continue;
			}
		}
		if (di)
		{
			Int subcount =
				di->getPristineBonePositionsForConditionState(m_conditionState, boneNamePrefix, startIndex, positions, transforms, maxBones);

			if (subcount > 0)
			{
				count += subcount;
				if (positions)
					positions += subcount;
				if (transforms)
					transforms += subcount;
				maxBones -= subcount;
			}
		}
	}
	return count;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1; claude_docs/pkg10_1205.md) see the header: the module
	* the BuildingDestruction names (no name: the first, 6E1E20), its default states; none there: no bones */
//-------------------------------------------------------------------------------------------------
Int Drawable::ra3DefaultBonePositions(Int drawIndex, const char* boneNamePrefix, Coord3D* positions, Matrix3D* transforms, Int maxBones) const
{
	const Int want = drawIndex >= 0 ? drawIndex : 0;
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const WeaponBoneDrawInterface* wi = (*dm)->getWeaponBoneDrawInterface();
		if (wi && wi->getRA3DrawIndex() == want)
			return wi->getRestBonePositionsFor(ModelConditionFlags(), boneNamePrefix, 1, positions, transforms, maxBones);
	}
	return 0;
}

//-------------------------------------------------------------------------------------------------
Int Drawable::getCurrentClientBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const
{
	Int count = 0;
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		if (maxBones <= 0)
			break;

		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
		{
			Int subcount =
				di->getCurrentBonePositions(boneNamePrefix, startIndex, positions, transforms, maxBones);

			if (subcount > 0)
			{
				count += subcount;
				if (positions)
					positions += subcount;
				if (transforms)
					transforms += subcount;
				maxBones -= subcount;
			}
		}
	}
	return count;
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::getCurrentWorldspaceClientBonePositions(const char* boneName, Matrix3D& transform) const
{
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di && di->getCurrentWorldspaceClientBonePositions(boneName, transform))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void Drawable::setTerrainDecal(TerrainDecalType type)
{
	if (m_terrainDecalType == type)
		return;

	m_terrainDecalType=type;

	DrawModule** dm = getDrawModules();

	//Only the first draw module gets a decal to prevent stacking.
	//Should be okay as long as we keep the primary object in the
	//first module.
	if (*dm)
		(*dm)->setTerrainDecal(type);

}

//-------------------------------------------------------------------------------------------------
void Drawable::setTerrainDecalSize(Real x, Real y)
{
	DrawModule** dm = getDrawModules();

	if (*dm)
		(*dm)->setTerrainDecalSize(x,y);
}

//-------------------------------------------------------------------------------------------------
void Drawable::setTerrainDecalFadeTarget(Real target, Real rate)
{
	if (m_decalOpacityFadeTarget != target)
	{
		m_decalOpacityFadeTarget = target;
		m_decalOpacityFadeRate = rate;
	}
	//else
	//	m_decalOpacityFadeRate = 0;

}

//-------------------------------------------------------------------------------------------------
void Drawable::setShadowsEnabled(Bool enable)
{
	// set status bit
	if( enable )
		setDrawableStatus( DRAWABLE_STATUS_SHADOWS );
	else
		clearDrawableStatus( DRAWABLE_STATUS_SHADOWS );

	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->setShadowsEnabled(enable);
	}
}

//-------------------------------------------------------------------------------------------------
/**frees all shadow resources used by this module - used by Options screen.*/
void Drawable::releaseShadows()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->releaseShadows();
	}
}

//-------------------------------------------------------------------------------------------------
/**create shadow resources if not already present. Used by Options screen.*/
void Drawable::allocateShadows()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->allocateShadows();
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::setFullyObscuredByShroud(Bool fullyObscured)
{
	if (m_drawableFullyObscuredByShroud != fullyObscured)
	{
		for (DrawModule** dm = getDrawModules(); *dm; ++dm)
		{
			(*dm)->setFullyObscuredByShroud(fullyObscured);
		}
		m_drawableFullyObscuredByShroud = fullyObscured;
	}
}

//-------------------------------------------------------------------------------------------------
/** Set drawable's "selected" status, if not already set.  Also update running
 * total count of selected drawables. */
//-------------------------------------------------------------------------------------------------
void Drawable::friend_setSelected()
{
	if(isSelected() == false)
	{
		m_selected = TRUE;
		onSelected();
	}

}

//-------------------------------------------------------------------------------------------------
/** Clear drawable's "selected" status, if not already clear.  Also update running
 * total count of selected drawables. */
//-------------------------------------------------------------------------------------------------
void Drawable::friend_clearSelected()
{
	if(isSelected())
	{
		m_selected = FALSE;
		onUnselected();
	}
}

// ------------------------------------------------------------------------------------------------
/** Flash the drawable with the color */
// ------------------------------------------------------------------------------------------------
void Drawable::colorFlash( const RGBColor* color, UnsignedInt decayFrames, UnsignedInt attackFrames, UnsignedInt sustainAtPeak )
{
	if (m_colorTintEnvelope == nullptr)
		m_colorTintEnvelope = newInstance(TintEnvelope);

	if( color )
	{
		m_colorTintEnvelope->play( color, attackFrames, decayFrames, sustainAtPeak);
	}
	else
	{
		RGBColor white;
		white.setFromInt(0xffffffff);
		m_colorTintEnvelope->play( &white );
	}
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::hasActiveRA3Tint() const
{
	if (testTintStatus(TINT_STATUS_DISABLED) || testTintStatus(TINT_STATUS_GAINING_SUBDUAL_DAMAGE) ||
	    testTintStatus(TINT_STATUS_FRENZY) || testTintStatus(TINT_STATUS_RA3_UNMANNED))
		return TRUE;
	return m_colorTintEnvelope != nullptr && m_colorTintEnvelope->isEffective();
}

//-------------------------------------------------------------------------------------------------
void Drawable::playRA3CustomTint( const RGBColor *multColor, Real preSec, Real postSec, Real sustainSec, Real frequency, Real amplitude )
{
	if (!multColor || hasActiveRA3Tint())
		return;
	if (m_colorTintEnvelope == nullptr)
		m_colorTintEnvelope = newInstance(TintEnvelope);
	// Retail 0x006DCAE0 / 0x0052E280: shaders multiply by (1 + envelopeColor), so retail multiplicative (R,G,B) -> delta (R-1, G-1, B-1);
	// TintEnvelope steps at 30 client Hz (stepMult = 2.0f at 15Hz logic, matching selection flash 0x0053A730).
	RGBColor delta;
	delta.red   = multColor->red   - 1.0f;
	delta.green = multColor->green - 1.0f;
	delta.blue  = multColor->blue  - 1.0f;
	m_ra3CustomTintBaseDelta = delta;
	m_ra3CustomTintFreq = frequency;
	m_ra3CustomTintAmp = amplitude;
	m_ra3CustomTintPhase = 0.0f;
	m_ra3CustomTintActive = TRUE;
	const UnsignedInt attackFrames  = (UnsignedInt)ceilf(std::max(0.0f, preSec) * 30.0f);
	const UnsignedInt decayFrames   = std::max<UnsignedInt>(1u, (UnsignedInt)ceilf(std::max(0.0f, postSec) * 30.0f));
	const UnsignedInt sustainFrames = (UnsignedInt)ceilf(std::max(0.0f, sustainSec) * 30.0f);
	m_colorTintEnvelope->play(&delta, attackFrames, decayFrames, sustainFrames);
}

//-------------------------------------------------------------------------------------------------
void Drawable::clearRA3CustomTint()
{
	if (!m_ra3CustomTintActive)
		return;
	m_ra3CustomTintActive = FALSE;
	m_ra3CustomTintFreq = 0.0f;
	m_ra3CustomTintAmp = 0.0f;
	if (m_colorTintEnvelope != nullptr &&
	    !testTintStatus(TINT_STATUS_DISABLED) && !testTintStatus(TINT_STATUS_GAINING_SUBDUAL_DAMAGE) &&
	    !testTintStatus(TINT_STATUS_FRENZY) && !testTintStatus(TINT_STATUS_RA3_UNMANNED))
	{
		m_colorTintEnvelope->release();
	}
}

// ------------------------------------------------------------------------------------------------
/** Tint a drawable a specified color */
// ------------------------------------------------------------------------------------------------
void Drawable::colorTint( const RGBColor* color )
{
	if( color )
	{
		// set the color via color flash
		colorFlash( color, 0, 0, ~0u );
	}
	else
	{
		if (m_colorTintEnvelope == nullptr)
			m_colorTintEnvelope = newInstance(TintEnvelope);

		// remove the tint applied to the object
		m_colorTintEnvelope->rest();
	}

}

//-------------------------------------------------------------------------------------------------
/** Gathering point for all things besides actual selection that must happen on selection */
//-------------------------------------------------------------------------------------------------
void Drawable::onSelected()
{

	flashAsSelected();//much simpler

	Object* obj = getObject();
	if ( obj )
	{
		ContainModuleInterface* contain = obj->getContain();
		if ( contain )
		{
			contain->clientVisibleContainedFlashAsSelected();
		}
	}

}

//-------------------------------------------------------------------------------------------------
/** Gathering point for all things besides actual selection that must happen on deselection */
//-------------------------------------------------------------------------------------------------
void Drawable::onUnselected()
{
	// nothing
}

//-------------------------------------------------------------------------------------------------
/** get FX color value to add to ALL LIGHTS when drawing */
//-------------------------------------------------------------------------------------------------
const Vector3 * Drawable::getTintColor() const
{
	if ( m_colorTintEnvelope )
	{
		if (m_colorTintEnvelope->isEffective())
		{
			return m_colorTintEnvelope->getColor();
		}
	}

	return nullptr;

}
//-------------------------------------------------------------------------------------------------
/** get SELECTION color value to add to ALL LIGHTS when drawing */
//-------------------------------------------------------------------------------------------------
const Vector3 * Drawable::getSelectionColor()	const
{
	if (m_selectionFlashEnvelope)
	{
		if (m_selectionFlashEnvelope->isEffective())
		{
			return m_selectionFlashEnvelope->getColor();
		}
	}

	return nullptr;

}


//-------------------------------------------------------------------------------------------------
/** fades the object out gradually...how gradually is determined by number of frames */
//-------------------------------------------------------------------------------------------------
void Drawable::fadeOut( UnsignedInt frames )		///< cloak object
{
	setDrawableOpacity(1.0);
	m_fadeMode = FADING_OUT;
	m_timeToFade = frames;
	m_timeElapsedFade = 0;
}

//-------------------------------------------------------------------------------------------------
/** fades the object in gradually...how gradually is determined by number of frames */
//-------------------------------------------------------------------------------------------------
void Drawable::fadeIn( UnsignedInt frames )		///< decloak object
{
	setDrawableOpacity(0.0);
	m_fadeMode = FADING_IN;
	m_timeToFade = frames;
	m_timeElapsedFade = 0;
}


//-------------------------------------------------------------------------------------------------
Real Drawable::getScale () const
{
	return m_instanceScale;
//	return getTemplate()->getAssetScale();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::reactToBodyDamageStateChange(BodyDamageType newState)
{
	static const ModelConditionFlagType TheDamageMap[BODYDAMAGETYPE_COUNT] =
	{
		MODELCONDITION_INVALID,
		MODELCONDITION_DAMAGED,
		MODELCONDITION_REALLY_DAMAGED,
		MODELCONDITION_RUBBLE,
	};

	ModelConditionFlags newDamage;
	if (TheDamageMap[newState] != MODELCONDITION_INVALID)
		newDamage.set(TheDamageMap[newState]);

	clearAndSetModelConditionFlags(
		MAKE_MODELCONDITION_MASK3(MODELCONDITION_DAMAGED, MODELCONDITION_REALLY_DAMAGED, MODELCONDITION_RUBBLE),
		newDamage);

  // When loading map, ambient sound starting is handled by onLevelStart(), so that we can
  // correctly react to customizations
  if ( !TheGameLogic->isLoadingMap() )
 	  startAmbientSound(newState, TheGlobalData->m_timeOfDay);
}

//-------------------------------------------------------------------------------------------------
void Drawable::setEffectiveOpacity( Real pulseFactor, Real explicitOpacity /* = -1.0f */)
{
	if( explicitOpacity != -1.0f )
	{
		m_stealthOpacity = MIN( 1.0f, MAX( 0.0f, explicitOpacity ) );
	}

	Real pf = MIN(1.0f, MAX(0.0f, pulseFactor));

	Real pulseMargin = (1.0f - m_stealthOpacity);
	Real pulseAmount = pulseMargin * pf;

	m_effectiveStealthOpacity = m_stealthOpacity + pulseAmount;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, 2026-10-31): how see-through setRA3TimedOpacity makes it now (1: not, once its time is up) */
//-------------------------------------------------------------------------------------------------
Real Drawable::ra3TimedOpacity() const
{
	return TheGameLogic && TheGameLogic->getFrame() < m_ra3TimedOpacityUntil ? m_ra3TimedOpacity : 1.0f;
}

//-------------------------------------------------------------------------------------------------
void Drawable::imitateStealthLook( Drawable& otherDraw )
{
  m_stealthOpacity = otherDraw.friend_getStealthOpacity();
  m_explicitOpacity = otherDraw.friend_getExplicitOpacity();
  m_effectiveStealthOpacity = otherDraw.friend_getEffectiveStealthOpacity();
  m_hidden = otherDraw.isDrawableEffectivelyHidden();
  m_hiddenByStealth = otherDraw.isDrawableEffectivelyHidden();
  m_stealthLook = otherDraw.getStealthLook();
  m_secondMaterialPassOpacity = otherDraw.getSecondMaterialPassOpacity();

}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E243 12-13, the third cycle's group 2 no. 16 V1 CREATE_FX: the playtest 12-09 issue 43; FXListBehavior's onCreate events, E2
	data) the object's onCreate effects (the importer's UnitSpecificFX RA3CreateFX1, 2...: Importer::ra3CreateFXBlock), played once at
	its place and facing (FXList::doFXObj: OrientToObject's default). Rules 4 in the Red Alert 3 mode only; GGC_RA3_CREATE_FX_OLD=1 (read
	once): none, as before. The client's effects (TheRA3FXListPlayer: no logic random, 0 CRC). STAND-IN: at the drawable's first update
	(the original's in the creation, its place given before its modules: r26 7C1C90; ours is placed after it is made, so the first
	update, the same logic frame). 2: played, 1: none */
//-------------------------------------------------------------------------------------------------
static Int ra3PlayCreateFX( const Object *obj )
{
	static const Bool s_old = getenv("GGC_RA3_CREATE_FX_OLD") != nullptr && getenv("GGC_RA3_CREATE_FX_OLD")[0] == '1';
	if (s_old || obj == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return 1;
	const ThingTemplate *tmpl = obj->getTemplate();
	Int played = 1;
	for (Int n = 1; n <= 8; ++n)
	{
		AsciiString key;
		key.format("RA3CreateFX%d", n);
		if (!tmpl->ra3HasPerUnitFX(key))
			break;
		if (const FXList *fx = tmpl->getPerUnitFX(key))
		{
			FXList::doFXObj(fx, obj);
			played = 2;
		}
	}
	return played;
}

//-------------------------------------------------------------------------------------------------
/** update is called once per frame */
//-------------------------------------------------------------------------------------------------
//DECLARE_PERF_TIMER(updateDrawable)
void Drawable::updateDrawable(Real timeScale)
{
	//USE_PERF_TIMER(updateDrawable)

	UnsignedInt now = TheGameLogic->getFrame();
	Object *obj = getObject();
	// OpenCNC (E243 12-13, V1 CREATE_FX) the first update: its object's onCreate effects (rules 4; GGC_RA3_CREATE_FX_OLD=1: none)
	if (m_ra3CreateFXState == 0)
		m_ra3CreateFXState = ra3PlayCreateFX( obj );

	{
		for (ClientUpdateModule** cu = getClientUpdateModules(); cu && *cu; ++cu)
		{
			(*cu)->clientUpdate();
		}
	}

	{

		// handle fading in or out
		// TheSuperHackers @tweak bobtista 15/09/2026 Decouple Drawable fade timing from render updates.
		if (m_fadeMode != FADING_NONE)
		{
			m_timeElapsedFade += timeScale;

			Real opacity;
			if (m_timeElapsedFade >= m_timeToFade)
			{
				opacity = m_fadeMode == FADING_IN ? 1.0f : 0.0f;
				m_fadeMode = FADING_NONE;
			}
			else
			{
				Real numer = (m_fadeMode == FADING_IN) ? (m_timeElapsedFade) : (m_timeToFade-m_timeElapsedFade);
				opacity = numer/(Real)m_timeToFade;
			}
			setDrawableOpacity(opacity);
		}
	}


	if ( getTerrainDecalType() != TERRAIN_DECAL_NONE )
	{
		DrawModule** dm = getDrawModules();

		if (*dm)
		{
			// TheSuperHackers @tweak bobtista 15/09/2026 Decouple decal opacity fade timing from render updates.
			if (m_decalOpacityFadeRate != 0)
			{
				//LERP
				m_decalOpacity += m_decalOpacityFadeRate * timeScale;
			}
			//---------------

			if (m_decalOpacityFadeRate < 0 && m_decalOpacity <= 0 )
			{
				m_decalOpacityFadeRate = 0.0f;
				m_decalOpacity = 0.0f;
				this->setTerrainDecal(TERRAIN_DECAL_NONE);
			}
			else if (m_decalOpacityFadeRate > 0 && m_decalOpacity >= 1.0f)
			{
				m_decalOpacity = 1.0f;
				m_decalOpacityFadeRate = 0.0f;
				(*dm)->setTerrainDecalOpacity(m_decalOpacity);
			}
			else if (m_decalOpacityFadeRate != 0)
			{
				(*dm)->setTerrainDecalOpacity(m_decalOpacity);
			}

		}
	}
	else
		m_decalOpacity = 0;


	{

		if (m_expirationDate != 0 && now >= m_expirationDate)
		{
			DEBUG_ASSERTCRASH(obj == nullptr, ("Drawables with Objects should not have expiration dates!"));
			TheGameClient->destroyDrawable(this);
			return;
		}
	}

	{

		if (m_flashCount > 0  && (TheGameClient->getFrame() % DRAWABLE_FRAMES_PER_FLASH) == 0)
		{
			RGBColor tmp;
			tmp.setFromInt(m_flashColor);
			colorFlash(&tmp);
			m_flashCount--;
		}
	}

	//Lets figure out whether we should be changing colors right about now
	// we'll use an ifelseif ladder since we are scanning bits
	if( m_prevTintStatus != m_tintStatus )// edge test
	{
		if ( testTintStatus( TINT_STATUS_DISABLED ) )
		{
			if (m_colorTintEnvelope == nullptr)
				m_colorTintEnvelope = newInstance(TintEnvelope);
			m_colorTintEnvelope->play( TheGlobalData->m_ra3Only ? &RA3_DISABLED_COLOR : &DARK_GRAY_DISABLED_COLOR, 30, 30, SUSTAIN_INDEFINITELY);
		}
		else if( testTintStatus(TINT_STATUS_GAINING_SUBDUAL_DAMAGE) )
		{
			// Disabled has precedence, so it goes first
			if (m_colorTintEnvelope == nullptr)
				m_colorTintEnvelope = newInstance(TintEnvelope);
			m_colorTintEnvelope->play( &SUBDUAL_DAMAGE_COLOR, 150, 150, SUSTAIN_INDEFINITELY);
		}
		else if( testTintStatus(TINT_STATUS_FRENZY) )
		{
			// Disabled has precedence, so it goes first
			if (m_colorTintEnvelope == nullptr)
				m_colorTintEnvelope = newInstance(TintEnvelope);

      m_colorTintEnvelope->play( isKindOf( KINDOF_INFANTRY) ? &FRENZY_COLOR_INFANTRY:&FRENZY_COLOR, 30, 30, SUSTAIN_INDEFINITELY);

    }
//		else if ( testTintStatus( TINT_STATUS_POISONED) )
//		{
//			if (m_colorTintEnvelope == nullptr)
//				m_colorTintEnvelope = newInstance(TintEnvelope);
//			m_colorTintEnvelope->play( &SICKLY_GREEN_POISONED_COLOR, 30, 30, SUSTAIN_INDEFINITELY);
//		}
//		else if ( testTintStatus( TINT_STATUS_IRRADIATED) )
//		{
//			if (m_colorTintEnvelope == nullptr)
//				m_colorTintEnvelope = newInstance(TintEnvelope);
//			m_colorTintEnvelope->play( &RED_IRRADIATED_COLOR, 30, 30, SUSTAIN_INDEFINITELY);
//		}
		else if( testTintStatus(TINT_STATUS_RA3_UNMANNED) )
		{
			if (m_colorTintEnvelope == nullptr)
				m_colorTintEnvelope = newInstance(TintEnvelope);
			m_colorTintEnvelope->play( &RA3_UNMANNED_COLOR, 30, 30, SUSTAIN_INDEFINITELY);
		}
		else
		{
			// NO TINTING SHOULD BE PRESENT (unless a custom RA3 TintObjectsNugget envelope is active)
			if (!m_ra3CustomTintActive)
			{
				if (m_colorTintEnvelope == nullptr)
					m_colorTintEnvelope = newInstance(TintEnvelope);
				m_colorTintEnvelope->release(); // head on back to normal, now
			}
		}

	}
	else if (testTintStatus(TINT_STATUS_DISABLED) || testTintStatus(TINT_STATUS_GAINING_SUBDUAL_DAMAGE) ||
	         testTintStatus(TINT_STATUS_FRENZY) || testTintStatus(TINT_STATUS_RA3_UNMANNED))
	{
		m_ra3CustomTintActive = FALSE;
	}

	m_prevTintStatus = m_tintStatus;//for next frame

	if ( obj )
	{
		if ( ! obj->isEffectivelyDead() )
			clearTintStatus( TINT_STATUS_IRRADIATED); // so the res glow stops when not exposed
	}

	if (m_colorTintEnvelope)
	{
		const Bool flash30Hz = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && m_ra3CustomTintActive;
		m_colorTintEnvelope->update( flash30Hz ? 2.0f : 1.0f ); // defector fx, disable fx, RA3 TintObjectsNugget (30 client steps/s)...
		if (m_ra3CustomTintActive)
		{
			if (!m_colorTintEnvelope->isEffective())
			{
				m_ra3CustomTintActive = FALSE;
			}
			else if (m_ra3CustomTintFreq > 0.0f && m_ra3CustomTintAmp != 0.0f)
			{
				// Retail 0x0052E280: sinusoidal modulation around custom tint color during sustain/fade
				const Real dtSec = (1.0f / (Real)LOGICFRAMES_PER_SECOND);
				m_ra3CustomTintPhase += dtSec * m_ra3CustomTintFreq * 6.2831853f;
				const Real osc = 1.0f + sinf(m_ra3CustomTintPhase) * m_ra3CustomTintAmp;
				RGBColor modPeak;
				modPeak.red   = (m_ra3CustomTintBaseDelta.red   + 1.0f) * osc - 1.0f;
				modPeak.green = (m_ra3CustomTintBaseDelta.green + 1.0f) * osc - 1.0f;
				modPeak.blue  = (m_ra3CustomTintBaseDelta.blue  + 1.0f) * osc - 1.0f;
				m_colorTintEnvelope->setModulatedColor(&modPeak);
			}
		}
	}

	if (m_selectionFlashEnvelope)
	{
		static const Bool flashMultOld = getenv("GGC_RA3_SELECT_FLASH_MULT_OLD") && getenv("GGC_RA3_SELECT_FLASH_MULT_OLD")[0] == '1';
		const Bool flash30Hz = !flashMultOld && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game();
		m_selectionFlashEnvelope->update( flash30Hz ? 2.0f : 1.0f ); // selection flashing (53A730: 30 client steps/s in RA3)
	}

	//If we have an ambient sound, and we aren't currently playing it, attempt to play it now.
  // However, if the attached sound is a one-shot (non-looping) sound, don't restart it -- only
  // start it ONCE. The problem is, looping sounds need to keep being restarted. Why? Because
  // MilesAudioManager will kill the sound (in MilesAudioManager::processPlayingList) if gets
  // out of range. Looping ambient sounds need to restart if the user moves back into range.
  // The MilesAudioManager doesn't handle this, so we need to keep checking looping sounds
  // to see if they are in range. But this messes up non-looping sounds -- they keep looping!
  // End result: a hack of testing the looping bit and only restarting the sound if the looping
  // bit is on and the loop count is 0 (loop forever).
  if( m_ambientSound && m_ambientSoundEnabled && m_ambientSoundEnabledFromScript &&
      !m_ambientSound->getEventName().isEmpty() && !m_ambientSound->isCurrentlyPlaying() )
  {
    const AudioEventInfo * eventInfo = m_ambientSound->getAudioEventInfo();

    if ( eventInfo == nullptr && TheAudio != nullptr )
    {
      // We'll need this in a second anyway so cache it
      TheAudio->getInfoForAudioEvent( m_ambientSound.Peek() );
      eventInfo = m_ambientSound->getAudioEventInfo();
    }

    if ( eventInfo == nullptr || ( eventInfo->isPermanentSound() ) )
    {
  		startAmbientSound();
    }
 	}
}

//-------------------------------------------------------------------------------------------------
// Called just after the level loads. Only called for NEW games, not save games.
void Drawable::onLevelStart()
{
  // Make sure the current ambient sound is playing if it should be playing. Needed because
  // the call to startAmbientSound in the constructor is too early to
  // actually start the sound if the constructor is called during level load.
  if( m_ambientSoundEnabled && m_ambientSoundEnabledFromScript &&
      ( m_ambientSound == nullptr ||
        ( !m_ambientSound->getEventName().isEmpty() && !m_ambientSound->isCurrentlyPlaying() ) ) )
  {
    // Unlike the check in the update() function, we want to do this for looping & one-shot sounds equally
    startAmbientSound();
  }
}

//-------------------------------------------------------------------------------------------------
void Drawable::flashAsSelected( const RGBColor *color ) ///< drawable takes care of the details if you spec no color
{
	if (m_selectionFlashEnvelope == nullptr)
		m_selectionFlashEnvelope = newInstance(TintEnvelope);

	if ( color )
	{
		m_selectionFlashEnvelope->play( color, 0, 4 );
	}
	else
	{
		Object *obj = getObject();
		if (obj)
		{
			RGBColor tempColor;
			if (TheGlobalData->m_selectionFlashHouseColor)
				tempColor.setFromInt(obj->getIndicatorColor());
			else
				tempColor.setFromInt(0xffffffff);//white

			Real saturation = TheGlobalData->m_selectionFlashSaturationFactor;
			saturateRGB( tempColor, saturation );
			m_selectionFlashEnvelope->play( &tempColor, 0, 4 );

		}
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::applyPhysicsXform(Matrix3D* mtx)
{
	if (m_physicsXform != nullptr)
	{
		// TheSuperHackers @tweak Advance physics only on WW Sync frames.
		if (WW3D::Get_Sync_Frame_Time() != 0)
		{
			m_physicsXform->setPrevTotals();
			calcPhysicsXform(*m_physicsXform);

			// New or previously undrawn objects have no result from the previous logic step.
			if (m_physicsXform->m_syncTime != WW3D::Get_Previous_Sync_Time())
			{
				m_physicsXform->setPrevTotals();
			}
			m_physicsXform->m_syncTime = WW3D::Get_Sync_Time();
		}

		// TheSuperHackers @tweak bobtista 14/09/2026 Interpolate the rendered transform between
		// logic frames, so the motion stays smooth when the render rate is above the logic rate.
		const Real t = TheFramePacer->getLogicFramePhase();

		const Real interpPitch = WWMath::Lerp(m_physicsXform->m_prevTotalPitch, m_physicsXform->m_totalPitch, t);
		const Real interpRoll = WWMath::Lerp(m_physicsXform->m_prevTotalRoll, m_physicsXform->m_totalRoll, t);
		const Real interpYaw = WWMath::Lerp(m_physicsXform->m_prevTotalYaw, m_physicsXform->m_totalYaw, t);
		const Real interpZ = WWMath::Lerp(m_physicsXform->m_prevTotalZ, m_physicsXform->m_totalZ, t);

		mtx->Translate(0.0f, 0.0f, interpZ);
		mtx->Rotate_Y( interpPitch );
		mtx->Rotate_X( -interpRoll );
		mtx->Rotate_Z( interpYaw );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool Drawable::calcPhysicsXform(PhysicsXformInfo& info)
{
	Bool hasPhysicsXform = false;

	if (const Locomotor *locomotor = getLocomotor())
	{
		switch (locomotor->getAppearance())
		{
			case LOCO_WHEELS_FOUR:
				calcPhysicsXformWheels(locomotor, info);
				hasPhysicsXform = true;
				break;
			case LOCO_MOTORCYCLE:
				calcPhysicsXformMotorcycle( locomotor, info );
				hasPhysicsXform = true;
				break;
			case LOCO_TREADS:
				calcPhysicsXformTreads(locomotor, info);
				hasPhysicsXform = true;
				break;
			case LOCO_HOVER:
			case LOCO_WINGS:
				calcPhysicsXformHoverOrWings(locomotor, info);
				hasPhysicsXform = true;
				break;
			case LOCO_THRUST:
				calcPhysicsXformThrust(locomotor, info);
				hasPhysicsXform = true;
				break;
		}
	}

  if (hasPhysicsXform)
  {
    // HOTFIX: Ensure that we are not passing denormalized values back to caller
    // @todo remove hotfix
    if (info.m_totalPitch>-1e-20f&&info.m_totalPitch<1e-20f)
      info.m_totalPitch=0.f;
    if (info.m_totalRoll>-1e-20f&&info.m_totalRoll<1e-20f)
      info.m_totalRoll=0.f;
    if (info.m_totalYaw>-1e-20f&&info.m_totalYaw<1e-20f)
      info.m_totalYaw=0.f;
    if (info.m_totalZ>-1e-20f&&info.m_totalZ<1e-20f)
      info.m_totalZ=0.f;
  }

	return hasPhysicsXform;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformThrust( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == nullptr)
		m_locoInfo = newInstance(DrawableLocoInfo);

	Real THRUST_ROLL = locomotor->getThrustRoll();
	Real WOBBLE_RATE = locomotor->getWobbleRate();
	Real MAX_WOBBLE  = locomotor->getMaxWobble();
	Real MIN_WOBBLE  = locomotor->getMinWobble();

	//
	// this is a kind of quick thrust implementation cause we need scud missiles to wobble *now*,
	// we deal with just adjusting pitch, yaw, and roll just a little bit
	//

	if( WOBBLE_RATE )
	{

		if( m_locoInfo->m_wobble >= 1.0f )
		{

			if( m_locoInfo->m_pitch < MAX_WOBBLE - WOBBLE_RATE * 2 )
			{

				m_locoInfo->m_pitch += WOBBLE_RATE;
				m_locoInfo->m_yaw += WOBBLE_RATE;

			}
			else
			{

				m_locoInfo->m_pitch += (WOBBLE_RATE / 2.0f);
				m_locoInfo->m_yaw += (WOBBLE_RATE / 2.0f);

			}

			if( m_locoInfo->m_pitch >= MAX_WOBBLE )
				m_locoInfo->m_wobble = -1.0f;

		}
		else
		{

			if( m_locoInfo->m_pitch >= MIN_WOBBLE + WOBBLE_RATE * 2.0f )
			{

				m_locoInfo->m_pitch -= WOBBLE_RATE;
				m_locoInfo->m_yaw -= WOBBLE_RATE;

			}
			else
			{

				m_locoInfo->m_pitch -= (WOBBLE_RATE / 2.0f);
				m_locoInfo->m_yaw -= (WOBBLE_RATE / 2.0f);

			}
			if( m_locoInfo->m_pitch <= MIN_WOBBLE )
				m_locoInfo->m_wobble = 1.0f;

		}

		info.m_totalPitch = m_locoInfo->m_pitch;
		info.m_totalYaw = m_locoInfo->m_yaw;

	}

	if( THRUST_ROLL )
	{

		m_locoInfo->m_roll += THRUST_ROLL;
		info.m_totalRoll = m_locoInfo->m_roll;

	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformHoverOrWings( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == nullptr)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real Z_VEL_PITCH_COEFF = locomotor->getPitchByZVelCoef();
	const Real FORWARD_VEL_COEFF = locomotor->getForwardVelCoef();
	const Real LATERAL_VEL_COEFF = locomotor->getLateralVelCoef();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	// get object from logic
	Object *obj = getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return;

	// OpenCNC (E181 12-06, the aircraft move package; GGC_RA3_AIR_BANK_OLD, read once, the client only; r47_result_C (continued) 4 (c),
	// E1: 532CA0 -> 51E800 for the appearances HOVER / HOVER_TANK / WINGS) a Red Alert 3 one: once a logic frame its roll goes toward
	// -cross(P1 - P0, P2 - P1) x LateralVelocityRollFactor of its last three positions (held to +-72 degrees: its path's bend, no slip
	// or acceleration in it) on the spring (RollStiffness, RollDamping) times UniformAxialDamping; the pitch 0 (51E800 only holds it
	// within AccelPitchLimit, nothing drives it), no yaw (no rudder or elevator read), no height. The Apollo's factor is the XSD's 0:
	// the original's does not roll. The sign: into the turn (E0). GGC_RA3_AIR_BANK_LOG=<object id>: its values each logic frame
	static const Bool s_ra3BankOld = getenv("GGC_RA3_AIR_BANK_OLD") != nullptr && getenv("GGC_RA3_AIR_BANK_OLD")[0] == '1';
	static const Int s_ra3BankLog = getenv("GGC_RA3_AIR_BANK_LOG") != nullptr ? atoi(getenv("GGC_RA3_AIR_BANK_LOG")) : 0;
	const LocomotorTemplate *ra3Lt = locomotor->getLocomotorTemplate();
	const Int ra3App = ra3Lt->getRA3Appearance();
	if (!s_ra3BankOld && (ra3App == 2 || ra3App == 3 || ra3App == 4))	// (RA3MoverPath.h: HOVER, HOVER_TANK, WINGS)
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		DrawableLocoInfo *li = m_locoInfo;
		if (li->m_ra3BankCount == 0 || li->m_ra3BankFrame != frame)
		{
			if (li->m_ra3BankCount > 0 && frame != li->m_ra3BankFrame + 1)
				li->m_ra3BankCount = 0;	// (not drawn a while: its positions anew)
			li->m_ra3BankFrame = frame;
			li->m_ra3BankPos[0] = li->m_ra3BankPos[1];
			li->m_ra3BankPos[1] = li->m_ra3BankPos[2];
			li->m_ra3BankPos[2] = *obj->getPosition();
			if (li->m_ra3BankCount < 3)
				++li->m_ra3BankCount;
			Real target = 0.0f;
			if (li->m_ra3BankCount >= 3)
			{
				const Coord3D &p0 = li->m_ra3BankPos[0], &p1 = li->m_ra3BankPos[1], &p2 = li->m_ra3BankPos[2];
				const Real cross = (p1.x - p0.x) * (p2.y - p1.y) - (p1.y - p0.y) * (p2.x - p1.x);
				target = -cross * ra3Lt->getRA3LateralRollFactor();
				const Real limit = 1.2566371f;	// (72 degrees)
				if (target > limit)
					target = limit;
				else if (target < -limit)
					target = -limit;
			}
			li->m_rollRate += (target - li->m_roll) * ROLL_STIFFNESS - li->m_rollRate * ROLL_DAMPING;
			li->m_roll += li->m_rollRate * ra3Lt->getRA3UniformAxialDamping();
			if (Locomotor::ra3LocoXsdOn(obj))
			{
				li->m_yawModulator += locomotor->getRudderCorrectionRate();
				li->m_pitchModulator += locomotor->getElevatorCorrectionRate();
				li->m_rollModulator += locomotor->getRA3AeleronCorrectionRate();
			}
			if (s_ra3BankLog != 0 && s_ra3BankLog == (Int)obj->getID())
				fprintf(stderr, "[ra3bank] f%u %u %s target %.4f roll %.4f rate %.4f (factor %.3f, K %.3f, D %.3f, U %.3f)\n", frame,
					(unsigned)obj->getID(), obj->getTemplate()->getName().str(), target, li->m_roll, li->m_rollRate,
					ra3Lt->getRA3LateralRollFactor(), ROLL_STIFFNESS, ROLL_DAMPING, ra3Lt->getRA3UniformAxialDamping());
		}
		info.m_totalRoll = li->m_roll;
		info.m_totalPitch = 0.0f;
		info.m_totalYaw = 0.0f;
		if (Locomotor::ra3LocoXsdOn(obj))
		{
			info.m_totalYaw += locomotor->getRudderCorrectionDegree() * sin(li->m_yawModulator);
			info.m_totalPitch += locomotor->getElevatorCorrectionDegree() * cos(li->m_pitchModulator);
			info.m_totalRoll += locomotor->getRA3AeleronCorrectionDegree() * sin(li->m_rollModulator);
		}
		info.m_totalZ = 0.0f;
		return;
	}

	// get our position and direction vector
//const Coord3D *pos = getPosition();
	const Coord3D* dir = getUnitDirectionVector2D();
	const Coord3D* accel = physics->getAcceleration();
	const Coord3D* vel = physics->getVelocity();

	m_locoInfo->m_pitchRate += ((-PITCH_STIFFNESS * m_locoInfo->m_pitch) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate));		// spring/damper
	m_locoInfo->m_rollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_roll) + (-ROLL_DAMPING * m_locoInfo->m_rollRate));		// spring/damper

	m_locoInfo->m_pitch += m_locoInfo->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	m_locoInfo->m_roll += m_locoInfo->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	m_locoInfo->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_accelerationPitch)) + (-PITCH_DAMPING * m_locoInfo->m_accelerationPitchRate));		// spring/damper
	m_locoInfo->m_accelerationPitch += m_locoInfo->m_accelerationPitchRate;

	m_locoInfo->m_accelerationRollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_accelerationRoll) + (-ROLL_DAMPING * m_locoInfo->m_accelerationRollRate));		// spring/damper
	m_locoInfo->m_accelerationRoll += m_locoInfo->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch;
	info.m_totalRoll = m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll;

	if (physics->isMotive())
  {
		if (Z_VEL_PITCH_COEFF != 0.0f)
		{
			const Real TINY_DZ = 0.001f;
			if (fabs(vel->z) > TINY_DZ)
			{
				Real pitch = atan2(vel->z, sqrt(sqr(vel->x)+sqr(vel->y)));
				m_locoInfo->m_pitch -= Z_VEL_PITCH_COEFF * pitch;
			}
		}

		// cause the chassis to pitch & roll in reaction to current speed
		Real forwardVel = dir->x * vel->x + dir->y * vel->y;
		m_locoInfo->m_pitch += -(FORWARD_VEL_COEFF * forwardVel);

		Real lateralVel = -dir->y * vel->x + dir->x * vel->y;
		m_locoInfo->m_roll += -(LATERAL_VEL_COEFF * lateralVel);

		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		m_locoInfo->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		m_locoInfo->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}

	// limit acceleration pitch and roll

	if (m_locoInfo->m_accelerationPitch > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (m_locoInfo->m_accelerationRoll > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = -ACCEL_PITCH_LIMIT;



	const Real RUDDER_CORRECTION_DEGREE   = locomotor->getRudderCorrectionDegree();
	const Real RUDDER_CORRECTION_RATE     = locomotor->getRudderCorrectionRate();
	const Real ELEVATOR_CORRECTION_DEGREE = locomotor->getElevatorCorrectionDegree();
	const Real ELEVATOR_CORRECTION_RATE   = locomotor->getElevatorCorrectionRate();
	const Real AELERON_CORRECTION_DEGREE  = locomotor->getRA3AeleronCorrectionDegree();
	const Real AELERON_CORRECTION_RATE    = locomotor->getRA3AeleronCorrectionRate();

  info.m_totalYaw = RUDDER_CORRECTION_DEGREE * sin( m_locoInfo->m_yawModulator += RUDDER_CORRECTION_RATE );
  info.m_totalPitch += ELEVATOR_CORRECTION_DEGREE * cos( m_locoInfo->m_pitchModulator += ELEVATOR_CORRECTION_RATE );
	if (AELERON_CORRECTION_DEGREE != 0.0f && Locomotor::ra3LocoXsdOn(obj))
		info.m_totalRoll += AELERON_CORRECTION_DEGREE * sin( m_locoInfo->m_rollModulator += AELERON_CORRECTION_RATE );


	info.m_totalZ = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E194 12-07, the playtest package: PT7-1 / PT6-B1; 525AA0 from 526BD0, E1 cl30 (r48_result_C 4-1) + E2 data;
	claude_docs/pkg_playtest_1207.md 1) the ground under a Red Alert 3 body whose locomotor has UseTerrainSmoothing, as the original's:
	four corners (pos +- L/2 dir +- W/2 perp), each over the water at the water's surface (85A780; ours isUnderwater), else at its
	layer's height, held to z + (L+W)/2; any corner more than (L+W)/2 off the body's z: FALSE (the centre's normal, the caller's own);
	else the corners' normal n: pitch = asin(n.dir), roll = asin(n.perp). On the sea all four corners are on the surface: level (the
	Riptide ACV rocked on the sea floor's slope before). STAND-IN: L / W = the geometry's major / minor radius x 2 (the original's
	obj+0x134 / +0x138, E0); 6FDD90's term 0 (E0); a SEA_LEVEL locomotor's corner on land not lowered by loco+0x54 + loco+0x44 (E0);
	n = the cross of the diagonals (the original sums the corners' pairwise crosses: the same direction for four points in a plane) */
// OpenCNC (E243 12-13, V1 WHEELS_SEA_CORNER: R50-45 Q4) landLower: a corner on land lowered by it (ra3SeaCornerLower; 0: as before)
static Bool ra3TerrainSmoothPose( const Object *obj, const Coord3D *pos, const Coord3D *dir, Real &pitch, Real &roll, Real h[4], Bool water[4],
		Real landLower )
{
	const Real L = obj->getGeometryInfo().getMajorRadius() * 2.0f;
	const Real W = obj->getGeometryInfo().getMinorRadius() * 2.0f;
	const Real limit = (L + W) * 0.5f;
	if (limit <= 0.0f)
		return FALSE;
	// the corners in turn round the body: front left, front right, rear right, rear left (perp = (-dir.y, dir.x): left)
	static const Real SL[4] = { 1.0f, 1.0f, -1.0f, -1.0f };
	static const Real SW[4] = { 1.0f, -1.0f, -1.0f, 1.0f };
	Coord3D c[4];
	Bool fallBack = FALSE;
	for (Int k = 0; k < 4; ++k)
	{
		c[k].x = pos->x + SL[k] * 0.5f * L * dir->x - SW[k] * 0.5f * W * dir->y;
		c[k].y = pos->y + SL[k] * 0.5f * L * dir->y + SW[k] * 0.5f * W * dir->x;
		Real waterZ = 0.0f;
		water[k] = TheTerrainLogic->isUnderwater( c[k].x, c[k].y, &waterZ );
		Real z = water[k] ? waterZ : TheTerrainLogic->getLayerHeight( c[k].x, c[k].y, obj->getLayer() );
		if (!water[k])
			z -= landLower;	// OpenCNC (E243 12-13, V1 WHEELS_SEA_CORNER) 525AA0: a SEA_LEVEL locomotor's corner on land
		if (z > pos->z + limit)
			z = pos->z + limit;
		if (fabs(z - pos->z) > limit)
			fallBack = TRUE;
		c[k].z = h[k] = z;
	}
	if (fallBack)
		return FALSE;
	const Coord3D d1 = { c[2].x - c[0].x, c[2].y - c[0].y, c[2].z - c[0].z };
	const Coord3D d2 = { c[3].x - c[1].x, c[3].y - c[1].y, c[3].z - c[1].z };
	Coord3D n;
	n.x = d1.y * d2.z - d1.z * d2.y;
	n.y = d1.z * d2.x - d1.x * d2.z;
	n.z = d1.x * d2.y - d1.y * d2.x;
	if (n.z < 0.0f)
	{
		n.x = -n.x;
		n.y = -n.y;
		n.z = -n.z;
	}
	const Real len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
	if (len <= 0.0f)
		return FALSE;
	Real sp = (n.x * dir->x + n.y * dir->y) / len;
	Real sr = (n.y * dir->x - n.x * dir->y) / len;
	sp = sp > 1.0f ? 1.0f : (sp < -1.0f ? -1.0f : sp);
	sr = sr > 1.0f ? 1.0f : (sr < -1.0f ? -1.0f : sr);
	pitch = asinf(sp);
	roll = asinf(sr);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E243 12-13, the third cycle's group 2 no. 16 V1 WHEELS_SEA_CORNER: R50-45 Q4, r50_result_D; 715180-7151B4 E2, 525AA0 E1) how
	much 525AA0 lowers a corner on land (not over the water): a SEA_LEVEL locomotor's (Red Alert 3's BehaviorZ 1) preferred height now
	(+0x44) plus +0x54 (0: no other writer, E1): the Tsunami's water locomotor (PreferredHeight -4) ground + 4; the others 0. Rules 4 in the
	Red Alert 3 mode (WATER_WHEELS' new way); GGC_RA3_WHEELS_SEA_CORNER_OLD=1 (read once): 0, as before. The client's pose (0 CRC) */
//-------------------------------------------------------------------------------------------------
static Real ra3SeaCornerLower( const Locomotor *locomotor )
{
	static const Bool s_old = getenv("GGC_RA3_WHEELS_SEA_CORNER_OLD") != nullptr && getenv("GGC_RA3_WHEELS_SEA_CORNER_OLD")[0] == '1';
	const Int SEA_LEVEL = 1;	// (Locomotor.cpp TheRA3LocoZNames: NO_MOTIVE_FORCE 0, SEA_LEVEL 1)
	if (s_old || locomotor == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return 0.0f;
	return locomotor->getLocomotorTemplate()->getRA3BehaviorZ() == SEA_LEVEL ? locomotor->getPreferredHeight() : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E243 12-13, the third cycle's group 2 no. 16 V1 WHEELS_OVERLAP: R50-45 Q6, r50_result_D; 526BD0 E1 cl30: 525AA0 at its start
	whatever it overlaps, no other branch) the treads take the four corners while they ride on what they crush too. Rules 4 in the Red
	Alert 3 mode (ra3TerrainSmoothGround asks the rest); GGC_RA3_WHEELS_OVERLAP_OLD=1 (read once): not while it overlaps, as before. The
	client's pose (0 CRC) */
//-------------------------------------------------------------------------------------------------
static Bool ra3SmoothOverlapOn()
{
	static const Bool s_old = getenv("GGC_RA3_WHEELS_OVERLAP_OLD") != nullptr && getenv("GGC_RA3_WHEELS_OVERLAP_OLD")[0] == '1';
	return !s_old && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
static Bool ra3DrawSmoothDecalR3On()
{
	const char *v = getenv("GGC_RA3_DRAW_SMOOTH_DECAL_R3_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Real Drawable::ra3CenterSmoothAngleForTest( Real dot )
{
	if (ra3DrawSmoothDecalR3On())
	{
		const Real clamped = dot > 1.0f ? 1.0f : (dot < -1.0f ? -1.0f : dot);
		return asinf( clamped );
	}
	return dot * (PI / 2.0f);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (E194 12-07, PT7-1; Route 3 R3-3 0x525AA0 LABEL_17) the wheels' and the treads' ground pitch / roll (526BD0 =
	FOUR_WHEELS / TREADS): a Red Alert 3 locomotor with UseTerrainSmoothing under rules 4 takes ra3TerrainSmoothPose's 4-corner
	pose when valid, and on !UseTerrainSmoothing or corner height fallback takes 0x525AA0 LABEL_17's asinf(n . dir) / asinf(n . perp)
	from the centre layer normal (GGC_RA3_DRAW_SMOOTH_DECAL_R3_OLD=1: Zero Hour's dot * pi/2, as before). Client only (0 CRC). */
static void ra3TerrainSmoothGround( const Object *obj, const Locomotor *locomotor, const Coord3D *pos, const Coord3D *dir,
	Real &groundPitch, Real &groundRoll, Real bodyPitch, Real bodyRoll, const char *kind )
{
	static const Bool s_old = getenv("GGC_RA3_WATER_WHEELS_OLD") != nullptr && getenv("GGC_RA3_WATER_WHEELS_OLD")[0] == '1';
	static const char *s_log = getenv("GGC_RA3_WHEELS_LOG");
	const Bool smoothing = locomotor->getLocomotorTemplate()->getRA3UseTerrainSmoothing();
	const Bool rules4On = !s_old && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game();
	const Bool on = smoothing && rules4On;
	const Bool centerAsinOn = rules4On && ra3DrawSmoothDecalR3On();
	Bool logIt = FALSE;
	if (s_log != nullptr)	// (a comma-separated list of template names)
	{
		const AsciiString &name = obj->getTemplate()->getName();
		for (const char *p = s_log; !logIt && *p; )
		{
			const char *e = strchr(p, ',');
			const size_t n = e ? (size_t)(e - p) : strlen(p);
			logIt = n == (size_t)name.getLength() && strncmp(p, name.str(), n) == 0;
			p = e ? e + 1 : p + n;
		}
	}
	if (!on && !centerAsinOn && !logIt)
		return;
	Real pitch = groundPitch, roll = groundRoll, h[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	Bool water[4] = { FALSE, FALSE, FALSE, FALSE };
	const Bool corners = smoothing && ra3TerrainSmoothPose( obj, pos, dir, pitch, roll, h, water, ra3SeaCornerLower( locomotor ) );	// (E243, Q4)
	if (logIt)
		fprintf(stderr, "[wheels] f%u %u %s %s smoothing %d on %d xyz %.2f %.2f %.2f centre %.4f %.4f corners %d %.4f %.4f body %.4f %.4f h %.2f%s %.2f%s %.2f%s %.2f%s\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), kind, (int)smoothing, (int)on,
			pos->x, pos->y, pos->z, groundPitch, groundRoll, (int)corners, pitch, roll, bodyPitch, bodyRoll,
			h[0], water[0] ? "w" : "", h[1], water[1] ? "w" : "", h[2], water[2] ? "w" : "", h[3], water[3] ? "w" : "");
	if (on && corners)
	{
		groundPitch = pitch;
		groundRoll = roll;
	}
	else if (centerAsinOn)
	{
		// IDA 0x525AA0 LABEL_17: centre layer normal -> pitch = asin(nx*dir.x + ny*dir.y), roll = asin(ny*dir.x - nx*dir.y)
		Coord3D n = { 0.0f, 0.0f, 1.0f };
		TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &n );
		Real sp = n.x * dir->x + n.y * dir->y;
		Real sr = n.y * dir->x - n.x * dir->y;
		sp = sp > 1.0f ? 1.0f : (sp < -1.0f ? -1.0f : sp);
		sr = sr > 1.0f ? 1.0f : (sr < -1.0f ? -1.0f : sr);
		groundPitch = asinf( sp );
		groundRoll = asinf( sr );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformTreads( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == nullptr)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const Real OVERLAP_SHRINK_FACTOR = 0.8f;
	const Real FLATTENED_OBJECT_HEIGHT = 0.5f;
	const Real LEAVE_OVERLAP_PITCH_KICK = PI/128;
	const Real OVERLAP_ROUGH_VIBRATION_FACTOR = 5.0f;
	const Real MAX_ROUGH_VIBRATION = 0.5f;
	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	// get object from logic
	Object *obj = getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return ;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return;

	// get our position and direction vector
	const Coord3D *pos = getPosition();
	const Coord3D *dir = getUnitDirectionVector2D();
	const Coord3D *accel = physics->getAcceleration();
	const Coord3D *vel = physics->getVelocity();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
/*	Real hheight = */ TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	// override surface normal if we are overlapping another object - crushing it
	Real overlapZ = 0.0f;

	// get object we are currently overlapping, if any
	Object* overlapped = TheGameLogic->findObjectByID(physics->getCurrentOverlap());
	if (overlapped && overlapped->isKindOf(KINDOF_SHRUBBERY)) {
		overlapped = nullptr; // We just smash through shrubbery.  jba.
	}

	if (overlapped)
	{
		const Coord3D *overPos = overlapped->getPosition();
		Real dx = overPos->x - pos->x;
		Real dy = overPos->y - pos->y;
		Real centerDistSqr = sqr(dx) + sqr(dy);

		// compute maximum distance between objects, if their edges just touched
		Real ourSize = getDrawableGeometryInfo().getBoundingCircleRadius();
		Real otherSize = overlapped->getGeometryInfo().getBoundingCircleRadius();
		Real maxCenterDist = otherSize + ourSize;

		// shrink the overlap distance a bit to avoid floating
		maxCenterDist *= OVERLAP_SHRINK_FACTOR;
		if (centerDistSqr < sqr(maxCenterDist))
		{
			Real centerDist = sqrtf(centerDistSqr);
			Real amount = 1.0f - centerDist/maxCenterDist;
			if (amount < 0.0f)
				amount = 0.0f;
			else if (amount > 1.0f)
				amount = 1.0f;

			// rough vibrations proportional to speed when we drive over something
			Real rough = (vel->x*vel->x + vel->y*vel->y) * OVERLAP_ROUGH_VIBRATION_FACTOR;
			if (rough > MAX_ROUGH_VIBRATION)
				rough = MAX_ROUGH_VIBRATION;

			Real height = overlapped->getGeometryInfo().getMaxHeightAbovePosition();

			// do not "go up" flattened crushed things
			Bool flat = false;
			if (overlapped->isKindOf(KINDOF_LOW_OVERLAPPABLE) ||
					overlapped->isKindOf(KINDOF_INFANTRY) ||
					(overlapped->getBodyModule()->getFrontCrushed() && overlapped->getBodyModule()->getBackCrushed()))
			{
				flat = true;
				height = FLATTENED_OBJECT_HEIGHT;
			}

			if (amount < FLATTENED_OBJECT_HEIGHT && flat == false)
			{
				overlapZ = height * 2.0f * amount;

				// compute vector along "surface"
				// not proportional to actual geometry to avoid overlay steep inclines, etc
				Coord3D v;
				v.x = dx/centerDist;
				v.y = dy/centerDist;
				v.z = 0.2f;		// 0.25

				Coord3D up;
				up.x = GameClientRandomValueReal( -rough, rough );
				up.y = GameClientRandomValueReal( -rough, rough );
				up.z = 1.0f;
				up.normalize();

				Coord3D prp;
				prp.crossProduct( v, up, prp );
				normal.crossProduct( prp, v, normal );

				// compute unit normal
				normal.normalize();
			}
			else
			{
				// sitting on top of object
				overlapZ = height;

				normal.x = GameClientRandomValueReal( -rough, rough );
				normal.y = GameClientRandomValueReal( -rough, rough );
				normal.z = 1.0f;
				normal.normalize();
			}
		}
	}
	else	// no overlap this frame
	{
		// if we had an overlap last frame, and we're now in the air, give a
		// kick to the pitch for effect
		if (physics->getPreviousOverlap() != INVALID_ID && m_locoInfo->m_overlapZ > 0.0f)
			m_locoInfo->m_pitchRate += LEAVE_OVERLAP_PITCH_KICK;
	}



	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);
	// OpenCNC (E194 12-07, the playtest package: PT7-1) UseTerrainSmoothing (526BD0 takes the treads too): the four corners, not while
	// it rides on what it crushes (Zero Hour's normal above). GGC_RA3_WATER_WHEELS_OLD=1: as before
	// OpenCNC (E243 12-13, V1 WHEELS_OVERLAP: R50-45 Q6, 526BD0 E1) while it overlaps too (GGC_RA3_WHEELS_OVERLAP_OLD=1: not, as before)
	if (overlapped == nullptr || ra3SmoothOverlapOn())
		ra3TerrainSmoothGround( obj, locomotor, pos, dir, groundPitch, groundRoll, m_locoInfo->m_pitch, m_locoInfo->m_roll, "treads" );

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (overlapped || m_locoInfo->m_overlapZ <= 0.0f)
	{
		m_locoInfo->m_pitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_pitch - groundPitch)) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate));		// spring/damper
		if (m_locoInfo->m_pitchRate > 0.0f)
			m_locoInfo->m_pitchRate *= 0.5f;

		m_locoInfo->m_rollRate += ((-ROLL_STIFFNESS * (m_locoInfo->m_roll - groundRoll)) + (-ROLL_DAMPING * m_locoInfo->m_rollRate));		// spring/damper
	}

	m_locoInfo->m_pitch += m_locoInfo->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	m_locoInfo->m_roll += m_locoInfo->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis recoil dynamics - damp back towards zero

	m_locoInfo->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_accelerationPitch)) + (-PITCH_DAMPING * m_locoInfo->m_accelerationPitchRate));		// spring/damper
	m_locoInfo->m_accelerationPitch += m_locoInfo->m_accelerationPitchRate;

	m_locoInfo->m_accelerationRollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_accelerationRoll) + (-ROLL_DAMPING * m_locoInfo->m_accelerationRollRate));		// spring/damper
	m_locoInfo->m_accelerationRoll += m_locoInfo->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch;
	info.m_totalRoll = m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll;

	if (physics->isMotive())
	{
		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		if (Locomotor::ra3LocoXsdOn(obj) && RA3Mover::handles(obj, locomotor) && ai->getRA3Mover() != nullptr)
		{
			const UnsignedInt frame = TheGameLogic->getFrame();
			const Real curSpd = ai->getRA3Mover()->getLoco().speed * (ai->isRA3ReverseMove() ? -1.0f : 1.0f);
			if (m_locoInfo->m_ra3PrevMoverFrame != frame)
			{
				m_locoInfo->m_ra3MoverAccel = (m_locoInfo->m_ra3PrevMoverFrame == frame - 1) ? (curSpd - m_locoInfo->m_ra3PrevMoverSpeed) : 0.0f;
				m_locoInfo->m_ra3PrevMoverSpeed = curSpd;
				m_locoInfo->m_ra3PrevMoverFrame = frame;
			}
			forwardAccel = m_locoInfo->m_ra3MoverAccel;
		}
		if (forwardAccel < 0.0f && Locomotor::ra3LocoXsdOn(obj) && locomotor->getRA3DontNegateDecelPitch())
			forwardAccel = -forwardAccel;
		m_locoInfo->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		m_locoInfo->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}
	if (Locomotor::ra3LocoXsdOn(obj))
	{
		if (locomotor->getRudderCorrectionDegree() != 0.0f)
			info.m_totalYaw += locomotor->getRudderCorrectionDegree() * sin(m_locoInfo->m_yawModulator += locomotor->getRudderCorrectionRate());
		if (locomotor->getElevatorCorrectionDegree() != 0.0f)
			info.m_totalPitch += locomotor->getElevatorCorrectionDegree() * cos(m_locoInfo->m_pitchModulator += locomotor->getElevatorCorrectionRate());
		if (locomotor->getRA3AeleronCorrectionDegree() != 0.0f)
			info.m_totalRoll += locomotor->getRA3AeleronCorrectionDegree() * sin(m_locoInfo->m_rollModulator += locomotor->getRA3AeleronCorrectionRate());
	}

	// limit recoil pitch and roll

	if (m_locoInfo->m_accelerationPitch > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (m_locoInfo->m_accelerationRoll > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	// adjust z
	if (overlapZ > m_locoInfo->m_overlapZ)
	{
		m_locoInfo->m_overlapZ = overlapZ;
		/// @todo Z needs to accelerate/decelerate, not be directly set (MSB)
		// m_locoInfo->m_overlapZ += 0.4f;
		m_locoInfo->m_overlapZVel = 0.0f;
	}

	Real ztmp = m_locoInfo->m_overlapZ/2.0f;

	// do fake Z physics
	if (m_locoInfo->m_overlapZ > 0.0f)
	{
		m_locoInfo->m_overlapZVel -= 0.2f;
		m_locoInfo->m_overlapZ += m_locoInfo->m_overlapZVel;
	}

	if (m_locoInfo->m_overlapZ <= 0.0f)
	{
		m_locoInfo->m_overlapZ = 0.0f;
		m_locoInfo->m_overlapZVel = 0.0f;
	}
	info.m_totalZ = ztmp;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformWheels( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == nullptr)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real BOUNCE_ANGLE_KICK = locomotor->getBounceKick();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	const Real MAX_SUSPENSION_EXTENSION = locomotor->getMaxWheelExtension(); //-2.3f;
//	const Real MAX_SUSPENSION_COMPRESSION = locomotor->getMaxWheelCompression(); //1.4f;
	const Real WHEEL_ANGLE = locomotor->getWheelTurnAngle(); //PI/8;

	const Bool DO_WHEELS = locomotor->hasSuspension();

	// get object from logic
	Object *obj = getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return ;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return ;

	// get our position and direction vector
	const Coord3D *pos = getPosition();
	const Coord3D *dir = getUnitDirectionVector2D();
	const Coord3D *accel = physics->getAcceleration();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
	Real hheight = TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);
	// OpenCNC (E194 12-07, the playtest package: PT7-1) UseTerrainSmoothing: the four corners, the water's surface under a corner over
	// the water (ra3TerrainSmoothGround; hheight, the suspension's and airborne's, as before). GGC_RA3_WATER_WHEELS_OLD=1: as before
	ra3TerrainSmoothGround( obj, locomotor, pos, dir, groundPitch, groundRoll, m_locoInfo->m_pitch, m_locoInfo->m_roll, "wheels" );

	Bool airborne = obj->isSignificantlyAboveTerrain();

	if (airborne)
	{
		if (DO_WHEELS)
		{
			// Wheels extend when airborne.
			m_locoInfo->m_wheelInfo.m_framesAirborne = 0;
			m_locoInfo->m_wheelInfo.m_framesAirborneCounter++;
			if (pos->z - hheight > -MAX_SUSPENSION_EXTENSION)
			{
				m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (MAX_SUSPENSION_EXTENSION - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				m_locoInfo->m_wheelInfo.m_rearRightHeightOffset += (MAX_SUSPENSION_EXTENSION - m_locoInfo->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
			}
			else
			{
				m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (0 - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				m_locoInfo->m_wheelInfo.m_rearRightHeightOffset += (0 - m_locoInfo->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
			}
		}
		// Calculate suspension info.
		Real length = obj->getGeometryInfo().getMajorRadius();
		Real width = obj->getGeometryInfo().getMinorRadius();
		Real pitchHeight = length*Sin(m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch - groundPitch);
		Real rollHeight = width*Sin(m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll - groundRoll);
		info.m_totalZ = fabs(pitchHeight)/4 + fabs(rollHeight)/4;
		return; // maintain the same orientation while we fly through the air.
	}

	// Bouncy.
	const Bool useRA3MoverVis = Locomotor::ra3LocoXsdOn(obj) && RA3Mover::handles(obj, locomotor) && ai->getRA3Mover() != nullptr;
	Real curSpeed = useRA3MoverVis ? ai->getRA3Mover()->getLoco().speed : physics->getVelocityMagnitude();
#if 1
	Real maxSpeed = ai->getCurLocomotorSpeed();
	// (OpenCNC, rules 4, E92 11-30, AM-5) not with a top speed of 0 (an attribute modifier's SPEED 0: curSpeed / 0)
	if (!airborne && curSpeed > maxSpeed/10 && !(maxSpeed <= 0.0f && RA3AttributeModifierPool::zeroOn()))
	{
		Real factor = curSpeed/maxSpeed;
		if (Locomotor::ra3LocoXsdOn(obj))
			factor *= locomotor->getRA3BounceKickTerrainMult(pos);
		if (fabs(m_locoInfo->m_pitchRate)<factor*BOUNCE_ANGLE_KICK/4 && fabs(m_locoInfo->m_rollRate)<factor*BOUNCE_ANGLE_KICK/8)
		{
			// do the bouncy.
			switch (GameClientRandomValue(0,3))
			{
			case 0:
				m_locoInfo->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 1:
				m_locoInfo->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 2:
				m_locoInfo->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 3:
				m_locoInfo->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			}
		}
	}

#endif

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (!airborne)
	{
		m_locoInfo->m_pitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_pitch - groundPitch)) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate));		// spring/damper
		if (m_locoInfo->m_pitchRate > 0.0f)
			m_locoInfo->m_pitchRate *= 0.5f;

		m_locoInfo->m_rollRate += ((-ROLL_STIFFNESS * (m_locoInfo->m_roll - groundRoll)) + (-ROLL_DAMPING * m_locoInfo->m_rollRate));		// spring/damper
	}

	m_locoInfo->m_pitch += m_locoInfo->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	m_locoInfo->m_roll += m_locoInfo->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	m_locoInfo->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_accelerationPitch)) + (-PITCH_DAMPING * m_locoInfo->m_accelerationPitchRate));		// spring/damper
	m_locoInfo->m_accelerationPitch += m_locoInfo->m_accelerationPitchRate;

	m_locoInfo->m_accelerationRollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_accelerationRoll) + (-ROLL_DAMPING * m_locoInfo->m_accelerationRollRate));		// spring/damper
	m_locoInfo->m_accelerationRoll += m_locoInfo->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch;
	info.m_totalRoll = m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll;

	if (physics->isMotive())
	{
		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		if (useRA3MoverVis)
		{
			const UnsignedInt frame = TheGameLogic->getFrame();
			const Real curSpd = ai->getRA3Mover()->getLoco().speed * (ai->isRA3ReverseMove() ? -1.0f : 1.0f);
			if (m_locoInfo->m_ra3PrevMoverFrame != frame)
			{
				m_locoInfo->m_ra3MoverAccel = (m_locoInfo->m_ra3PrevMoverFrame == frame - 1) ? (curSpd - m_locoInfo->m_ra3PrevMoverSpeed) : 0.0f;
				m_locoInfo->m_ra3PrevMoverSpeed = curSpd;
				m_locoInfo->m_ra3PrevMoverFrame = frame;
			}
			forwardAccel = m_locoInfo->m_ra3MoverAccel;
		}
		if (forwardAccel < 0.0f && Locomotor::ra3LocoXsdOn(obj) && locomotor->getRA3DontNegateDecelPitch())
			forwardAccel = -forwardAccel;
		m_locoInfo->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		m_locoInfo->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}
	if (Locomotor::ra3LocoXsdOn(obj))
	{
		if (locomotor->getRudderCorrectionDegree() != 0.0f)
			info.m_totalYaw += locomotor->getRudderCorrectionDegree() * sin(m_locoInfo->m_yawModulator += locomotor->getRudderCorrectionRate());
		if (locomotor->getElevatorCorrectionDegree() != 0.0f)
			info.m_totalPitch += locomotor->getElevatorCorrectionDegree() * cos(m_locoInfo->m_pitchModulator += locomotor->getElevatorCorrectionRate());
		if (locomotor->getRA3AeleronCorrectionDegree() != 0.0f)
			info.m_totalRoll += locomotor->getRA3AeleronCorrectionDegree() * sin(m_locoInfo->m_rollModulator += locomotor->getRA3AeleronCorrectionRate());
	}

	// limit acceleration pitch and roll

	if (m_locoInfo->m_accelerationPitch > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (m_locoInfo->m_accelerationRoll > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	info.m_totalZ = 0;

	// Calculate suspension info.
	Real length = obj->getGeometryInfo().getMajorRadius();
	Real width = obj->getGeometryInfo().getMinorRadius();
	Real pitchHeight = length*Sin(info.m_totalPitch-groundPitch);
	Real rollHeight = width*Sin(info.m_totalRoll-groundRoll);
	if (DO_WHEELS)
	{
		// calculate each wheel position
		m_locoInfo->m_wheelInfo.m_framesAirborne = m_locoInfo->m_wheelInfo.m_framesAirborneCounter;
		m_locoInfo->m_wheelInfo.m_framesAirborneCounter = 0;
		TWheelInfo newInfo = m_locoInfo->m_wheelInfo;
		PhysicsTurningType rotation = physics->getTurning();
		if (rotation == TURN_NEGATIVE) {
			newInfo.m_wheelAngle = -WHEEL_ANGLE;
		} else if (rotation == TURN_POSITIVE) {
			newInfo.m_wheelAngle = WHEEL_ANGLE;
		}	else {
			newInfo.m_wheelAngle = 0;
		}
		if (physics->getForwardSpeed2D() < 0.0f || (useRA3MoverVis && ai->isRA3ReverseMove())) {
			// if we're moving backwards, the wheels rotate in the opposite direction.
			newInfo.m_wheelAngle = -newInfo.m_wheelAngle;
		}

		//
		///@todo Steven/John ... please review this and make sure it makes sense (CBD)
		// we're going to add the angle to the current wheel rotation ... but we're going to
		// divide that number to add small angles.  This allows for "smoother" wheel turning
		// transitions ... and when the AI has things move in a straight line, since it's
		// constantly telling the object to go left, go straight, go right, go straight,
		// etc, this smaller angle we'll be adding covers the constant wheel shifting
		// left and right when moving in a relatively straight line
		//
		#define WHEEL_SMOOTHNESS 10.0f  // higher numbers add smaller angles, make it more "smooth"
		m_locoInfo->m_wheelInfo.m_wheelAngle += (newInfo.m_wheelAngle - m_locoInfo->m_wheelInfo.m_wheelAngle)/WHEEL_SMOOTHNESS;

		const Real SPRING_FACTOR = 0.9f;
		if (pitchHeight<0) {
			// Front raising up
			newInfo.m_frontLeftHeightOffset = SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_frontRightHeightOffset = SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset = -pitchHeight/2 + pitchHeight/4;
			newInfo.m_rearRightHeightOffset = -pitchHeight/2 + pitchHeight/4;
		}	else {
			// Back rasing up.
			newInfo.m_frontLeftHeightOffset = (-pitchHeight/4+pitchHeight/2);
			newInfo.m_frontRightHeightOffset = (-pitchHeight/4+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset = SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
			newInfo.m_rearRightHeightOffset = SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
		}
		if (rollHeight>0) {
			// Right raising up
			newInfo.m_frontRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearLeftHeightOffset += rollHeight/2 - rollHeight/4;
			newInfo.m_frontLeftHeightOffset += rollHeight/2 - rollHeight/4;
		}	else {
			// Left rasing up.
			newInfo.m_frontRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_frontLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
		}
		if (newInfo.m_frontLeftHeightOffset < m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset) {
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset += (newInfo.m_frontLeftHeightOffset - m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset)/2.0f;
		}	else {
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset = newInfo.m_frontLeftHeightOffset;
		}
		if (newInfo.m_frontRightHeightOffset < m_locoInfo->m_wheelInfo.m_frontRightHeightOffset) {
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset += (newInfo.m_frontRightHeightOffset - m_locoInfo->m_wheelInfo.m_frontRightHeightOffset)/2.0f;
		}	else {
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset = newInfo.m_frontRightHeightOffset;
		}
		if (newInfo.m_rearLeftHeightOffset < m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset) {
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (newInfo.m_rearLeftHeightOffset - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
		}	else {
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset = newInfo.m_rearLeftHeightOffset;
		}
		if (newInfo.m_rearRightHeightOffset < m_locoInfo->m_wheelInfo.m_rearRightHeightOffset) {
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset += (newInfo.m_rearRightHeightOffset - m_locoInfo->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
		}	else {
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = newInfo.m_rearRightHeightOffset;
		}
		//m_locoInfo->m_wheelInfo = newInfo;
		if (m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset<MAX_SUSPENSION_EXTENSION) {
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (m_locoInfo->m_wheelInfo.m_frontRightHeightOffset<MAX_SUSPENSION_EXTENSION) {
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset<MAX_SUSPENSION_EXTENSION) {
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearRightHeightOffset<MAX_SUSPENSION_EXTENSION) {
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
/*
		if (m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (m_locoInfo->m_wheelInfo.m_frontRightHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearRightHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		*/
	}
	// If we are > 22 degrees, need to raise height;
	Real divisor = 4;
	Real pitch = fabs(info.m_totalPitch-groundPitch);

	if (pitch>PI/8) {
		divisor = ((4*PI/8) + (1*(pitch-PI/8)))/pitch;
	}
	info.m_totalZ += fabs(pitchHeight)/divisor;
	info.m_totalZ += fabs(rollHeight)/divisor;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformMotorcycle( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == nullptr)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real BOUNCE_ANGLE_KICK = locomotor->getBounceKick();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	const Real MAX_SUSPENSION_EXTENSION = locomotor->getMaxWheelExtension(); //-2.3f;
//	const Real MAX_SUSPENSION_COMPRESSION = locomotor->getMaxWheelCompression(); //1.4f;
	const Real WHEEL_ANGLE = locomotor->getWheelTurnAngle(); //PI/8;

	const Bool DO_WHEELS = locomotor->hasSuspension();

	// get object from logic
	Object *obj = getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return ;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return ;

	// get our position and direction vector
	const Coord3D *pos = getPosition();
	const Coord3D *dir = getUnitDirectionVector2D();
	const Coord3D *accel = physics->getAcceleration();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
	Real hheight = TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);

	Bool airborne = obj->isSignificantlyAboveTerrain();

	if (airborne)
	{
		if (DO_WHEELS)
		{
			// Wheels extend when airborne.
			m_locoInfo->m_wheelInfo.m_framesAirborne = 0;
			m_locoInfo->m_wheelInfo.m_framesAirborneCounter++;
			if (pos->z - hheight > -MAX_SUSPENSION_EXTENSION)
			{
				m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (MAX_SUSPENSION_EXTENSION - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset;
			}
			else
			{
				m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (0 - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset;
			}
		}
		// Calculate suspension info.
		Real length = obj->getGeometryInfo().getMajorRadius();
		//Real width = obj->getGeometryInfo().getMinorRadius();
		Real pitchHeight = length*Sin(m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch - groundPitch);
		//Real rollHeight = width*Sin(m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll - groundRoll);
		info.m_totalZ = fabs(pitchHeight)/4;// + fabs(rollHeight)/4;
		//return; // maintain the same orientation while we fly through the air.
	}

	// Bouncy.
	const Bool useRA3MoverVis = Locomotor::ra3LocoXsdOn(obj) && RA3Mover::handles(obj, locomotor) && ai->getRA3Mover() != nullptr;
	Real curSpeed = useRA3MoverVis ? ai->getRA3Mover()->getLoco().speed : physics->getVelocityMagnitude();
#if 1
	Real maxSpeed = ai->getCurLocomotorSpeed();
	// (OpenCNC, rules 4, E92 11-30, AM-5) not with a top speed of 0 (an attribute modifier's SPEED 0: curSpeed / 0)
	if (!airborne && curSpeed > maxSpeed/10 && !(maxSpeed <= 0.0f && RA3AttributeModifierPool::zeroOn()))
	{
		Real factor = curSpeed/maxSpeed;
		if (Locomotor::ra3LocoXsdOn(obj))
			factor *= locomotor->getRA3BounceKickTerrainMult(pos);
		if (fabs(m_locoInfo->m_pitchRate)<factor*BOUNCE_ANGLE_KICK/4 && fabs(m_locoInfo->m_rollRate)<factor*BOUNCE_ANGLE_KICK/8)
		{
			// do the bouncy.
			switch (GameClientRandomValue(0,3))
			{
			case 0:
				m_locoInfo->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 1:
				m_locoInfo->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 2:
				m_locoInfo->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 3:
				m_locoInfo->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			}
		}
	}

#endif

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (!airborne)
	{
		m_locoInfo->m_pitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_pitch - groundPitch)) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate));		// spring/damper
		m_locoInfo->m_rollRate += ((-ROLL_STIFFNESS * (m_locoInfo->m_roll - groundRoll)) + (-ROLL_DAMPING * m_locoInfo->m_rollRate));		// spring/damper
	}
	else
	{
		//Autolevel
		m_locoInfo->m_pitchRate += ( (-PITCH_STIFFNESS * m_locoInfo->m_pitch) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate) );		// spring/damper
		m_locoInfo->m_rollRate += ( (-ROLL_STIFFNESS * m_locoInfo->m_roll) + (-ROLL_DAMPING * m_locoInfo->m_rollRate) );		// spring/damper
	}

	m_locoInfo->m_pitch += m_locoInfo->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	m_locoInfo->m_roll += m_locoInfo->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	m_locoInfo->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_accelerationPitch)) + (-PITCH_DAMPING * m_locoInfo->m_accelerationPitchRate));		// spring/damper
	m_locoInfo->m_accelerationPitch += m_locoInfo->m_accelerationPitchRate;

	m_locoInfo->m_accelerationRollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_accelerationRoll) + (-ROLL_DAMPING * m_locoInfo->m_accelerationRollRate));		// spring/damper
	m_locoInfo->m_accelerationRoll += m_locoInfo->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch;


  // THis logic had recently been added to Drawable::applyPhysicsXform(), which was naughty, since it clamped the roll in every drawable in the game
  // Now only motorcycles enjoy this constraint
  Real unclampedRoll = m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll;
  info.m_totalRoll = (unclampedRoll > 0.5f && unclampedRoll < -0.5f ? unclampedRoll : 0.0f);

	if( airborne )
	{
	}

	if (physics->isMotive())
	{
		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		if (useRA3MoverVis)
		{
			const UnsignedInt frame = TheGameLogic->getFrame();
			const Real curSpd = ai->getRA3Mover()->getLoco().speed * (ai->isRA3ReverseMove() ? -1.0f : 1.0f);
			if (m_locoInfo->m_ra3PrevMoverFrame != frame)
			{
				m_locoInfo->m_ra3MoverAccel = (m_locoInfo->m_ra3PrevMoverFrame == frame - 1) ? (curSpd - m_locoInfo->m_ra3PrevMoverSpeed) : 0.0f;
				m_locoInfo->m_ra3PrevMoverSpeed = curSpd;
				m_locoInfo->m_ra3PrevMoverFrame = frame;
			}
			forwardAccel = m_locoInfo->m_ra3MoverAccel;
		}
		if (forwardAccel < 0.0f && Locomotor::ra3LocoXsdOn(obj) && locomotor->getRA3DontNegateDecelPitch())
			forwardAccel = -forwardAccel;
		m_locoInfo->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		m_locoInfo->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}
	if (Locomotor::ra3LocoXsdOn(obj))
	{
		if (locomotor->getRudderCorrectionDegree() != 0.0f)
			info.m_totalYaw += locomotor->getRudderCorrectionDegree() * sin(m_locoInfo->m_yawModulator += locomotor->getRudderCorrectionRate());
		if (locomotor->getElevatorCorrectionDegree() != 0.0f)
			info.m_totalPitch += locomotor->getElevatorCorrectionDegree() * cos(m_locoInfo->m_pitchModulator += locomotor->getElevatorCorrectionRate());
		if (locomotor->getRA3AeleronCorrectionDegree() != 0.0f)
			info.m_totalRoll += locomotor->getRA3AeleronCorrectionDegree() * sin(m_locoInfo->m_rollModulator += locomotor->getRA3AeleronCorrectionRate());
	}

	// limit acceleration pitch and roll

	if (m_locoInfo->m_accelerationPitch > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (m_locoInfo->m_accelerationRoll > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	info.m_totalZ = 0;

	// Calculate suspension info.
	Real length = obj->getGeometryInfo().getMajorRadius();
	Real width = obj->getGeometryInfo().getMinorRadius();
	Real pitchHeight = length*Sin(info.m_totalPitch-groundPitch);
	Real rollHeight = width*Sin(info.m_totalRoll-groundRoll);
	if (DO_WHEELS)
	{
		// calculate each wheel position
		m_locoInfo->m_wheelInfo.m_framesAirborne = m_locoInfo->m_wheelInfo.m_framesAirborneCounter;
		m_locoInfo->m_wheelInfo.m_framesAirborneCounter = 0;
		TWheelInfo newInfo = m_locoInfo->m_wheelInfo;
		PhysicsTurningType rotation = physics->getTurning();
		if (rotation == TURN_NEGATIVE) {
			newInfo.m_wheelAngle = -WHEEL_ANGLE;
		} else if (rotation == TURN_POSITIVE) {
			newInfo.m_wheelAngle = WHEEL_ANGLE;
		}	else {
			newInfo.m_wheelAngle = 0;
		}
		if (physics->getForwardSpeed2D() < 0.0f || (useRA3MoverVis && ai->isRA3ReverseMove())) {
			// if we're moving backwards, the wheels rotate in the opposite direction.
			newInfo.m_wheelAngle = -newInfo.m_wheelAngle;
		}

		//
		///@todo Steven/John ... please review this and make sure it makes sense (CBD)
		// we're going to add the angle to the current wheel rotation ... but we're going to
		// divide that number to add small angles.  This allows for "smoother" wheel turning
		// transitions ... and when the AI has things move in a straight line, since it's
		// constantly telling the object to go left, go straight, go right, go straight,
		// etc, this smaller angle we'll be adding covers the constant wheel shifting
		// left and right when moving in a relatively straight line
		//
		#define WHEEL_SMOOTHNESS 10.0f  // higher numbers add smaller angles, make it more "smooth"
		m_locoInfo->m_wheelInfo.m_wheelAngle += (newInfo.m_wheelAngle - m_locoInfo->m_wheelInfo.m_wheelAngle)/WHEEL_SMOOTHNESS;

		const Real SPRING_FACTOR = 0.9f;
		if (pitchHeight<0)
		{
			// Front raising up
			newInfo.m_frontLeftHeightOffset		= SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset		= -pitchHeight/2 + pitchHeight/4;
			newInfo.m_frontRightHeightOffset	= newInfo.m_frontLeftHeightOffset;
			newInfo.m_rearRightHeightOffset		= newInfo.m_rearLeftHeightOffset;
		}
		else
		{
			// Back raising up.
			newInfo.m_frontLeftHeightOffset		= (-pitchHeight/4+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset		= SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
			newInfo.m_frontRightHeightOffset	= newInfo.m_frontLeftHeightOffset;
			newInfo.m_rearRightHeightOffset		= newInfo.m_rearLeftHeightOffset;
		}
		/*
		if (rollHeight>0) {
			// Right raising up
			newInfo.m_frontRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearLeftHeightOffset += rollHeight/2 - rollHeight/4;
		}	else {
			// Left raising up.
			newInfo.m_frontRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
		}
		*/
		if (newInfo.m_frontLeftHeightOffset < m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset)
		{
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset += (newInfo.m_frontLeftHeightOffset - m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset)/2.0f;
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset = m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset;
		}
		else
		{
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset = newInfo.m_frontLeftHeightOffset;
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset = newInfo.m_frontLeftHeightOffset;
		}
		if (newInfo.m_rearLeftHeightOffset < m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)
		{
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (newInfo.m_rearLeftHeightOffset - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset;
		}
		else
		{
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset = newInfo.m_rearLeftHeightOffset;
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = newInfo.m_rearLeftHeightOffset;
		}
		//m_locoInfo->m_wheelInfo = newInfo;
		if (m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset<MAX_SUSPENSION_EXTENSION)
		{
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset = MAX_SUSPENSION_EXTENSION;
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset = MAX_SUSPENSION_EXTENSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset<MAX_SUSPENSION_EXTENSION)
		{
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset = MAX_SUSPENSION_EXTENSION;
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = MAX_SUSPENSION_EXTENSION;
		}
	}
	// If we are > 22 degrees, need to raise height;
	Real divisor = 4;
	Real pitch = fabs(info.m_totalPitch-groundPitch);

	if (pitch>PI/8) {
		divisor = ((4*PI/8) + (1*(pitch-PI/8)))/pitch;
	}

	if( !airborne )
	{
		info.m_totalZ += fabs(pitchHeight)/divisor;
		info.m_totalZ += fabs(rollHeight)/divisor;
	}
}


//-------------------------------------------------------------------------------------------------
/** decodes the current previous damage type and sets the ambient sound set from that. */
//-------------------------------------------------------------------------------------------------
const AudioEventRTS& Drawable::getAmbientSoundByDamage(BodyDamageType dt)
{
	switch (dt)
	{
		case BODY_DAMAGED:
			return *getTemplate()->getSoundAmbientDamaged();
		case BODY_REALLYDAMAGED:
			return *getTemplate()->getSoundAmbientReallyDamaged();
		case BODY_RUBBLE:
			return *getTemplate()->getSoundAmbientRubble();
		case BODY_PRISTINE:
		default:
			return *getTemplate()->getSoundAmbient();
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
#ifdef RTS_DEBUG
void Drawable::validatePos() const
{
	const Coord3D* ourPos = getPosition();
	if (_isnan(ourPos->x) || _isnan(ourPos->y) || _isnan(ourPos->z))
	{
		DEBUG_CRASH(("Drawable/Object position NAN! '%s'", getTemplate()->getName().str()));
	}
	if (getObject())
	{
		const Coord3D* objPos = getObject()->getPosition();
		if (ourPos->x != objPos->x || ourPos->y != objPos->y || ourPos->z != objPos->z)
		{
			DEBUG_CRASH(("Drawable/Object position mismatch! '%s'", getTemplate()->getName().str()));
		}
	}
}
#endif


//=============================================================================
void Drawable::setStealthLook(StealthLookType look)
{
	if (look != m_stealthLook)
	{

		m_stealthOpacity = 1.0f;	//assume not transparent
		switch (look)
		{
			case STEALTHLOOK_NONE:
				m_hiddenByStealth = false;
				m_secondMaterialPassOpacity = 0.0f;
				break;

			case STEALTHLOOK_VISIBLE_FRIENDLY:
			case STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED:
			{
				Real opacity = TheGlobalData->m_stealthFriendlyOpacity;

				Object *obj = getObject();
				if( obj )
				{
					//Try to get the stealthupdate module and see if the opacity value is overridden.
          StealthUpdate *stealth = obj->getStealth();
					if( stealth )
					{
						if( stealth->isDisguised() )
						{
							//Disguised objects drive the opacity level directly, hence the break.
							m_hiddenByStealth = false;
							break;
						}
						else
						{
							Real friendlyOpacity = stealth->getFriendlyOpacity();
							if( friendlyOpacity != INVALID_OPACITY )
							{
								opacity = friendlyOpacity;
							}
						}
					}
				}

				m_stealthOpacity = opacity;	// make as partially transparent as this while pulsing
				m_hiddenByStealth = false;

			/** @todo srj -- evil hack here... this whole heat-vision thing is fucked.
				don't want it on mines but no good way to do that. hack for now. */
				if (look == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED && !isKindOf(KINDOF_MINE))
					m_secondMaterialPassOpacity = 1.0f;
				else
					m_secondMaterialPassOpacity = 0.0f;

				break;
			}

			case STEALTHLOOK_DISGUISED_ENEMY:
				m_hiddenByStealth = false;
				m_secondMaterialPassOpacity = 0.0f;
				break;

			// this is for the non-controllingplayer that can see me anyway
			case STEALTHLOOK_VISIBLE_DETECTED:
				m_hiddenByStealth = false;// let the scene omit the first drawing pass
				/** @todo srj -- evil hack here... this whole heat-vision thing is fucked.
					don't want it on mines but no good way to do that. hack for now. */
				if (isKindOf(KINDOF_MINE))
					m_secondMaterialPassOpacity = 0.0f;
				else
					m_secondMaterialPassOpacity = 1.0f;// Draw() will fade until it is set to 1 again
				break;

			case STEALTHLOOK_INVISIBLE:
				m_hiddenByStealth = true;
				m_secondMaterialPassOpacity = 0.0f;
				break;
		}
		m_stealthLook = look;
		updateHiddenStatus();
	}
}


//-------------------------------------------------------------------------------------------------
/** default draw is to just call the database defined draw */
//-------------------------------------------------------------------------------------------------
void Drawable::draw()
{
	if ( testTintStatus( TINT_STATUS_FRENZY ) == FALSE )
	{
		if ( getObject() && getObject()->isEffectivelyDead() )
		{
			//dead folks don't stealth anyway
			m_secondMaterialPassOpacity = 0.0f;
		}
		else if ( m_secondMaterialPassOpacity > VERY_TRANSPARENT_MATERIAL_PASS_OPACITY )
		{
			// keep fading any added material unless something has set it to zero
			// TheSuperHackers @tweak The stealth opacity fade time step is now decoupled from the render update.
			static_assert(MATERIAL_PASS_OPACITY_FADE_SCALAR > 0.0f && MATERIAL_PASS_OPACITY_FADE_SCALAR < 1.0f, "MATERIAL_PASS_OPACITY_FADE_SCALAR must be between 0 and 1");

			const Real timeScale = TheFramePacer->getActualLogicTimeScaleOverFpsRatio();
			const Real fadeScalar = 1.0f - (1.0f - MATERIAL_PASS_OPACITY_FADE_SCALAR) * timeScale;
			m_secondMaterialPassOpacity *= fadeScalar;
		}
		else
		{
			m_secondMaterialPassOpacity = 0.0f;
		}
	}

	if (m_hidden || m_hiddenByStealth || getFullyObscuredByShroud())
		return;	// my, that was easy

	if ( getObject() && !getObject()->isEffectivelyDead() )
		setShadowsEnabled( m_stealthLook != STEALTHLOOK_VISIBLE_DETECTED );



#ifdef RTS_DEBUG
	validatePos();
#endif

	// call the database defined draw action method
	Matrix3D transformMtx = *getTransformMatrix();
	interpolateTransform(&transformMtx);
	if (!isInstanceIdentity())
	{
#ifdef ALLOW_TEMPORARIES
		transformMtx = transformMtx * (*getInstanceMatrix());
#else
		transformMtx.postMul(*getInstanceMatrix());
#endif
	}

	if (TheGlobalData->m_showClientPhysics && getObject() && !getObject()->isDisabledByType( DISABLED_HELD ))
	{
		applyPhysicsXform(&transformMtx);
	}

	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->doDrawModule(&transformMtx);
	}
}

// ------------------------------------------------------------------------------------------------
/** Render interpolation.  The logic moves objects 30 times a second; when the screen is drawn
	more often, an object's drawable is shown between where it was in the previous logic frame and
	where it is now, by how far the render has advanced into the current logic frame (the logic
	frame phase).  This shows the world up to one logic frame late, which is what makes the motion
	smooth.  Drawables without an object move on the client and are already updated per render
	frame, so they are left alone.  Only rendering is affected: the logic never sees these
	transforms. */
// ------------------------------------------------------------------------------------------------
void Drawable::interpolateTransform(Matrix3D* mtx)
{
	if (getObject() == nullptr || TheGameLogic == nullptr)
		return;

	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame != m_interpFrame)
	{
		// Interpolate only across consecutive logic frames this drawable was drawn in: after a gap
		// (off screen, just created) the previous transform is unknown, so start from the current one.
		const Bool consecutive = (m_interpFrame != ~0u && frame == m_interpFrame + 1);
		m_interpPrevTransform = consecutive ? m_interpCurTransform : *mtx;
		m_interpFrame = frame;
	}
	m_interpCurTransform = *mtx;

	const Real phase = TheFramePacer->getLogicFramePhase();
	if (phase >= 1.0f)
		return;

	// A jump further than anything moves in one logic frame is a teleport: do not slide across.
	const Vector3 from = m_interpPrevTransform.Get_Translation();
	const Vector3 to = m_interpCurTransform.Get_Translation();
	const Real MAX_INTERPOLATED_STEP = 60.0f;
	if ((to - from).Length2() > MAX_INTERPOLATED_STEP * MAX_INTERPOLATED_STEP)
		return;

	Vector3 pos;
	Vector3::Lerp(from, to, phase, &pos);

	Bool sameRotation = TRUE;
	for (Int r = 0; r < 3 && sameRotation; ++r)
		for (Int c = 0; c < 3 && sameRotation; ++c)
			sameRotation = m_interpPrevTransform[r][c] == m_interpCurTransform[r][c];

	if (!sameRotation)
	{
		// Slerp the orientation; the quaternion drops any scale, so put the current one back.
		Matrix3D::Lerp(m_interpPrevTransform, m_interpCurTransform, phase, *mtx);
		for (Int c = 0; c < 3; ++c)
		{
			const Real scale = Vector3(m_interpCurTransform[0][c], m_interpCurTransform[1][c], m_interpCurTransform[2][c]).Length();
			for (Int r = 0; r < 3; ++r)
				(*mtx)[r][c] *= scale;
		}
	}
	mtx->Set_Translation(pos);
}

// ------------------------------------------------------------------------------------------------
/** The position interpolateTransform shows this render frame, for client code that must line up
	with the drawn object (the camera following a unit).  Can be called before draw(). */
// ------------------------------------------------------------------------------------------------
void Drawable::getInterpolatedPosition(Coord3D* pos) const
{
	*pos = *getPosition();
	if (getObject() == nullptr || TheGameLogic == nullptr)
		return;

	const Real phase = TheFramePacer->getLogicFramePhase();
	if (phase >= 1.0f)
		return;

	// The previous logic frame's transform: kept by draw() in this frame or the one before.
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Matrix3D* prev;
	if (m_interpFrame == frame)
		prev = &m_interpPrevTransform;
	else if (m_interpFrame != ~0u && m_interpFrame + 1 == frame)
		prev = &m_interpCurTransform;
	else
		return;

	const Vector3 from = prev->Get_Translation();
	const Real dx = pos->x - from.X, dy = pos->y - from.Y, dz = pos->z - from.Z;
	const Real MAX_INTERPOLATED_STEP = 60.0f;
	if (dx * dx + dy * dy + dz * dz > MAX_INTERPOLATED_STEP * MAX_INTERPOLATED_STEP)
		return;
	pos->x = from.X + dx * phase;
	pos->y = from.Y + dy * phase;
	pos->z = from.Z + dz * phase;
}

static Bool ra3UiSelCursorOverlayOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_UI_SEL_CURSOR_OVERLAY_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// OpenCNC (Playtest-6 #1) GGC_RA3_MINER_DOCK_ORE_DRAW_OLD=1: a miner's load drawn by its boxes, as before
static Bool ra3MinerDockOreDrawOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_MINER_DOCK_ORE_DRAW_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static Bool ra3ContainPipsRepairAnchorOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_CONTAIN_PIPS_REPAIR_ANCHOR_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

static void ra3GetInterpolatedHealthBoxPosition(const Drawable *draw, const Object *obj, Coord3D &p)
{
	obj->getHealthBoxPosition(p);
	if (ra3UiSelCursorOverlayOn() && draw != nullptr)
	{
		Coord3D interp;
		draw->getInterpolatedPosition(&interp);
		const Coord3D *raw = obj->getPosition();
		p.x += interp.x - raw->x;
		p.y += interp.y - raw->y;
		p.z += interp.z - raw->z;
	}
}

/// Retail 0x00527850 (called by 0x00528860 for structure Repair/Power/Infiltrated status icons):
/// pos.z + HealthBoxHeightOffset + 0.25f * maxHealthBoxShapeHeight (on building body, not 1.0f rooftop).
static void ra3GetInterpolatedStatusIconPosition(const Drawable *draw, const Object *obj, Coord3D &p)
{
	p = *obj->getPosition();
	if (ra3UiSelCursorOverlayOn() && draw != nullptr)
		draw->getInterpolatedPosition(&p);
	const ThingTemplate *tt = obj->getTemplate();
	const Real hbOffset = tt ? tt->getRA3HealthBoxOffset() : 10.0f;
	const Real shapeTop = (tt && tt->getRA3HealthBoxHeight() >= 0.0f)
		? std::max(0.0f, tt->getRA3HealthBoxHeight() - hbOffset)
		: std::max(0.0f, obj->getGeometryInfo().getMaxHeightAbovePosition());
	p.z += hbOffset + 0.25f * shapeTop;
}

// ------------------------------------------------------------------------------------------------
/** Compute the health bar region based on the health of the object and the
	* zoom level of the camera */
// ------------------------------------------------------------------------------------------------
static Bool computeHealthRegion( const Drawable *draw, IRegion2D& region )
{

	// sanity
	if( draw == nullptr )
		return FALSE;

	const Object *obj = draw->getObject();
	if( obj == nullptr )
		return FALSE;

	Coord3D p;
	ra3GetInterpolatedHealthBoxPosition(draw, obj, p);
	ICoord2D screenCenter;
	if( !TheTacticalView->worldToScreen( &p, &screenCenter ) )
		return FALSE;

	Real healthBoxWidth, healthBoxHeight;
	if (!obj->getHealthBoxDimensions(healthBoxHeight, healthBoxWidth))
		return FALSE;

	// scale the health bars according to the zoom
	Real zoom = TheTacticalView->getZoom();
	//Real widthScale = 1.3f / zoom;
	Real widthScale = 1.0f / zoom;
	//Real heightScale = 0.8f / zoom;
	Real heightScale = 1.0f;

	healthBoxWidth *= widthScale;
	healthBoxHeight *= heightScale;

	// do this so health bar doesn't get too skinny or fat after scaling
	//healthBoxHeight = max(3.0f, healthBoxHeight);
	// OpenCNC (R10.2): Red Alert 3's are taller (getHealthBoxDimensions)
	healthBoxHeight = TheGlobalData->m_ra3Only ? healthBoxHeight : 3.0f;

	// OpenCNC (E231 12-12, UI-4: the playtest 12-09 issue 36, Q36-1 E3; 52EA60 E1) Red Alert 3's: its HealthBarTemplate's Length times
	// the interface's scale (the camera's zoom not in it), centred over it (RA3UIData::healthBarWidth; 0, or
	// GGC_RA3_HEALTHBAR_TEMPLATE_OLD=1: as before)
	const Real ra3Width = TheGlobalData->m_ra3Only ? RA3UIData::healthBarWidth(obj) : 0.0f;
	if (ra3Width > 0.0f)
		healthBoxWidth = ra3Width;

	// figure out the final region for the health box
	region.lo.x = screenCenter.x - healthBoxWidth * 0.45f;
	if (ra3Width > 0.0f)
		region.lo.x = screenCenter.x - healthBoxWidth * 0.5f;	// (E231 12-12, UI-4: 52EA60 centres it)
	region.lo.y = screenCenter.y - healthBoxHeight * 0.5f;
	region.hi.x = region.lo.x + healthBoxWidth;
	region.hi.y = region.lo.y + healthBoxHeight;

	return TRUE;

}


// ------------------------------------------------------------------------------------------------

Bool Drawable::drawsAnyUIText()
{
	if (!isSelected())
		return FALSE;

	const Object *obj = getObject();
	if ( !obj || obj->getControllingPlayer() != rts::getObservedOrLocalPlayer())
		return FALSE;

	Player *owner = obj->getControllingPlayer();
	Int groupNum = owner->getSquadNumberForObject(obj);

	if (groupNum > NO_HOTKEY_SQUAD && groupNum < NUM_HOTKEY_SQUADS )
		return TRUE;
	else
		m_groupNumber = nullptr;

	if ( obj->getFormationID() != NO_FORMATION_ID )
		return TRUE;

	return FALSE;
}


// ------------------------------------------------------------------------------------------------
/** This is called as part of the "post draw" phase when drawable a drawable.  It is there
	* that we should overlay on the screen any 2D elements for purposes of user interface
	* information (such as a heatlh bar, veterency levels, etc.) */
// ------------------------------------------------------------------------------------------------
void Drawable::drawIconUI()
{
	if( TheGameLogic->getDrawIconUI() && (TheScriptEngine->getFade()==ScriptEngine::FADE_NONE) )
	{
		IRegion2D healthBarRegionStorage;
		const IRegion2D* healthBarRegion = nullptr;
		if (computeHealthRegion(this, healthBarRegionStorage))
			healthBarRegion = &healthBarRegionStorage; //both data and a PointerAsFlag for logic in the methods below

		Object *obj = getObject();

		// we only draw icons drawables with objects, so one bail here -------------------------
		if ( ! obj )
			return;

		//Icons that can be drawn on dead things
		drawHealthBar( healthBarRegion );
		drawEmoticon( healthBarRegion );

		drawCaption( healthBarRegion );
		drawConstructPercent( healthBarRegion );

		//All Icons Below only draw on ALIVE things, so  bail here -------------------------
		if( obj->isEffectivelyDead() || obj->isKindOf( KINDOF_IGNORED_IN_GUI )) // object explicitly wants nothing to do with these icons, so...
			return;
		drawHealing( healthBarRegion );//call so dead things can kill their healing icons
		drawBombed( healthBarRegion );


		//Disabled for multiplay!
		//drawBattlePlans( healthBarRegion );

		if ( drawsAnyUIText() )
			TheGameClient->addTextBearingDrawable( this );

		drawEnthusiastic( healthBarRegion );
#ifdef ALLOW_DEMORALIZE
		drawDemoralized( healthBarRegion );
#endif
		drawDisabled( healthBarRegion );

		drawAmmo( healthBarRegion );
		drawContained( healthBarRegion );

		//Moved this to last so that it shows up over contained and ammo icons.
		drawVeterancy( healthBarRegion );
	}
}

//------------------------------------------------------------------------------------------------
DrawableIconInfo* Drawable::getIconInfo()
{
	if (m_iconInfo == nullptr)
		m_iconInfo = newInstance(DrawableIconInfo);
	return m_iconInfo;
}

//------------------------------------------------------------------------------------------------
void Drawable::clearEmoticon()
{
	if (!hasIconInfo())
		return;

	killIcon(ICON_EMOTICON);
}

//------------------------------------------------------------------------------------------------
void Drawable::setEmoticon( const AsciiString &name, Int duration )
{
	//A duration of -1 means FOREVER
	clearEmoticon();
	Anim2DTemplate *animTemplate = TheAnim2DCollection->findTemplate( name );
	if( animTemplate )
	{
		DEBUG_ASSERTCRASH( getIconInfo()->m_icon[ ICON_EMOTICON ] == nullptr, ("Drawable::setEmoticon - Emoticon isn't empty, need to refuse to set or destroy the old one in favor of the new one") );
		if( getIconInfo()->m_icon[ ICON_EMOTICON ] == nullptr )
		{
			getIconInfo()->m_icon[ ICON_EMOTICON ] = newInstance(Anim2D)( animTemplate, TheAnim2DCollection );
			getIconInfo()->m_keepTillFrame[ ICON_EMOTICON ] = duration >= 0 ? TheGameLogic->getFrame() + duration : FOREVER;
		}
	}
}

//------------------------------------------------------------------------------------------------
void Drawable::drawEmoticon( const IRegion2D *healthBarRegion )
{
	if( hasIconInfo() && getIconInfo()->m_icon[ ICON_EMOTICON ] )
	{
		UnsignedInt now = TheGameLogic->getFrame();
		if( healthBarRegion && getIconInfo()->m_keepTillFrame[ ICON_EMOTICON ] >= now )
		{
			//Draw the emoticon.
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			//Int barHeight = healthBarRegion.hi.y - healthBarRegion.lo.y;
			Int frameWidth = getIconInfo()->m_icon[ ICON_EMOTICON ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_EMOTICON ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif
			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = (Int)(healthBarRegion->lo.x + (barWidth * 0.5f) - (frameWidth * 0.5f));
			screen.y = healthBarRegion->hi.y - frameHeight;
			getIconInfo()->m_icon[ ICON_EMOTICON ]->draw( screen.x, screen.y, frameWidth, frameHeight );
		}
		else
		{
			//Get rid of the emoticon.
			clearEmoticon();
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawAmmo( const IRegion2D *healthBarRegion )
{
	const Object *obj = getObject();

	if (!(
				TheGlobalData->m_showObjectHealth &&
				(isSelected() || (TheInGameUI && (TheInGameUI->getMousedOverDrawableID() == getID()))) &&
				obj->getControllingPlayer() == rts::getObservedOrLocalPlayer()
			))
		return;

	Int numTotal;
	Int numFull;
	if (!obj->getAmmoPipShowingInfo(numTotal, numFull))
		return;

	if (!s_fullAmmo || !s_emptyAmmo)
		return;



#ifdef SCALE_ICONS_WITH_ZOOM_ML
	Real scale = TheGlobalData->m_ammoPipScaleFactor / CLAMP_ICON_ZOOM_FACTOR( TheTacticalView->getZoom() );
#else
	Real scale = 1.0f;
#endif

	Int boxWidth  = REAL_TO_INT(s_emptyAmmo->getImageWidth() * scale);
	Int boxHeight = REAL_TO_INT(s_emptyAmmo->getImageHeight() * scale);
	const Int SPACING = 1;
	//Int totalWidth = (boxWidth+SPACING)*numTotal;

	ICoord2D screenCenter;
	Coord3D pos = *obj->getPosition();
	pos.x += TheGlobalData->m_ammoPipWorldOffset.x;
	pos.y += TheGlobalData->m_ammoPipWorldOffset.y;
	pos.z += TheGlobalData->m_ammoPipWorldOffset.z + obj->getGeometryInfo().getMaxHeightAbovePosition();
	if( !TheTacticalView->worldToScreen( &pos, &screenCenter ) )
		return;

	Real bounding = obj->getGeometryInfo().getBoundingSphereRadius() * scale;
	//Int posx = screenCenter.x + REAL_TO_INT(TheGlobalData->m_ammoPipScreenOffset.x*bounding) - totalWidth;
	//**CHANGING CODE: Left justify with health bar min
	Int posx = healthBarRegion->lo.x;
	Int posy = screenCenter.y + REAL_TO_INT(TheGlobalData->m_ammoPipScreenOffset.y*bounding);
	for (Int i = 0; i < numTotal; ++i)
	{
		TheDisplay->drawImage(i < numFull ? s_fullAmmo : s_emptyAmmo, posx, posy + 1, posx + boxWidth, posy + 1 + boxHeight);
		posx += boxWidth + SPACING;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawContained( const IRegion2D *healthBarRegion )
{
	const Object *obj = getObject();

	ContainModuleInterface* container = obj->getContain();
	if (!container)
		return;

	if (!(
				TheGlobalData->m_showObjectHealth &&
				(isSelected() || (TheInGameUI && (TheInGameUI->getMousedOverDrawableID() == getID()))) &&
				obj->getControllingPlayer() == rts::getObservedOrLocalPlayer()
			))
		return;

	Int numTotal;
	Int numFull;
	if (!container->getContainerPipsToShow(numTotal, numFull))
		return;

	// if empty, don't show nothin'
	if (numFull == 0)
		return;

	// OpenCNC (R10.11): Red Alert 3's data has no SCPPipFull / SCPPipEmpty (as drawAmmo: none drawn; the user's issue 15,
	// a garrisoned civilian house selected or under the mouse crashed the game)
	if (!s_fullContainer || !s_emptyContainer || !healthBarRegion)
		return;

	Int numInfantry = 0;
	const ContainedItemsList* contained = container->getContainedItemsList();
	if (contained)
	{
		for (ContainedItemsList::const_iterator it = contained->begin(); it != contained->end(); ++it)
		{
			if ((*it)->isKindOf(KINDOF_INFANTRY))
				++numInfantry;
		}
	}

#ifdef SCALE_ICONS_WITH_ZOOM_ML
	Real scale = TheGlobalData->m_ammoPipScaleFactor / CLAMP_ICON_ZOOM_FACTOR( TheTacticalView->getZoom() );
#else
	Real scale = 1.0f;
#endif
	Int boxWidth  = REAL_TO_INT(s_emptyContainer->getImageWidth() * scale);
	Int boxHeight = REAL_TO_INT(s_emptyContainer->getImageHeight() * scale);
	const Int SPACING = 1;
	//Int totalWidth = (boxWidth+SPACING)*numTotal;

	ICoord2D screenCenter;
	Coord3D pos = *obj->getPosition();
	pos.x += TheGlobalData->m_containerPipWorldOffset.x;
	pos.y += TheGlobalData->m_containerPipWorldOffset.y;
	pos.z += TheGlobalData->m_containerPipWorldOffset.z + obj->getGeometryInfo().getMaxHeightAbovePosition();
	if( !TheTacticalView->worldToScreen( &pos, &screenCenter ) )
		return;

	Real bounding = obj->getGeometryInfo().getBoundingSphereRadius() * scale;

	//Int posx = screenCenter.x + REAL_TO_INT(TheGlobalData->m_containerPipScreenOffset.x*bounding) - totalWidth;
	//**CHANGING CODE: Left justify with health bar min
	Int posx = healthBarRegion->lo.x;
	Int posy = screenCenter.y + REAL_TO_INT(TheGlobalData->m_containerPipScreenOffset.y*bounding);

	for (Int i = 0; i < numTotal; ++i)
	{
		const Color INFANTRY_COLOR = GameMakeColor(0, 255, 0, 255);
		const Color NON_INFANTRY_COLOR = GameMakeColor(0, 0, 255, 255);
		if (i < numFull)
			TheDisplay->drawImage(s_fullContainer, posx, posy, posx + boxWidth, posy + boxHeight,
				(i < numInfantry) ? INFANTRY_COLOR : NON_INFANTRY_COLOR);
		else
			TheDisplay->drawImage(s_emptyContainer, posx, posy + 1, posx + boxWidth, posy + 1 + boxHeight);
		posx += boxWidth + SPACING;
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::drawBattlePlans( const IRegion2D *healthBarRegion )
{
	Object *obj = getObject();
	if( !obj || !healthBarRegion )
	{
		return;
	}


	Player *player = obj->getControllingPlayer();
	if( player && player->getNumBattlePlansActive() > 0 && player->doesObjectQualifyForBattlePlan( obj ) )
	{
		if( player->getBattlePlansActiveSpecific( PLANSTATUS_BOMBARDMENT ) )
		{
			if( !getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ] )
			{
				getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ] = s_animationTemplates[ ICON_BATTLEPLAN_BOMBARD ] ? newInstance(Anim2D)( s_animationTemplates[ ICON_BATTLEPLAN_BOMBARD ], TheAnim2DCollection ) : nullptr;
			}
			//Int barHeight = healthBarRegion.hi.y - healthBarRegion.lo.y;
			Int frameWidth = getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif
			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = healthBarRegion->lo.x;
			screen.y = healthBarRegion->lo.y + frameHeight;
			getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ]->draw( screen.x, screen.y, frameWidth, frameHeight );
		}
		else
		{
			killIcon(ICON_BATTLEPLAN_BOMBARD);
		}

		if( player->getBattlePlansActiveSpecific( PLANSTATUS_HOLDTHELINE ) )
		{
			if( !getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ] )
			{
				getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ] = s_animationTemplates[ ICON_BATTLEPLAN_HOLDTHELINE ] ? newInstance(Anim2D)( s_animationTemplates[ ICON_BATTLEPLAN_HOLDTHELINE ], TheAnim2DCollection ) : nullptr;
			}
			// draw the icon
			Int frameWidth = getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif
			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = healthBarRegion->lo.x;
			screen.y = healthBarRegion->lo.y + frameHeight;
			getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ]->draw( screen.x + frameWidth, screen.y, frameWidth, frameHeight );
		}
		else
		{
			killIcon(ICON_BATTLEPLAN_HOLDTHELINE);
		}

		if( player->getBattlePlansActiveSpecific( PLANSTATUS_SEARCHANDDESTROY ) )
		{
			if( !getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ] )
			{
				getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ] = s_animationTemplates[ ICON_BATTLEPLAN_SEARCHANDDESTROY ] ? newInstance(Anim2D)( s_animationTemplates[ ICON_BATTLEPLAN_SEARCHANDDESTROY ], TheAnim2DCollection ) : nullptr;
			}
			// draw the icon
			Int frameWidth = getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif

			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = healthBarRegion->lo.x;
			screen.y = healthBarRegion->lo.y + frameHeight;
			getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ]->draw( screen.x + (frameWidth * 2), screen.y, frameWidth, frameHeight );
		}
		else
		{
			killIcon(ICON_BATTLEPLAN_SEARCHANDDESTROY);
		}

	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawUIText()
{

	// This gets called by GameClient now
	// GameClient caches a list of us drawables during Drawablepostdraw()
	// then our group numbers get spit out last, so they draw in front

	const IRegion2D* healthBarRegion = nullptr;
	IRegion2D healthBarRegionStorage;
	if (computeHealthRegion(this, healthBarRegionStorage))
		healthBarRegion = &healthBarRegionStorage; //both data and a PointerAsFlag for logic in the methods below

	if (!healthBarRegion)
		return;

	const Object *obj = getObject();

	Player *owner = obj->getControllingPlayer();
	Int groupNum = owner->getSquadNumberForObject(obj);

	Color color = TheDrawGroupInfo->m_usePlayerColor ? owner->getPlayerColor() : TheDrawGroupInfo->m_colorForText;

	if (groupNum > NO_HOTKEY_SQUAD && groupNum < NUM_HOTKEY_SQUADS )
	{
		Int xPos = healthBarRegion->lo.x;
		Int yPos = healthBarRegion->lo.y;

		if (TheDrawGroupInfo->m_usingPixelOffsetX) {
			xPos += TheDrawGroupInfo->m_pixelOffsetX;
		} else {
			xPos += (healthBarRegion->width() * TheDrawGroupInfo->m_percentOffsetX);
		}

		if (TheDrawGroupInfo->m_usingPixelOffsetY) {
			yPos += TheDrawGroupInfo->m_pixelOffsetY;
		} else {
			yPos += (healthBarRegion->width() * TheDrawGroupInfo->m_percentOffsetY);
		}

		m_groupNumber = TheDisplayStringManager->getGroupNumeralString(groupNum);


		m_groupNumber->draw(xPos, yPos, color,
												TheDrawGroupInfo->m_colorForTextDropShadow,
												TheDrawGroupInfo->m_dropShadowOffsetX,
												TheDrawGroupInfo->m_dropShadowOffsetY);
	}


	if ( obj->getFormationID() != NO_FORMATION_ID )
	{
		//draw an F, here
		Coord3D p;
		ICoord2D screenCenter;
		ra3GetInterpolatedHealthBoxPosition(this, obj, p);
		if( ! TheTacticalView->worldToScreen( &p, &screenCenter ) )
			return;

		Real healthBoxWidth, healthBoxHeight;
		if ( ! obj->getHealthBoxDimensions(healthBoxHeight, healthBoxWidth))
			return;

		Real scale = 1.3f/CLAMP_ICON_ZOOM_FACTOR( TheTacticalView->getZoom() );
		screenCenter.x += (healthBoxWidth * scale * 0.5f) + 10 ;


		DisplayString *formationMarker = TheDisplayStringManager->getFormationLetterString();
		//static DisplayString *formationMarker = TheDisplayStringManager->getGroupNumeralString( 5 );
		if ( formationMarker )
			formationMarker->draw(screenCenter.x, screenCenter.y, color,
													TheDrawGroupInfo->m_colorForTextDropShadow,
													TheDrawGroupInfo->m_dropShadowOffsetX,
													TheDrawGroupInfo->m_dropShadowOffsetY);

	}
}

// ------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 HEAL_ICON: R51-35 = 527900, E2) Red Alert 3's heal / repair icon over a unit
	(Drawable::ra3HealIconWanted): a VEHICLE's RepairVehicleIconImageSequence, else HealUnitIconImageSequence (UnitOverlayIconSettings),
	its image's size x HealingIconScale x the interface's scale (51A3B0: RA3UIData::interfaceScale), centred, its bottom 2.5 pixels over the
	anchor. STAND-INs: the anchor the health bar's top (527900's 5277A0: the drawable's place + its draw data's +0xC0 offset + its
	geometry's top, E0 here); 1 / the display's vt+0xEC left out (as the ammo pips'); the sequence a frame a logic frame (51A4D0's rate E0).
	TRUE: the Red Alert 3 way is on (drawn or not); FALSE: as before (not rules 4, GGC_RA3_HEAL_ICON_OLD=1) */
// ------------------------------------------------------------------------------------------------
static Bool ra3DrawHealIcon(const Drawable *draw, const IRegion2D *region)
{
	static const Bool old = getenv("GGC_RA3_HEAL_ICON_OLD") && getenv("GGC_RA3_HEAL_ICON_OLD")[0] == '1';
	if (old || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	if (region == nullptr && !RA3VisualSettings6::drawParityOn())
		return TRUE;
	if (!RA3UIData::overlayDrawer)
		return TRUE;
	const Object *obj = draw->getObject();
	Bool structureRepair = FALSE;
	if (ra3UiSelCursorOverlayOn() && obj != nullptr && obj->isKindOf(KINDOF_STRUCTURE) &&
	    !obj->isKindOf(KINDOF_NO_HEAL_ICON) && !obj->isEffectivelyDead() &&
	    obj->testStatus(OBJECT_STATUS_UNDERGOING_REPAIR) && !obj->testStatus(OBJECT_STATUS_SOLD))
	{
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (!me || obj->getControllingPlayer() == me || (obj->getTeam() != nullptr && me->getRelationship(obj->getTeam()) == ALLIES))
			structureRepair = TRUE;
	}
	if (!structureRepair && !draw->ra3HealIconWanted())
		return TRUE;
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	const std::vector<const Sage::Asset *> &seq = structureRepair ? icons.repairStructure
	                                            : (draw->isKindOf(KINDOF_VEHICLE) ? icons.repairVehicle : icons.healUnit);
	if (seq.empty())
		return TRUE;
	const Sage::Asset *texture = nullptr;
	float rect[4];
	// OpenCNC (rules 4, E273 12-18, HEAL_ICON_SEQ: R52-31 = R52C-5, 527900 -> 51A4D0, E2 + E3) ping-pong sequence: k = frame % 2n,
	// k >= n -> 2n - 1 - k (15 images/s; GGC_RA3_HEAL_ICON_SEQ_OLD=1: frame % n)
	static const Bool seqOld = getenv("GGC_RA3_HEAL_ICON_SEQ_OLD") && getenv("GGC_RA3_HEAL_ICON_SEQ_OLD")[0] == '1';
	const size_t n = seq.size();
	size_t seqIdx = TheGameLogic->getFrame() % n;
	if (!seqOld && n > 0)
	{
		const char *repSpdOld = GGC_LOGIC_ENV("GGC_RA3_REPAIR_SPEED_OLD");
		const Bool halfRate = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			!(repSpdOld != nullptr && repSpdOld[0] == '1');
		const size_t animTick = halfRate
			? static_cast<size_t>((TheGameLogic->getFrame() * 15u) / static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND))
			: static_cast<size_t>(TheGameLogic->getFrame());
		const size_t k = animTick % (2 * n);
		seqIdx = k >= n ? 2 * n - 1 - k : k;
	}
	if (!RA3UIData::packedImage(seq[seqIdx], texture, rect))
		return TRUE;
	const Real iconScale = structureRepair ? icons.statusIconScale : icons.healingIconScale;
	// OpenCNC (Phase 6, GGC_RA3_DRAW_PARITY_P6_OLD: 527900 -> 5277A0 + 1 / display vt+0xEC, E1 + E2):
	// project 3D anchor (getHealthBoxPosition) directly without requiring healthBarRegion, bottom = ic.y - 2.5f,
	// and multiply icon scale by 1 / zoom.
	if (RA3VisualSettings6::drawParityOn())
	{
		if (!obj || !TheTacticalView)
			return TRUE;
		const Bool bodyCentered = structureRepair && ra3ContainPipsRepairAnchorOn();
		Coord3D anchor3D;
		if (bodyCentered)
			ra3GetInterpolatedStatusIconPosition(draw, obj, anchor3D);
		else
			ra3GetInterpolatedHealthBoxPosition(draw, obj, anchor3D);
		ICoord2D screenAnchor;
		if (!TheTacticalView->worldToScreen(&anchor3D, &screenAnchor))
			return TRUE;
		const Real invZoom = 1.0f / std::max(0.01f, TheTacticalView->getZoom());
		const Real k = iconScale * RA3UIData::interfaceScale() * invZoom;
		const Real w = rect[2] * k, h = rect[3] * k;
		const Real cx = static_cast<Real>(screenAnchor.x);
		const float uv[4] = {rect[0], rect[1], rect[0] + rect[2], rect[1] + rect[3]};
		if (bodyCentered)
		{
			// Retail 0x00528860 lines 427-430: vertically centered on 0x00527850 anchor
			const Real y0 = static_cast<Real>(screenAnchor.y) - 0.5f * h;
			const float box[4] = {cx - 0.5f * w, y0, cx + 0.5f * w, y0 + h};
			RA3UIData::overlayDrawer(texture, uv, box, 0xFFFFFFFFu);
			return TRUE;
		}
		const Real bottom = static_cast<Real>(static_cast<Int>(static_cast<Real>(screenAnchor.y) - 2.5f));
		const float box[4] = {cx - 0.5f * w, bottom - h, cx + 0.5f * w, bottom};
		RA3UIData::overlayDrawer(texture, uv, box, 0xFFFFFFFFu);
		return TRUE;
	}
	const Real k = iconScale * RA3UIData::interfaceScale();
	const Real w = rect[2] * k, h = rect[3] * k;
	const Real cx = 0.5f * (region->lo.x + region->hi.x), bottom = region->lo.y - 2.5f;
	const float uv[4] = {rect[0], rect[1], rect[0] + rect[2], rect[1] + rect[3]};
	const float box[4] = {cx - 0.5f * w, bottom - h, cx + 0.5f * w, bottom};
	RA3UIData::overlayDrawer(texture, uv, box, 0xFFFFFFFFu);
	return TRUE;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawHealing(const IRegion2D* healthBarRegion)
{
	// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 HEAL_ICON: R51-35) Red Alert 3's heal / repair icon (ra3DrawHealIcon); none of
	// Zero Hour's. GGC_RA3_HEAL_ICON_OLD=1 (and rules 2 / 3): as before
	if (ra3DrawHealIcon(this, healthBarRegion))
		return;

	const Object *obj = getObject();

	// we do show show icons for things that explicitly forbid it
	if( obj->isKindOf( KINDOF_NO_HEAL_ICON ) || obj->getStatusBits().test( OBJECT_STATUS_SOLD ) )
		return;


	// see if healing has been done to us recently
	Bool showHealing = FALSE;
	BodyModuleInterface *body = obj->getBodyModule();
	if( body->getHealth() != body->getMaxHealth() )
	{
//		const DamageInfo* lastDamage = body->getLastDamageInfo();
//		if( lastDamage != nullptr && lastDamage->in.m_damageType == DAMAGE_HEALING
//			&&(TheGameLogic->getFrame() - body->getLastHealingTimestamp()) <= HEALING_ICON_DISPLAY_TIME
//			)
		const UnsignedInt *lastHealingTimestamp = body->getLastHealingTimestamp();
		if ( TheGameLogic->getFrame() > HEALING_ICON_DISPLAY_TIME && // because so many things init health early in game
			lastHealingTimestamp != nullptr &&
			(TheGameLogic->getFrame() - *lastHealingTimestamp <= HEALING_ICON_DISPLAY_TIME) )

			showHealing = TRUE;
	}

	// based on our own kind of we have certain icons to display at a size scale
	Real scale;
	DrawableIconType typeIndex;
	if( isKindOf( KINDOF_STRUCTURE ) )
	{
		typeIndex = ICON_STRUCTURE_HEAL;
		scale = 0.33f;
	}
	else if( isKindOf( KINDOF_VEHICLE ) )
	{
		typeIndex = ICON_VEHICLE_HEAL;
		scale = 0.7f;
	}
	else
	{
		typeIndex = ICON_DEFAULT_HEAL;
		scale = 0.7f;
	}

	//
	// if we are to show healing make sure we have the animation for it allocated, otherwise
	// free any animation we may have allocated back to the animation memory pool
	//
	if( showHealing ) /// @todo HERE, WE NEED TO LEAVE STUFF ALONE, IF WE ARE ALREADY SHOWING HEALING
	{
		if (healthBarRegion != nullptr)
		{

			if( getIconInfo()->m_icon[ typeIndex ] == nullptr )
				getIconInfo()->m_icon[ typeIndex ] = s_animationTemplates[ typeIndex ] ? newInstance(Anim2D)( s_animationTemplates[ typeIndex ], TheAnim2DCollection ) : nullptr;

			// draw the animation if present
			if( getIconInfo()->m_icon[ typeIndex ] != nullptr)
			{

				//
				// we are going to draw the healing icon relative to the size of the health bar region
				// since that region takes into account hit point size and zoom factor of the camera too
				//
				Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;

				Int frameWidth = getIconInfo()->m_icon[ typeIndex ]->getCurrentFrameWidth();
				Int frameHeight = getIconInfo()->m_icon[ typeIndex ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
				// adjust the width to be a % of the health bar region size
				Int size = REAL_TO_INT( barWidth * scale );
				frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
				frameWidth = size;
#endif
				// given our scaled width and height we need to find the top left point to draw the image at
				ICoord2D screen;
				screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.75f) - (frameWidth * 0.5f) );
				screen.y = REAL_TO_INT( healthBarRegion->lo.y - frameHeight );
				getIconInfo()->m_icon[ typeIndex ]->draw( screen.x, screen.y, frameWidth, frameHeight );

			}
		}
	}
	else
	{
		killIcon(typeIndex);
	}

}

// ------------------------------------------------------------------------------------------------
/** This enthusiastic effect is TEMPORARY for the multiplayer test */
// ------------------------------------------------------------------------------------------------
void Drawable::drawEnthusiastic(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();
	//
	// if we are to show effect make sure we have the animation for it allocated, otherwise
	// free any animation we may have allocated back to the animation memory pool
	//
	// only display if have enthusiasm

	if( obj->testWeaponBonusCondition( WEAPONBONUSCONDITION_ENTHUSIASTIC ) == TRUE &&
			healthBarRegion != nullptr )
	{

		DrawableIconType iconIndex = ICON_ENTHUSIASTIC;

		if (obj->testWeaponBonusCondition( WEAPONBONUSCONDITION_SUBLIMINAL ) == TRUE )// unless...
			iconIndex = ICON_ENTHUSIASTIC_SUBLIMINAL;




		if( getIconInfo()->m_icon[ iconIndex ] == nullptr )
			getIconInfo()->m_icon[ iconIndex ] = s_animationTemplates[ iconIndex ] ? newInstance(Anim2D)( s_animationTemplates[ iconIndex ], TheAnim2DCollection ) : nullptr;

		// draw the animation if present
		if( getIconInfo()->m_icon[ iconIndex ] != nullptr)
		{

			//
			// we are going to draw the healing icon relative to the size of the health bar region
			// since that region takes into account hit point size and zoom factor of the camera too
			//
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;// used for position

			// based on our own kind of we have certain icons to display at a size scale
			Real scale;
			if( isKindOf( KINDOF_STRUCTURE ) || isKindOf( KINDOF_HUGE_VEHICLE ) )
				scale = 1.00f;
			else if( isKindOf( KINDOF_VEHICLE ) )
				scale = 0.75f;
			else
				scale = 0.5f;

			Int frameWidth = getIconInfo()->m_icon[ iconIndex ]->getCurrentFrameWidth() * scale;
			Int frameHeight = getIconInfo()->m_icon[ iconIndex ]->getCurrentFrameHeight() * scale;

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int size = REAL_TO_INT( barWidth * scale );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif
			// given our scaled width and height we need to find the bottom left point to draw the image at
			ICoord2D screen;
			screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.25f) - (frameWidth * 0.5f) );
			screen.y = healthBarRegion->hi.y + (frameHeight * 0.25);
			getIconInfo()->m_icon[ iconIndex ]->draw( screen.x, screen.y, frameWidth, frameHeight );

		}
	}
	else
	{
		killIcon(ICON_ENTHUSIASTIC);
		killIcon(ICON_ENTHUSIASTIC_SUBLIMINAL);
	}

}

#ifdef ALLOW_DEMORALIZE
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawDemoralized(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();


	//
	// Demoralized
	//
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai)
		return;

	if( ai->isDemoralized() )
	{
		// draw the icon
		if( healthBarRegion )
		{
			// create icon if necessary
			if( getIconInfo()->m_icon[ ICON_DEMORALIZED ] == nullptr )
				getIconInfo()->m_icon[ ICON_DEMORALIZED ] = s_animationTemplates[ ICON_DEMORALIZED ] ? newInstance(Anim2D)( s_animationTemplates[ ICON_DEMORALIZED ], TheAnim2DCollection ) : nullptr;

			if (getIconInfo()->m_icon[ ICON_DEMORALIZED ])
			{

				Int frameWidth = getIconInfo()->m_icon[ ICON_DEMORALIZED ]->getCurrentFrameWidth();
				Int frameHeight = getIconInfo()->m_icon[ ICON_DEMORALIZED ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
				// adjust the width to be a % of the health bar region size
				Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
				Int size = REAL_TO_INT( barWidth * 0.3f );
				frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
				frameWidth = size;
#endif
				// given our scaled width and height we need to find the top left point to draw the image at
				ICoord2D screen;
				screen.x = healthBarRegion->lo.x;
				screen.y = healthBarRegion->hi.y;
				getIconInfo()->m_icon[ ICON_DEMORALIZED ]->draw( screen.x, screen.y, frameWidth, frameHeight );
			}
		}
	}
	else
	{
		killIcon(ICON_DEMORALIZED);
	}
}
#endif

enum
{
	// The code tries to be below the health bar, but that pus it square under passenger pips.
	BOMB_ICON_EXTRA_OFFSET = 5
};
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawBombed(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();


	UnsignedInt now = TheGameLogic->getFrame();

	if( obj->testWeaponSetFlag( WEAPONSET_CARBOMB ) &&
				obj->getControllingPlayer() == rts::getObservedOrLocalPlayer())
	{
		if( !getIconInfo()->m_icon[ ICON_CARBOMB ] )
			getIconInfo()->m_icon[ ICON_CARBOMB ] = s_animationTemplates[ ICON_CARBOMB ] ? newInstance(Anim2D)( s_animationTemplates[ ICON_CARBOMB ], TheAnim2DCollection ) : nullptr;

		if( getIconInfo()->m_icon[ ICON_CARBOMB ] )
		{
			//
			// we are going to draw the healing icon relative to the size of the health bar region
			// since that region takes into account hit point size and zoom factor of the camera too
			//
			if( healthBarRegion )
			{
				Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
				Int barHeight = healthBarRegion->hi.y - healthBarRegion->lo.y;

				Int frameWidth = getIconInfo()->m_icon[ ICON_CARBOMB ]->getCurrentFrameWidth();
				Int frameHeight = getIconInfo()->m_icon[ ICON_CARBOMB ]->getCurrentFrameHeight();

				// adjust the width to be a % of the health bar region size
				Int size = REAL_TO_INT( barWidth * 0.5f );
				frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
				frameWidth = size;

				// given our scaled width and height we need to find the top left point to draw the image at
				ICoord2D screen;
				screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.5f) - (frameWidth * 0.5f) );
				screen.y = REAL_TO_INT( healthBarRegion->lo.y + barHeight * 0.5f ) + BOMB_ICON_EXTRA_OFFSET;

				getIconInfo()->m_icon[ ICON_CARBOMB ]->draw( screen.x, screen.y, frameWidth, frameHeight );
				getIconInfo()->m_keepTillFrame[ ICON_CARBOMB ] = FOREVER;
			}
		}
}
	else
	{
		killIcon(ICON_CARBOMB);
	}

	//
	// Bombed?
	//
	static NameKeyType key_StickyBombUpdate = NAMEKEY( "StickyBombUpdate" );
	StickyBombUpdate *update = (StickyBombUpdate*)obj->findUpdateModule( key_StickyBombUpdate );
	if( update )
	{
		//This case is tricky. The object that is bombed doesn't know it... but the bomb itself does.
		//So what we do is get it's target, then determine if the target has the icon or not.
		Object *target = update->getTargetObject();
		if( target )
		{
			if( update->isTimedBomb() )
			{
				//Timed bomb
				if( !getIconInfo()->m_icon[ ICON_BOMB_TIMED ] )
				{
					getIconInfo()->m_icon[ ICON_BOMB_REMOTE ] = s_animationTemplates[ ICON_BOMB_REMOTE ] ? newInstance(Anim2D)( s_animationTemplates[ ICON_BOMB_REMOTE ], TheAnim2DCollection ) : nullptr;
					getIconInfo()->m_icon[ ICON_BOMB_TIMED ] = s_animationTemplates[ ICON_BOMB_TIMED ] ? newInstance(Anim2D)( s_animationTemplates[ ICON_BOMB_TIMED ], TheAnim2DCollection ) : nullptr;

					//Because this is a counter icon that ranges from 0-60 seconds, we need to calculate which frame to
					//start the animation from. Because timers are second based -- 1000 ms equal 1 frame. So we simply
					//calculate the time via detonation frame.
					//
					// srj sez: this may sound familiar somehow, but let me reiterate, just in case you missed it:
					//
					// hardcoding is bad.
					//
					// the anim got changed and now is only 20 seconds max, so the previous code was wrong.
					//
					// hey, I've got an idea! why don't we ASK the anim how long it is?
					//
					UnsignedInt dieFrame = update->getDetonationFrame();
					UnsignedInt seconds = REAL_TO_INT_CEIL( (dieFrame - now) * SECONDS_PER_LOGICFRAME_REAL);

					UnsignedInt numFrames = getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->getAnimTemplate()->getNumFrames();
					// this anim goes from "N" seconds down to zero, so the max seconds we can use is N-1.
					if (seconds > numFrames - 1)
						seconds = numFrames - 1;

					getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->setMinFrame(numFrames - seconds - 1);
					getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->reset();
				}
				if( getIconInfo()->m_icon[ ICON_BOMB_TIMED ] )
				{
					//
					// we are going to draw the healing icon relative to the size of the health bar region
					// since that region takes into account hit point size and zoom factor of the camera too
					//
					if( healthBarRegion )
					{
						Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
						Int barHeight = healthBarRegion->hi.y - healthBarRegion->lo.y;

						Int frameWidth = getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->getCurrentFrameWidth();
						Int frameHeight = getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->getCurrentFrameHeight();

						// adjust the width to be a % of the health bar region size
						Int size = REAL_TO_INT( barWidth * 0.65f );
						frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
						frameWidth = size;

						// given our scaled width and height we need to find the top left point to draw the image at
						ICoord2D screen;
						screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.5f) - (frameWidth * 0.5f) );
						screen.y = REAL_TO_INT( healthBarRegion->lo.y + barHeight * 0.5f ) + BOMB_ICON_EXTRA_OFFSET;

						getIconInfo()->m_icon[ ICON_BOMB_REMOTE ]->draw( screen.x, screen.y, frameWidth, frameHeight );
						getIconInfo()->m_keepTillFrame[ ICON_BOMB_REMOTE ] = now + 1;
						getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->draw( screen.x, screen.y, frameWidth, frameHeight );
						getIconInfo()->m_keepTillFrame[ ICON_BOMB_TIMED ] = now + 1;
					}
				}
			}
			else
			{
				//Remote charge
				//Timed bomb
				if( !getIconInfo()->m_icon[ ICON_BOMB_REMOTE ] )
				{
					getIconInfo()->m_icon[ ICON_BOMB_REMOTE ] = s_animationTemplates[ ICON_BOMB_REMOTE ] ? newInstance(Anim2D)( s_animationTemplates[ ICON_BOMB_REMOTE ], TheAnim2DCollection ) : nullptr;
				}
				if( getIconInfo()->m_icon[ ICON_BOMB_REMOTE ] )
				{
					//
					// we are going to draw the healing icon relative to the size of the health bar region
					// since that region takes into account hit point size and zoom factor of the camera too
					//
					if( healthBarRegion )
					{
						Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
						Int barHeight = healthBarRegion->hi.y - healthBarRegion->lo.y;

						Int frameWidth = getIconInfo()->m_icon[ ICON_BOMB_REMOTE ]->getCurrentFrameWidth();
						Int frameHeight = getIconInfo()->m_icon[ ICON_BOMB_REMOTE ]->getCurrentFrameHeight();


						// adjust the width to be a % of the health bar region size
						Int size = REAL_TO_INT( barWidth * 0.65f );
						frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
						frameWidth = size;

						// given our scaled width and height we need to find the top left point to draw the image at
						ICoord2D screen;
						screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.5f) - (frameWidth * 0.5f) );
						screen.y = REAL_TO_INT( healthBarRegion->lo.y + barHeight * 0.5f ) + BOMB_ICON_EXTRA_OFFSET;

						getIconInfo()->m_icon[ ICON_BOMB_REMOTE ]->draw( screen.x, screen.y, frameWidth, frameHeight );
						getIconInfo()->m_keepTillFrame[ ICON_BOMB_REMOTE ] = now + 1;
					}
				}
			}
		}
	}

	if (hasIconInfo())
	{
		if(getIconInfo()->m_keepTillFrame[ ICON_BOMB_TIMED ] <= now )
		{
			killIcon(ICON_BOMB_TIMED);
		}
		if(getIconInfo()->m_keepTillFrame[ ICON_BOMB_REMOTE ] <= now )
		{
			killIcon(ICON_BOMB_REMOTE);
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Draw any icon information that needs to be drawn */
// ------------------------------------------------------------------------------------------------
void Drawable::drawDisabled(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();


	//
	// Disabled Emoticon /Lightning
	//                   7/
	if( obj->isDisabledByType( DISABLED_HACKED ) ||
		obj->isDisabledByType( DISABLED_PARALYZED ) ||
		obj->isDisabledByType( DISABLED_EMP ) ||
		obj->isDisabledByType( DISABLED_SUBDUED ) ||
		obj->isDisabledByType( DISABLED_UNDERPOWERED )
		)
	{
		// create icon if necessary
		if( getIconInfo()->m_icon[ ICON_DISABLED ] == nullptr && s_animationTemplates[ ICON_DISABLED ] != nullptr )
		{
			getIconInfo()->m_icon[ ICON_DISABLED ] = newInstance(Anim2D)
			( s_animationTemplates[ ICON_DISABLED ], TheAnim2DCollection );
		}

		// draw the icon (OpenCNC: none without its animation -- Red Alert 3 mode has none of the icons)
		if( healthBarRegion && getIconInfo()->m_icon[ ICON_DISABLED ] != nullptr )
		{
			Int barHeight = healthBarRegion->hi.y - healthBarRegion->lo.y;

			Int frameWidth = getIconInfo()->m_icon[ ICON_DISABLED ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_DISABLED ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif
			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = healthBarRegion->lo.x;
			screen.y = healthBarRegion->hi.y - (frameHeight + barHeight);
			getIconInfo()->m_icon[ ICON_DISABLED ]->draw( screen.x, screen.y, frameWidth, frameHeight );

		}
	}
	else
	{
		// delete icon if necessary
		killIcon(ICON_DISABLED);

	}

}

//-------------------------------------------------------------------------------------------------
/** Draw construction percent for drawables that have objects that are "under construction" */
//-------------------------------------------------------------------------------------------------
void Drawable::drawConstructPercent( const IRegion2D *healthBarRegion )
{

	// this data is in an attached object
	Object *obj = getObject();

	// OpenCNC (V3 of the comparison with the original): Red Alert 3 draws no "under construction NN%" text over a building
	// (its data has no CONTROLBAR:UnderConstructionDesc either: "MISSING: ..." was drawn across each one)
	if( obj == nullptr || !obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
			obj->getStatusBits().test( OBJECT_STATUS_SOLD ) || TheGlobalData->m_ra3Only )
	{
		// no object, or we are now complete get rid of the string if we have one
		if( m_constructDisplayString )
		{

			TheDisplayStringManager->freeDisplayString( m_constructDisplayString );
			m_constructDisplayString = nullptr;
		}
		return;
	}

	//if( obj->isEffectivelyDead() )
	//{
		//Don't render icons for dead things.
	//	return;
	//}

	// construction is partially complete, allocate a display string if we need one
	if( m_constructDisplayString == nullptr )
		m_constructDisplayString = TheDisplayStringManager->newDisplayString();

	// set the string if the value has changed
	if( m_lastConstructDisplayed != obj->getConstructionPercent() )
	{
		UnicodeString buffer;


		buffer.format( TheGameText->fetch("CONTROLBAR:UnderConstructionDesc"), obj->getConstructionPercent());
		m_constructDisplayString->setText( buffer );

		// record this percent as our last displayed so we don't un-necessarily rebuild the string
		m_lastConstructDisplayed = obj->getConstructionPercent();

	}

	// get center position in drawable
	ICoord2D screen;
	Coord3D pos;
	getDrawableGeometryInfo().getCenterPosition(*getPosition(), pos);

	// convert drawable center position to screen coords
	TheTacticalView->worldToScreen( &pos, &screen );

  if ( screen.x < 1 )
    return;

	// draw the text
	Color color = GameMakeColor( 255, 255, 255, 255 );
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );
	screen.x -= (m_constructDisplayString->getWidth() / 2);
	m_constructDisplayString->draw( screen.x, screen.y, color, dropColor );

}

//-------------------------------------------------------------------------------------------------
/** Draw caption */
//-------------------------------------------------------------------------------------------------
void Drawable::drawCaption( const IRegion2D *healthBarRegion )
{
	if (!m_captionDisplayString)
		return;

	// get center position in drawable
	ICoord2D screen;
	Coord3D pos;
	getDrawableGeometryInfo().getCenterPosition(*getPosition(), pos);

	// convert drawable center position to screen coords
	TheTacticalView->worldToScreen( &pos, &screen );
	screen.x -= (m_captionDisplayString->getWidth() / 2);

	// draw background
	{
		Int width, xPos;
		Int height, yPos;
		m_captionDisplayString->getSize(&width,&height);
		xPos = screen.x - 1;
		yPos = screen.y - 1;

		TheDisplay->drawFillRect(xPos, yPos, width + 2,height + 2, GameMakeColor(0,0,0,125));
		TheDisplay->drawOpenRect(xPos, yPos, width + 2,height + 2, 1.0, GameMakeColor(20,20,20,255));
	}

	// draw the text
	Color color = TheInGameUI->getDrawableCaptionColor();
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );
	m_captionDisplayString->draw( screen.x, screen.y, color, dropColor );

}

// ------------------------------------------------------------------------------------------------
/** Draw any veterency markers that should be displayed */
// ------------------------------------------------------------------------------------------------
void Drawable::drawVeterancy( const IRegion2D *healthBarRegion )
{
	// get object from drawable
	Object* obj = getObject();

	if( obj->getExperienceTracker() == nullptr )
	{
		//Only objects with experience trackers can possibly have veterancy.
		return;
	}

	VeterancyLevel level = obj->getVeterancyLevel();
	const Image* image = s_veterancyImage[level];
	if (!image)
		return;

	Real scale = 1.3f/CLAMP_ICON_ZOOM_FACTOR( TheTacticalView->getZoom() );
#ifdef SCALE_ICONS_WITH_ZOOM_ML
	Real objScale = scale * 1.55f;
#else
	Real objScale = 1.0f;
#endif


	Real vetBoxWidth  = image->getImageWidth()*objScale;
	Real vetBoxHeight = image->getImageHeight()*objScale;

	//
	// take the center position of the object, go down to it's bottom extent, and project
	// that point to the screen, that will be the "center" of our veterancy box
	//

	Coord3D p;
	ICoord2D screenCenter;
	ra3GetInterpolatedHealthBoxPosition(this, obj, p);
	if( !TheTacticalView->worldToScreen( &p, &screenCenter ) )
		return;

	Real healthBoxWidth, healthBoxHeight;
	if (!obj->getHealthBoxDimensions(healthBoxHeight, healthBoxWidth))
		return;

	screenCenter.x += healthBoxWidth * scale * 0.5f;

	// draw the image
	TheDisplay->drawImage(image, screenCenter.x + 1, screenCenter.y + 1, screenCenter.x + 1 + vetBoxWidth, screenCenter.y + 1 + vetBoxHeight);

}

// ------------------------------------------------------------------------------------------------
// OpenCNC (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md; r47_result_D-cont 1, E2; the user's screenshots
// 12-06 01 / 02 / 06, E3) Red Alert 3's overhead bars (5389D0's stack): the health bar by its ratio alone (51A9D0: from 2/3 green,
// from 1/3 yellow, else red; building, unpacking, disabled, low power change nothing: R47D-9), then under it, a pixel apart and
// as wide and high, the rows RA3UIData::overheadRows gives: production (5282A0, R47D-8), a miner's load or an ore node's ore
// (528500, R47D-10), ammo (528680, R47D-11: a bar, or pips of UnitOverlayIconSettings' images). The client only (nothing of the
// logic changes: 0 CRC). GGC_RA3_HUD_BARS_OLD=1: as before (Zero Hour's health bar and colours, blue to cyan while building or
// disabled, none of the rows)
// ------------------------------------------------------------------------------------------------
static Bool ra3HudBarsOn()
{
	static const Bool old = getenv("GGC_RA3_HUD_BARS_OLD") && getenv("GGC_RA3_HUD_BARS_OLD")[0] == '1';
	return TheGlobalData->m_ra3Only && !old;
}

namespace
{

const Int RA3_BAR_HEIGHT = 5;		// (52EA60: 5 high; a pixel of black, three of colour, a pixel of black: 01 / 02 / 06)

/// a bar (523B90 / 524020 / 524370 / 5246C0), as the screenshots 09 / 02 / 01 show it pixel by pixel (E3): its frame a pixel of
/// black on each side, not at the corners; inside it three rows, the top and the bottom one a pixel shorter at each end (those end
/// pixels black: a rounded end), the middle one the inside's whole width; each 60 % black (0x9A000000) under, as much of it as it is
/// full in its colour (rows: the top's, the middle's, the bottom's; a taller bar: the middle colour between)
void ra3Bar(Int x, Int y, Int w, Int h, Real ratio, const Color rows[3])
{
	if (w < 5 || h < 3)
		return;
	ratio = ratio < 0.0f ? 0.0f : ratio > 1.0f ? 1.0f : ratio;
	const Int inner = w - 2;
	const Int fill = REAL_TO_INT_FLOOR(inner * ratio);
	const Color black = GameMakeColor(0, 0, 0, 255), shade = GameMakeColor(0, 0, 0, 0x9A);
	TheDisplay->drawFillRect(x + 1, y, w - 2, 1, black);
	TheDisplay->drawFillRect(x + 1, y + h - 1, w - 2, 1, black);
	TheDisplay->drawFillRect(x, y + 1, 1, h - 2, black);
	TheDisplay->drawFillRect(x + w - 1, y + 1, 1, h - 2, black);
	for (Int r = 0; r < h - 2; ++r)
	{
		const Bool edge = r == 0 || r == h - 3;
		const Int from = x + 1 + (edge ? 1 : 0), length = inner - (edge ? 2 : 0);
		if (edge)
		{
			TheDisplay->drawFillRect(x + 1, y + 1 + r, 1, 1, black);
			TheDisplay->drawFillRect(x + w - 2, y + 1 + r, 1, 1, black);
		}
		TheDisplay->drawFillRect(from, y + 1 + r, length, 1, shade);
		const Int part = min(fill - (edge ? 1 : 0), length);
		if (part > 0)
			TheDisplay->drawFillRect(from, y + 1 + r, part, 1, rows[r == 0 ? 0 : r == h - 3 ? 2 : 1]);
	}
}

/// 51EAE0: the clip's AmmoPipFrames, the first `left` of them with an AmmoPip in, AmmoPipScale big, a pixel (scaled) apart, all
/// narrowed to the bar's width when wider; the row's height (0: not drawn: no images, no drawer). STAND-IN: 51EAE0 also scales them
/// by the interface's size (1 / display vt+0xEC x 51A3B0, E0); ours are drawn at the images' size
Int ra3Pips(Int x, Int y, Int barWidth, Int clip, Int left)
{
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	const Sage::Asset *frameTexture = nullptr, *pipTexture = nullptr;
	float fr[4], pr[4];
	if (!RA3UIData::overlayDrawer || clip <= 0 || !RA3UIData::packedImage(icons.ammoPipFrame, frameTexture, fr) ||
	    !RA3UIData::packedImage(icons.ammoPip, pipTexture, pr))
		return 0;
	const Bool parityP6 = RA3VisualSettings6::drawParityOn();
	const Real invZoom = (parityP6 && TheTacticalView) ? (1.0f / std::max(0.01f, TheTacticalView->getZoom())) : 1.0f;
	Real k = parityP6 ? (RA3UIData::interfaceScale() * invZoom * icons.ammoPipScale) : icons.ammoPipScale;
	Real fw = fr[2] * k, fh = fr[3] * k, pw = pr[2] * k, ph = pr[3] * k, gap = k;
	Real cw = max(fw, pw), ch = max(fh, ph);
	const Real total = clip * cw + (clip - 1) * gap;
	if (total > barWidth && total > 0)
	{
		const Real f = barWidth / total;
		if (parityP6)
		{
			// 51EAE0 lines 173-180: narrows horizontal widths and horizontal spacing only; height and top pad stay unshrunk.
			fw *= f, pw *= f, cw *= f, gap *= f;
		}
		else
		{
			fw *= f, fh *= f, pw *= f, ph *= f, cw *= f, ch *= f, gap *= f;
		}
	}
	const Real vGap = parityP6 ? k : gap;
	const Real top = y + vGap;
	for (Int i = 0; i < clip; ++i)
	{
		const Real cx = x + i * (cw + gap);
		const float fuv[4] = {fr[0], fr[1], fr[0] + fr[2], fr[1] + fr[3]};
		const float fbox[4] = {cx + (cw - fw) * 0.5f, top + (ch - fh) * 0.5f, cx + (cw + fw) * 0.5f, top + (ch + fh) * 0.5f};
		RA3UIData::overlayDrawer(frameTexture, fuv, fbox, 0xFFFFFFFFu);
		if (i < left)
		{
			const float puv[4] = {pr[0], pr[1], pr[0] + pr[2], pr[1] + pr[3]};
			const float pbox[4] = {cx + (cw - pw) * 0.5f, top + (ch - ph) * 0.5f, cx + (cw + pw) * 0.5f, top + (ch + ph) * 0.5f};
			RA3UIData::overlayDrawer(pipTexture, puv, pbox, 0xFFFFFFFFu);
		}
	}
	return static_cast<Int>(ceilf(vGap + ch));
}

/// OpenCNC (Allied Playtest-17 #5, GGC_RA3_OVERLAY_PIPS_TYPEICON_OLD: 0x0051EDC0, E1 + E2)
/// overhead passenger/garrison pip slots (ContainPipFrame / GarrisonPipFrame, occupied = 0xFFFFFFFF + rider UnitTypeIcon, empty = 0xFF464646)
Int ra3ContainPips(const Object *obj, Int x, Int y, Int barWidth)
{
	if (!RA3UIData::overlayPipsTypeIconOn() || !RA3UIData::overlayDrawer)
		return 0;
	bool isGarrison = false;
	std::vector<RA3UIData::ContainPipSlot> slots;
	if (!RA3UIData::containPipsOf(obj, isGarrison, slots) || slots.empty())
		return 0;
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	const char *pipUnifyOld = GGC_LOGIC_ENV("GGC_RA3_CONTAIN_PIP_UNIFY_OLD");
	const Bool pipUnified = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		!(pipUnifyOld != nullptr && pipUnifyOld[0] == '1');
	const Sage::Asset *frameImg = (pipUnified || isGarrison)
		? (icons.garrisonPipFrame ? icons.garrisonPipFrame : icons.containPipFrame)
		: (icons.containPipFrame ? icons.containPipFrame : icons.garrisonPipFrame);
	const Sage::Asset *frameTex = nullptr;
	float fr[4];
	if (!RA3UIData::packedImage(frameImg, frameTex, fr))
		return 0;
	const Real invZoom = TheTacticalView ? (1.0f / std::max(0.01f, TheTacticalView->getZoom())) : 1.0f;
	const Real scale = (!pipUnified && isGarrison) ? icons.garrisonPipScale : icons.containPipScale;
	Real k = RA3UIData::interfaceScale() * invZoom * scale;
	Real fw = fr[2] * k, fh = fr[3] * k;
	Real gap = 1.5f * k; // 0x51EDC0 line 547: v12 = v9 * 1.5
	const Int n = static_cast<Int>(slots.size());
	const Real total = n * fw + (n - 1) * gap;
	// Retail 0x0051EDC0 never shrinks contain/garrison pips to barWidth (unlike 0x0051EAE0 ammo pips);
	// shrinking crushed 5-slot Riptide ACV (HealthBar Length=40) pips to ~50% linear size.
	if (!ra3ContainPipsRepairAnchorOn() && total > barWidth && total > 0.0f)
	{
		const Real f = barWidth / total;
		k *= f;
		fw *= f;
		fh *= f;
		gap *= f;
	}
	const Real top = static_cast<Real>(y) + std::max(0.0f, 0.5f * k);
	const float fuv[4] = {fr[0], fr[1], fr[0] + fr[2], fr[1] + fr[3]};
	for (Int i = 0; i < n; ++i)
	{
		const Real cx = static_cast<Real>(x) + i * (fw + gap);
		const float fbox[4] = {cx, top, cx + fw, top + fh};
		const RA3UIData::ContainPipSlot &sl = slots[static_cast<size_t>(i)];
		if (sl.occupied)
		{
			RA3UIData::overlayDrawer(frameTex, fuv, fbox, 0xFFFFFFFFu);
			const Sage::Asset *riderImg = sl.icon ? sl.icon : icons.containPip;
			const Sage::Asset *riderTex = nullptr;
			float ir[4];
			if (RA3UIData::packedImage(riderImg, riderTex, ir))
			{
				const Real iw = ir[2] * k, ih = ir[3] * k;
				const Real ix = cx + (fw - iw) * 0.5f + sl.offX * k;
				const Real iy = top + (fh - ih) * 0.5f + sl.offY * k;
				const float iuv[4] = {ir[0], ir[1], ir[0] + ir[2], ir[1] + ir[3]};
				const float ibox[4] = {ix, iy, ix + iw, iy + ih};
				RA3UIData::overlayDrawer(riderTex, iuv, ibox, 0xFFFFFFFFu);
			}
		}
		else
		{
			// 0x51EDC0 line 594: -12171706 = 0xFF464646
			RA3UIData::overlayDrawer(frameTex, fuv, fbox, 0xFF464646u);
		}
	}
	return static_cast<Int>(ceilf(fh + 2.0f * k));
}

/// OpenCNC (Allied Playtest-17 #12, GGC_RA3_OVERLAY_PIPS_TYPEICON_OLD: 0x0051F1C0, E1 + E2)
/// overhead UnitTypeIcon badge (UnitTypeIconBackground + UnitTypeIcon.Image) drawn beneath the bar stack on the left,
/// shifting x right and narrowing remaining width w for any ammo pips beside it.
void ra3UnitTypeBadge(const Object *obj, Int &x, Int y, Int &w)
{
	if (!RA3UIData::overlayPipsTypeIconOn() || !RA3UIData::overlayDrawer || w <= 4)
		return;
	const Sage::Asset *iconImg = nullptr;
	float offX = 0.0f, offY = 0.0f;
	if (!RA3UIData::unitTypeIconOf(obj, iconImg, offX, offY))
		return;
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	const Sage::Asset *bgTex = nullptr, *iconTex = nullptr;
	float br[4], ir[4];
	if (!RA3UIData::packedImage(icons.unitTypeIconBg, bgTex, br) || !RA3UIData::packedImage(iconImg, iconTex, ir))
		return;
	const Real invZoom = TheTacticalView ? (1.0f / std::max(0.01f, TheTacticalView->getZoom())) : 1.0f;
	Real k = RA3UIData::interfaceScale() * invZoom * icons.unitTypeIconScale;
	Real bgW = br[2] * k;
	if (bgW > static_cast<Real>(w) && bgW > 0.0f)
	{
		k *= static_cast<Real>(w) / bgW;
		bgW = static_cast<Real>(w);
	}
	const Real bgH = br[3] * k;
	const Real bx = static_cast<Real>(x) - k;
	const Real by = static_cast<Real>(y) - k;
	const float buv[4] = {br[0], br[1], br[0] + br[2], br[1] + br[3]};
	const float bbox[4] = {bx, by, bx + bgW, by + bgH};
	RA3UIData::overlayDrawer(bgTex, buv, bbox, 0xFFFFFFFFu);

	const Real iw = ir[2] * k, ih = ir[3] * k;
	const Real ix = bx + (bgW - iw) * 0.5f + offX * k;
	const Real iy = by + (bgH - ih) * 0.5f + offY * k;
	const float iuv[4] = {ir[0], ir[1], ir[0] + ir[2], ir[1] + ir[3]};
	const float ibox[4] = {ix, iy, ix + iw, iy + ih};
	RA3UIData::overlayDrawer(iconTex, iuv, ibox, 0xFFFFFFFFu);

	const Int shift = static_cast<Int>(ceilf(bgW));
	x += shift;
	w = std::max(0, w - shift);
}

Bool ra3TimeBombProgressOf(const Object *obj, Real &outRatio)
{
	const char *tbOld = GGC_LOGIC_ENV("GGC_RA3_TIMEBOMB_BAR_OLD");
	if (!obj || obj->isEffectivelyDead() || !TheGlobalData || !TheGlobalData->m_ra3Only ||
	    !Pathfinder::ra3Rules4Game() || (tbOld != nullptr && tbOld[0] == '1'))
		return FALSE;
	const ThingTemplate *tt = obj->getTemplate();
	const Int tbBit = ThingTemplate::ra3KindOfBit("TIME_BOMB");
	if (!tt || !tt->hasRA3KindOf() || tbBit < 0 || !tt->hasRA3KindOfBit(tbBit))
		return FALSE;
	static const NameKeyType lifeKey = NAMEKEY("LifetimeUpdate");
	const LifetimeUpdate *lu = static_cast<const LifetimeUpdate *>(obj->findUpdateModule(lifeKey));
	if (!lu)
		return FALSE;
	outRatio = lu->getLifetimeProgress();
	return TRUE;
}

/// the health bar and the rows under it (the health bar's own test before: seen, selected or under the mouse)
void ra3DrawBars(const Object *obj, const IRegion2D *region)
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real health = body ? body->getHealth() : 0.0f, maxHealth = body ? body->getMaxHealth() : 0.0f;
	// (as before: none at no health or none at all; 52EEA0 draws none for a maximum of 0)
	if (maxHealth <= 0.0f || health <= 0.0f)
		return;
	static const Color GREEN[3] = {GameMakeColor(205, 255, 205, 255), GameMakeColor(0, 255, 0, 255), GameMakeColor(77, 180, 3, 255)};
	static const Color YELLOW[3] = {GameMakeColor(254, 254, 202, 255), GameMakeColor(253, 193, 1, 255), GameMakeColor(184, 97, 2, 255)};
	static const Color RED[3] = {GameMakeColor(255, 203, 203, 255), GameMakeColor(255, 79, 79, 255), GameMakeColor(182, 0, 0, 255)};
	static const Color BLUE[3] = {GameMakeColor(201, 237, 253, 255), GameMakeColor(1, 166, 255, 255), GameMakeColor(0, 118, 181, 255)};
	static const Color ORE[3] = {GameMakeColor(255, 255, 198, 255), GameMakeColor(255, 255, 6, 255), GameMakeColor(128, 128, 0, 255)};
	static const Color WHITE[3] = {GameMakeColor(255, 255, 255, 255), GameMakeColor(200, 200, 200, 255), GameMakeColor(150, 150, 150, 255)};
	static const Color PDD_SHIELD[3] = {GameMakeColor(255, 255, 255, 255), GameMakeColor(187, 232, 255, 255), GameMakeColor(98, 200, 255, 255)};
	static const Color SHIELD[3] = {GameMakeColor(255, 255, 255, 255), GameMakeColor(249, 255, 0, 255), GameMakeColor(255, 128, 0, 255)};
	const Real ratio = health / maxHealth;
	Int x = region->lo.x, w = region->hi.x - region->lo.x;
	Int y = region->lo.y;
	// (BEC2C0 / BEC2BC: the floats 2/3 and 1/3, compared with >=)
	ra3Bar(x, y, w, RA3_BAR_HEIGHT, ratio, ratio >= 2.0f / 3.0f ? GREEN : ratio >= 1.0f / 3.0f ? YELLOW : RED);
	y += RA3_BAR_HEIGHT + 1;
	if (obj->isEffectivelyDead())
		return;
	// 0x005389D0 -> 0x00538890 (Object_scanFlag400000) -> 0x0052CE00 (CDBA44..CDBA4F cyan gradient), before ShieldSphereUpdate (0x00528070)
	Real pddRatio = 0.0f;
	if (RA3AttachUpdate::activeAbsorbDroneRatioOf(obj, pddRatio))
	{
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, pddRatio, PDD_SHIELD);
		y += RA3_BAR_HEIGHT + 1;
	}
	Real shieldRatio = 0.0f;
	if (RA3ShieldSphereUpdate::activeShieldRatioOf(obj, shieldRatio))
	{
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, shieldRatio, SHIELD);
		y += RA3_BAR_HEIGHT + 1;
	}
	Real tbRatio = 0.0f;
	if (ra3TimeBombProgressOf(obj, tbRatio))
	{
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, tbRatio, BLUE);
		y += RA3_BAR_HEIGHT + 1;
	}
	std::vector<RA3UIData::BarRow> rows;
	RA3UIData::overheadRows(obj, rows);
	// 0x005389D0 order: UNPACK (0x5280C0) -> PRODUCTION (0x5282A0) -> CONTAIN_PIPS (0x51EDC0) -> CARGO -> UNIT_TYPE_ICON (0x51F1C0) -> AMMO (0x528680)
	for (const RA3UIData::BarRow &r : rows)
	{
		if (r.kind != RA3UIData::BarRow::UNPACK && r.kind != RA3UIData::BarRow::PRODUCTION)
			continue;
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, r.ratio, BLUE);
		y += RA3_BAR_HEIGHT + 1;
	}
	y += ra3ContainPips(obj, x, y, w);
	for (const RA3UIData::BarRow &r : rows)
	{
		if (r.kind != RA3UIData::BarRow::CARGO)
			continue;
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, r.ratio, ORE);
		y += RA3_BAR_HEIGHT + 1;
	}
	ra3UnitTypeBadge(obj, x, y, w);
	for (const RA3UIData::BarRow &r : rows)
	{
		if (r.kind == RA3UIData::BarRow::UNPACK || r.kind == RA3UIData::BarRow::PRODUCTION || r.kind == RA3UIData::BarRow::CARGO)
			continue;
		if (r.kind == RA3UIData::BarRow::AMMO_PIPS)
		{
			y += ra3Pips(x, y, w, r.clip, r.left);
			continue;
		}
		ra3Bar(x, y, w, RA3_BAR_HEIGHT, r.ratio, WHITE);
		y += RA3_BAR_HEIGHT + 1;
	}
}

} // namespace
// ------------------------------------------------------------------------------------------------
/** Draw health bar information for drawable */
// ------------------------------------------------------------------------------------------------
void Drawable::drawHealthBar(const IRegion2D* healthBarRegion)
{
	if (!healthBarRegion)
		return;

	//
	// only draw health for selected drawables and drawables that have been moused over
	// by the cursor
	//
	// OpenCNC (multi-game 1.3.4): a Command & Conquer 3 squad's member, while its squad is selected or under the mouse
	const Drawable *self = TheGlobalData->m_ra3Only ? CC3HordeMemberUpdate::standIn(this) : this;
	// OpenCNC (R11.3): Red Alert 3's ShowAllHealthBars key: every unit's and building's (what can be selected, anyone's;
	// not the trees and the props: GameClient/RA3HotKeys.h)
	const Bool all = TheGlobalData->m_ra3Only && RA3HotKeys::allHealthBars() && self->isSelectable();
	const Bool showFullBars = TheGlobalData->m_showObjectHealth &&
		(all || self->isSelected() || (TheInGameUI && (TheInGameUI->getMousedOverDrawableID() == self->getID())));
	if (!showFullBars && ra3HudBarsOn())
	{
		Real tbRatio = 0.0f;
		const Object *tbObj = getObject();
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (tbObj && ra3TimeBombProgressOf(tbObj, tbRatio) &&
		    (!me || tbObj->getShroudedStatus(me->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR))
		{
			static const Color TB_BLUE[3] = {GameMakeColor(201, 237, 253, 255), GameMakeColor(1, 166, 255, 255), GameMakeColor(0, 118, 181, 255)};
			ra3Bar(healthBarRegion->lo.x, healthBarRegion->lo.y + RA3_BAR_HEIGHT + 1,
			       healthBarRegion->hi.x - healthBarRegion->lo.x, RA3_BAR_HEIGHT, tbRatio, TB_BLUE);
		}
		return;
	}
	if( showFullBars )
	{
		Object *obj = getObject();

		// if no object, nothing to do
		if( obj == nullptr )
			return;

		if( obj->isKindOf( KINDOF_FORCEATTACKABLE ) )
		{
			//Currently (Nov 2002), everything that is forceattackable are civ fences, and they all have a
			//single hit point and they aren't selectable. However, a bug is when you force attack it, it shows
			//the healthbar. Well, this stops it, however, should force attackable kindofs change, then this
			//will require reevaluation.
			return;
		}

		// OpenCNC (E182 12-07, the interface package: R47D-8 .. -11) Red Alert 3's bars (ra3DrawBars above); GGC_RA3_HUD_BARS_OLD=1:
		// Zero Hour's, as before
		if (ra3HudBarsOn())
		{
			ra3DrawBars(obj, healthBarRegion);
			return;
		}
		// get body module of object
		BodyModuleInterface *body = obj->getBodyModule();

		// get the health and max health
		Real health = body->getHealth();
		Real maxHealth = body->getMaxHealth();

		// if no max health or health at all we will draw nothing
		if( maxHealth == 0.0f || health == 0.0f )
			return;

		// what is our health ratio
		Real healthRatio = health / maxHealth;

		//
		// what color will we use for the health bar based on our ratio, this makes it
		// slowly go from green to red, (or from blue to cyan if under construction, or disabled)
		//

		Color color, outlineColor;
		DisabledMaskType mask = obj->getDisabledFlags();
		mask.clear(MAKE_DISABLED_MASK(DISABLED_HELD));

		if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) || DISABLEDMASK_ANY_SET(mask))
		{
			color = GameMakeColor( 0, healthRatio * 255.0f, 255, 255 );//blue to cyan
			outlineColor = GameMakeColor( 0, healthRatio * 128.0f, 128, 255 );//dark blue to dark cyan

		}
		else //red to green
		{

			RGBColor inColor, outColor;
			inColor.blue = 0; // health bars do not display blue...
			outColor.blue = 0; // health bars do not display blue...

			if( healthRatio >= 0.5f )
			{
				inColor.red = 1.0f - ((healthRatio - 0.5f) / 0.5f);
				inColor.green = 1.0f;
//				color = GameMakeColor       (  255 - ((healthRatio - 0.5f) / 0.5f) * 255, 255, 0, 255 );
//				outlineColor = GameMakeColor( (255 - ((healthRatio - 0.5f) / 0.5f) * 255) * 0.5, 255 * 0.5, 0, 255 );
			}
			else
			{
				inColor.red = 1.0f;
				inColor.green = 1.0f - ((0.5f - healthRatio) / 0.5f);
//				color = GameMakeColor( 255, 255 - ((0.5f - healthRatio) / 0.5f) * 255, 0, 255 );
//				outlineColor = GameMakeColor( 255 * 0.5, (255 - ((0.5f - healthRatio) / 0.5f) * 255) * 0.5, 0, 255 );
			}

			outColor.red = inColor.red * 0.5f;
			outColor.green =inColor.green * 0.5f;

			if( m_conditionState.test( MODELCONDITION_REALLY_DAMAGED ) == TRUE )
			{
				//average the above color with red
				inColor.red = (1.0f + inColor.red) * 0.5f;
				inColor.green *= 0.5f;
			}
			else if ( m_conditionState.test( MODELCONDITION_DAMAGED ) == FALSE )
			{
				//average the above color with green
				inColor.green = (1.0f + inColor.green) * 0.5f;
				inColor.red *= 0.5f;
			}

			color =        GameMakeColor( 255.0 * inColor.red, 255.0 * inColor.green, 255.0 * inColor.blue, 255);
			outlineColor = GameMakeColor( 255.0 * outColor.red, 255.0 * outColor.green, 255.0 * outColor.blue, 255);
			// OpenCNC (R10.2): Red Alert 3's has a black edge
			if (TheGlobalData->m_ra3Only)
				outlineColor = GameMakeColor( 0, 0, 0, 255 );


		}




///		Real scale = 1.3f / TheTacticalView->getZoom();
		Real healthBoxWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;

		Real healthBoxHeight = max(3, healthBarRegion->hi.y - healthBarRegion->lo.y);
		Real healthBoxOutlineSize = 1.0f;

		// draw the health box outline
		TheDisplay->drawOpenRect( healthBarRegion->lo.x, healthBarRegion->lo.y, healthBoxWidth, healthBoxHeight,
															healthBoxOutlineSize, outlineColor );

		// draw a filled bar for the health
		TheDisplay->drawFillRect( healthBarRegion->lo.x + 1, healthBarRegion->lo.y + 1,
															(healthBoxWidth - 2) * healthRatio, healthBoxHeight - 2,
															color );
	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::clearAndSetModelConditionState( ModelConditionFlagType clr, ModelConditionFlagType set )
{
	ModelConditionFlags c, s;
	if (clr != MODELCONDITION_INVALID)
		c.set(clr);
	if (set != MODELCONDITION_INVALID)
		s.set(set);
	clearAndSetModelConditionFlags(c, s);
}

//-------------------------------------------------------------------------------------------------
DrawModule** Drawable::getDrawModulesNonDirty()
{
	DrawModule** dm = (DrawModule**)getModuleList(MODULETYPE_DRAW);
	DEBUG_ASSERTCRASH(dm != nullptr, ("Draw Module List is not expected null"));
	return dm;
}

//-------------------------------------------------------------------------------------------------
DrawModule** Drawable::getDrawModules()
{
	DrawModule** dm = (DrawModule**)getModuleList(MODULETYPE_DRAW);

#ifdef DIRTY_CONDITION_FLAGS
	if (m_isModelDirty)
	{
		if (s_modelLockCount > 0)
		{
			DEBUG_CRASH(("Should not need to update dirty stuff while locked-for-iteration. Ignoring."));
			// this shouldn't happen, but if it does, just return the current (dirty) scenario.
			// we must NOT update the condition state, as someone is relying on the current
			// list of W3D render objects not being munged. (srj)
		}
		else
		{
			replaceModelConditionStateInDrawable();
		}
	}
#endif

	DEBUG_ASSERTCRASH(dm != nullptr, ("Draw Module List is not expected null"));
	return dm;
}

//-------------------------------------------------------------------------------------------------
DrawModule const** Drawable::getDrawModules() const
{
	DrawModule const** dm = (DrawModule const**)getModuleList(MODULETYPE_DRAW);

#ifdef DIRTY_CONDITION_FLAGS
	if (m_isModelDirty)
	{
		if (s_modelLockCount > 0)
		{
			DEBUG_CRASH(("Should not need to update dirty stuff while locked-for-iteration. Ignoring."));
			// this shouldn't happen, but if it does, just return the current (dirty) scenario.
			// we must NOT update the condition state, as someone is relying on the current
			// list of W3D render objects not being munged. (srj)
		}
		else
		{
			const_cast<Drawable*>(this)->replaceModelConditionStateInDrawable();
		}
	}
#endif

	DEBUG_ASSERTCRASH(dm != nullptr, ("Draw Module List is not expected null"));
	return dm;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::clearAndSetModelConditionFlags(const ModelConditionFlags& clr, const ModelConditionFlags& setf)
{
	ModelConditionFlags oldFlags = m_conditionState;

	m_conditionState.clearAndSet(clr, setf);

	if (m_conditionState == oldFlags)
		return;
	// OpenCNC (R11.1): the model conditions drawables have had, for the gap log
	if (RA3Game::gapLogging())
		RA3Game::gapConditionsSet(m_conditionState);

#ifdef DIRTY_CONDITION_FLAGS
	m_isModelDirty = true;
#else
	replaceModelConditionStateInDrawable();
#endif
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::replaceModelConditionFlags( const ModelConditionFlags &flags, Bool forceReplace )
{

	//
	// this is a no-op if the new flags are the same as our existing flags (unless we
	// have the forceReplace parameter set, in which case we will force the setting of the
	// new flags)
	//
	if( forceReplace == FALSE && m_conditionState == flags )
		return;

	m_conditionState = flags;
	// OpenCNC (R11.1): the model conditions drawables have had, for the gap log
	if (RA3Game::gapLogging())
		RA3Game::gapConditionsSet(m_conditionState);
#ifdef DIRTY_CONDITION_FLAGS
	// when forcing a replace we won't use dirty flags, we will immediately do an update now
	if( forceReplace == TRUE )
	{
		replaceModelConditionStateInDrawable();
	}
	else
	{
		m_isModelDirty = true;
	}
#else
	replaceModelConditionStateInDrawable();
#endif
}

//-------------------------------------------------------------------------------------------------
void Drawable::replaceModelConditionStateInDrawable()
{
	// TheSuperHackers @info Set not dirty early to avoid recursive calls from within getDrawModules().
	m_isModelDirty = false;

	// TheSuperHackers @bugfix Remove and re-add the terrain decal before processing the individual draw
	// modules, because the terrain decal is applied to the first draw module only, and the new first
	// draw module may be different than before.
	const TerrainDecalType terrainDecalType = getTerrainDecalType();
	setTerrainDecal(TERRAIN_DECAL_NONE);

	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->replaceModelConditionState( m_conditionState );
	}

	setTerrainDecal(terrainDecalType);
}

//-------------------------------------------------------------------------------------------------
void Drawable::setIndicatorColor(Color color)
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->replaceIndicatorColor(color);
	}
}

// ------------------------------------------------------------------------------------------------
const GeometryInfo& Drawable::getDrawableGeometryInfo() const
{
	return getObject() ? getObject()->getGeometryInfo() : getTemplate()->getTemplateGeometryInfo();
}

// ------------------------------------------------------------------------------------------------
/** Set the id for this drawable */
// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ModelConditionFlags Drawable::getDrawConditions() const
{
	ModelConditionFlags now = m_conditionState;
	if (m_ra3TimedModelCondition != MODELCONDITION_INVALID && m_ra3TimedModelConditionUntil != 0 &&
	    TheGameLogic && TheGameLogic->getFrame() < m_ra3TimedModelConditionUntil)
		now.set(m_ra3TimedModelCondition);
	const Object *obj = getObject();
	const Bool moving = now.test(MODELCONDITION_MOVING);
	if (const PhysicsBehavior *phys = obj ? obj->getPhysics() : nullptr)
	{
		const Real speed = phys->getForwardSpeed2D();
		if (moving && speed < -0.01f)
			now.set(MODELCONDITION_BACKING_UP);
		// at speed: three quarters of the locomotor's top speed or more (both the turn and its fast version are set: the
		// state with the most conditions is the one)
		Real top = 0;
		if (const AIUpdateInterface *ai = obj->getAI())
			if (const Locomotor *loco = ai->getCurLocomotor())
				top = loco->getMaxSpeedForCondition(BODY_PRISTINE);
		const Bool fast = top > 0 && fabs(speed) >= 0.75f * top;
		if (moving && phys->getTurning() != TURN_NONE)
		{
			const Bool left = phys->getTurning() == TURN_POSITIVE;	// (the angle grows anticlockwise)
			now.set(left ? MODELCONDITION_TURN_LEFT : MODELCONDITION_TURN_RIGHT);
			if (fast)
				now.set(left ? MODELCONDITION_TURN_LEFT_HIGH_SPEED : MODELCONDITION_TURN_RIGHT_HIGH_SPEED);
		}
		const Coord3D *a = phys->getAcceleration();
		const Coord3D *dir = obj->getUnitDirectionVector2D();
		const Real along = a->x * dir->x + a->y * dir->y;
		if (moving && along > 0.001f)
			now.set(MODELCONDITION_ACCELERATE);
		else if (moving && along < -0.001f)
			now.set(MODELCONDITION_DECELERATE);
	}
	if (isSelected())
		now.set(MODELCONDITION_SELECTED);
	// OpenCNC (Red Alert 3, R10.10): an airfield's hangar doors (PARKINGPLACE_<n>_DOOR_*): opening and closing as its doors
	// do (DOOR_<n>_*: an aircraft coming out), open while the place has an aircraft, else closed (the original: one
	// aircraft, three hangars shut)
	if (obj && TheGlobalData->m_ra3Only && !ParkingPlaceBehavior::ra3ParkingDoorsFilterOn())
		for (BehaviorModule **b = obj->getBehaviorModules(); b && *b; ++b)
			if (const ParkingPlaceBehaviorInterface *pp = (*b)->getParkingPlaceBehaviorInterface())
			{
				static const ModelConditionFlagType DOOR_OPENING[4] = {MODELCONDITION_DOOR_1_OPENING, MODELCONDITION_DOOR_2_OPENING,
				                                                       MODELCONDITION_DOOR_3_OPENING, MODELCONDITION_DOOR_4_OPENING};
				static const ModelConditionFlagType DOOR_CLOSING[4] = {MODELCONDITION_DOOR_1_CLOSING, MODELCONDITION_DOOR_2_CLOSING,
				                                                       MODELCONDITION_DOOR_3_CLOSING, MODELCONDITION_DOOR_4_CLOSING};
				static const ModelConditionFlagType DOOR_OPEN[4] = {MODELCONDITION_DOOR_1_WAITING_OPEN, MODELCONDITION_DOOR_2_WAITING_OPEN,
				                                                    MODELCONDITION_DOOR_3_WAITING_OPEN, MODELCONDITION_DOOR_4_WAITING_OPEN};
				for (Int i = 0; i < pp->getSpaceCount() && i < 4; ++i)
				{
					Int st;	// 0 opening, 1 open, 2 closing, 3 closed: PARKINGPLACE_1_DOOR_OPENING + 4 * st + i
					if (now.test(DOOR_OPENING[i]))
						st = 0;
					else if (now.test(DOOR_CLOSING[i]))
						st = 2;
					else if (now.test(DOOR_OPEN[i]) || pp->getSpaceOccupant(i) != INVALID_ID)
						st = 1;
					else
						st = 3;
					now.set((ModelConditionFlagType)(MODELCONDITION_PARKINGPLACE_1_DOOR_OPENING + 4 * st + i));
				}
				break;
			}
	if (now.test(MODELCONDITION_ATTACKING))
		now.set(MODELCONDITION_ENGAGED);
	// OpenCNC (Red Alert 3, 2026-10-29): AFFECTED_BY_EMP while an EMP disables it (Red Alert 3 sets it with the disabling,
	// 0x7AE860; here for the model states only): the infantry a dog's bark or a bear's roar stuns cower with sparks
	// (Allied_DogStun01), the buildings' lights go out. GGC_RA3_EMP_CONDITION_OLD=1: never, as before
	static const Bool empConditionOld = getenv("GGC_RA3_EMP_CONDITION_OLD") && getenv("GGC_RA3_EMP_CONDITION_OLD")[0] == '1';
	if (obj && TheGlobalData->m_ra3Only && !empConditionOld && obj->isDisabledByType(DISABLED_EMP))
		now.set(MODELCONDITION_AFFECTED_BY_EMP);
	// OpenCNC (Red Alert 3, V4 step 3): MONEY_STORED_AMOUNT_1..4, how much ore an ore mine has left or a miner carries, a
	// quarter each (none: empty). The mine's states drain its pile a quarter at a time (AMOUNT_4 its first frame: full,
	// the original's test3 f736; AMOUNT_3 to AMOUNT_1: NBOreNode1_VAL4..VAL2 to their ends; none: VAL1, empty); a miner
	// shows its load in any of them (Ore_Gold_AHIDL)
	if (obj && TheGlobalData->m_ra3Only && (Sage::currentGame() == Sage::Game::RedAlert3 || Sage::currentGame() == Sage::Game::Uprising))
	{
		Real full = -1;
		static const NameKeyType warehouseKey = NAMEKEY("SupplyWarehouseDockUpdate");
		if (const SupplyWarehouseDockUpdate *w = static_cast<const SupplyWarehouseDockUpdate *>(obj->findUpdateModule(warehouseKey)))
		{
			if (w->getStartingBoxes() > 0)
				full = (Real)w->getBoxesStored() / (Real)w->getStartingBoxes();
		}
		else if (const AIUpdateInterface *ai = obj->getAI())
			if (const SupplyTruckAIInterface *truck = ai->getSupplyTruckAIInterface())
			{
				// OpenCNC (Playtest-6 #1, 0x71C8D0 -> 0x5292B0, E1) a miner's load as the original shows it: CARRYING with any,
				// MONEY_STORED_AMOUNT_1..4 all set at once (> 0, >= 1/4, >= 1/2, >= 3/4 of its DeliveryCapacity), from what
				// its load is worth frame by frame (the mine's loading, the refinery's unloading; the Japanese miner has
				// AMOUNT_1 only); GGC_RA3_MINER_DOCK_ORE_DRAW_OLD=1: one of them by the boxes, as before
				if (ra3MinerDockOreDrawOn() && truck->ra3DeliveryCapacity() > 0)
				{
					const Real load = (Real)truck->ra3Cargo() / (Real)truck->ra3DeliveryCapacity();
					if (load > 0)
					{
						now.set(MODELCONDITION_CARRYING);
						now.set(MODELCONDITION_MONEY_STORED_AMOUNT_1);
						if (load >= 0.25f)
							now.set(MODELCONDITION_MONEY_STORED_AMOUNT_2);
						if (load >= 0.5f)
							now.set(MODELCONDITION_MONEY_STORED_AMOUNT_3);
						if (load >= 0.75f)
							now.set(MODELCONDITION_MONEY_STORED_AMOUNT_4);
					}
				}
				else if (truck->getMaxBoxes() > 0)
					full = (Real)truck->getNumberBoxes() / (Real)truck->getMaxBoxes();
			}
		if (full > 0)
			now.set(full > 0.75f ? MODELCONDITION_MONEY_STORED_AMOUNT_4 : full > 0.5f ? MODELCONDITION_MONEY_STORED_AMOUNT_3 :
			        full > 0.25f ? MODELCONDITION_MONEY_STORED_AMOUNT_2 : MODELCONDITION_MONEY_STORED_AMOUNT_1);
	}
	// OpenCNC (multi-game 1.3.10b): Command & Conquer 3's and Kane's Wrath's FLYING: in the air (an airborne target: the
	// Shadows on their gliders, the Orcas); LOCOMOTOR_NORMAL_UPGRADED: with its upgraded locomotor set (the Shadows'
	// gliders open)
	if (obj && TheGlobalData->m_ra3Only && Sage::structuredGame(Sage::currentGame()))
	{
		if (obj->isAirborneTarget())
			now.set(MODELCONDITION_FLYING);
		if (const AIUpdateInterface *ai = obj->getAI())
		{
			if (ai->getCurLocomotorSetType() == LOCOMOTORSET_NORMAL_UPGRADED)
				now.set(MODELCONDITION_LOCOMOTOR_NORMAL_UPGRADED);
		}
	}
	if (obj && TheGlobalData->m_ra3Only && Sage::isRedAlert3Family())
	{
		if (const AIUpdateInterface *ai = obj->getAI())
		{
			// OpenCNC (Soviet Playtest-20 S15: retail bit 394 LOCOMOTOR_TAXIING, 0x00BE0F20)
			// Suppresses MiG (SovietFighterAircraft) airborne hover/sway idle animation while parked/taxiing on airfield!
			const char *migParkedOld = GGC_LOGIC_ENV("GGC_RA3_MIG_PARKED_ANIM_OLD");
			if (!(migParkedOld != nullptr && migParkedOld[0] == '1') && ai->getCurLocomotorSetType() == LOCOMOTORSET_TAXIING)
				now.set(MODELCONDITION_LOCOMOTOR_TAXIING);
		}
	}
	if (const AIUpdateInterface *ai = obj ? obj->getAI() : nullptr)
		if (const Object *victim = ai->getCurrentVictim())
			if (victim->isAirborneTarget())
				now.set(MODELCONDITION_AIM_HIGH);
	static const ModelConditionFlagType FIRING[3] = {MODELCONDITION_FIRING_A, MODELCONDITION_FIRING_B, MODELCONDITION_FIRING_C};
	static const ModelConditionFlagType PREATTACK[3] = {MODELCONDITION_PREATTACK_A, MODELCONDITION_PREATTACK_B, MODELCONDITION_PREATTACK_C};
	static const ModelConditionFlagType BETWEEN[3] = {MODELCONDITION_BETWEEN_FIRING_SHOTS_A, MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
	                                             MODELCONDITION_BETWEEN_FIRING_SHOTS_C};
	static const ModelConditionFlagType RELOADING[3] = {MODELCONDITION_RELOADING_A, MODELCONDITION_RELOADING_B, MODELCONDITION_RELOADING_C};
	static const ModelConditionFlagType OR_PREATTACK[3] = {MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B,
	                                                  MODELCONDITION_FIRING_OR_PREATTACK_C};
	static const ModelConditionFlagType OR_RELOADING[3] = {MODELCONDITION_FIRING_OR_RELOADING_A, MODELCONDITION_FIRING_OR_RELOADING_B,
	                                                  MODELCONDITION_FIRING_OR_RELOADING_C};
	for (Int k = 0; k < 3; ++k)
	{
		if (now.test(FIRING[k]) || now.test(PREATTACK[k]))
			now.set(OR_PREATTACK[k]);
		if (now.test(FIRING[k]) || now.test(BETWEEN[k]) || now.test(RELOADING[k]))
			now.set(OR_RELOADING[k]);
	}
	return now;
}

//-------------------------------------------------------------------------------------------------
void Drawable::setID( DrawableID id )
{

	// if id hasn't changed do nothing
	if( m_id == id )
		return;

	// remove this objects previous id from the lookup table
	if( m_id != INVALID_DRAWABLE_ID )
		TheGameClient->removeDrawableFromLookupTable( this );

	// assign new id
	m_id = id;

	// add new id to lookup table
	if( m_id != INVALID_DRAWABLE_ID )
	{
		TheGameClient->addDrawableToLookupTable( this );
		if (m_ambientSound)
			m_ambientSound->setDrawableID(m_id);
	}

}

// ------------------------------------------------------------------------------------------------
/** Return drawable ID, this ID is only good on the client */
// ------------------------------------------------------------------------------------------------
DrawableID Drawable::getID() const
{

	// we should never be getting the ID of a drawable who doesn't yet have and ID assigned to it
	DEBUG_ASSERTCRASH( m_id != 0, ("Drawable::getID - Using ID before it was assigned!!!!") );

	return m_id;

}

//-------------------------------------------------------------------------------------------------
void Drawable::friend_bindToObject( Object *obj ) ///< bind this drawable to an object ID
{
	m_object = obj;
	if (getObject())
	{
		if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			setIndicatorColor(getObject()->getNightIndicatorColor());
		else
			setIndicatorColor(getObject()->getIndicatorColor());

		if (getObject()->isKindOf(KINDOF_FS_FAKE))
		{
			Relationship rel = rts::getObservedOrLocalPlayer()->getRelationship(getObject()->getTeam());
			if (rel == ALLIES || rel == NEUTRAL)
				setTerrainDecal(TERRAIN_DECAL_SHADOW_TEXTURE);
			else
				setTerrainDecal(TERRAIN_DECAL_NONE);
		}
	}

	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->onDrawableBoundToObject();
	}

	PhysicsXformInfo physicsXform;
	if (calcPhysicsXform(physicsXform))
	{
		DEBUG_ASSERTCRASH(m_physicsXform == nullptr, ("m_physicsXform is not null"));
		m_physicsXform = new PhysicsXformInfo;
		*m_physicsXform = physicsXform;
	}
}
//-------------------------------------------------------------------------------------------------
	// when our Object changes teams, it calls us to let us know, so
	// we can update our model, etc., if necessary. NOTE, we don't guarantee
	// that the new team is different from the old team, nor do we guarantee
	// that the team is nonnull.
void Drawable::changedTeam()
{
	Object *object = getObject();
	if( object )
	{
		if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			setIndicatorColor( object->getNightIndicatorColor() );
		else
			setIndicatorColor( object->getIndicatorColor() );

		if (object->isKindOf(KINDOF_FS_FAKE))
		{
			Relationship rel = rts::getObservedOrLocalPlayer()->getRelationship(object->getTeam());
			if (rel == ALLIES || rel == NEUTRAL)
				setTerrainDecal(TERRAIN_DECAL_SHADOW_TEXTURE);
			else
				setTerrainDecal(TERRAIN_DECAL_NONE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::setPosition(const Coord3D *pos)
{
	// extend
	Thing::setPosition(pos);

}

//-------------------------------------------------------------------------------------------------
void Drawable::reactToTransformChange(const Matrix3D* oldMtx, const Coord3D* oldPos, Real oldAngle)
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->reactToTransformChange(oldMtx, oldPos, oldAngle);
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::reactToGeometryChange()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->reactToGeometryChange();
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::applyRA3Bounce(Real bounceAmount, Real bounceAngle)
{
	if (bounceAmount != 0.0f)
	{
		if (getObject())
			bounceAngle -= getObject()->getOrientation();
		bounceAngle += PI;
		if (m_locoInfo)
		{
			m_locoInfo->m_accelerationPitchRate += bounceAmount * Cos(bounceAngle);
			m_locoInfo->m_accelerationRollRate += bounceAmount * Sin(bounceAngle);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const FXList* fxl, Real weaponSpeed, Real recoilAmount, Real recoilAngle, const Coord3D* victimPos, Real damageRadius)
{
	if (wslot >= 0 && wslot < WEAPONSLOT_COUNT)
		m_lastFiredBarrel[wslot] = specificBarrelToUse >= 0 ? specificBarrelToUse : 0;
	if (recoilAmount != 0.0f)
	{
		// adjust recoil from absolute to relative.
		if (getObject())
			recoilAngle -= getObject()->getOrientation();
		// flip direction 180 degrees.
		recoilAngle += PI;
		if (m_locoInfo)
		{
			m_locoInfo->m_accelerationPitchRate += recoilAmount * Cos(recoilAngle);
			m_locoInfo->m_accelerationRollRate += recoilAmount * Sin(recoilAngle);
		}
	}

	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di && di->handleWeaponFireFX(wslot, specificBarrelToUse, fxl, weaponSpeed, victimPos, damageRadius))
			return true;
	}
	// OpenCNC: Red Alert 3 models
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		WeaponBoneDrawInterface* wi = (*dm)->getWeaponBoneDrawInterface();
		if (wi && wi->handleWeaponFireFX(wslot, specificBarrelToUse, fxl, weaponSpeed, victimPos, damageRadius))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
Int Drawable::getBarrelCount(WeaponSlotType wslot) const
{
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		Int count = di ? di->getBarrelCount(wslot) : 0;
		if (count != 0)
			return count;
	}
	// OpenCNC: Red Alert 3 models
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const WeaponBoneDrawInterface* wi = (*dm)->getWeaponBoneDrawInterface();
		Int count = wi ? wi->getBarrelCount(wslot) : 0;
		if (count != 0)
			return count;
	}
	return 0;
}

//-------------------------------------------------------------------------------------------------
/** Set the Drawable's instance transform */
//-------------------------------------------------------------------------------------------------
void Drawable::setInstanceMatrix( const Matrix3D *instance )
{
	if (instance)
	{
		m_instance = *instance;
		m_instanceIsIdentity = false;
	}
	else
	{
		m_instance.Make_Identity();
		m_instanceIsIdentity = true;
	}
}


//-------------------------------------------------------------------------------------------------
/**
 * Return the Drawable's world transform.
 * If this Drawable is attached to an Object, return the Object's transform instead.
 */
//-------------------------------------------------------------------------------------------------
const Matrix3D *Drawable::getTransformMatrix() const
{
	const Object *obj = getObject();

	if (obj)
		return obj->getTransformMatrix();
	else
		return Thing::getTransformMatrix();
}

//-------------------------------------------------------------------------------------------------
/**
 * Set and clear the drawable's caption text
 */
//-------------------------------------------------------------------------------------------------
void Drawable::setCaptionText( const UnicodeString& captionText )
{
	if (captionText.isEmpty())
	{
		clearCaptionText();
		return;
	}

	UnicodeString sanitizedString = captionText;
	TheLanguageFilter->filterLine(sanitizedString);

	if( m_captionDisplayString == nullptr )
	{
		m_captionDisplayString = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheFontLibrary->getFont(
			TheInGameUI->getDrawableCaptionFontName(),
			TheGlobalLanguageData->adjustFontSize(TheInGameUI->getDrawableCaptionPointSize()),
			TheInGameUI->isDrawableCaptionBold() );
		m_captionDisplayString->setFont( font );
		m_captionDisplayString->setText( sanitizedString );
	}
	else
	{
		// set the string if the value has changed
		if( m_captionDisplayString->getText().compare(sanitizedString) != 0 )
		{
			m_captionDisplayString->setText( sanitizedString );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::clearCaptionText()
{
	if (m_captionDisplayString)
		TheDisplayStringManager->freeDisplayString(m_captionDisplayString);
	m_captionDisplayString = nullptr;
}

//-------------------------------------------------------------------------------------------------
UnicodeString Drawable::getCaptionText()
{
	if (m_captionDisplayString)
		return m_captionDisplayString->getText();

	return UnicodeString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
/** Attach and start playing an ambient sound to this drawable */
//-------------------------------------------------------------------------------------------------
void	Drawable::setTimeOfDay(TimeOfDay tod)
{
	BodyDamageType dt = BODY_PRISTINE;
	if (getObject() && getObject()->getBodyModule())
		dt = getObject()->getBodyModule()->getDamageState();

	startAmbientSound(dt, tod);

	ModelConditionFlags c = m_conditionState;
	c.set(MODELCONDITION_NIGHT, (tod == TIME_OF_DAY_NIGHT) ? 1 : 0);
	replaceModelConditionFlags(c);
}


/**
 * If you wish to change some parameters of the default ambient sound, but keep the rest,
 * this function will give you the default ambient sound's info
 */
const AudioEventInfo * Drawable::getBaseSoundAmbientInfo() const
{
  const AudioEventRTS * baseAmbient = getTemplate()->getSoundAmbient();
  if ( baseAmbient )
    return baseAmbient->getAudioEventInfo();

  return nullptr;
}

/**
 * Produce a unique-across-entire-level name for this audio event
 */
void Drawable::mangleCustomAudioName( DynamicAudioEventInfo * audioToMangle ) const
{
  AsciiString customizedName;
  customizedName.format( " CUSTOM %d ", (Int)getID() ); // Note space at beginning prevents collision with any names from INI file
  customizedName.concat( audioToMangle->m_audioName );
  audioToMangle->overrideAudioName( customizedName );
}

/**
 * Force the Drawable to not ever get an ambient sound attached to it (except possibly for RUBBLE)
 */
void Drawable::setCustomSoundAmbientOff()
{
  clearCustomSoundAmbient( false );

  m_customSoundAmbientInfo = getNoSoundMarker();
}

/**
 * Force the Drawable to use the sound described by customAmbientInfo as its ambient sound.
 * The Drawable expects TheAudio to own the actual info pointer
 */
void Drawable::setCustomSoundAmbientInfo( DynamicAudioEventInfo * customAmbientInfo )
{
  clearCustomSoundAmbient( false );

  // This is mostly to make sure no one delete's the no sound marker, causing it to be
  // recycled as a new no sound marker
  DEBUG_ASSERTCRASH( customAmbientInfo != getNoSoundMarker(), ("No sound marker passed as custom ambient") );

  // Set name to something different so we don't get confused

  m_customSoundAmbientInfo = customAmbientInfo;

  startAmbientSound(); // Note: checks for enabled flag
}

/**
 * Return to using default ambient sound
 */
void Drawable::clearCustomSoundAmbient( bool restartSound )
{
  if ( m_ambientSound )
  {
    // Make sure sound doesn't keep a reference to the deleted pointer
    m_ambientSound->setAudioEventInfo( nullptr );
  }

  // Stop using old info
  stopAmbientSound();

  m_customSoundAmbientInfo = nullptr;

  if ( restartSound )
  {
    startAmbientSound(); // Note: checks for enabled flag
  }
}


//-------------------------------------------------------------------------------------------------
/** Attach and start playing an ambient sound to this drawable */
//-------------------------------------------------------------------------------------------------
void Drawable::startAmbientSound(BodyDamageType dt, TimeOfDay tod, Bool onlyIfPermanent)
{
	stopAmbientSound();

  Bool trySound = FALSE;

  // Look for customized sound info
  if ( dt != BODY_RUBBLE && m_customSoundAmbientInfo != nullptr )
  {
    if ( m_customSoundAmbientInfo != getNoSoundMarker() )
    {
      if (m_ambientSound == nullptr)
        m_ambientSound.Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS));

      // Make sure m_event will accept the custom info
      m_ambientSound->setEventName( m_customSoundAmbientInfo->m_audioName );
      m_ambientSound->setAudioEventInfo( m_customSoundAmbientInfo );
      trySound = TRUE;
    }
  }
  else
  {
    // Didn't get customized sound
    //Get the specific ambient sound for the damage type.
	  const AudioEventRTS& audio = getAmbientSoundByDamage(dt);
	  if( audio.getEventName().isNotEmpty() )
	  {
		  if (m_ambientSound == nullptr)
			  m_ambientSound.Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS));

		  *m_ambientSound = audio;
		  trySound = TRUE;
	  }
	  else if( dt != BODY_PRISTINE && dt != BODY_RUBBLE )
	  {
		  //If the ambient sound was absent in the case of non-pristine damage types,
		  //try getting the pristine one. Most of our cases actually specify just the
		  //pristine sound and want to use it for all states (except dead/rubble).
		  const AudioEventRTS& pristineAudio = getAmbientSoundByDamage( BODY_PRISTINE );
		  if( pristineAudio.getEventName().isNotEmpty() )
		  {
			  if (m_ambientSound == nullptr)
				  m_ambientSound.Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS));
			  *m_ambientSound = pristineAudio;
			  trySound = TRUE;
		  }
	  }
  }


	if( trySound && m_ambientSound )
	{
		const AudioEventInfo *info = m_ambientSound->getAudioEventInfo();
		if( info )
		{
      if ( !onlyIfPermanent || info->isPermanentSound() )
      {
			  if( BitIsSet( info->m_type, ST_GLOBAL) || info->m_priority == AP_CRITICAL )
			  {
				  //Play it anyways.
				  m_ambientSound->setDrawableID(getID());
				  m_ambientSound->setTimeOfDay(tod);
				  m_ambientSound->setPlayingHandle(TheAudio->addAudioEvent( m_ambientSound.Peek() ));
			  }
			  else
			  {
				  //Check if it's close enough to try playing (optimization)
				  Coord3D vector = *getPosition();
				  vector.sub( *TheAudio->getListenerPosition() );
				  Real distSqr = vector.lengthSqr();
				  if( distSqr < sqr( info->m_maxDistance ) )
				  {
					  m_ambientSound->setDrawableID(getID());
					  m_ambientSound->setTimeOfDay(tod);
					  m_ambientSound->setPlayingHandle(TheAudio->addAudioEvent( m_ambientSound.Peek() ));
				  }
			  }
      }
		}
		else
		{
			DEBUG_CRASH( ("Ambient sound %s missing! Skipping...", m_ambientSound->getEventName().str() ) );
			m_ambientSound.Clear();
		}
	}
}

//-------------------------------------------------------------------------------------------------
// Attach and start playing an ambient sound to this drawable. Calculates states automatically.
//-------------------------------------------------------------------------------------------------
void Drawable::startAmbientSound( Bool onlyIfPermanent )
{
  // Must go through enableAmbientSound() if sound is disabled
  if ( !m_ambientSoundEnabled || !m_ambientSoundEnabledFromScript )
    return;

  stopAmbientSound();
	BodyDamageType bodyCondition = BODY_PRISTINE;
	Object *obj = getObject();
	if( obj )
	{
		bodyCondition = obj->getBodyModule()->getDamageState();
	}
	startAmbientSound( bodyCondition, TheGlobalData->m_timeOfDay, onlyIfPermanent );
}

//-------------------------------------------------------------------------------------------------
/** Stop playing the drawables ambient sound if it has one */
//-------------------------------------------------------------------------------------------------
void	Drawable::stopAmbientSound()
{
	if (m_ambientSound)
  {
		TheAudio->removeAudioEvent(m_ambientSound->getPlayingHandle());
  }
}

//-------------------------------------------------------------------------------------------------
// Enable and disable ambient sound from the game logic
void Drawable::enableAmbientSound( Bool enable )
{
	if( m_ambientSoundEnabled == enable )
	{
		return;
	}

	m_ambientSoundEnabled = enable;
	if( enable )
	{
    if ( m_ambientSoundEnabledFromScript )
    {
      startAmbientSound();
    }
	}
	else
	{
		stopAmbientSound();
	}
}

//-------------------------------------------------------------------------------------------------
// Enable and disable sound because the map designer wants us too
void Drawable::enableAmbientSoundFromScript( Bool enable )
{
  // Note: deliberately skipping if( m_ambientSoundEnabledFromScript == enable ) check here
  // Allow ENABLE_OBJECT_SOUND to trigger one-shot attached sound multiple times

  m_ambientSoundEnabledFromScript = enable;
  if( enable )
  {
    if ( m_ambientSoundEnabled )
    {
      startAmbientSound();
    }
  }
  else
  {
    stopAmbientSound();
  }
}


//-------------------------------------------------------------------------------------------------
/** add self to the linked list */
//-------------------------------------------------------------------------------------------------
void Drawable::prependToList(Drawable **pListHead)
{
	// add the object to the global list
	m_prevDrawable = nullptr;
	m_nextDrawable = *pListHead;
	if (*pListHead)
		(*pListHead)->m_prevDrawable = this;
	*pListHead = this;
}

//-------------------------------------------------------------------------------------------------
/** remove self from the linked list */
//-------------------------------------------------------------------------------------------------
void Drawable::removeFromList(Drawable **pListHead)
{
	if (m_nextDrawable)
		m_nextDrawable->m_prevDrawable = m_prevDrawable;

	if (m_prevDrawable)
		m_prevDrawable->m_nextDrawable = m_nextDrawable;
	else
		*pListHead = m_nextDrawable;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::updateHiddenStatus()
{
	Bool hidden = m_hidden || m_hiddenByStealth;
	if( hidden )
		TheInGameUI->deselectDrawable( this );

	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->setHidden(hidden != 0);
	}

}

//-------------------------------------------------------------------------------------------------
/** Hide or un-hide drawable */
//-------------------------------------------------------------------------------------------------
void Drawable::setDrawableHidden( Bool hidden )
{
	if (hidden != m_hidden)
	{
		m_hidden = hidden;
		updateHiddenStatus();
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::updateDrawableClipStatus( UnsignedInt shotsRemaining, UnsignedInt maxShots, WeaponSlotType slot )
{
	for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->updateProjectileClipStatus(shotsRemaining, maxShots, slot);
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::updateDrawableSupplyStatus( Int maxSupply, Int currentSupply )
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->updateDrawModuleSupplyStatus( maxSupply, currentSupply );
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::notifyDrawableDependencyCleared()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->notifyDrawModuleDependencyCleared();
	}
}

//-------------------------------------------------------------------------------------------------
/** Set as selectable or not. */
//-------------------------------------------------------------------------------------------------
void Drawable::setSelectable( Bool selectable )
{
	// unselect drawable if it is no longer selectable.
	if( !selectable )
		TheInGameUI->deselectDrawable( this );

	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->setSelectable(selectable);
	}
}

//-------------------------------------------------------------------------------------------------
/** Return whether or not this Drawable is selectable. */
//-------------------------------------------------------------------------------------------------
Bool Drawable::isSelectable() const
{
	return getObject() && getObject()->isSelectable();
}

//-------------------------------------------------------------------------------------------------
/** Return whether or not this Drawable is selectable as part of a group. */
//-------------------------------------------------------------------------------------------------
Bool Drawable::isMassSelectable() const
{
	return getObject() && getObject()->isMassSelectable();
}

//-------------------------------------------------------------------------------------------------
/** Preload all our assets that we can for all our possible states in this time of day */
//-------------------------------------------------------------------------------------------------
void Drawable::preloadAssets( TimeOfDay timeOfDay )
{

	/// walk all our modules and preload any assets we need to
	for( Int i = 0; i < NUM_DRAWABLE_MODULE_TYPES; ++i )
		for( Module** m = m_modules[i]; m && *m; ++m )
			(*m)->preloadAssets( timeOfDay );

}

//-------------------------------------------------------------------------------------------------
// Simply searches for the first occurrence of a specified client update module.
//-------------------------------------------------------------------------------------------------
ClientUpdateModule* Drawable::findClientUpdateModule( NameKeyType key )
{
	ClientUpdateModule **clientModules = getClientUpdateModules();
	if( clientModules )
	{
		while( *clientModules )
		{
			if( (*clientModules)->getModuleNameKey() == key )
			{
				return *clientModules;
			}
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void Drawable::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer the drawable modules
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void Drawable::xferDrawableModules( Xfer *xfer )
{

	// version
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	//
	// when using dirty condition flags ... we want to make sure that the modules are updated to
	// the current state of the drawable
	//
#ifdef DIRTY_CONDITION_FLAGS
	if( xfer->getXferMode() == XFER_SAVE )
		getDrawModules();  // will re-evaluate modules that are dirty and update them
#endif

	// xfer number of module types
	UnsignedShort moduleTypes = NUM_DRAWABLE_MODULE_TYPES;
	xfer->xferUnsignedShort( &moduleTypes );

	// xfer each set of modules for each type
	AsciiString moduleIdentifier;
	for( UnsignedShort curModuleType = 0; curModuleType < moduleTypes; ++curModuleType )
	{

		// how many modules are here for this type
		Module **m;
		UnsignedShort moduleCount = 0;
		for( m = m_modules[ curModuleType ]; m && *m; ++m )
			moduleCount++;
		xfer->xferUnsignedShort( &moduleCount );

		// xfer each module data
		if( xfer->getXferMode() == XFER_SAVE )
		{

			// save each module
			for( m = m_modules[ curModuleType ]; m && *m; ++m )
			{

				// write module identifier
				moduleIdentifier = TheNameKeyGenerator->keyToName( (*m)->getModuleTagNameKey() );
				DEBUG_ASSERTCRASH( moduleIdentifier != AsciiString::TheEmptyString,
													 ("Drawable::xferDrawableModules - module name key does not translate to a string!") );
				xfer->xferAsciiString( &moduleIdentifier );

				// begin data block
				xfer->beginBlock();

				// xfer data
				xfer->xferSnapshot( *m );

				// end data block
				xfer->endBlock();

			}

		}
		else
		{
			// read each module
			for( UnsignedShort j = 0; j < moduleCount; ++j )
			{

				// read module identifier
				xfer->xferAsciiString( &moduleIdentifier );
				NameKeyType moduleIdentifierKey = TheNameKeyGenerator->nameToKey(moduleIdentifier);

				// find module in the drawable module list
				Module* module = nullptr;
				for( Module **m = m_modules[curModuleType]; m && *m; ++m )
				{
					if (moduleIdentifierKey == (*m)->getModuleTagNameKey())
					{

						module = *m;
						break;  // exit for m

					}

				}

				// new block of data
				Int dataSize = xfer->beginBlock();

				//
				// if we didn't find the module, it's quite possible that we have removed
				// it from the object definition in a future patch, if that is so, we need to
				// skip the module data in the file
				//
				if( module == nullptr )
				{

					// for testing purposes, this module better be found
					DEBUG_CRASH(( "Drawable::xferDrawableModules - Module '%s' was indicated in file, but not found on Drawable %s %d",
												moduleIdentifier.str(), getTemplate()->getName().str(),getID() ));

					// skip this data in the file
					xfer->skip( dataSize );

				}
				else
				{

					// xfer the data into this module
					xfer->xferSnapshot( module );

				}

				// end of data block
				xfer->endBlock();

			}

		}

	}

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info;
	* 1: Initial version
	* 2: Moved condition state xfer before module xfer so we can restore anim frame
	*    during the module xfer (CBD)
	* 4: Added m_ambientSoundEnabled flag
	* 5: save full mtx, not pos+orient.
	* 6: Added m_ambientSoundEnabledFromScript flag (Added in Zero Hour)
	* 7: Save the customize ambient sound info (Added in Zero Hour)
	* 8: TheSuperHackers @bugfix Removed m_prevTintStatus because loading its value is unnecessary and undesirable
	* 9: TheSuperHackers @tweak m_timeElapsedFade is now serialized as Real instead of UnsignedInt
	*/
// ------------------------------------------------------------------------------------------------
void Drawable::xfer( Xfer *xfer )
{

	// version
#if RETAIL_COMPATIBLE_XFER_SAVE && RTS_GENERALS
	const XferVersion currentVersion = 5;
#elif RETAIL_COMPATIBLE_XFER_SAVE
	const XferVersion currentVersion = 7;
#else
	const XferVersion currentVersion = 9;
#endif
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	// OpenCNC (E243 12-13, V1 CREATE_FX) a loaded drawable has played its onCreate effects (not saved: the format as it is)
	if( xfer->getXferMode() == XFER_LOAD )
		m_ra3CreateFXState = 1;

	//Wow, because the constructor creates the ambient sound, the xfer can
	//change the ID the sound points to, therefore, we must remove it now
	//and restore it in loadPostProcess().
	if( xfer->getXferMode() == XFER_LOAD && m_ambientSound )
	{
		TheAudio->killAudioEventImmediately( m_ambientSound->getPlayingHandle() );
		m_ambientSound.Clear();
	}

	// drawable id
	DrawableID id = getID();
	xfer->xferDrawableID( &id );
	setID( id );

	// condition state, note that when we're loading we need to force a replace of these flags
	if( version >= 2 )
	{

		m_conditionState.xfer( xfer );
		if( xfer->getXferMode() == XFER_LOAD	)
			replaceModelConditionFlags( m_conditionState, TRUE );

	}

	if( version >= 3 )
	{
		if (version >= 5)
		{
			Matrix3D mtx = *getTransformMatrix();
			xfer->xferMatrix3D(&mtx);
			setTransformMatrix(&mtx);
		}
		else
		{
			// position
			Coord3D pos = *getPosition();
			xfer->xferCoord3D( &pos );
			setPosition( &pos );

			// orientation
			Real orientation = getOrientation();
			xfer->xferReal( &orientation );
			setOrientation( orientation );
		}
	}

	// selection flash envelope
	Bool selFlash = (m_selectionFlashEnvelope != nullptr);
	xfer->xferBool( &selFlash );
	if( selFlash )
	{

		// allocate selection flash envelope if we need to
		if( m_selectionFlashEnvelope == nullptr )
			m_selectionFlashEnvelope = newInstance( TintEnvelope );

		// xfer
		xfer->xferSnapshot( m_selectionFlashEnvelope );

	}

	// color tint envelope
	Bool colFlash = (m_colorTintEnvelope != nullptr);
	xfer->xferBool( &colFlash );
	if( colFlash )
	{

		// allocate envelope if we need to
		if( m_colorTintEnvelope == nullptr )
			m_colorTintEnvelope = newInstance( TintEnvelope );

		// xfer
		xfer->xferSnapshot( m_colorTintEnvelope );

	}

	// terrain decal type
	TerrainDecalType decal = getTerrainDecalType();
	xfer->xferUser( &decal, sizeof( TerrainDecalType ) );
	if( xfer->getXferMode() == XFER_LOAD )
		setTerrainDecal( decal );

	// explicit opacity
	xfer->xferReal( &m_explicitOpacity );

	// stealth opacity
	xfer->xferReal( &m_stealthOpacity );

	// effective stealth opacity
	xfer->xferReal( &m_effectiveStealthOpacity );

	// decalOpacityFadeTarget
	xfer->xferReal( &m_decalOpacityFadeTarget );

	// decalOpacityFadeRate
	xfer->xferReal( &m_decalOpacityFadeRate );

	// decalOpacityFadeRate
	xfer->xferReal( &m_decalOpacity );

	// object (if present)
	ObjectID objectID = m_object ? m_object->getID() : INVALID_ID;
	xfer->xferObjectID( &objectID );
	// sanity
	if( xfer->getXferMode() == XFER_LOAD )
	{

		if( m_object )
		{

			if( objectID != m_object->getID() )
			{

				DEBUG_CRASH(( "Drawable::xfer - Drawable '%s' is attached to wrong object '%s'",
											getTemplate()->getName().str(), m_object->getTemplate()->getName().str() ));
				throw SC_INVALID_DATA;

			}


		}
		else
		{

			if( objectID != INVALID_ID )
			{
#ifdef DEBUG_CRASHING
				Object *obj = TheGameLogic->findObjectByID( objectID );

				DEBUG_CRASH(( "Drawable::xfer - Drawable '%s' is not attached to an object but should be attached to object '%s' with id '%d'",
											getTemplate()->getName().str(),
											obj ? obj->getTemplate()->getName().str() : "Unknown",
											objectID ));
#endif
				throw SC_INVALID_DATA;

			}

		}

	}


	// particle
	// we don't need to worry about this, the particle itself will set it upon loading

	// selected
	// we won't worry about selection, we'll let TheInGameUI take care of it all

	// status
	xfer->xferUnsignedInt( &m_status );

	// tint status
	xfer->xferUnsignedInt( &m_tintStatus );

	if (version <= 7)
	{
		// prev tint status
		xfer->xferUnsignedInt( &m_prevTintStatus );

		// TheSuperHackers @bugfix Caball009 21/12/2025 Trigger tinting after loading a save game.
		if (xfer->getXferMode() == XFER_LOAD)
			m_prevTintStatus = 0;
	}

	// fading mode
	xfer->xferUser( &m_fadeMode, sizeof( FadingMode ) );

	// time elapsed fade
	if (version >= 9)
	{
		xfer->xferReal( &m_timeElapsedFade );
	}
	else
	{
		UnsignedInt timeElapsedFadeFrames = static_cast<UnsignedInt>(m_timeElapsedFade);
		xfer->xferUnsignedInt( &timeElapsedFadeFrames );
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_timeElapsedFade = static_cast<Real>(timeElapsedFadeFrames);
		}
	}

	// time to fade
	xfer->xferUnsignedInt( &m_timeToFade );

	Bool hasLocoInfo = (m_locoInfo != nullptr);
	xfer->xferBool( &hasLocoInfo );
	if (hasLocoInfo)
	{
		if( xfer->getXferMode() == XFER_LOAD && m_locoInfo == nullptr	)
			m_locoInfo = newInstance(DrawableLocoInfo);

		// pitch
		xfer->xferReal( &m_locoInfo->m_pitch );

		// pitch rate
		xfer->xferReal( &m_locoInfo->m_pitchRate );

		// roll
		xfer->xferReal( &m_locoInfo->m_roll );

		// roll rate
		xfer->xferReal( &m_locoInfo->m_rollRate );

		// yaw
		xfer->xferReal( &m_locoInfo->m_yaw );

		// acceleration pitch
		xfer->xferReal( &m_locoInfo->m_accelerationPitch );

		// acceleration pitch rate
		xfer->xferReal( &m_locoInfo->m_accelerationPitchRate );

		// acceleration roll
		xfer->xferReal( &m_locoInfo->m_accelerationRoll );

		// acceleration roll rate
		xfer->xferReal( &m_locoInfo->m_accelerationRollRate );

		// overlap z vel
		xfer->xferReal( &m_locoInfo->m_overlapZVel );

		// overlap z
		xfer->xferReal( &m_locoInfo->m_overlapZ );

		// wobble
		xfer->xferReal( &m_locoInfo->m_wobble );

		// wheel info
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset );
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_frontRightHeightOffset );
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset );
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_rearRightHeightOffset );
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_wheelAngle );
		xfer->xferInt( &m_locoInfo->m_wheelInfo.m_framesAirborneCounter );
		xfer->xferInt( &m_locoInfo->m_wheelInfo.m_framesAirborne );
	}

	// modules
	xferDrawableModules( xfer );

	// stealth look
	xfer->xferUser( &m_stealthLook, sizeof( StealthLookType ) );


	// flash count
	xfer->xferInt( &m_flashCount );

	// flash color
	xfer->xferColor( &m_flashColor );

	// hidden
	xfer->xferBool( &m_hidden );

	// hidden by stealth
	xfer->xferBool( &m_hiddenByStealth );

	// heat vision opacity
	xfer->xferReal( &m_secondMaterialPassOpacity );

	// instance is identity
	xfer->xferBool( &m_instanceIsIdentity );

	// instance matrix
	xfer->xferUser( &m_instance, sizeof( Matrix3D ) );

	// instance scale
	xfer->xferReal( &m_instanceScale );

	// drawable Info - mostly hold FOW related data.
	xfer->xferObjectID(&m_drawableInfo.m_shroudStatusObjectID);

	// we do not need to save m_drawableInfo
	// m_drawableInfo <--- do nothing with this

	// condition state used to be here so we must keep it here for compatibility
	if( version < 2 )
	{

		// sanity, we don't write old versions we can only read them
		DEBUG_ASSERTCRASH( xfer->getXferMode() == XFER_LOAD,
											 ("Drawable::xfer - Writing an old format!!!") );

		// condition state, note that when we're loading we need to force a replace of these flags
		m_conditionState.xfer( xfer );
		if( xfer->getXferMode() == XFER_LOAD	)
			replaceModelConditionFlags( m_conditionState, TRUE );

	}

	// expiration date
	xfer->xferUnsignedInt( &m_expirationDate );

	// icon count
	UnsignedByte iconCount = 0;
	if (hasIconInfo())
	{
		for( UnsignedByte i = 0; i < MAX_ICONS; ++i )
			if( getIconInfo()->m_icon[ i ] )
				iconCount++;
	}
	xfer->xferUnsignedByte( &iconCount );

	// icon data
	AsciiString iconIndexName;
	AsciiString iconTemplateName;
	UnsignedInt iconKeepFrame;
	if( xfer->getXferMode() == XFER_SAVE )
	{

		for( UnsignedByte i = 0; i < MAX_ICONS; ++i )
		{

			// skip empty icon slots
			if( !hasIconInfo() || getIconInfo()->m_icon[ i ] == nullptr )
				continue;

			// icon index name
			iconIndexName.set( drawableIconIndexToName( (DrawableIconType)i ) );
			xfer->xferAsciiString( &iconIndexName );

			// keep till frame
			iconKeepFrame = getIconInfo()->m_keepTillFrame[ i ];
			xfer->xferUnsignedInt( &iconKeepFrame );

			// icon template name
			iconTemplateName = getIconInfo()->m_icon[ i ]->getAnimTemplate()->getName();
			xfer->xferAsciiString( &iconTemplateName );

			// icon data
			xfer->xferSnapshot( getIconInfo()->m_icon[ i ] );

		}

	}
	else
	{
		Int i;

		// destroy any icons that might be present right now in favor of what we'll load from the file
		if (hasIconInfo())
			getIconInfo()->clear();

		// read each data segment from the file
		DrawableIconType iconIndex;
		Anim2DTemplate *animTemplate;
		for( i = 0; i < iconCount; ++i )
		{

			// icon index name
			xfer->xferAsciiString( &iconIndexName );
			iconIndex = drawableIconNameToIndex( iconIndexName.str() );

			// keep till frame
			xfer->xferUnsignedInt( &iconKeepFrame );
			getIconInfo()->m_keepTillFrame[ iconIndex ] = iconKeepFrame;

			// icon template name
			xfer->xferAsciiString( &iconTemplateName );
			animTemplate = TheAnim2DCollection->findTemplate( iconTemplateName );
			if( animTemplate == nullptr )
			{

				DEBUG_CRASH(( "Drawable::xfer - Unknown icon template '%s'", iconTemplateName.str() ));
				throw SC_INVALID_DATA;

			}

			// create icon
			getIconInfo()->m_icon[ iconIndex ] = newInstance(Anim2D)( animTemplate, TheAnim2DCollection );

			// icon data
			xfer->xferSnapshot( getIconInfo()->m_icon[ iconIndex ] );

		}

	}

	if( xfer->getXferMode() == XFER_LOAD )
	{
		// On load, we want to set it to none, because stealthlook updates
		// when it changes.  So in the next stealth update, it will be set to
		// it's correct value, and the drawable updated (hide shadows and such).  jba.
		m_stealthLook = STEALTHLOOK_NONE;
		// Also, need to update the hidden status for all sub-modules.
		if (m_hidden || m_hiddenByStealth) {
			updateHiddenStatus();
		}
	}


	//
	// when saving we should never have dirty modules, but when loading we will force the modules
	// to be dirty just to be sure that they get re-evaluated after the load
	//
#ifdef DIRTY_CONDITION_FLAGS
	if( xfer->getXferMode() == XFER_SAVE )
		DEBUG_ASSERTCRASH( m_isModelDirty == FALSE, ("Drawable::xfer - m_isModelDirty is not FALSE!") );
	else
		m_isModelDirty = TRUE;
#endif

  if( xfer->getXferMode() == XFER_LOAD )
  {
    stopAmbientSound(); // Restarted in loadPostProcess()
  }

  if( version >= 4 )
	{
		xfer->xferBool( &m_ambientSoundEnabled );
	}

  if( version >= 6 )
  {
    xfer->xferBool( &m_ambientSoundEnabledFromScript );
  }


  if ( version >= 7 )
  {
    Bool customized = ( m_customSoundAmbientInfo != nullptr );
    xfer->xferBool( &customized );

    if ( customized )
    {
      Bool customizedToSilence = ( m_customSoundAmbientInfo == getNoSoundMarker() );

      xfer->xferBool( &customizedToSilence );
      if ( xfer->getXferMode() == XFER_LOAD )
      {
        if ( customizedToSilence )
        {
          setCustomSoundAmbientOff();
        }
        else
        {
          AsciiString baseInfoName;
          xfer->xferAsciiString( &baseInfoName );

          const AudioEventInfo * baseInfo = TheAudio->findAudioEventInfo( baseInfoName );
          DynamicAudioEventInfo * customizedInfo;
          Bool successfulLoad = true;

          if ( baseInfo == nullptr )
          {
            DEBUG_CRASH( ( "Load failed to load customized ambient sound because sound '%s' no longer exists", baseInfoName.str() ) );

            // Keep trying to load if we possibly can... Don't completely ruin save files just because an old sound
            // entry in the INI files was removed or renamed
            customizedInfo = newInstance( DynamicAudioEventInfo );
            successfulLoad = false;
          }
          else
          {
            customizedInfo = newInstance( DynamicAudioEventInfo )( *baseInfo );
          }

          try
          {
            // Get custom name back
            mangleCustomAudioName( customizedInfo );

            customizedInfo->xferNoName( xfer );

            if ( successfulLoad )
            {
              TheAudio->addAudioEventInfo( customizedInfo );

              clearCustomSoundAmbient( false );
              m_customSoundAmbientInfo = customizedInfo;

              customizedInfo = nullptr; // Belongs to TheAudio now
            }
            else
            {
              deleteInstance(customizedInfo);
              customizedInfo = nullptr;
            }
          }
          catch( ... )
          {
            // since Xfer can throw exceptions -- don't leak memory!
            deleteInstance(customizedInfo);

            throw; //rethrow
          }
        }
      }
      else // else we are saving...
      {
        if ( !customizedToSilence )
        {
          AsciiString baseInfoName = m_customSoundAmbientInfo->getOriginalName();
          xfer->xferAsciiString( &baseInfoName );
          m_customSoundAmbientInfo->xferNoName( xfer );
        }
      }
    }
  }
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Drawable::loadPostProcess()
{
		// if we have an object, we don't need to save/load the pos, just restore it.
		// if we don't, we'd better save it!
	if (m_object != nullptr)
	{
		setTransformMatrix(m_object->getTransformMatrix());
	}

	if( m_ambientSoundEnabled && m_ambientSoundEnabledFromScript )
	{
    // Do we actually want to start the ambient sound up?
    // If it is a permanent sound, then yes; but if it is
    // a one-shot sound, we don't want to start it even
    // if it's enabled (because the sound might have finished
    // playing long ago). This is what the "onlyIfPermanent"
    // parameter does -- almost like it was added just for
    // this special case!
    startAmbientSound( true );
	}
	else
	{
		stopAmbientSound();
	}

}

//-------------------------------------------------------------------------------------------------
const Locomotor* Drawable::getLocomotor() const
{
	if (const Object* obj = getObject())
	{
		if (const AIUpdateInterface *ai = obj->getAIUpdateInterface())
		{
			return ai->getCurLocomotor();
		}
	}
	return nullptr;
}

//=================================================================================================
//=================================================================================================
#ifdef DIRTY_CONDITION_FLAGS
/*static*/ void Drawable::friend_lockDirtyStuffForIteration()
{
	if (s_modelLockCount == 0)
	{
		if (TheGameClient)	// WB has no GameClient!
		{
			for (Drawable* d = TheGameClient->firstDrawable(); d != nullptr; d = d->getNextDrawable())
			{
				// this will force us to update stuff.
				d->getDrawModules();
			}
		}
	}
	++s_modelLockCount;
}
#endif

//=================================================================================================
//=================================================================================================
#ifdef DIRTY_CONDITION_FLAGS
/*static*/ void Drawable::friend_unlockDirtyStuffForIteration()
{
	if (s_modelLockCount > 0)
		--s_modelLockCount;
}
#endif

//=================================================================================================
//=================================================================================================
TintEnvelope::TintEnvelope()
{
	m_attackRate.Set(0,0,0);
	m_decayRate.Set(0,0,0);
	m_peakColor.Set(0,0,0);
	m_currentColor.Set(0,0,0);
	m_envState = ENVELOPE_STATE_REST;
	m_sustainCounter = 0;
	m_affect = FALSE;
}

//-------------------------------------------------------------------------------------------------
const Real FADE_RATE_EPSILON = (0.001f);

//-------------------------------------------------------------------------------------------------
void TintEnvelope::play(const RGBColor *peak, UnsignedInt attackFrames, UnsignedInt decayFrames, UnsignedInt sustainAtPeak )
{
	setPeakColor( peak );

	setAttackFrames( attackFrames );
	setDecayFrames( decayFrames );

	m_envState = ENVELOPE_STATE_ATTACK;
	m_sustainCounter = sustainAtPeak;
	m_affect = TRUE;

	Vector3 delta;
	Vector3::Subtract(m_currentColor, m_peakColor, &delta);

	if ( delta.Length() <= FADE_RATE_EPSILON ) // we are practically already at this color
		m_envState = ENVELOPE_STATE_SUSTAIN;

}

//-------------------------------------------------------------------------------------------------
void TintEnvelope::setAttackFrames(UnsignedInt frames)
{
	Real recipFrames = 1.0f / (Real)MAX(1,frames);
	m_attackRate.Set( m_currentColor );
	Vector3::Subtract( m_peakColor, m_attackRate, &m_attackRate);
	m_attackRate.Scale( Vector3(recipFrames, recipFrames, recipFrames) );
}

//-------------------------------------------------------------------------------------------------
void TintEnvelope::setDecayFrames( UnsignedInt frames )
{
	Real recipFrames = ( -1.0f ) / (Real)MAX(1,frames);
	m_decayRate.Set( m_peakColor );
	m_decayRate.Scale( Vector3(recipFrames, recipFrames, recipFrames) );
}

//-------------------------------------------------------------------------------------------------
void TintEnvelope::update( Real stepMult )
{
	// TheSuperHackers @tweak The tint time step is now decoupled from the render update.
	const Real timeScale = TheFramePacer->getActualLogicTimeScaleOverFpsRatio() * stepMult;

	switch ( m_envState )
	{
		case ( ENVELOPE_STATE_REST ) : //most likely case
		{
			m_currentColor.Set(0,0,0);
			m_affect = FALSE;
			break;
		}
		case ( ENVELOPE_STATE_DECAY ) : // much more likely than attack
		{
			const Vector3 decayRate = m_decayRate * timeScale;

			if (decayRate.Length() > m_currentColor.Length() || m_currentColor.Length() <= FADE_RATE_EPSILON)
			{
				// We are at rest
				m_envState = ENVELOPE_STATE_REST;
				m_affect = FALSE;
			}
			else
			{
				// Add the decayRate to the current color
				Vector3::Add( decayRate, m_currentColor, &m_currentColor );
				m_affect = TRUE;
			}
			break;
		}
		case ( ENVELOPE_STATE_ATTACK ) :
		{
			const Vector3 attackRate = m_attackRate * timeScale;
			Vector3 delta;
			Vector3::Subtract(m_currentColor, m_peakColor, &delta);

			if (attackRate.Length() > delta.Length() || delta.Length() <= FADE_RATE_EPSILON)
			{
				// We are at the peak
				if ( m_sustainCounter )
				{
					m_envState = ENVELOPE_STATE_SUSTAIN;
				}
				else
				{
					m_envState = ENVELOPE_STATE_DECAY;
				}
			}
			else
			{
				// Add the attackRate to the current color
				Vector3::Add( attackRate, m_currentColor, &m_currentColor );
				m_affect = TRUE;
			}

			break;
		}
		case ( ENVELOPE_STATE_SUSTAIN ) :
		{
			if ( m_sustainCounter > 0.0f )
				m_sustainCounter -= timeScale;
			else
				release();

			break;
		}
		default:
		{
			//do nothing, we are sustaining until externally triggered to release (decay)
			break;
		}
	}
	// here we transition the color from current to peak to release, according to

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void TintEnvelope::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info;
	* 1: Initial version
	* 2: TheSuperHackers @tweak Serialize sustain counter as double instead of integer
	*/
// ------------------------------------------------------------------------------------------------
void TintEnvelope::xfer( Xfer *xfer )
{

	// version
#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 1;
#else
	XferVersion currentVersion = 2;
#endif
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// attack rate
	xfer->xferUser( &m_attackRate, sizeof( Vector3 ) );

	// decay rate
	xfer->xferUser( &m_decayRate, sizeof( Vector3 ) );

	// peak color
	xfer->xferUser( &m_peakColor, sizeof( Vector3 ) );

	// current color
	xfer->xferUser( &m_currentColor, sizeof( Vector3 ) );

	// sustain counter
	if (version <= 1)
	{
		// TheSuperHackers @info bobtista 23/09/2026 The double counter can represent SUSTAIN_INDEFINITELY exactly.
		UnsignedInt sustainCounter = (UnsignedInt)m_sustainCounter;
		xfer->xferUnsignedInt( &sustainCounter );
		if( xfer->getXferMode() == XFER_LOAD )
		{
			m_sustainCounter = sustainCounter;
		}
	}
	else
	{
		xfer->xferDouble( &m_sustainCounter );
	}

	// affect
	xfer->xferBool( &m_affect );

	// state
	xfer->xferByte( &m_envState );

}

// ------------------------------------------------------------------------------------------------
/** Load Post Process */
// ------------------------------------------------------------------------------------------------
void TintEnvelope::loadPostProcess()
{

}

