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
// WeaponEffect.h -- what a weapon does where it hits, as a list of effects.
//
// Firing (range, aim, turret, delays, clips, projectile flight) is the same for
// every weapon. When the shot lands -- at once, after a delay, or when its
// projectile detonates -- the weapon runs its list of effects:
//
//   Standard      the engine weapon's own fields: PrimaryDamage/Radius,
//                 SecondaryDamage/Radius, DamageType, DeathType, shock wave, ...
//                 (a weapon without Effect blocks runs exactly this, as before)
//   Damage        Red Alert 3 DamageNugget: Amount, Radius, MinRadius, TaperOff (the damage at the edge of
//                 Radius, falling linearly from Amount at MinRadius; < 0: none), Arc (degrees about the
//                 shooter's facing; ArcInverted), DamageType, DeathType, Filter (who it hurts), Scalar
//                 (DamageScalarDetails: "Scalar = 50% <filter>", as many as there are); times the shooter's
//                 damage bonus (a projectile's: its launcher's DAMAGE_MULT modifiers)
//   LineDamage    Red Alert 3 LineDamageNugget: Damage (no radius, no taper) on everything within Width / 2
//                 of a line from the shooter towards the target: Dynamic (as long as the distance to the
//                 target, and OverShoot beyond) or Radius long; OffsetAngle (degrees), LeadIn, LeadOut
//   Shock         Red Alert 3 MetaImpactNugget: infantry within Radius thrown away from the hit (Amount: the
//                 speed a second at the centre, TaperOff: the fraction left at the edge, ZMult: upwards), Arc,
//                 ArcInverted, Filter; down (DISABLED_PARALYZED) for the flight, StunTime and StandTime
//                 (1 s, 1.5 s); SkipStunned: not those already down
//   Paralyze      Red Alert 3 ParalyzeNugget: disabled (Type = EMP | PARALYZED | UNMANNED | HELD) for
//                 Duration ms, or no longer (Remove = type); Radius, Arc, Filter, FX (on each one)
//   AttributeModifier  Red Alert 3 AttributeModifierNugget: a modifier (Modifier = name of the AttributeModifier
//                 asset) on each object within Radius (or the target) that Arc and Filter take, OwnerModifier on
//                 the shooter when it reached one (RA3AttributeModifierPool)
//   OCL           Red Alert 3 WeaponOCLNugget: an ObjectCreationList (OCL = name) at the shooter, or AtTarget
//                 (the target's middle); what it makes gives its experience to the shooter, a Prism node
//                 (RA3ScatterUpdate) does not fire again at the target
//   Delayed       Red Alert 3 nuggets with DelayTimeSeconds: another weapon's effects (Weapon = name) at
//                 the same place Delay ms later (through the WeaponStore's delayed damage)
//   Upgraded      Red Alert 3 nuggets with a RequiredUpgrade: another weapon's effects (Weapon = name) at the same
//                 place, if the shooter (or its player) has one of the upgrades (Upgrade = names), R6.7 (6)
//   Warhead       Red Alert 3 ProjectileNugget's warhead: runs another weapon's effects
//                 at the same place (Weapon = name); Filter: only against a targeted object it takes
//   Suppression   Command & Conquer 3 SuppressionNugget: Amount for Duration seconds to the CC3SuppressionUpdate of each
//                 object within Radius (or the target) that Filter takes (multi-game 1.3.14)
//   SpecialPower  Command & Conquer 3 SpecialPowerNugget: the shooter uses its power (Power = name) at the unit it hits,
//                 which Filter takes, when the power is ready (the Mastermind's mind control; multi-game 1.3.17b)
//   InformTarget  Red Alert 3 InformTargetNugget (read; nothing uses it yet)
//   FX            an FXList where the shot lands (Red Alert 3: the warhead's FireFX, the impact);
//                 for the eye only (FXList = name)
//   Laser         Red Alert 3 ActivateLaserNugget: the shooter's beam of that id (LaserState and
//                 LaserDraw) to the target for a while; for the eye only (LaserId, Lifetime, OverShoot)
//   Attach        Red Alert 3 AttachNugget: the shooter onto the one it hits, which Filter takes (its
//                 RA3AttachUpdate: the terror drone into a vehicle, the burst drone onto one), R5.9
//   DamageContained  Red Alert 3 DamageContainedNugget: Amount to at most MaxUnits of those inside (Inside: which) of
//                 what it hits within Radius (Filter: which containers), R5.10
//   LiftObject    Red Alert 3 ActivateLiftObjectNugget: the shooter's RA3LiftObjectUpdate holds the target for Lifetime
//                 ms (Yuriko), R5.10
//   GrapplingHook Red Alert 3 GrapplingHookNugget: the shooter's RA3GrapplingHookUpdate hooks the target (the
//                 Apocalypse's harpoon), R5.10
//   ActivateSweep Red Alert 3 ActivateLinearDamageNugget / ActivateCircularDamageNugget: the shooter's
//                 RA3SweepDamageUpdate of that Shape (LINE: towards where it fired, CIRCLE) for Lifetime ms (the Dolphin's
//                 sonar, the Stingray's Tesla nova), R5.10
//   SecondaryDamage Red Alert 3 SecondaryDamageNugget: Amount of cold (falling to TaperOff at Radius) into the
//                 RA3SecondaryDamageTracker of what it hits, which Filter takes (the Cryocopter's beam), R5.10
//   Attach's Radius: fired at a place, onto the nearest within it (the magnetic bomb), R5.10
// (Damage's MaxHealthPercent: a part of the victim's full health instead of Amount, StripMaxHealthPercentNugget)
//
// In INI, inside a Weapon block:
//   Effect = Damage
//     Amount = 60
//     Radius = 0
//     DamageType = CANNON
//     DeathType = EXPLODED
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Common/KindOf.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/Damage.h"

