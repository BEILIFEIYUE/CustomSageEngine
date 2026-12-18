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

// FILE: ThingTemplate.h //////////////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2001
// Desc:	 Thing templates are a 'roadmap' to creating things
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Lib/BaseType.h"

#include "Common/AudioEventRTS.h"
#include "Common/FileSystem.h"
#include "Common/GameCommon.h"
#include "Common/Geometry.h"
#include "Common/KindOf.h"
#include "Common/ModuleFactory.h"
#include "Common/Overridable.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/Science.h"
#include "Common/UnicodeString.h"

#include "GameLogic/ArmorSet.h"
#include "GameLogic/WeaponSet.h"
#include "Common/STLTypedefs.h"
#include "GameClient/Color.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class AIUpdateModuleData;
class Image;
class Object;
class Drawable;
class ProductionPrerequisite;
struct FieldParse;
class Player;
class INI;
enum RadarPriorityType CPP_11(: Int);
enum ScienceType CPP_11(: Int);
enum EditorSortingType CPP_11(: Int);
enum ShadowType CPP_11(: Int);
class WeaponTemplateSet;
class WeaponTemplate;
class ArmorTemplateSet;
class FXList;

// TYPEDEFS FOR FILE //////////////////////////////////////////////////////////////////////////////
typedef std::map<AsciiString, AudioEventRTS> PerUnitSoundMap;
typedef std::map<AsciiString, const FXList*> PerUnitFXMap;

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//Code renderer handles these states now.
//enum InventoryImageType
//{
//	INV_IMAGE_ENABLED = 0,
//	INV_IMAGE_DISABLED,
//	INV_IMAGE_HILITE,
//	INV_IMAGE_PUSHED,
//
//	INV_IMAGE_NUM_IMAGES
//
//};
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
enum
{
	MAX_UPGRADE_CAMEO_UPGRADES = 5
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
enum ThingTemplateAudioType CPP_11(: Int)
{
	TTAUDIO_voiceSelect,							///< Response when unit is selected
	TTAUDIO_voiceGroupSelect,					///< Response when a group of this unit is selected
	TTAUDIO_voiceSelectElite,					///< Response when unit is selected and elite
	TTAUDIO_voiceMove,								///< Response when unit moves
	TTAUDIO_voiceAttack,							///< Response when unit is told to attack
	TTAUDIO_voiceEnter,								///< Response when unit is told to enter a building
	TTAUDIO_voiceFear,								///< Response when unit is under attack
	TTAUDIO_voiceCreated,							///< Response when unit is created
	TTAUDIO_voiceNearEnemy,						///< Unit is near an enemy
	TTAUDIO_voiceTaskUnable,					///< Unit is told to do something impossible
	TTAUDIO_voiceTaskComplete,				///< Unit completes a move, or other task indicated
	TTAUDIO_voiceMeetEnemy,						///< Unit meets an enemy unit
	TTAUDIO_soundMoveStart,						///< Sound when unit starts moving
	TTAUDIO_soundMoveStartDamaged,		///< Sound when unit starts moving and is damaged
	TTAUDIO_soundMoveLoop,						///< Sound when unit is moving
	TTAUDIO_soundMoveLoopDamaged,			///< Sound when unit is moving and is damaged
#if RTS_GENERALS && RETAIL_COMPATIBLE_DATA
	TTAUDIO_soundDie,									///< Sound when unit is dieing
	TTAUDIO_soundDieFire,							///< Sound when unit dies by fire. NOTE: Replaces soundDie if present and unit dies by fire.
	TTAUDIO_soundDieToxin,						///< Sound when unit dies by Toxin. NOTE: Replaces soundDie if present and unit dies by fire.
	TTAUDIO_soundCrush,								///< Sound when unit is crushed
#endif
	TTAUDIO_soundAmbient,							///< Ambient sound for unit during normal status. Also the default sound
	TTAUDIO_soundAmbientDamaged,			///< Ambient sound for unit if damaged. Corresponds to body info damage
	TTAUDIO_soundAmbientReallyDamaged,///< Ambient sound for unit if badly damaged.
	TTAUDIO_soundAmbientRubble,				///< Ambient sound for unit if it is currently rubble. (Dam, for instance)
	TTAUDIO_soundStealthOn,           ///< Sound when unit stealths
	TTAUDIO_soundStealthOff,          ///< Sound when unit destealths
	TTAUDIO_soundCreated,							///< Sound when unit is created
	TTAUDIO_soundOnDamaged,           ///< Sound when unit enters damaged state
	TTAUDIO_soundOnReallyDamaged,     ///< Sound when unit enters really damaged state
	TTAUDIO_soundEnter,								///< Sound when another unit enters me.
	TTAUDIO_soundExit,								///< Sound when another unit exits me.
	TTAUDIO_soundPromotedVeteran,			///< Sound when unit gets promoted to Veteran level
	TTAUDIO_soundPromotedElite,				///< Sound when unit gets promoted to Elite level
	TTAUDIO_soundPromotedHero,				///< Sound when unit gets promoted to Hero level
	TTAUDIO_voiceGarrison,						///< Unit is ordered to enter a garrisonable building
	TTAUDIO_soundFalling,							///< This sound is actually called on a unit when it is exiting another.
																		///< However, there is a soundExit which refers to the container, and this is only used for bombs falling from planes.
#ifdef ALLOW_SURRENDER
	TTAUDIO_voiceSurrender,						///< Unit surrenders
#endif
	TTAUDIO_voiceDefect,							///< Unit is forced to defect
	TTAUDIO_voiceAttackSpecial,				///< Unit is ordered to use a special attack
	TTAUDIO_voiceAttackAir,						///< Unit is ordered to attack an airborne unit
	TTAUDIO_voiceGuard,								///< Unit is ordered to guard an area

	TTAUDIO_COUNT
};

class AudioArray
{
public:
	RefCountPtr<DynamicAudioEventRTS> m_audio[TTAUDIO_COUNT];

	AudioArray() {}

	~AudioArray() {}

	AudioArray(const AudioArray& that)
	{
		for (Int i = 0; i < TTAUDIO_COUNT; ++i)
		{
			if (that.m_audio[i])
				m_audio[i].Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS)(*that.m_audio[i]));
			else
				m_audio[i] = nullptr;
		}
	}

	AudioArray& operator=(const AudioArray& that)
	{
		if (this != &that)
		{
			for (Int i = 0; i < TTAUDIO_COUNT; ++i)
			{
				if (that.m_audio[i])
				{
					if (m_audio[i])
						*m_audio[i] = *that.m_audio[i];
					else
						m_audio[i].Assign_No_Add_Ref(newInstance(DynamicAudioEventRTS)(*that.m_audio[i]));
				}
				else
				{
					m_audio[i] = nullptr;
				}
			}
		}
		return *this;
	}
};

//-------------------------------------------------------------------------------------------------
/** Object class type enumeration */
//-------------------------------------------------------------------------------------------------
enum BuildCompletionType CPP_11(: Int)
{
	BC_INVALID = 0,
	BC_APPEARS_AT_RALLY_POINT,	///< unit appears at rally point of its #1 prereq
	BC_PLACED_BY_PLAYER,				///< unit must be manually placed by player

	BC_NUM_TYPES
};
#ifdef DEFINE_BUILD_COMPLETION_NAMES
static const char *const BuildCompletionNames[] =
{
	"INVALID",
	"APPEARS_AT_RALLY_POINT",
	"PLACED_BY_PLAYER",

	nullptr
};
static_assert(ARRAY_SIZE(BuildCompletionNames) == BC_NUM_TYPES + 1, "Incorrect array size");
#endif  // end DEFINE_BUILD_COMPLETION_NAMES

enum BuildableStatus CPP_11(: Int)
{
	// saved into savegames... do not change or remove values!
	BSTATUS_YES = 0,
	BSTATUS_IGNORE_PREREQUISITES,
	BSTATUS_NO,
	BSTATUS_ONLY_BY_AI,

	BSTATUS_NUM_TYPES
};

