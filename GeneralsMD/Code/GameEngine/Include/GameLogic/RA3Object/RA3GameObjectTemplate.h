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

// FILE: RA3GameObjectTemplate.h ///////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 game object's template has beyond Zero Hour's ThingTemplate
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/ThingTemplate.h"
#include "Common/SparseMatchFinder.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/RA3Object/RA3CrusherInfo.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectResourceInfo.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/RA3Object/RA3VisionInfo.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

//-------------------------------------------------------------------------------------------------
/** A SAGE 2 object's own template data, on its ThingTemplate (ThingTemplate::getExtension) */
//-------------------------------------------------------------------------------------------------
class RA3GameObjectTemplate : public ThingTemplateExtension
{
	friend class SageBinaryBinder;

public:

	/// a template's; one with nothing set for one of Zero Hour's
	static const RA3GameObjectTemplate &of(const ThingTemplate *tt);
	/// (7DF770, E1) what a script has made of it, else the data's Buildable
	static BuildableStatus buildableOf(const ThingTemplate *tt);
	static Bool has(const ThingTemplate *tt) { return tt != nullptr && tt->getExtension() != nullptr; }
	/// a template's, made when it has none
	static RA3GameObjectTemplate &make(ThingTemplate *tt);

	virtual ThingTemplateExtension *clone() const override { return NEW RA3GameObjectTemplate(*this); }
	virtual void setCopiedFromDefault() override { m_weaponSlotsCopiedFromDefault = TRUE; }
	virtual const WeaponTemplateSet *findWeaponTemplateSet(const WeaponSetFlags &t) const override;
	virtual Bool canPossiblyHaveAnyWeapon() const override;
	virtual Bool namesEquivalent(const AsciiString &name) const override;
	virtual void takeBaseData(const ThingTemplateBaseData &base) override;
	virtual Bool calcCostToBuild(const Player *player, Int &cost) const override;
	virtual Bool calcTimeToBuild(const Player *player, Int &frames) const override;
	/// gives the ThingTemplate the values that code shared with Zero Hour reads there
	void applyToEngine(ThingTemplate &tt) const;

	/// the INI lines of an object that are these data's ("RA3QueueType = ..."), read with ThingTemplate's own
	static const FieldParse *getFieldParse() { return s_fieldParseTable; }

	const RA3CrusherInfo &getCrusherInfo() const { return m_crusherInfo; }
	const RA3GeometryInfo &getGeometryInfo() const { return m_geometryInfo; }
	/// nullptr: it is not put down and has no area
	const RA3ProjectedBuildabilityInfo *getProjectedBuildability() const { return m_hasProjectedBuildability ? &m_projectedBuildability : nullptr; }
	const RA3VisionInfo &getVisionInfo() const { return m_visionInfo; }
	const RA3ObjectResourceInfo &getResourceInfo() const { return m_resourceInfo; }

	/// what the announcer says about it (EvaEventArray): the EvaEvents by their type (dieOwner, damagedOwner,
	/// productionStarted...; a type may have several)
	const std::vector<std::pair<AsciiString, AsciiString> > &getEva() const { return m_eva; }
	Bool hasEva(const char *type) const;