#include <utility>
#include <vector>

class INI;
class Object;
class WeaponTemplate;
class WeaponBonus;
struct Coord3D;
struct RA3FixedVictim;	// OpenCNC (rules 4, E205 12-08, 8f-2: DELAY_VICTIMS) Weapon.h
namespace Sage { struct BinaryWeaponEffectSpec; struct BinaryWeaponNuggetCheckSpec; }

/// one landing shot
struct WeaponHit
{
	const WeaponTemplate *weapon;   ///< whose effects run (a warhead's, for a Warhead effect)
	ObjectID sourceID;
	ObjectID victimID;              ///< the targeted object, or INVALID_ID for a position
	/// (test9) the object the weapon was fired at, also when its damage is centred on the shooter
	/// (DamageDealtAtSelfPosition: victimID is then none): RadiusDamageAffects always lets it be reached, as the
	/// targeted object (test9.3: a Peacekeeper force-firing at its own Peacekeeper hurts and throws it)
	ObjectID intendedID = INVALID_ID;
	/// (IDA round 15, 15.6.3) fired in a forced attack: RadiusDamageAffects' relationships do not hold anyone back (the
	/// shooter itself still needs SELF)
	Bool forced = FALSE;
	const Coord3D *pos;
	const WeaponBonus *bonus;
	Bool isProjectileDetonation;
	Int depth;                      ///< warhead nesting
};

/** Red Alert 3's ObjectFilter (a nugget's SpecialObjectFilter, DamageScalarDetails, ScatterRadiusVsType):
	* which objects something applies to. In INI, the rest of a line:
	*   <ALL | ANY | NONE> [KINDOF | +KINDOF | -KINDOF | ALLIES | ENEMIES | NEUTRAL | SAME_PLAYER |
	*                       +STATUS:X | -STATUS:X | +THING:Name | -THING:Name | +CONDITION:X | -CONDITION:X] ...
	* KindOfs with or without '+' are included, with '-' excluded. With included KindOfs an object needs one
	* of them (whatever the rule); without, ALL and ANY take everything and NONE nothing. Excluded KindOfs,
	* -STATUS and -THING always reject; relationships (to the source's player): when any is given, only those;
	* among them +THING always accepts; +STATUS must all be set. Names the engine does not know are left out, but
	* for statuses: those are Red Alert 3's (RA3WeaponStatuses: VEHICLE_ATTACHED...), R5.9. +CONDITION: model conditions
	* the object's drawable must all show, -CONDITION: any rejects (R5.13: ScatterRadiusVsType's RequiredModelConditions,
	* the shrunk targets of the Shrink ray).
	* (R11.2 (1)) Red Alert 3 and Uprising: the original's seven steps (the user's ObjectFilter notes, O-I05). 1 the
	* relationships (when any is given) reject the others; 2 +THING accepts; 3 -THING rejects; 4 an excluded KindOf
	* rejects; 5 by the rule: ALL goes on whatever the KindOfs, ANY needs one of the included KindOfs (none included:
	* rejects), UNPARSED rejects, NONE needs one of the included KindOfs too (none included: rejects; the original's
	* "the same KindOfs" would leave its 57 filters with included KindOfs, the dogs' bark's INFANTRY among them, taking
	* nothing: kept as before until the original's code shows what they do); 6 +STATUS: one of them is enough;
	* 7 -STATUS: any rejects; then +CONDITION / -CONDITION. GGC_RA3_FILTER_OLD=1, and the other games: as before.
	* (R11.2 (4), IDA round 5: 0x4DFF50, 0x4DC740, 0x4E39C0) NONE needs all the included KindOfs (the object may have
	* more); +THING takes the thing or one equivalent to it (ThingTemplate::isEquivalentTo), and the statuses (6, 7) still
	* count after it. GGC_RA3_FILTER2_OLD=1: as R11.2 (1) (NONE: one of them; +THING accepts outright). */