#ifdef DEFINE_BUILDABLE_STATUS_NAMES
static const char *const BuildableStatusNames[] =
{
	"Yes",
	"Ignore_Prerequisites",
	"No",
	"Only_By_AI",
	nullptr
};
static_assert(ARRAY_SIZE(BuildableStatusNames) == BSTATUS_NUM_TYPES + 1, "Incorrect array size");
#endif	// end DEFINE_BUILDABLE_STATUS_NAMES

//-------------------------------------------------------------------------------------------------
enum ModuleParseMode CPP_11(: Int)
{
	MODULEPARSE_NORMAL,
	MODULEPARSE_ADD_REMOVE_REPLACE,
	MODULEPARSE_INHERITABLE,
  MODULEPARSE_OVERRIDEABLE_BY_LIKE_KIND,

};

//-------------------------------------------------------------------------------------------------
class ModuleInfo
{
private:
	struct Nugget
	{
		AsciiString first;
		AsciiString m_moduleTag;
		const ModuleData* second;
		Int interfaceMask;
		Bool copiedFromDefault;
		Bool inheritable;
    Bool overrideableByLikeKind;

		Nugget(const AsciiString& n, const AsciiString& moduleTag, const ModuleData* d, Int i, Bool inh, Bool oblk)
		: first(n),
			m_moduleTag(moduleTag),
			second(d),
			interfaceMask(i),
			copiedFromDefault(false),
			inheritable(inh),
      overrideableByLikeKind(oblk)
		{
		}

	};
	std::vector<Nugget> m_info;

public:

	ModuleInfo() { }

	void addModuleInfo( ThingTemplate *thingTemplate, const AsciiString& name, const AsciiString& moduleTag, const ModuleData* data, Int interfaceMask, Bool inheritable, Bool overrideableByLikeKind = FALSE );
	const ModuleInfo::Nugget *getNuggetWithTag( const AsciiString& tag ) const;

	Int getCount() const
	{
		return m_info.size();
	}

#if defined(RTS_DEBUG)
	Bool containsPartialName(const char* n) const
	{
		for (size_t i = 0; i < m_info.size(); i++)
			if (strstr(m_info[i].first.str(), n) != nullptr)
				return true;
		return false;
	}
#endif

	AsciiString getNthName(size_t i) const
	{
		if (i >= 0 && i < m_info.size())
		{
			return m_info[i].first;
		}
		return AsciiString::TheEmptyString;
	}

	AsciiString getNthTag(size_t i) const
	{
		if (i >= 0 && i < m_info.size())
		{
			return m_info[i].m_moduleTag;
		}
		return AsciiString::TheEmptyString;
	}

	const ModuleData* getNthData(size_t i) const
	{
		if (i >= 0 && i < m_info.size())
		{
			return m_info[i].second;
		}
		return nullptr;
	}

	// for use only by ThingTemplate::friend_getAIModuleInfo
	ModuleData* friend_getNthData(Int i);

	void clear()
	{
		m_info.clear();
	}

	void setCopiedFromDefault(Bool v)
	{
		for (size_t i = 0; i < m_info.size(); i++)
			m_info[i].copiedFromDefault = v;
	}

	Bool clearModuleDataWithTag(const AsciiString& tagToClear, AsciiString& clearedModuleNameOut);
	Bool clearCopiedFromDefaultEntries(Int interfaceMask, const AsciiString &name, const ThingTemplate *fullTemplate );
	Bool clearAiModuleInfo();
};

//-------------------------------------------------------------------------------------------------
/** Definition of a thing template to read from our game data framework */
//-------------------------------------------------------------------------------------------------
class ThingTemplate : public Overridable
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ThingTemplate, "ThingTemplatePool" )
	friend class SageBinaryBinder;

private:

#if defined(_MSC_VER) && _MSC_VER < 1300
	ThingTemplate(const ThingTemplate& that) : m_geometryInfo(that.m_geometryInfo)
	{
		DEBUG_CRASH(("This should never be called"));
	}
#else
	ThingTemplate(const ThingTemplate& that) = delete;
#endif

public:


	ThingTemplate();

	// copy the guts of that into this, but preserve this' name, id, and list-links.
	void copyFrom(const ThingTemplate* that);

	/// called by ThingFactory after all templates have been loaded.
	void resolveNames();

#ifdef LOAD_TEST_ASSETS
	void initForLTA(const AsciiString& name);
	inline AsciiString getLTAName() const { return m_LTAName; }
#endif

	/**
		return a unique identifier suitable for identifying this ThingTemplate on machines playing
		across the net. this should be considered a Magic Cookie and used only for net traffic or
		similar sorts of things. To convert an id back to a ThingTemplate, use ThingFactory::findByID().
		Note that 0 is always an invalid id.  NOTE that we are not referencing m_override here
		because even though we actually have multiple templates here representing overrides,
		we still only conceptually have one template and want to always use one single
		pointer for comparisons of templates.  However, even if we did reference m_override
		the IDs would be the same for each one since every override first *COPIES* data
		from the current/parent template data.
	*/
	UnsignedShort getTemplateID() const { return m_templateID; }

	// note that m_override is not used here, see getTemplateID(), for it is the same reasons
	const AsciiString& getName() const { return m_nameString; }  ///< return the name of this template

	/// get the display color (used for the editor)
	Color getDisplayColor() const { return m_displayColor; }

	/// get the editor sorting
	EditorSortingType getEditorSorting() const { return (EditorSortingType)m_editorSorting; }

	/// return true iff the template has the specified kindOf flag set.
	Bool isKindOf(KindOfType t) const
	{
		return TEST_KINDOFMASK(m_kindof, t);
	}

	/// convenience for doing multiple kindof testing at once.
	Bool isKindOfMulti(const KindOfMaskType& mustBeSet, const KindOfMaskType& mustBeClear) const
	{
		return TEST_KINDOFMASK_MULTI(m_kindof, mustBeSet, mustBeClear);
	}

	Bool isAnyKindOf( const KindOfMaskType& anyKindOf ) const
	{
		return TEST_KINDOFMASK_ANY(m_kindof, anyKindOf);
	}

	/// set the display name
	const UnicodeString& getDisplayName() const { return m_displayName; }  ///< return display name

	RadarPriorityType getDefaultRadarPriority() const { return (RadarPriorityType)m_radarPriority; }  ///< return radar priority from INI

	// note, you should not call this directly; rather, call Object::getTransportSlotCount().
	Int getRawTransportSlotCount() const { return m_transportSlotCount; }

	Real getFenceWidth() const { return m_fenceWidth; }  // return fence width

	Real getFenceXOffset() const { return m_fenceXOffset; }  // return fence offset

	Bool isBridge() const { return m_isBridge; }  // return fence offset
	Bool isBridgeLike() const { return isBridge() || isKindOf(KINDOF_WALK_ON_TOP_OF_WALL); }

	// Only Object can ask this.  Everyone else should ask the Object.  In fact, you really should ask the Object everything.
	Real friend_calcVisionRange() const { return m_visionRange; }  ///< get vision range
	Real friend_calcShroudClearingRange() const { return m_shroudClearingRange; }  ///< get vision range for Shroud ONLY (Design requested split)

	//This one is okay to check directly... because it doesn't get effected by bonuses.
	Real getShroudRevealToAllRange() const { return m_shroudRevealToAllRange; }

	// This function is only for use by the AIUpdateModuleData::parseLocomotorSet function.
	AIUpdateModuleData *friend_getAIModuleInfo();
	/// OpenCNC (rules 4, E168 12-06, FIRSTMODULE) the AI module marked RA3FirstAIModule (the Sea-wing's second one), nullptr none
	AIUpdateModuleData *friend_getRA3FirstAIModuleInfo();

	ShadowType getShadowType() const { return (ShadowType)m_shadowType; }
	Real getShadowSizeX() const { return m_shadowSizeX; }
	Real getShadowSizeY() const { return m_shadowSizeY; }
	Real getShadowOffsetX() const { return m_shadowOffsetX; }
	Real getShadowOffsetY() const { return m_shadowOffsetY; }

	const AsciiString& getShadowTextureName() const { return m_shadowTextureName; }
	UnsignedInt getOcclusionDelay() const { return m_occlusionDelay;}

	const ModuleInfo& getBehaviorModuleInfo() const { return m_behaviorModuleInfo; }
	const ModuleInfo& getDrawModuleInfo() const { return m_drawModuleInfo; }
	const ModuleInfo& getClientUpdateModuleInfo() const { return m_clientUpdateModuleInfo; }

	const Image *getSelectedPortraitImage() const { return m_selectedPortraitImage; }
	const Image *getButtonImage() const { return m_buttonImage; }

	//Code renderer handles these states now.
	//const AsciiString& getInventoryImageName( InventoryImageType type ) const { return m_inventoryImage[ type ]; }

	Int getSkillPointValue(Int level) const;

	Int getExperienceValue(Int level) const { return m_experienceValues[level]; }
	Int getExperienceRequired(Int level) const {return m_experienceRequired[level]; }
	Bool isTrainable() const{return m_isTrainable; }
	Bool isEnterGuard() const{return m_enterGuard; }
	Bool isHijackGuard() const{return m_hijackGuard; }

	const AudioEventRTS *getVoiceSelect() const								{ return getAudio(TTAUDIO_voiceSelect); }
	const AudioEventRTS *getVoiceGroupSelect() const					{ return getAudio(TTAUDIO_voiceGroupSelect); }
	const AudioEventRTS *getVoiceMove() const									{ return getAudio(TTAUDIO_voiceMove); }
	const AudioEventRTS *getVoiceAttack() const								{ return getAudio(TTAUDIO_voiceAttack); }
	const AudioEventRTS *getVoiceEnter() const								{ return getAudio(TTAUDIO_voiceEnter); }
	const AudioEventRTS *getVoiceFear() const									{ return getAudio(TTAUDIO_voiceFear); }
	const AudioEventRTS *getVoiceSelectElite() const					{ return getAudio(TTAUDIO_voiceSelectElite); }
	const AudioEventRTS *getVoiceCreated() const							{ return getAudio(TTAUDIO_voiceCreated); }
	const AudioEventRTS *getVoiceNearEnemy() const						{ return getAudio(TTAUDIO_voiceNearEnemy); }
	const AudioEventRTS *getVoiceTaskUnable() const						{ return getAudio(TTAUDIO_voiceTaskUnable); }
	const AudioEventRTS *getVoiceTaskComplete() const					{ return getAudio(TTAUDIO_voiceTaskComplete); }
	const AudioEventRTS *getVoiceMeetEnemy() const						{ return getAudio(TTAUDIO_voiceMeetEnemy); }
	const AudioEventRTS *getVoiceGarrison() const							{ return getAudio(TTAUDIO_voiceGarrison); }