	/// the build queue it is made in (ProductionQueueType MAIN_STRUCTURE, OTHER_STRUCTURE, INFANTRY, VEHICLE, AIRCRAFT,
	/// WATERCRAFT), its button's and its portrait's images (PackedTextureImages); empty if none
	const AsciiString &getQueueType() const { return m_queueType; }
	const AsciiString &getButtonImageName() const { return m_buttonImage; }
	const AsciiString &getPortraitName() const { return m_portrait; }
	/// how high its health bar is (the top of the highest of its shapes); 0: the geometry's; the offset: 5277A0 +0xC0
	Real getHealthBoxHeight() const { return m_healthBoxHeight; }
	Real getHealthBoxOffset() const { return m_healthBoxOffset; }
	/// SubGroupPriority: its place among the kinds selected together (the lower first)
	Int getSubGroupPriority() const { return m_subGroupPriority; }
	/// PathPriority (template +0x12C: the larger goes on in 786210; the XSD's default 25, BaseVehicle 30)
	Int getPathPriority() const { return m_pathPriority; }
	/// MaxSimultaneousOfType (commandos, superweapons, the Japanese superweapons' cores: 1 each); 0: none given. The engine's
	/// own stays unwritten; Player::canBuildMoreOfType takes this one under rules 4
	UnsignedInt getMaxSimultaneousOfType() const { return m_maxSimultaneousOfType; }
	/// +356: -1 NONE, 0 STRUCTURE, 1 INFANTRY, 2 VEHICLE, 3 AIRCRAFT
	Int getUnitCategory() const { return m_unitCategory; }
	/// +360: -1 NONE, 0 GUN, 1 BLAST, 2 CANNON, 3 MISSILE, 4 LIGHTNING, 5 RADIATION
	Int getWeaponCategory() const { return m_weaponCategory; }
	/// IsTrainable: it gains experience (its levels: RA3ExperienceLevelStore)
	Bool isTrainable() const { return m_isTrainable; }
	/// what it makes; negative: what it uses. The bonus: of RA3PowerUpgrade
	Int getEnergyProduction() const { return m_energyProduction; }
	Int getEnergyBonus() const { return m_energyBonus; }
	Int getTransportSlotCount() const { return m_transportSlotCount; }
	/// (GOA-1) JustBuiltTime in seconds; 0: none given. ProductionUpdate holds a new unit trunc(x 15) frames from its exit
	/// (CSE_RA3_JUSTBUILT_HELD_OLD)
	Real getJustBuiltTime() const { return m_justBuiltTime; }
	Real getCaptureTime() const { return m_captureTime; }
	/// ReinvisibilityDelay in seconds
	Real getReinvisibilityDelay() const { return m_reinvisibilityDelay; }
	/// HasFiredRecentlyTime in seconds (template +356, 7183F0)
	Real getFiredRecentlyTime() const { return m_firedRecentlyTime; }

	/// native 256-bit ObjectStatus state: whether it has it, the statuses mapped to WEAPONSET_STATUS_1..8, those active on
	/// creation, and those of the first list that only rules 4 takes
	Bool hasObjectStatuses() const { return m_hasObjectStatuses; }
	const std::vector<AsciiString> &getWeaponStatusSlots() const { return m_weaponStatusSlots; }
	const std::vector<AsciiString> &getInitialStatuses() const { return m_initialStatuses; }
	const std::vector<AsciiString> &getRules4Statuses() const { return m_rules4Statuses; }

	/// UnitIntro: the movie (Data\Movies\<name>.vp6) and its AudioEvent; empty if none
	const AsciiString &getUnitIntroVideo() const { return m_unitIntroVideo; }
	const AsciiString &getUnitIntroAudio() const { return m_unitIntroAudio; }