class WeaponObjectFilter
{
public:
	enum Rule { RULE_ALL, RULE_ANY, RULE_NONE, RULE_UNPARSED };

	WeaponObjectFilter();
	/// reads the rest of the INI line
	void parse(INI *ini);
	/// reads space-separated filter tokens directly
	void parseString(const char *text);
	/// whether `victim` passes (relationships from `source`, which may be null)
	Bool matches(const Object *victim, const Object *source, Bool ignoreRelationship = FALSE) const;
	/// OpenCNC (rules 4, Phase 1C REGISTERED_OBJSET / GIFT: 0x4FBA30 / 0x4E9D10, E1 + E2): player-sourced filter test
	Bool matchesForPlayer(const Object *victim, const class Player *sourcePlayer) const;
	/// OpenCNC (rules 4, Phase 1B-1 PARKING_DOORS_FILTER: 0x4DFF50 Template_eitherList, E1 + E2): template-level filter test
	Bool matchesTemplate(const class ThingTemplate *vt, const class Player *victimPlayer, const Object *source) const;
	Bool isSet() const { return m_set; }
	/// (rules 4, E91 11-29, GD-6) its relationships: 1 allies, 2 enemies, 4 neutral, 8 same player
	UnsignedInt getRA3Relationships() const { return m_relationships; }
	/// (rules 4, base package 2a M-32) judged by the objects' Red Alert 3 KindOfs whatever GGC_RA3_KINDOF_OLD says (the victory
	/// filters: IGNORE_FOR_VICTORY is not the engine's)
	void setRA3KindsAlways() { m_ra3KindsAlways = TRUE; }

private:
	/// (R11.2 (1)) the original's seven steps (Red Alert 3, Uprising)
	Bool matchesRA3(const Object *victim, const Object *source, Bool ignoreRelationship = FALSE) const;
	Bool matchesRA3Player(const Object *victim, const class Player *sourcePlayer) const;
	/// the relationships from the source's player (step 1)
	Bool relationshipAllows(const Object *victim, const Object *source) const;
	Bool relationshipAllowsPlayer(const Object *victim, const class Player *sourcePlayer) const;
	/// +CONDITION / -CONDITION on its drawable
	Bool conditionsAllow(const Object *victim) const;
	/// (R11.2 (4)) whether +THING names the victim's thing, or one it is equivalent to
	Bool includesThing(const Object *victim) const;
	Bool includesThingTemplate(const class ThingTemplate *tmpl) const;
	/// (rules 4, base package 2a M-09) steps 4 and 5 by the object's Red Alert 3 KindOfs (ThingTemplate::hasRA3KindOfBit)
	Bool ra3KindsPass(const class ThingTemplate *vt, Bool old2) const;