#ifdef ALLOW_SURRENDER
	const AudioEventRTS *getVoiceSurrender() const						{ return getAudio(TTAUDIO_voiceSurrender); }
#endif
	const AudioEventRTS *getVoiceDefect() const								{ return getAudio(TTAUDIO_voiceDefect); }
	const AudioEventRTS *getVoiceAttackSpecial() const				{ return getAudio(TTAUDIO_voiceAttackSpecial); }
	const AudioEventRTS *getVoiceAttackAir() const						{ return getAudio(TTAUDIO_voiceAttackAir); }
	const AudioEventRTS *getVoiceGuard() const								{ return getAudio(TTAUDIO_voiceGuard); }
	const AudioEventRTS *getSoundMoveStart() const						{ return getAudio(TTAUDIO_soundMoveStart); }
	const AudioEventRTS *getSoundMoveStartDamaged() const			{ return getAudio(TTAUDIO_soundMoveStartDamaged); }
	const AudioEventRTS *getSoundMoveLoop() const							{ return getAudio(TTAUDIO_soundMoveLoop); }
	const AudioEventRTS *getSoundMoveLoopDamaged() const			{ return getAudio(TTAUDIO_soundMoveLoopDamaged); }
#if RTS_GENERALS && RETAIL_COMPATIBLE_DATA
	const AudioEventRTS *getSoundDie() const									{ return getAudio(TTAUDIO_soundDie); }
	const AudioEventRTS *getSoundDieFire() const							{ return getAudio(TTAUDIO_soundDieFire); }
	const AudioEventRTS *getSoundDieToxin() const							{ return getAudio(TTAUDIO_soundDieToxin); }
	const AudioEventRTS *getSoundCrush() const								{ return getAudio(TTAUDIO_soundCrush); }
#endif
	const AudioEventRTS *getSoundAmbient() const							{ return getAudio(TTAUDIO_soundAmbient); }
	const AudioEventRTS *getSoundAmbientDamaged() const				{ return getAudio(TTAUDIO_soundAmbientDamaged); }
	const AudioEventRTS *getSoundAmbientReallyDamaged() const	{ return getAudio(TTAUDIO_soundAmbientReallyDamaged); }
	const AudioEventRTS *getSoundAmbientRubble() const				{ return getAudio(TTAUDIO_soundAmbientRubble); }
	const AudioEventRTS *getSoundStealthOn() const						{ return getAudio(TTAUDIO_soundStealthOn); }
	const AudioEventRTS *getSoundStealthOff() const						{ return getAudio(TTAUDIO_soundStealthOff); }
	const AudioEventRTS *getSoundCreated() const							{ return getAudio(TTAUDIO_soundCreated); }
	const AudioEventRTS *getSoundOnDamaged() const						{ return getAudio(TTAUDIO_soundOnDamaged); }
	const AudioEventRTS *getSoundOnReallyDamaged() const			{ return getAudio(TTAUDIO_soundOnReallyDamaged); }
	const AudioEventRTS *getSoundEnter() const								{ return getAudio(TTAUDIO_soundEnter); }
	const AudioEventRTS *getSoundExit() const									{ return getAudio(TTAUDIO_soundExit); }
	const AudioEventRTS *getSoundPromotedVeteran() const			{ return getAudio(TTAUDIO_soundPromotedVeteran); }
	const AudioEventRTS *getSoundPromotedElite() const				{ return getAudio(TTAUDIO_soundPromotedElite); }
	const AudioEventRTS *getSoundPromotedHero() const					{ return getAudio(TTAUDIO_soundPromotedHero); }
	const AudioEventRTS *getSoundFalling() const							{ return getAudio(TTAUDIO_soundFalling); }

  Bool hasSoundAmbient() const                              { return hasAudio(TTAUDIO_soundAmbient); }

  const AudioEventRTS *getPerUnitSound(const AsciiString& soundName) const;
	/// OpenCNC (R5.12): all of them (the Red Alert 3 scenarios check they can be played)
	const PerUnitSoundMap* getAllPerUnitSounds() const { return &m_perUnitSounds; }
	const FXList* getPerUnitFX(const AsciiString& fxName) const;
	/// OpenCNC (E243 12-13, V1 CREATE_FX) whether it has that UnitSpecificFX entry (getPerUnitFX DEBUG_CRASHes on one it has not)
	Bool ra3HasPerUnitFX(const AsciiString& fxName) const { return m_perUnitFX.find(fxName) != m_perUnitFX.end(); }

	UnsignedInt getThreatValue() const								{ return m_threatValue; }

  //-------------------------------------------------------------------------------------------------
  /** If this is not NAMEKEY_INVALID, it indicates that all the templates which return the same name key
    * should be counted as the same "type" when looking at getMaxSimultaneousOfType(). For instance,
    * a Scud Storm and a Scud Storm rebuild hole will return the same value, so that the player
    * can't build another Scud Storm while waiting for the rebuild hole to start rebuilding */
  //-------------------------------------------------------------------------------------------------
  NameKeyType getMaxSimultaneousLinkKey() const { return m_maxSimultaneousLinkKey; }
  UnsignedInt getMaxSimultaneousOfType() const;

	void validate();