	/// (Red Alert 3, rules 4 M3) KindOfs the engine has not got that are often asked for: a mask made with m_kindOf from the
	/// same names (setKindOf), so a check needs no name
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
		RA3_KIND_HARVESTABLE,				///< Command & Conquer 3, 686B90: a crystal (kindof 216)
		RA3_KIND_TIBERIUM_FIELD,			///< the same: a Tiberium field (kindof 115)
		/// (E266 12-16, the fifth cycle's no. 2: GARRISON_PARKED; R52TA-9, E2) 71F570: its container takes no one while it is not
		/// parked at its airfield (status 173) (kindof 251; the Century Bomber alone, its two campaign kinds take the KindOf off)
		RA3_KIND_AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED,
		RA3_KIND_CAN_SHOOT_OVER_WALLS,		///< Command & Conquer 3, 70D0CF / 707FEE: its view test (kindof 219)
		RA3_KIND_LINE_OF_SIGHT_IGNORES_BUILDINGS,	///< the same, 70D170 (kindof 257)
		RA3_KIND_WALL_SEGMENT,				///< the same, 707FEE: a wall (kindof 190)
		RA3_KIND_EXTRA_COUNT
	};
	Bool hasKindOfExtra(RA3KindOfExtra k) const { return (m_kindOfExtra & (1u << k)) != 0; }

	/// (M-09; 4E39C0 judges an object's every KindOf) all of its Red Alert 3 KindOfs, those the engine has not got too:
	/// WeaponObjectFilter judges by them under rules 4 (CSE_RA3_KINDOF_OLD=1: not; the victory filters: always). The bits are
	/// the current game's table's (Common/SageEnums.h KindOfNames: Red Alert 3's 284 in 9 words, Uprising's 10)
	enum { KINDOF_WORDS = 11 };
	static Bool cc3KindOfModelCondOn();
	Bool hasKindOf() const { return m_hasKindOf; }
	Bool hasKindOfBit(Int bit) const
		{ return bit >= 0 && bit < KINDOF_WORDS * 32 && (m_kindOf[bit >> 5] & (1u << (bit & 31))) != 0; }
	/// (12-24, the map scan) the same in every game, by its own table: Command & Conquer 3's data asks for kinds by its numbers
	Bool hasGameKindOfBit(Int bit) const
		{ return bit >= 0 && bit < KINDOF_WORDS * 32 && (m_gameKindOf[bit >> 5] & (1u << (bit & 31))) != 0; }
	/// the bit of a KindOf name in Red Alert 3's canonical table (or the current game's standalone table), -1: not there
	static Int kindOfBit(const char *name);
	/// the bit of a KindOf name in the current Sage::KindOfNames table (even in dual-game mode), -1: not there
	static Int gameKindOfBit(const char *name);
	/// whether a template has a KindOf the engine has under another name or not at all (SHIP, FS_WAR_FACTORY...)
	static Bool isNamedKindOf(const ThingTemplate *tt, const char *name) { return of(tt).hasKindOfBit(kindOfBit(name)); }
	/// all of its KindOfs by name, in place of the ones it has (a name the game has not got is left out)
	void setKindOf(const std::vector<AsciiString> &names);

	/// native linear weapon slots (no 2^N WeaponSet combinations, no 8-status cap, evaluated by RA3WeaponSet)
	struct WeaponSlotEntry
	{
		Int ordering = 0;
		AsciiString weaponName;
		AsciiString upgradeName;
		std::vector<AsciiString> requiredStatuses;
		std::vector<AsciiString> forbiddenStatuses;
	};
	struct WeaponSlotSpec
	{
		Int slotId = 0;
		Bool isTurret = FALSE;
		Bool interleaved = FALSE;
		Int criteria = 0;
		Bool checkCombinedAttached = FALSE;
		std::vector<WeaponSlotEntry> entries;
	};
	const std::vector<WeaponSlotSpec> &getWeaponSlots() const { return m_weaponSlots; }
	Int getMaxEngineWeaponSlots() const { return m_maxEngineWeaponSlots; }
	Bool getWeaponSlotChoice() const { return m_weaponSlotChoice; }
	void addWeaponSlot(const WeaponSlotSpec &spec, Int maxEngineSlots, Bool slotChoice);