	Bool m_set;
	Rule m_rule;
	KindOfMaskType m_include;
	KindOfMaskType m_exclude;
	ObjectStatusMaskType m_status;
	ObjectStatusMaskType m_statusExclude;
	UnsignedInt m_relationships;            ///< 1 allies, 2 enemies, 4 neutral, 8 same player
	std::vector<AsciiString> m_includeThings;
	std::vector<AsciiString> m_excludeThings;
	std::vector<UnsignedInt> m_includeThingHashes;
	std::vector<UnsignedInt> m_excludeThingHashes;
	std::vector<AsciiString> m_ra3Status;          ///< (R5.9) Red Alert 3's statuses the engine does not have: all needed (R11.2 (1): one of them or of m_status)
	std::vector<AsciiString> m_ra3StatusExclude;   ///< any rejects
	std::vector<Int> m_conditions;                 ///< (R5.13) model conditions: all needed
	std::vector<Int> m_conditionsExclude;          ///< any rejects
	mutable std::vector<const class ThingTemplate *> m_includeTemplates;   ///< (R11.2 (4)) m_includeThings', once looked up
	mutable Bool m_includeTemplatesResolved = FALSE;
	// (rules 4, base package 2a M-09; R11.2 (4), E2: 4E39C0) every KindOf it names by Red Alert 3's bit (ThingTemplate::ra3KindOfBit:
	// the current game's table, the ones the engine has not got too: T2_UNIT, ORE_NODE, SHIP ...): steps 4 and 5 by them and the
	// object's RA3KindOf; a name not in the table (m_ra3KindsKnown false), or an object without RA3KindOf: the engine's, as before
	std::vector<Int> m_ra3Include;
	std::vector<Int> m_ra3Exclude;
	Bool m_ra3KindsKnown = TRUE;
	Bool m_ra3KindsAlways = FALSE;		///< (M-32) by Red Alert 3's KindOfs whatever GGC_RA3_KINDOF_OLD says
};

/** (OpenCNC, Red Alert 3, R11.2 (8); IDA round 6, 6.2: the original's 0x7B0420, 0x75A5D0) a projectile's end, while a
	* projectile (one launched: DumbProjectileBehavior; or its shooter itself: RA3SelfProjectileUpdate) goes off. The
	* warheads of the weapon it carries (its Warhead effects) land by Red Alert 3's rule: one with HitStoredTarget (when
	* its HitStoredObjectFilter, if it has one, takes it) on the object the shot was fired at, still there (the dog's
	* bite, the molotov on a building, the depth charge on a submarine); the others where the projectile is, on no object
	* (the original keeps the target there when it is a bridge: not yet, there are no bridges). Red Alert 3 and Uprising;
	* GGC_RA3_HITSTORED_OLD=1: as before (a launched projectile's where it is, its shooter's on its target). */
class RA3ProjectileEnd
{
public:
	RA3ProjectileEnd( ObjectID storedTarget, const Coord3D *at, Bool direct ) : m_storedTarget( storedTarget ), m_at( at ),
		m_direct( direct ), m_outer( s_current ) { s_current = this; }
	~RA3ProjectileEnd() { s_current = m_outer; }
	/// the one going off (the innermost), or nullptr
	static const RA3ProjectileEnd *current() { return s_current; }
	/// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: BRIDGE_PART_VICTIM; R52A-1 / -4: 7192F0 = the template's KindOf one of 23
	/// BRIDGE, 219 BRIDGE_SEGMENT, 256 BRIDGE_ENDCAP, 257 BRIDGE_GATEHOUSE, E2) victim is a bridge's part and the switch's new way holds
	/// (a Red Alert 3 game of rules 4, GGC_RA3_BRIDGE_PART_VICTIM_OLD not 1): the projectile's end takes it as its warheads' direct
	/// victim (7ABDAD-7ABDB8, 7B0809-7B0814), and a shot fired at it is direct however scattered (75A7B2-75A7D9)
	static Bool ra3BridgePartDirect( const Object *victim );
	ObjectID m_storedTarget;	///< what the shot was fired at, or INVALID_ID
	const Coord3D *m_at;		///< where the projectile is
	/// (rules 4, round 24 D 24.10 (d)) fired at an object and not scattered (the original's request at an object, +28):
	/// only then a bridge's part counts the stored target as a direct hit (RA3BridgeBuilderBehavior::splashSpares).
	/// (Round 26 D 26.6.3) test16-8 A-C's 0: the mother rocket's FocusFireKindOfFlag is empty, so its rockets go to the
	/// point with no victim (7A0C90), and their warheads' RadiusAffectsBridges is false, so the radius damage spares the
	/// bridge's parts (483DC0 +151). DamageInfo: +28 DamageType, +32 DamageFXType, +52 DeathType; +12..+24 not named
	Bool m_direct;
	/// OpenCNC (rules 4, E178 12-06, R44C-7: 75B330 writes the damage's +12 (the projectile going off) and +132 (it has HIT_SHIELD_SPHERE,
	/// 175: a shield caught it), E1) for 73EAE0 (RA3ShieldSphereUpdate::ra3Protect); set by DumbProjectileBehavior::detonate
	ObjectID m_ra3Shot = INVALID_ID;
	Bool m_ra3ShotHitShield = FALSE;
	void ra3SetShot( ObjectID shot, Bool hitShield ) { m_ra3Shot = shot; m_ra3ShotHitShield = hitShield; }
private:
	const RA3ProjectileEnd *m_outer;
	static const RA3ProjectileEnd *s_current;
};

/** OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: SHOCK_TARGET_GATE; R52TC-4: 714170 asks each effect whether it takes the
	* request's direct target first (7141CC) and skips the whole effect when it does not (7141D0), E2; t52d 1330 / 1629 / 1857: the King
	* Oni's ram at a Hammer, an Apocalypse and another vehicle ran 790D80 and never 7BEEF0, E3) while one lives, a straight shot at an
	* object runs its effects (Weapon::ra3FireStraight from the ram's first contact: 790F30 -> 790D80): WeaponTemplate::applyEffects
	* does not run an effect of that weapon (depth 0) whose sayAbout refuses the target. Only this path: whether 714170 serves every
	* request with a victim is not read (E269-D7). GGC_RA3_SHOCK_TARGET_GATE_OLD=1, or not rules 4: every effect runs, as before */
class RA3StraightShot
{
public:
	explicit RA3StraightShot( ObjectID target ) : m_outer( s_target ) { s_target = target; }
	~RA3StraightShot() { s_target = m_outer; }
	static ObjectID target() { return s_target; }
	static Bool gateOn();
private:
	ObjectID m_outer;
	static ObjectID s_target;
};

class WeaponEffect
{
public:
	virtual ~WeaponEffect() {}
	virtual void apply(const WeaponHit &hit) const = 0;
	virtual const char *getTypeName() const = 0;

	/// (R11.2 (3)) what the effect says of a targeted object, for choosing targets (Red Alert 3: a weapon whose effects
	/// all refuse an object cannot target it): ACCEPTS (it acts on it: its filter takes it, or it has none), REFUSES (its
	/// filter, or its warhead's, rejects it), NEUTRAL (an effect for the eye or a notice: it does not say)
	enum Say { SAY_NEUTRAL, SAY_ACCEPTS, SAY_REFUSES };
	virtual Say sayAbout(const Object *victim, const Object *source, Int depth) const { return SAY_ACCEPTS; }
	/// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: DELAY_VICTIMS; R44C-15 / 75B330) whether a delayed run can have its victims
	/// fixed at the hit (its forEachVictim's: Damage but the line and kill-the-shooter kinds, Shock, DamageContained)
	virtual Bool ra3FixesVictims() const { return FALSE; }
	/// (8f-2) a Red Alert 3 game of rules 4 with GGC_RA3_DELAY_VICTIMS_OLD not 1
	static Bool ra3DelayVictimsOn();
	/// OpenCNC (rules 4, E222 12-12, 10'-b DELAY_RECORD: R49-14 E1, t50e LD E3) with ra3DelayVictimsOn unless GGC_RA3_DELAY_RECORD_OLD=1: a
	/// delayed run's records whole at the hit (the amount, the throw; a KillObjectFilter's kill then), delivered at F+T+1's segment 1
	static Bool ra3DelayRecordOn();
	/// (E222, the coordinator 12-12 (1)) with ra3DelayRecordOn unless GGC_RA3_DELAY_RECORD_PHASE_OLD=1: such a record delivered at F+T+1's
	/// segment 1 (WeaponStore::ra3DeliverRecords), not at F+T's end
	static Bool ra3DelayRecordPhaseOn();
	/// (E222, DELAY_RECORD) whether its forEachVictim's callback records itself whole (the Damage effect, the Shock effect)
	virtual Bool ra3RecordsWhole() const { return FALSE; }
	/// (8f-2) WeaponTemplate::applyEffects: the effect it runs (read only while a delayed run hands on its fixed victims)
	static void ra3FixNote(const WeaponEffect *e);
	/// (8f-2) WeaponStore::update: a delayed run's fixed victims for the effects it runs (nullptr: none, as before)
	static void ra3FixReplay(const std::vector<RA3FixedVictim> *fixed);
	/// by a filter: REFUSES when it is set and rejects the object
	static Say byFilter(const class WeaponObjectFilter &filter, const Object *victim, const Object *source);