// The version that does not take an Object argument is labeled friend for use by WorldBuilder.  All game requests
// for CommandSet must use Object::getCommandSetString, as we have two different sources for dynamic answers.
	const AsciiString& friend_getCommandSetString() const { return m_commandSetString; }

	const std::vector<AsciiString>& getBuildVariations() const { return m_buildVariations; }

	Real getAssetScale() const { return m_assetScale; }						///< return uniform scaling
	Real getInstanceScaleFuzziness() const { return m_instanceScaleFuzziness; }						///< return uniform scaling
	Real getStructureRubbleHeight() const { return (Real)m_structureRubbleHeight; }						///< return uniform scaling

	/*
		NOTE: if you have a Thing, don't call this function; call Thing::getGeometryInfo instead, since
		geometry can now vary on a per-object basis. Only call this when you have no Thing around,
		and want to get info for the "prototype" (eg, for building new Things)...
	*/
	const GeometryInfo& getTemplateGeometryInfo() const { return m_geometryInfo; }

	//
	// these are intended ONLY for the private use of ThingFactory and do not use
	// the m_override pointer, it deals only with templates at the "top" level
	//
	void friend_setTemplateName( const AsciiString& name ) { m_nameString = name; }
	ThingTemplate *friend_getNextTemplate() const { return m_nextThingTemplate; }
	void friend_setNextTemplate(ThingTemplate *tmplate) { m_nextThingTemplate = tmplate; }
	void friend_setTemplateID(UnsignedShort id) { m_templateID = id; }

	Int getEnergyProduction() const { return m_energyProduction; }
	Int getEnergyBonus() const { return m_energyBonus; }

	// these are NOT publicly available; you should call calcCostToBuild() or calcTimeToBuild()
	// instead, because they will take player handicaps into account.
	// Int getBuildCost() const { return m_buildCost; }

	Int getRefundValue() const { return m_refundValue; }

	BuildCompletionType getBuildCompletion() const { return (BuildCompletionType)m_buildCompletion; }

	BuildableStatus getBuildable() const;

	Int getPrereqCount() const { return m_prereqInfo.size(); }
	const ProductionPrerequisite *getNthPrereq(Int i) const { return &m_prereqInfo[i]; }

	/**
		return the BuildFacilityTemplate, if any.

		if this template needs no build facility, null is returned.

		if the template needs a build facility but the given player doesn't have any in existence,
		null will be returned.

		if you pass null for player, we'll return the 'natural' build facility.
	*/
	const ThingTemplate *getBuildFacilityTemplate( const Player *player ) const;

	Bool isBuildableItem() const;

	/// calculate how long (in logic frames) it will take the given player to build this unit
	Int calcTimeToBuild( const Player* player) const;

	/// calculate how much money it will take the given player to build this unit
	Int calcCostToBuild( const Player* player) const;

	/// Used only by Skirmish AI. Everyone else should call calcCostToBuild.
	Int friend_getBuildCost() const { return m_buildCost; }

	const AsciiString& getDefaultOwningSide() const { return m_defaultOwningSide; }

	/// get us the table to parse the fields for thing templates
	const FieldParse* getFieldParse() const { return s_objectFieldParseTable; }
	const FieldParse* getReskinFieldParse() const { return s_objectReskinFieldParseTable; }

	Bool isBuildFacility() const { return m_isBuildFacility; }
	Real getPlacementViewAngle() const { return m_placementViewAngle; }

	Real getFactoryExitWidth() const { return m_factoryExitWidth; }
	Real getFactoryExtraBibWidth() const { return m_factoryExtraBibWidth; }

	void setCopiedFromDefault();

	void setReskinnedFrom(const ThingTemplate* tt) { DEBUG_ASSERTCRASH(m_reskinnedFrom == nullptr, ("should be null")); m_reskinnedFrom = tt; }

	Bool isPrerequisite() const { return m_isPrerequisite; }

	const WeaponTemplateSet* findWeaponTemplateSet(const WeaponSetFlags& t) const;
	const ArmorTemplateSet* findArmorTemplateSet(const ArmorSetFlags& t) const;

	// returns true iff we have at least one weaponset that contains a weapon.
	// returns false if we have no weaponsets, or they are all empty.
	Bool canPossiblyHaveAnyWeapon() const;

	Bool isEquivalentTo(const ThingTemplate* tt) const;

	UnsignedByte getCrushableLevel() const { return m_crushableLevel; }
	UnsignedByte getCrusherLevel() const { return m_crusherLevel; }
	/// OpenCNC (Red Alert 3, R5.10): other crusher and crushable levels while the object is in all of some model
	/// conditions (ExtraCrushLevels: the King Oni charging). "RA3ExtraCrushLevels = <crusher> <crushable> <condition>..."
	struct RA3ExtraCrush
	{
		UnsignedByte crusher;
		UnsignedByte crushable;
		std::vector<Int> conditions;    ///< model condition bits
		AsciiString filter;             ///< Uprising ExtraCrushLevels ObjectFilter INI tokens (empty: any)
	};
	const std::vector<RA3ExtraCrush> &getRA3ExtraCrush() const { return m_ra3ExtraCrush; }
	static void parseRA3ExtraCrush( INI* ini, void *instance, void *store, const void* userData );
	/// OpenCNC (Red Alert 3, rules 4, round 25 D section 8 (b) step 1): its contact points, in its frame ("RA3ContactPoint =
	/// x y z", one a line); a stand-in set: one per shape whose ContactPointGeneration is not NONE, its centre
	const std::vector<Coord3D> &getRA3ContactPoints() const { return m_ra3ContactPoints; }
	static void parseRA3ContactPoint( INI* ini, void *instance, void *store, const void* userData );
	/// OpenCNC (Red Alert 3): its SquishCollide's data (Modules/SquishCollide.xsd): CrushKillDelay in ms (-1: no
	/// SquishCollide), UseDirectionCheck, UseVehicleStyleCrush ("RA3CrushKillDelay", "RA3CrushDirectionCheck",
	/// "RA3VehicleStyleCrush", from the importer)
	Int getRA3CrushKillDelayMs() const { return m_ra3CrushKillDelayMs; }
	Bool getRA3CrushDirectionCheck() const { return m_ra3CrushDirectionCheck; }
	Bool getRA3VehicleStyleCrush() const { return m_ra3VehicleStyleCrush; }
	/// OpenCNC (Red Alert 3, round 24 C 24.6.2, the crush ally rule): its SquishCollide's AllowAllyCrush (+18; walls);
	/// its CrusherInfo's CrushAllies (+784), CrushWhileStationary (+785), MinCrushVelocityPercent (+744, a fraction; the
	/// XSD's default 1 %). (Round 26 B 26.3.1, E1: 7EC920 copies CrusherInfo +0x21 / +0x22 to the template's +784 / +785 as
	/// it loads: tw26.c 465-466, machine code 7ED478 / 7ED488)
	Bool getRA3AllowAllyCrush() const { return m_ra3AllowAllyCrush; }
	Bool getRA3CrushAllies() const { return m_ra3CrushAllies; }
	/// (round 25 C c1, round 26 C 8 (c) c1') its CrusherInfo's CrushWeapon (nullptr: none)
	const WeaponTemplate *getRA3CrushWeapon() const { return m_ra3CrushWeapon; }
	Bool getRA3CrushWhileStationary() const { return m_ra3CrushWhileStationary; }
	struct RA3ExtraCrushDelay
	{
		Int delayMs;
		Real deceleratePct;
		AsciiString filter;
	};
	const std::vector<RA3ExtraCrushDelay> &getRA3ExtraCrushDelays() const { return m_ra3ExtraCrushDelays; }
	static void parseRA3ExtraCrushDelay( INI* ini, void *instance, void *store, const void* userData );
	Bool getRA3CannotCrushTarget() const { return m_ra3CannotCrushTarget; }
	Bool getRA3CrushAircraftWhileStationary() const { return m_ra3CrushAircraftWhileStationary; }
	Bool getRA3ShouldSquishOnCollide() const { return m_ra3ShouldSquishOnCollide; }
	Bool getRA3DecelerateForAllCollides() const { return m_ra3DecelerateForAllCollides; }
	Real getRA3MinCrushVelocity() const { return m_ra3MinCrushVelocity; }
	/// OpenCNC (Red Alert 3, R6.9 (3)): what the announcer says about it (its EvaEventArray): the EvaEvents by their type
	/// (dieOwner, damagedOwner, productionStarted...; a type may have several). "RA3Eva = <type> <EvaEvent>"
	const std::vector<std::pair<AsciiString, AsciiString> > &getRA3Eva() const { return m_ra3Eva; }
	Bool hasRA3Eva( const char *type ) const;
	static void parseRA3Eva( INI* ini, void *instance, void *store, const void* userData );
	/// OpenCNC (Red Alert 3, R7.6): what the interface shows of it: the build queue it is made in (its build page:
	/// ProductionQueueType MAIN_STRUCTURE, OTHER_STRUCTURE, INFANTRY, VEHICLE, AIRCRAFT, WATERCRAFT; "RA3QueueType"), its
	/// button's and its portrait's images (PackedTextureImages; "RA3ButtonImage", "RA3Portrait"). Empty if none.
	const AsciiString &getRA3QueueType() const { return m_ra3QueueType; }
	const AsciiString &getRA3ButtonImage() const { return m_ra3ButtonImage; }
	const AsciiString &getRA3Portrait() const { return m_ra3Portrait; }
	/// OpenCNC (Red Alert 3, R10.2): how high its health bar is (the top of the highest of its geometry's shapes, the
	/// engine's geometry being only the first: a construction yard's is its 5-high deck); 0: the geometry's
	Real getRA3HealthBoxHeight() const { return m_ra3HealthBoxHeight; }
	Real getRA3HealthBoxOffset() const { return m_ra3HealthBoxOffset; }
	/// OpenCNC (Red Alert 3, R11.3): its place among the kinds selected together (SubGroupPriority: the lower first; the
	/// selection panel's subgroups, TAB the next); 500 if not given
	Int getRA3SubGroupPriority() const { return m_ra3SubGroupPriority; }
	/// OpenCNC (Red Alert 3, rules 4 M3 commit D; IDA round 20 A 20.2.3): its PathPriority (template +0x12C: the larger goes
	/// on in 786210; the XSD's default 25, BaseVehicle 30), RA3PushGame.cpp priorityOrder. "RA3PathPriority = <n>"
	Int getRA3PathPriority() const { return m_ra3PathPriority; }
	/// OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-01): its MaxSimultaneousOfType ("RA3MaxSimultaneousOfType = <n>",
	/// the importer: the commandos, the superweapons, the Japanese superweapons' cores, 1 each); 0: none given. The engine's
	/// MaxSimultaneousOfType stays unwritten (rules 3 as before); Player::canBuildMoreOfType takes this one under rules 4
	UnsignedInt getRA3MaxSimultaneousOfType() const { return m_ra3MaxSimultaneousOfType; }
	/// OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-08): its RefundValue ("RA3RefundValue = <n>": the refineries,
	/// the Soviet bunker); 0: none given. The engine's RefundValue stays unwritten; RA3StructureSellUpdate gives this back
	/// for a sale under rules 4
	UnsignedInt getRA3RefundValue() const { return m_ra3RefundValue; }
	/// OpenCNC (Red Alert 3, rules 4; S-D, SM-10 (a)): its target chooser's multiple of the vision for the second scan
	/// ("RA3VisionScanMultiplier = <x>": max(1, its ObjectVisionRange Ranges), the importer); 1.0: none given
	Real getRA3VisionScanMultiplier() const { return m_ra3VisionScanMultiplier; }
	Int getRA3UnitCategory() const { return m_ra3UnitCategory; }
	Int getRA3WeaponCategory() const { return m_ra3WeaponCategory; }
	/// OpenCNC (Red Alert 3, rules 4; E109 11-30, XP-1): how many ExperienceLevelTemplates it has from Rank 1 on
	/// ("RA3ExperienceLevels = <n>", the importer: 1 or 4 in the data); 0: none given (no limit). ExperienceTracker keeps
	/// its level below n under rules 4 (the original's 6DCD20 stops with no next level; GGC_RA3_VET_MISSING_RANK_OLD)
	Int getRA3ExperienceLevels() const { return m_ra3ExperienceLevels; }
	/// OpenCNC (Red Alert 3, rules 4; E148 12-04, GOA-1): its JustBuiltTime in seconds ("RA3JustBuiltTime = <s>", the importer: the
	/// Soviet ore collectors 3.0, the King Oni 1.5, the Allied power plant 1.2, the Soviet naval yard 4.8); 0: none given.
	/// ProductionUpdate HELDs a new unit trunc(x 15) frames from its exit (GGC_RA3_JUSTBUILT_HELD_OLD)
	Real getRA3JustBuiltTime() const { return m_ra3JustBuiltTime; }
	/// OpenCNC (Red Alert 3, rules 4; E151 12-05, XP-4): the experience it is born with, its Rank 1's RequiredExperience
	/// ("RA3StartExperience = <n>", the importer: 1 in the data; 7437E0); 0: none given. ExperienceTracker starts it there
	/// under rules 4 (GGC_RA3_VET_FLOAT_XP_OLD)
	Int getRA3StartExperience() const { return m_ra3StartExperience; }
	/// OpenCNC (Red Alert 3, rules 4; E241 12-13, BOMBARD_PLAYER_STORE: R50-39 = R50B-28) it has a StoreTemplateIDBehavior (Red Alert 3's
	/// PlayerSpellBook: the player's store of template IDs; the module has no field of its own, the XSD's): "RA3StoreTemplateID = Yes",
	/// the importer's. Read under rules 4 only (RA3PlayerPowers.cpp: GGC_RA3_BOMBARD_PLAYER_STORE_OLD)
	Bool hasRA3StoreTemplateID() const { return m_ra3StoreTemplateID; }
	/// OpenCNC (Red Alert 3, rules 4; E257 12-14, STORE_CONSUME: R51-62 = R51E-57 / -58) it has a RenderStoredThingTemplate (the XSD's
	/// ReplaceDrawModuleBehaviorModuleData) with ConsumeItem (true by default; the Orbital Refuse's random debris): "RA3ConsumeStoreItem = Yes",
	/// the importer's. Read under rules 4 only (RA3BombardAreaUpdate::ra3StoreConsumeOnBirth: GGC_RA3_STORE_CONSUME_OLD)
	Bool hasRA3ConsumeStoreItem() const { return m_ra3ConsumeStoreItem; }
	/// OpenCNC (Red Alert 3, R11.3): its unit profile (UnitIntro: the selection panel's button shows it): the movie
	/// (Data\Movies\<name>.vp6) and the sound played with it (an AudioEvent); empty if it has none
	const AsciiString &getRA3UnitIntroVideo() const { return m_ra3UnitIntroVideo; }
	const AsciiString &getRA3UnitIntroAudio() const { return m_ra3UnitIntroAudio; }
	/// OpenCNC (Red Alert 3, rules 4 M3): KindOfs the engine has not got that its pushing reads ("RA3KindOfExtra =
	/// MOVE_FOR_NOONE PATH_THROUGH_INFANTRY HORDE"; the importer writes those the object has)
	enum RA3KindOfExtra
	{
		RA3_KIND_MOVE_FOR_NOONE = 0,		///< 786210: it pushes no one (the miners)
		RA3_KIND_PATH_THROUGH_INFANTRY,		///< 7B78D0: no response against infantry
		RA3_KIND_HORDE,						///< 7B78D0 / 796AA0
		RA3_KIND_PATH_THROUGH_EACH_OTHER,	///< 68BCB0 (M3 item 3): two of them do not ask each other to give way
		RA3_KIND_OPTIMIZED_PROP,			///< (2026-11-04) 616390: on the map, never an object (a prop: bushes, small rocks)
		RA3_KIND_OPTIMIZED_SOUND,			///< (2026-11-04) 616390: on the map, no object (the ambient sounds, Amb_*)
		RA3_KIND_COMMANDO,					///< (bridges, commit 4) 7D1030: not dropped when the bridge under it breaks (not with SNIPER)
		RA3_KIND_CAN_PLACE_CHARGE,			///< (bridges, commit 4) 7D1030: as COMMANDO
		RA3_KIND_SNIPER,					///< (bridges, commit 4) 7D1030: dropped all the same
		RA3_KIND_CRUSHABLE_OBSTACLE,		///< (round 24 C 24.6.2) 7A34E0: crushed by allies too (kindof 231)
		RA3_KIND_CRUSHABLE_BUILDING,		///< (round 24 C 24.6.2) 7A34E0: crushed by allies and neutrals (kindof 271)
		RA3_KIND_SIMPLE_OBJECT_PROP,		///< (round 25 C c1) 7A3AD0: crushed to death without the crush weapon (kindof 180)
		// (push E, round 26 A 26.1.1 / 26.1.2) the ones 6A8EB0 (a structure's cells of Red Alert 3) reads
		RA3_KIND_WALL_PIECE,				///< its cells type 10; the first two passes skipped (kindof 152)
		RA3_KIND_CLASSIFY_ENTIRE_FOOTPRINT,	///< a box takes every cell it covers, not only those near their middles (kindof 58)
		RA3_KIND_SCALEABLE_WALL,			///< its cells get 0x400000
		RA3_KIND_CAN_BUILD_ON_WATER,		///< it takes shallow water (type 1)
		RA3_KIND_CAN_BUILD_ON_DEEP_WATER,	///< it takes deep water (type 7)
		RA3_KIND_DO_NOT_CLASSIFY,			///< no cells at all
		RA3_KIND_WALL_HUB,					///< (r28 B 8.10) 713950 item 4: with WALL_PIECE the wall kinds (template +208 0x2000000)
		RA3_KIND_DEBRIS,					///< (P-D R32-30) a collapse debris (BaseCollapsingObject): a bridge breaking under it kills it (rules 4)
		RA3_KIND_CAN_CAPTURE,				///< (S-C1) 7F6DB0: an engineer waits before it takes an enemy building (kindof 70)
		RA3_KIND_EXPANSION_UNIT,			///< (the exit package, R37-26') 7B6A00: a new one gets its exit path only while its AI is idle (kindof 244)
		RA3_KIND_ORE_NODE,					///< (the miner package 2, M2) 696E40: a miner leaving its factory passes its structure cells (kindof 159)
		RA3_KIND_LIMITED_PRODUCTION_AIRCRAFT,	///< (the pad package, R38-11 (3)) 6F48F0 / 723F50: counted against its player's airfields' spots (kindof 266)
		RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES,	///< Uprising Grinder: paths and collides through enemy vehicles without stopping
		/// (E266 12-16, the fifth cycle's no. 2: GARRISON_PARKED; R52TA-9, E2) 71F570: its container takes no one while it is not
		/// parked at its airfield (status 173) (kindof 251; the Century Bomber alone, its two campaign kinds take the KindOf off)
		RA3_KIND_AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED,
		RA3_KIND_EXTRA_COUNT
	};
	Bool hasRA3KindOfExtra( RA3KindOfExtra k ) const { return (m_ra3KindOfExtra & (1u << k)) != 0; }
	/// OpenCNC (Red Alert 3, rules 4, base package 2a M-09; R11.2 (4), E2: the filter 4E39C0 judges an object's every KindOf) all
	/// of its Red Alert 3 KindOfs ("RA3KindOf = <names>": the importer writes the data's, those the engine has not got too; Red
	/// Alert 3 and Uprising): WeaponObjectFilter judges by them under rules 4 (GGC_RA3_KINDOF_OLD=1: not; the victory filters:
	/// always). The bits are the current game's table's (Common/SageEnums.h KindOfNames: Red Alert 3's 284 in 9 words, Uprising's 10)
	enum { RA3_KINDOF_WORDS = 10 };
	Bool hasRA3KindOf() const { return m_hasRA3KindOf; }
	Bool hasRA3KindOfBit( Int bit ) const
		{ return bit >= 0 && bit < RA3_KINDOF_WORDS * 32 && (m_ra3KindOf[bit >> 5] & (1u << (bit & 31))) != 0; }
	/// the bit of a KindOf name in the current game's table, -1: not there
	static Int ra3KindOfBit( const char *name );
	static void parseRA3KindOf( INI* ini, void *instance, void *store, const void* userData );
	/// OpenCNC (Red Alert 3, rules 4, base package 2a M-45; R34-11, E2: 7E43F0) the things its EquivalentTo names ("RA3EquivalentTo =
	/// <names>", the importer): isEquivalentTo takes either one's list under rules 4 (GGC_RA3_EQUIV_OLD=1: not)
	static void parseRA3EquivalentTo( INI* ini, void *instance, void *store, const void* userData );
	/// OpenCNC (Red Alert 3, bridges, commit 1): its FreefallUpdate (BaseInfantry, the King Oni: the original's 7CCCB0
	/// drops it when the bridge under it breaks). A field, not a module: a sleeping update module on every infantry would
	/// change the update heap (the bridge design, commit 1). "RA3Freefall = <InitialVelocity> <Acceleration>
	/// <TerminalVelocity> [<ModelConditionsToSet>...]": the numbers as the data has them (SageReal); nothing reads it yet
	struct RA3Freefall
	{
		Bool has = FALSE;
		Real initialVelocity = 0.0f;
		Real acceleration = 1.0f;
		Real terminalVelocity = 15.0f;
		std::vector<Int> conditions;	///< ModelConditionsToSet: the engine's bits
	};
	const RA3Freefall &getRA3Freefall() const { return m_ra3Freefall; }
	static void parseRA3Freefall( INI* ini, void *instance, void *store, const void* userData );

	/// OpenCNC: native SAGE 2.0 linear weapon slot specifications (eliminates exponential 2^N WeaponSet combinations,
	/// 8-status cap, and 31-upgrade single-mutex limit when evaluated live by WeaponSet::updateWeaponSet).
	struct RA3WeaponSlotEntry
	{
		Int ordering = 0;
		AsciiString weaponName;
		AsciiString upgradeName;
		std::vector<AsciiString> requiredStatuses;
		std::vector<AsciiString> forbiddenStatuses;
	};
	struct RA3WeaponSlotSpec
	{
		Int slotId = 0;
		Bool isTurret = FALSE;
		Bool interleaved = FALSE;
		Int criteria = 0;
		Bool checkCombinedAttached = FALSE;
		std::vector<RA3WeaponSlotEntry> entries;
	};
	const std::vector<RA3WeaponSlotSpec> &getRA3WeaponSlots() const { return m_ra3WeaponSlots; }
	Int getRA3MaxEngineWeaponSlots() const { return m_ra3MaxEngineWeaponSlots; }
	Bool getRA3WeaponSlotChoice() const { return m_ra3WeaponSlotChoice; }
	void clearRA3WeaponSlots() { m_ra3WeaponSlots.clear(); m_ra3WeaponSlotsCopiedFromDefault = FALSE; }
	void addRA3WeaponSlot( const RA3WeaponSlotSpec &spec, Int maxEngineSlots = 3, Bool slotChoice = TRUE );
	static void parseRA3WeaponSlot( INI* ini, void *instance, void *store, const void* userData );
	static void parseRA3WeaponSlotEntry( INI* ini, void *instance, void *store, const void* userData );

	AsciiString getUpgradeCameoName( Int n)const{ return m_upgradeCameoUpgradeNames[n];	}

	const WeaponTemplateSetVector& getWeaponTemplateSets() const {return m_weaponTemplateSets;}