private:

	RA3ProjectedBuildabilityInfo &makeProjectedBuildability() { m_hasProjectedBuildability = TRUE; return m_projectedBuildability; }

	static const FieldParse s_fieldParseTable[];
	static void parseWeaponSlot(INI *ini, void *instance, void *store, const void *userData);
	static void parseWeaponSlotEntry(INI *ini, void *instance, void *store, const void *userData);
	static void parseEva(INI *ini, void *instance, void *store, const void *userData);
	static void parseContactPoint(INI *ini, void *instance, void *store, const void *userData);
	static void parseKindOf(INI *ini, void *instance, void *store, const void *userData);
	static void parseEquivalentTo(INI *ini, void *instance, void *store, const void *userData);

	typedef std::vector<RA3WeaponTemplateSet> RA3WeaponTemplateSetVector;
	typedef SparseMatchFinder<RA3WeaponTemplateSet, WeaponSetFlags, SparseMatchFinderFlags_NoCopy> RA3WeaponTemplateSetFinder;

	RA3WeaponTemplateSetVector m_weaponTemplateSets;
	RA3WeaponTemplateSetFinder m_weaponTemplateSetFinder;

	RA3CrusherInfo m_crusherInfo;
	RA3GeometryInfo m_geometryInfo;
	RA3VisionInfo m_visionInfo;
	RA3ProjectedBuildabilityInfo m_projectedBuildability;
	Bool m_hasProjectedBuildability = FALSE;
	RA3ObjectResourceInfo m_resourceInfo;

	std::vector<std::pair<AsciiString, AsciiString> > m_eva;
	AsciiString m_queueType;
	AsciiString m_buttonImage;
	AsciiString m_portrait;
	AsciiString m_unitIntroVideo;
	AsciiString m_unitIntroAudio;
	Real m_healthBoxHeight = -1.0f;
	Real m_healthBoxOffset = 10.0f;
	Int m_subGroupPriority = 500;
	Int m_pathPriority = 25;
	UnsignedInt m_maxSimultaneousOfType = 0;
	Int m_unitCategory = -1;
	Int m_weaponCategory = -1;
	Int m_energyProduction = 0;
	Int m_energyBonus = 0;
	UnsignedByte m_transportSlotCount = 0;
	Bool m_isTrainable = FALSE;
	Real m_justBuiltTime = 0.0f;
	Real m_captureTime = 0.0f;
	Real m_reinvisibilityDelay = 0.5f;
	Real m_firedRecentlyTime = 2.0f;
	std::vector<AsciiString> m_weaponStatusSlots;
	std::vector<AsciiString> m_initialStatuses;
	std::vector<AsciiString> m_rules4Statuses;
	std::vector<AsciiString> m_equivalentTo;	///< (M-45) isEquivalentTo
	UnsignedInt m_kindOf[KINDOF_WORDS] = {};
	UnsignedInt m_gameKindOf[KINDOF_WORDS] = {};	///< hasGameKindOfBit
	UnsignedInt m_kindOfExtra = 0;		///< made with m_kindOf
	Bool m_hasKindOf = FALSE;
	Bool m_hasObjectStatuses = FALSE;
	std::vector<WeaponSlotSpec> m_weaponSlots;
	Int m_maxEngineWeaponSlots = 3;				///< engine slots the native evaluation may use (3 or 12)
	Bool m_weaponSlotChoice = TRUE;				///< whether secondary slots keep alternative weapon entries
	Bool m_weaponSlotsCopiedFromDefault = FALSE;	///< the first slot added clears the inherited ones
};

//-------------------------------------------------------------------------------------------------
/** The game objects' templates by name. Each is kept by its ThingTemplate, so it goes when that one goes, and an override's or
	a copy's is its own: the store keeps no second list */
//-------------------------------------------------------------------------------------------------
class RA3GameObjectStore : public SubsystemInterface
{
public:
	virtual void init() override { }
	virtual void reset() override { }
	virtual void update() override { }

	/// nullptr: no object of that name, or one of Zero Hour's
	const RA3GameObjectTemplate *findGameObjectTemplate(const AsciiString &name) const;
	/// the object of that name and its template, made if there is none; nullptr: it can not be made
	RA3GameObjectTemplate *createOrFind(const AsciiString &name, ThingTemplate *&thing);
	/// how many objects have one
	Int getTemplateCount() const;
};

extern RA3GameObjectStore *TheRA3GameObjectStore;