	/// parses "Effect = <type>" ... "End"; the new effect is kept until deleteAll()
	static WeaponEffect *parse(INI *ini);
	/// builds an effect directly from a SAGE 2.0 binary descriptor; kept until deleteAll()
	static WeaponEffect *createFromSageBinary(const Sage::BinaryWeaponEffectSpec &spec);
	/// the effect every weapon without Effect blocks runs (its standard fields)
	static const WeaponEffect *standard();
	/// parses a filter from the rest of the INI line (kept, like the effects, until deleteAll())
	static const WeaponObjectFilter *parseFilter(INI *ini);
	/// builds a filter from a space-separated string (kept until deleteAll())
	static const WeaponObjectFilter *createFilterFromSageString(const char *text);
	/// frees every parsed effect and filter (WeaponStore teardown)
	static void deleteAll();
	/// OpenCNC (rules 4, E132 12-01, NBM-5 / NUG-7; GGC_RA3_INFORM_TARGET_OLD) a weapon fires (WeaponTemplate::fireWeaponTemplate, not a
	/// projectile's detonation): its InformTarget effects tell the target what is coming (75BD90, its nugget's "fired" call)
	static void ra3InformAtFire(const class WeaponTemplate *w, const std::vector<const WeaponEffect *> &effects, const Object *source,
								Object *victim, const Coord3D *pos, const WeaponBonus &bonus);

	/// (OpenCNC, Red Alert 3, rules 4; XSD fixes package 1, M-14) the upgrades its nugget's ForbiddenUpgrade names
	/// ("RA3ForbiddenUpgrade = <upgrade> ..." in its block, from the importer): WeaponTemplate::applyEffects does not run it
	/// under rules 4 when the shooter or its player has one of them (GGC_RA3_FORBIDDEN_UPG_OLD=1: it always runs, as before)
	void ra3AddForbidden(const AsciiString &name) { m_ra3ForbiddenNames.push_back(name); }
	Bool hasRA3Forbidden() const { return !m_ra3ForbiddenNames.empty(); }
	/// OpenCNC (rules 4, E154 12-05, the package 10 B2: NUG-3 / M-47) "RA3ForbiddenLeechHeld = Yes" (the importer: forbidden by Crush
	/// Puppies, whose LeechPercentMaxHealthDamageNugget runs instead): forbidden only under GGC_RA3_LEECHCRUSH_OLD's new way; with =1
	/// it runs (the M-14 STAND-IN before, when that nugget did nothing)
	void ra3SetLeechHeld() { m_ra3LeechHeld = TRUE; }
	/// (B2) rules 4 and GGC_RA3_LEECHCRUSH_OLD not 1
	static Bool ra3LeechCrushOn();
	/// whether the shooter (hit.sourceID) or its player has one of them, as UpgradedEffect asks for a RequiredUpgrade; no
	/// shooter: no
	Bool ra3ForbiddenFor(const WeaponHit &hit) const;

	/// OpenCNC (rules 4, E204 12-08, the damage leftovers 8f-1) "RA3Switch = <NUGGET_FRAMES | UPGNUG_ORDER> <NEW | OLD>" in its block (the
	/// importer's, only when that switch is not 1): an effect only that switch's new (old) way runs; ra3Inactive: TRUE while the other way is
	/// in force (WeaponTemplate::applyEffects does not run it, ra3EffectsRefuse does not ask it)
	enum { RA3_SWITCH_NONE, RA3_SWITCH_NUGGET_FRAMES, RA3_SWITCH_UPGNUG_ORDER };
	void ra3SetSwitch(Int which, Bool newWay) { m_ra3Switch = which; m_ra3SwitchNew = newWay; }
	Bool ra3HasSwitch() const { return m_ra3Switch != RA3_SWITCH_NONE; }
	Bool ra3Inactive() const;
	/// (8f-1) a Red Alert 3 game of rules 4 with that switch not 1: GGC_RA3_NUGGET_FRAMES_OLD, GGC_RA3_UPGNUG_ORDER_OLD,
	/// GGC_RA3_NUGGET_TESTTYPE_OLD, GGC_RA3_POWER_NUGGET_OLD
	static Bool ra3NuggetFramesOn();
	static Bool ra3UpgNugOrderOn();
	static Bool ra3NuggetTestTypeOn();
	static Bool ra3PowerNuggetOn();
	/// (8f-1) GGC_RA3_NUGGET_LOG=1: [nugget] lines (prints only)
	static Bool ra3NuggetLog();

private:
	std::vector<AsciiString> m_ra3ForbiddenNames;
	mutable std::vector<const class UpgradeTemplate *> m_ra3Forbidden;
	mutable Bool m_ra3ForbiddenResolved = FALSE;
	Bool m_ra3LeechHeld = FALSE;	///< (rules 4, E154 12-05, B2) RA3ForbiddenLeechHeld
	Int m_ra3Switch = RA3_SWITCH_NONE;	///< OpenCNC (rules 4, E204 12-08, 8f-1) RA3Switch
	Bool m_ra3SwitchNew = FALSE;
};