protected:

	//
	// these are NOT publicly available; you should call calcCostToBuild() or calcTimeToBuild()
	// instead, because they will take player handicaps into account.
	//
	Int getBuildCost() const { return m_buildCost; }
	Real getBuildTime() const { return m_buildTime; }
	void validateAudio();
	const AudioEventRTS* getAudio(ThingTemplateAudioType t) const { return m_audioarray.m_audio[t] ? m_audioarray.m_audio[t].Peek() : &s_audioEventNoSound; }
  Bool hasAudio(ThingTemplateAudioType t) const { return m_audioarray.m_audio[t] != nullptr; }

	// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
	/** Table for parsing the object fields */
	// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

	static void parseArmorTemplateSet( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseWeaponTemplateSet( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parsePrerequisites( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseModuleName(INI* ini, void *instance, void* /*store*/, const void* userData);
	static void parseIntList(INI* ini, void *instance, void* store, const void* userData);

	static void parsePerUnitSounds(INI* ini, void *instance, void* store, const void* userData);
	static void parsePerUnitFX(INI* ini, void *instance, void* store, const void* userData);

	static void parseAddModule(INI *ini, void *instance, void *store, const void *userData);
	static void parseRemoveModule(INI *ini, void *instance, void *store, const void *userData);
	static void parseReplaceModule(INI *ini, void *instance, void *store, const void *userData);
	static void parseInheritableModule(INI *ini, void *instance, void *store, const void *userData);
  static void OverrideableByLikeKind(INI *ini, void *instance, void *store, const void *userData);

  static void parseMaxSimultaneous(INI *ini, void *instance, void *store, const void *userData);

	Bool removeModuleInfo(const AsciiString& moduleToRemove, AsciiString& clearedModuleNameOut);

private:
	static const FieldParse s_objectFieldParseTable[];		///< the parse table
	static const FieldParse s_objectReskinFieldParseTable[];		///< the parse table
	static AudioEventRTS s_audioEventNoSound;

private:

	// ---- Strings
	UnicodeString			m_displayName;			///< UI display for onscreen display
	AsciiString				m_nameString;					///< name of this thing template
	AsciiString				m_defaultOwningSide;	///< default owning side (owning player is inferred)
	AsciiString				m_commandSetString;
	AsciiString				m_selectedPortraitImageName;
	AsciiString				m_buttonImageName;
	AsciiString				m_upgradeCameoUpgradeNames[MAX_UPGRADE_CAMEO_UPGRADES];	///< Use these to find the upgrade images to display on the control bar
	AsciiString				m_shadowTextureName;					///< name of texture to use for shadow decal
	AsciiString				m_moduleBeingReplacedName;		///< used only during map.ini loading... name (not tag) of Module being replaced, or empty if not inside ReplaceModule block
	AsciiString				m_moduleBeingReplacedTag;			///< used only during map.ini loading... tag (not name) of Module being replaced, or empty if not inside ReplaceModule block
#ifdef LOAD_TEST_ASSETS
	AsciiString				m_LTAName;
#endif

	// ---- Misc Larger-than-int things
	GeometryInfo			m_geometryInfo;			///< geometry information
	KindOfMaskType		m_kindof;					///< kindof bits
	AudioArray				m_audioarray;
	ModuleInfo				m_behaviorModuleInfo;
	ModuleInfo				m_drawModuleInfo;
	ModuleInfo				m_clientUpdateModuleInfo;

	// ---- Misc Arrays-of-things
	Int											m_skillPointValues[LEVEL_COUNT];
	Int											m_experienceValues[LEVEL_COUNT];		///< How much I am worth at each experience level
	Int											m_experienceRequired[LEVEL_COUNT];	///< How many experience points I need for each level

	//Code renderer handles these states now.
	//AsciiString							m_inventoryImage[ INV_IMAGE_NUM_IMAGES ];  ///< portrait inventory pictures

	// TheSuperHackers @bugfix Caball009/xezon 06/07/2025 No longer copy SparseMatchFinder to prevent copied instances linking to unrelated data.
	// This avoids mismatching in certain maps, for example those that spawn units with veterancy.
	typedef SparseMatchFinder<WeaponTemplateSet, WeaponSetFlags, SparseMatchFinderFlags_NoCopy> WeaponTemplateSetFinder;
	typedef SparseMatchFinder<ArmorTemplateSet, ArmorSetFlags, SparseMatchFinderFlags_NoCopy> ArmorTemplateSetFinder;

	// ---- STL-sized things
	std::vector<ProductionPrerequisite>	m_prereqInfo;				///< the unit Prereqs for this tech
	std::vector<AsciiString>						m_buildVariations;	/**< if we build a unit of this type via script or ui, randomly choose one
																														of these templates instead. (doesn't apply to MapObject-created items) */
	WeaponTemplateSetVector							m_weaponTemplateSets;					///< our weaponsets
	WeaponTemplateSetFinder							m_weaponTemplateSetFinder;		///< helper to allow us to find the best sets, quickly
	ArmorTemplateSetVector							m_armorTemplateSets;	///< our armorsets
	ArmorTemplateSetFinder							m_armorTemplateSetFinder;		///< helper to allow us to find the best sets, quickly
	PerUnitSoundMap											m_perUnitSounds;					///< An additional set of sounds that only apply for this template.
	PerUnitFXMap												m_perUnitFX;									///< An additional set of fx that only apply for this template.

	// ---- Pointer-sized things
	ThingTemplate*				m_nextThingTemplate;
	const ThingTemplate*	m_reskinnedFrom;									///< non nullptr if we were generated via a reskin
	const Image *					m_selectedPortraitImage;		/// portrait image when selected (to display in GUI)
	const Image	*					m_buttonImage;

	// ---- Real-sized things
	Real					m_fenceWidth;								///< Fence width for fence type objects.
	Real					m_fenceXOffset;							///< Fence X offset for fence type objects.
	Real					m_visionRange;								///< object "sees" this far around itself
	Real					m_shroudClearingRange;				///< Since So many things got added to "Seeing" functionality, we need to split this part out.
	Real					m_shroudRevealToAllRange;			///< When > zero, the shroud gets revealed to all players.
	Real					m_placementViewAngle;				///< when placing buildings this will be the angle of the building when "floating" at the mouse
	Real					m_factoryExitWidth;					///< when placing buildings this will be the width of the reserved exit area on the right side.
	Real					m_factoryExtraBibWidth;					///< when placing buildings this will be the width of the reserved exit area on the right side.
	Real					m_buildTime;									///< Seconds to build
	Real					m_assetScale;
	Real					m_instanceScaleFuzziness; ///< scale randomization tolerance to init for each Drawable instance,
	Real					m_shadowSizeX;				///< world-space extent of decal shadow texture
	Real					m_shadowSizeY;				///< world-space extent of decal shadow texture
	Real					m_shadowOffsetX;			///< world-space offset of decal shadow texture
	Real					m_shadowOffsetY;			///< world-space offset of decal shadow texture

	// ---- Int-sized things
	Int						m_energyProduction;						///< how much Energy this takes (negative values produce Energy, rather than consuming it)
	Int						m_energyBonus;								///< how much extra Energy this produces due to the upgrade
	Color					m_displayColor;								///< for the editor display color
	UnsignedInt		m_occlusionDelay;							///< delay after object creation before building occlusion is allowed.
  NameKeyType   m_maxSimultaneousLinkKey;     ///< If this is not NAMEKEY_INVALID, it indicates that all the templates which have the same name key should be counted as the same "type" when looking at getMaxSimultaneousOfType().

	// ---- Short-sized things
	UnsignedShort		m_templateID;									///< id for net (etc.) transmission purposes
	UnsignedShort		m_buildCost;									///< money to build (0 == not buildable)
	UnsignedShort		m_refundValue;								///< custom resale value, if sold. (0 == use default)
	UnsignedShort		m_threatValue;								///< Threat map info
	UnsignedShort		m_maxSimultaneousOfType;			///< max simultaneous of this unit we can have (per player) at one time. (0 == unlimited)

	// ---- Bool-sized things
  Bool          m_maxSimultaneousDeterminedBySuperweaponRestriction; ///< If true, override value in m_maxSimultaneousOfType with value from GameInfo::getSuperweaponRestriction()
	Bool					m_isPrerequisite;							///< Is this thing considered in a prerequisite for any other thing?
	Bool					m_isBridge;										///< True if this model is a bridge.
 	Bool					m_isBuildFacility;						///< is this the build facility for something? (calculated based on other template's prereqs)
	Bool					m_isTrainable;								///< Whether or not I can even gain experience
	Bool          m_enterGuard;									///< Whether or not I can enter objects when guarding
	Bool          m_hijackGuard;								///< Whether or not I can hijack objects when guarding
	Bool					m_isForbidden;								///< useful when overriding in <mapfile>.ini
	Bool					m_armorCopiedFromDefault;
	Bool					m_weaponsCopiedFromDefault;

	// ---- Byte-sized things
	Byte					m_radarPriority;						///< does object appear on radar, and if so at what priority
	Byte					m_transportSlotCount;				///< how many "slots" we take in a transport (0 == not transportable)
	Byte					m_buildable;								///< is this thing buildable at all?
	Byte					m_buildCompletion;					///< how the units come into the world when build is complete
	Byte					m_editorSorting;						///< editor sorting type, see EditorSortingType enum
	Byte					m_structureRubbleHeight;
	Byte					m_shadowType;								///< settings which determine the type of shadow rendered
	Byte					m_moduleParsingMode;
	UnsignedByte	m_crusherLevel;							///< crusher > crushable level to actually crush
	UnsignedByte	m_crushableLevel;						///< Specifies the level of crushability (must be hit by a crusher greater than this to crush me).
	std::vector<RA3ExtraCrush> m_ra3ExtraCrush;	///< OpenCNC (Red Alert 3): getRA3ExtraCrush
	std::vector<Coord3D> m_ra3ContactPoints;	///< OpenCNC (Red Alert 3): getRA3ContactPoints
	Int m_ra3CrushKillDelayMs;		///< OpenCNC (Red Alert 3): getRA3CrushKillDelayMs
	Bool m_ra3CrushDirectionCheck;	///< OpenCNC (Red Alert 3): getRA3CrushDirectionCheck
	Bool m_ra3VehicleStyleCrush;	///< OpenCNC (Red Alert 3): getRA3VehicleStyleCrush
	Bool m_ra3AllowAllyCrush;		///< OpenCNC (Red Alert 3): getRA3AllowAllyCrush
	Bool m_ra3CrushAllies;			///< OpenCNC (Red Alert 3): getRA3CrushAllies
	const WeaponTemplate *m_ra3CrushWeapon;	///< OpenCNC (Red Alert 3): getRA3CrushWeapon
	Bool m_ra3CrushWhileStationary;	///< OpenCNC (Red Alert 3): getRA3CrushWhileStationary
	std::vector<RA3ExtraCrushDelay> m_ra3ExtraCrushDelays;	///< OpenCNC (Uprising, RU1-03): getRA3ExtraCrushDelays
	Bool m_ra3CannotCrushTarget;	///< OpenCNC (Uprising): getRA3CannotCrushTarget
	Bool m_ra3CrushAircraftWhileStationary;	///< OpenCNC (Uprising): getRA3CrushAircraftWhileStationary
	Bool m_ra3ShouldSquishOnCollide;	///< OpenCNC (Uprising, RU1-03): getRA3ShouldSquishOnCollide
	Bool m_ra3DecelerateForAllCollides;	///< OpenCNC (Uprising, RU1-03): getRA3DecelerateForAllCollides
	Real m_ra3MinCrushVelocity;		///< OpenCNC (Red Alert 3): getRA3MinCrushVelocity
	std::vector<std::pair<AsciiString, AsciiString> > m_ra3Eva;	///< OpenCNC (Red Alert 3): getRA3Eva
	AsciiString m_ra3QueueType;		///< OpenCNC (Red Alert 3): getRA3QueueType
	AsciiString m_ra3ButtonImage;	///< OpenCNC (Red Alert 3): getRA3ButtonImage
	AsciiString m_ra3Portrait;		///< OpenCNC (Red Alert 3): getRA3Portrait
	Real m_ra3HealthBoxHeight;		///< OpenCNC (Red Alert 3, R10.2): getRA3HealthBoxHeight
	Real m_ra3HealthBoxOffset;		///< OpenCNC (rules 4, E273 12-18, HEALTHBOX_OFFSET: 5277A0 +0xC0 HealthBoxHeightOffset, default 10)
	Int m_ra3SubGroupPriority;		///< OpenCNC (Red Alert 3, R11.3): getRA3SubGroupPriority
	Int m_ra3PathPriority;			///< OpenCNC (Red Alert 3, rules 4 M3 commit D): getRA3PathPriority
	UnsignedInt m_ra3MaxSimultaneousOfType;	///< OpenCNC (Red Alert 3, XSD fixes package 1): getRA3MaxSimultaneousOfType
	UnsignedInt m_ra3RefundValue;			///< OpenCNC (Red Alert 3, XSD fixes package 1): getRA3RefundValue
	Real m_ra3VisionScanMultiplier;		///< OpenCNC (Red Alert 3, S-D): getRA3VisionScanMultiplier
	Int m_ra3UnitCategory;				///< OpenCNC (RA3/EP1 GameObject/@UnitCategory, +356: -1 NONE, 0 STRUCTURE, 1 INFANTRY, 2 VEHICLE, 3 AIRCRAFT)
	Int m_ra3WeaponCategory;			///< OpenCNC (RA3/EP1 GameObject/@WeaponCategory, +360: -1 NONE, 0 GUN, 1 BLAST, 2 CANNON, 3 MISSILE, 4 LIGHTNING, 5 RADIATION)
	Int m_ra3ExperienceLevels;			///< OpenCNC (Red Alert 3, rules 4, XP-1): getRA3ExperienceLevels
	Real m_ra3JustBuiltTime;			///< OpenCNC (Red Alert 3, rules 4, E148 GOA-1): getRA3JustBuiltTime
	Int m_ra3StartExperience;			///< OpenCNC (Red Alert 3, rules 4, E151 XP-4): getRA3StartExperience
	Bool m_ra3StoreTemplateID;			///< OpenCNC (Red Alert 3, rules 4, E241 BOMBARD_PLAYER_STORE): hasRA3StoreTemplateID
	Bool m_ra3ConsumeStoreItem;			///< OpenCNC (Red Alert 3, rules 4, E257 STORE_CONSUME): hasRA3ConsumeStoreItem
	AsciiString m_ra3UnitIntroVideo;	///< OpenCNC (Red Alert 3, R11.3): getRA3UnitIntroVideo
	AsciiString m_ra3UnitIntroAudio;	///< OpenCNC (Red Alert 3, R11.3): getRA3UnitIntroAudio
	UnsignedInt m_ra3KindOfExtra;		///< OpenCNC (Red Alert 3, rules 4 M3): hasRA3KindOfExtra
	UnsignedInt m_ra3KindOf[RA3_KINDOF_WORDS];	///< OpenCNC (Red Alert 3, base package 2a M-09): hasRA3KindOfBit
	Bool m_hasRA3KindOf;				///< OpenCNC (base package 2a M-09): an RA3KindOf line was read
	std::vector<AsciiString> m_ra3EquivalentTo;	///< OpenCNC (Red Alert 3, base package 2a M-45): isEquivalentTo
	RA3Freefall m_ra3Freefall;			///< OpenCNC (Red Alert 3, bridges): getRA3Freefall
	std::vector<RA3WeaponSlotSpec> m_ra3WeaponSlots;	///< OpenCNC: native SAGE 2.0 linear weapon slots
	Int m_ra3MaxEngineWeaponSlots;		///< OpenCNC: max engine slots available for native evaluation (3 or 12)
	Bool m_ra3WeaponSlotChoice;			///< OpenCNC: whether secondary slots keep alternative weapon entries
	Bool m_ra3WeaponSlotsCopiedFromDefault;	///< OpenCNC: clears inherited native weapon slots on override


};

//-----------------------------------------------------------------------------
//           Inlining
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
//           Externals
//-----------------------------------------------------------------------------