/** (R11.2 (4)) Red Alert 3 (and Uprising): one of a weapon's nuggets, as the original checks them to choose targets (IDA
	* round 5: 0x747260 and the nuggets' tables): a weapon can target an object when it has no nuggets, or one that is legal
	* against it and counts as an attack. All but TintObjectsNugget and InformTargetNugget count. Legal (0x78CDE0): the
	* shooter (or its player) has one of its RequiredUpgrades; its SpecialObjectFilter with its ForbiddenTargetObjectStatus
	* takes it. Then by kind:
	*   ATTACK      nothing more
	*   DAMAGE      (DamageNugget and those made from it: LineDamage, DOT, LeechHealth, FireOnObjects, GrapplingHook...,
	*               0x79C150) the damage it would do there is more than 0: Amount, times the first Scalar whose filter
	*               takes it, by the object's armour for DamageType; healing a full-health one is nothing
	*   PROJECTILE  (0x79C3D0) its warhead's AntiMask and ForbiddenAntiMask take it, and its warhead can target it
	*   CONTAINED   (DamageContainedNugget, 0x79C070) one of those inside it passes Inside
	*   ALWAYS      (LuaEventNugget) always legal
	*   NOT_ATTACK  does not count
	* The importer writes one for each nugget, in order (WeaponTemplate's RA3Nuggets, RA3Nugget):
	*   RA3Nugget = DAMAGE
	*     Upgrade = <upgrade> ...
	*     Filter = <the rest of the line: WeaponObjectFilter>
	*     Amount = 60
	*     DamageType = CANNON
	*     Scalar = 50% <filter>
	*     Warhead = <weapon>
	*     Inside = <filter>
	*   End */
class WeaponNuggetCheck
{
public:
	enum Kind { KIND_ATTACK, KIND_DAMAGE, KIND_PROJECTILE, KIND_CONTAINED, KIND_ALWAYS, KIND_NOT_ATTACK };

	/// parses "RA3Nugget = <kind>" ... "End"; kept until WeaponEffect::deleteAll()
	static WeaponNuggetCheck *parse(INI *ini);
	/// builds an RA3Nugget check directly from a SAGE 2.0 binary descriptor; kept until WeaponEffect::deleteAll()
	static WeaponNuggetCheck *createFromSageBinary(const Sage::BinaryWeaponNuggetCheckSpec &spec);
	/// whether it counts as an attack and is legal against `victim` (`source`: the shooter, may be null)
	Bool legalAttack(const Object *victim, const Object *source, Int depth, Bool isForced = FALSE) const;
	Kind getKind() const { return m_kind; }

	Kind m_kind = KIND_ATTACK;
	std::vector<AsciiString> m_upgradeNames;
	WeaponObjectFilter m_filter;
	Real m_amount = 0;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	std::vector<std::pair<Real, WeaponObjectFilter> > m_scalars;
	AsciiString m_warheadName;
	WeaponObjectFilter m_inside;

private:
	void resolve() const;
	mutable Bool m_resolved = FALSE;
	mutable const WeaponTemplate *m_warhead = nullptr;
	mutable std::vector<const class UpgradeTemplate *> m_upgrades;
};

/// OpenCNC (rules 4, E272 12-18, DEATH_EVA: R52-39 = R52B-6, 79ECB0 record +0x10 -> +0x147 ShouldPlayTargetDeadEvaEvent, E2) the weapon
/// template dealing the current attemptDamage call, so Object::onDie can suppress "Unit lost" for weapons with RA3PlayTargetDeadEva = No
class RA3DamageWeaponScope
{
public:
	explicit RA3DamageWeaponScope(const class WeaponTemplate *w) : m_prev(s_current) { s_current = w; }
	~RA3DamageWeaponScope() { s_current = m_prev; }
	static const class WeaponTemplate *current() { return s_current; }
private:
	const class WeaponTemplate *m_prev;
	static const class WeaponTemplate *s_current;
};
