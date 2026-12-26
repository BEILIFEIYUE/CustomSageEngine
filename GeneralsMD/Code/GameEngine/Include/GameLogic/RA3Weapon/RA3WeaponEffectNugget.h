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


// RA3WeaponEffectNugget.h -- Red Alert 3's WeaponEffectNugget (AssetTypeWeaponTemplate.xsd: the abstract base of every nugget
// of a RA3WeaponTemplate) and what the nuggets share: whom a landing shot reaches, and the record of a delayed nugget's victims.
//
// A weapon holds its nuggets in the data's order (RA3WeaponTemplate::m_nuggets), one object of the nugget's own class for each:
//   evaluateTarget   may the weapon be fired at that object for this nugget's sake (0x747260, 0x78CDE0 and the kinds' own checks)
//   onWeaponFired    the weapon fires (0x75BD90)
//   executeOnImpact  the shot lands (0x75A5D0 / 0x75B330)
// RequiredUpgrade and ForbiddenUpgrade are asked where the nugget runs, and a nugget with a delay puts its record into the
// WeaponStore's queue at the hit (F + T + 1, segment 1): no weapon is made up for either.

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"

#include <functional>
#include <string>
#include <vector>

class SageFXList;
class RA3UpgradeTemplate;
class RA3ArmorTemplate;
class ThingTemplate;
struct RA3FixedVictim;
namespace Sage { struct BinaryRA3NuggetSpec; struct BinaryWeaponEffectSpec; }

enum RA3NuggetTargetVerdict
{
	RA3_NUGGET_NOT_ATTACK,	///< it does not count as an attack (TintObjects, InformTarget)
	RA3_NUGGET_ILLEGAL,		///< it may not act on that object
	RA3_NUGGET_LEGAL
};

class RA3WeaponEffectNugget
{
	friend class RA3WeaponTemplate;		///< (78C800) asks its upgrades
public:
	virtual ~RA3WeaponEffectNugget() {}
	virtual const char *getTypeName() const { return "Unhandled"; }

	/// (0x714170) whether the weapon can target `victim` for this nugget's sake
	RA3NuggetTargetVerdict evaluateTarget(const Object *source, const Object *victim, Int depth, Bool isForced) const;
	/// (0x75BD90) the weapon fires
	virtual void onWeaponFired(const RA3WeaponTemplate *weapon, const Object *source, Object *victim, const Coord3D *targetPos, const WeaponBonus &bonus) const {}
	/// (0x75A5D0 / 0x75B330) the shot lands
	virtual void executeOnImpact(const RA3WeaponHitContext &hit) const {}

	/// Red Alert 3's landing (75A5D0, E1): the shot is on an object, or at a place. GGC_RA3_NUGGET_LAND_OLD=1, Command & Conquer 3: whom
	/// executeOnImpact finds
	static Bool landsOwn();
	/// SHOT_WORD (75A5D0, 7BEDC6, 7BEAA1; E2) one shot has one word for whom it names, all its nuggets through, as it is fired too; a target the weapon does not
	/// affect stays in it. GGC_RA3_SHOT_WORD_OLD=1 (and REQUEST_VICTIM's): as a weapon with a projectile fires each nugget has its target anew, and a refused
	/// target is forgotten there and at a kept aim point
	static Bool keepsWord();
	/// Uprising mended it (7F77CB, 7F78AB to 7F78B8, E2): a blast gives the request's victim back, so the nuggets behind it act as if it had not been.
	/// GGC_RAU_VICTIM_WORD_OLD=1: as Red Alert 3
	static Bool givesWordBack();
	/// (slot 7) on that object, which it takes: `victim` is the hit's own
	virtual void strikeObject(const RA3WeaponHitContext &hit, Object *victim) const { executeOnImpact(hit); }
	/// (slot 8) at the hit's place, no object
	virtual void strikePlace(const RA3WeaponHitContext &hit) const { executeOnImpact(hit); }
	/// (slot 1: 78CDE0 and the kinds' own) whether it acts on that object at all
	virtual Bool takes(const RA3WeaponHitContext &hit, const Object *victim) const;
	/// (slot 3: 7D7B30 and the kinds' own) whether it acts at the hit's place
	virtual Bool takesPlace(const RA3WeaponHitContext &hit) const;
	/// (slot 20: 6DC290) the damage it would do to that object now; none but the damage nuggets does any
	virtual Real estimate(const RA3WeaponHitContext &hit, const Object *victim) const { return 0.0f; }
	/// (its +58h: 776950, 7147A0; E1) that projectile is on its way to the victim with it
	virtual void expect(const RA3WeaponHitContext &hit, const Object *victim, ObjectID shot) const { }
	/// (7142D0, E1) the damage of all a weapon's nuggets on that object, added up: as in a forced attack (75BA40), each by its own filters,
	/// a ProjectileNugget by its warhead's
	static Real estimateAll(const RA3WeaponTemplate *weapon, const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *source,
		const Object *victim, const WeaponBonus &bonus);
	/// (the request's second word, E1) whose shot it is: a projectile's shooter while he is there (creditOf), else the source itself
	static const Object *attackerOf(const RA3WeaponHitContext &hit);
	/// (713950, E1) whether the weapon affects that object: its RadiusDamageAffects, however it comes to it
	static Bool weaponTakes(const RA3WeaponTemplate &weapon, const Object *source, const Object *victim, Bool forced);

	/// what its own filters say of an object: ACCEPTS, REFUSES, or NEUTRAL (it does not say: for the eye, or a notice)
	enum Say { SAY_NEUTRAL, SAY_ACCEPTS, SAY_REFUSES };
	virtual Say sayAbout(const Object *victim, const Object *source, Int depth) const { return byFilter(m_specialObjectFilter, victim, source); }
	static Say byFilter(const RA3ObjectFilter &filter, const Object *victim, const Object *source);

	/// (vt+76; 6DC290 for the kinds without one) the damage a shot of it does to one of that kind (nullptr: to anything) in that armour, by
	/// the data alone: RA3ConquerMetrics
	virtual Real estimateOnTemplate(const RA3ArmorTemplate *armor, const ThingTemplate *victim) const { return 0.0f; }

	/// (vt+68, E1) how far round where it lands it works, from that owner
	virtual Real reachAround(const RA3WeaponTemplate &weapon, const Object *owner) const;
	/// GGC_RA3_WIDTH_OWNER_OLD=1: with the owner's RANGE for one that acts at its shooter, a warhead's bare, a shock wave's own radius
	static Bool widthByOwner();

	/// a ProjectileNugget (a ProjectileSelf weapon's split flight runs these at the landing, the others at the fire)
	virtual Bool isProjectile() const { return FALSE; }
	virtual Bool isInformTarget() const { return FALSE; }
	/// a delayed one's victims can be fixed at the hit / its victims record themselves whole (see RA3FixedVictim)
	virtual Bool fixesVictims() const { return FALSE; }
	virtual Bool recordsWhole() const { return FALSE; }

	/// builds one nugget from its compiled data; kept until deleteAll()
	static RA3WeaponEffectNugget *create(const Sage::BinaryRA3NuggetSpec &spec);
	static void deleteAll();

	/// a weapon's nuggets where its shot lands, in the data's order
	/// then its impact FX (nullptr: none); FALSE: none of them does anything there (the weapon's own damage instead)
	static Bool runAll(const RA3WeaponTemplate *weapon, const std::vector<const RA3WeaponEffectNugget *> &nuggets, const SageFXList *impactFX,
		const RA3WeaponHitContext &hit);
	/// one of them is legal against `victim` and counts as an attack (no nugget at all: it can)
	static Bool allowTarget(const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *victim, const Object *source, Int depth, Bool isForced);
	/// (725BA0, 79C3D0, 78CDE0; E1) the same as an estimate asks it (3): a warhead's side is not asked, a filter's is, and no dome is between them
	static Bool allowEstimated(const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *victim, const Object *source);
	/// (GGC_RA3_LEGAL_OLD=1) every one that has a say refuses `victim` by its filters
	static Bool allRefuse(const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *victim, const Object *source, Int depth);
	/// a ProjectileNugget and another that acts where it hits: a ProjectileSelf weapon's shot is split between the fire and the landing
	static Bool splits(const std::vector<const RA3WeaponEffectNugget *> &nuggets);
	/// ... as the weapon fires
	static void fireAll(const RA3WeaponTemplate *weapon, const std::vector<const RA3WeaponEffectNugget *> &nuggets, const Object *source,
		Object *victim, const Coord3D *targetPos, const WeaponBonus &bonus);
	/// a delayed nugget's record is due: the nugget runs on the victims fixed at the hit (nullptr: it looks for them now)
	void deliver(const RA3WeaponHitContext &hit, const std::vector<RA3FixedVictim> *fixed) const;

	/// whether it does anything where it hits (the import knows what to do with it)
	Bool acts() const { return m_acts; }
	/// (777200) its upgrades let that one have it
	Bool takesUpgrades(const Object *source) const { return upgradesHeld(source); }

	// WeaponEffectNugget (XSD)
	RA3ObjectFilter m_specialObjectFilter;	///< SpecialObjectFilter with ForbiddenTargetObjectStatus
	Real m_radius = 0.0f;
	Int m_partitionFilterTestType = 4;		///< PartitionFilterTestType (4: EXTENTS_3D, the schema's default)
	Bool m_hasPartitionFilterTestType = FALSE;	///< the data names one

	// the switches of the nuggets' ways (each "=1: as before")
	static Bool nuggetFramesOn();
	static Bool testTypeOn();
	static Bool powerNuggetOn();
	static Bool leechCrushOn();
	static Bool forbiddenUpgradesOn();
	static Bool delayVictimsOn();
	static Bool delayRecordOn();
	static Bool delayRecordPhaseOn();
	static Bool nuggetLog();	///< GGC_RA3_NUGGET_LOG=1: [nugget] lines (prints only)
	static Bool isDelivering();	///< a delayed nugget hands on the victims it had at the hit
	/// (6F98D0, the request's +61) the shot that hits now has had a large blast
	static Bool &largeBlastSeen();

protected:
	/// its own data (the common part is read by create())
	virtual void bind(const Sage::BinaryWeaponEffectSpec &spec) {}
	/// its kind's own part of evaluateTarget, once its upgrades and its filter have taken the object; `source` is never null
	virtual Bool legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const { return TRUE; }
	virtual Bool countsAsAttack() const { return TRUE; }
	/// what its kind asks more of one a weapon may be fired at; where it lands takes asks it itself
	virtual Bool targetsFrom(const Object *source, const Object *victim) const { return TRUE; }
	/// (0x7138F0) whether the weapon's AntiMask and ForbiddenAntiMask let it hurt `victim`. GGC_RA3_UPGNUG_ANTI_OLD=1: one with a
	/// RequiredUpgrade by the engine's default mask (the ground), as before (it ran as a weapon of its own, without the data's)
	Bool antiMaskTakes(const RA3WeaponTemplate *weapon, const Object *victim) const;

	static void bindDamageType(const std::string &name, DamageType &dst);
	static void bindDeathType(const std::string &name, DeathType &dst);

private:
	Bool requiredUpgradeHeld(const Object *source) const;	///< and its RequiredObjectStatus (Kane's Wrath)
	Bool forbiddenUpgradeHeld(const Object *source) const;
	void resolveUpgrades() const;
	void run(const RA3WeaponHitContext &hit) const;
	void land(const RA3WeaponHitContext &hit, Object *victim) const;
	/// (slot 7 of the leech nuggets, after the damage nugget's) the shot has been on that object: at once, also when its damage comes later
	virtual void afterStrike(const RA3WeaponHitContext &hit, Object *victim) const {}
	Bool upgradesHeld(const Object *source) const;		///< 777200: all of RequiredUpgrade, none of ForbiddenUpgrade
	void queue(const RA3WeaponHitContext &hit) const;
	void fixVictims(const RA3WeaponHitContext &hit, const Coord3D &pos) const;

	Bool m_acts = FALSE;
	Bool m_alwaysLegal = FALSE;					///< LuaEventNugget
	Bool m_requiresUpgrade = FALSE;				///< RequiredUpgrade given (also when the game has none of them)
	std::vector<AsciiString> m_requiredUpgradeNames;
	std::vector<AsciiString> m_requiredStatuses;		///< RequiredObjectStatus (Kane's Wrath)
	std::vector<AsciiString> m_forbiddenUpgradeNames;
	Bool m_forbiddenLeechHeld = FALSE;			///< forbidden by Crush Puppies, whose leech nugget runs instead: only when that one runs
	mutable Bool m_upgradesResolved = FALSE;
	mutable std::vector<const RA3UpgradeTemplate *> m_requiredUpgrades;		///< any of them
	mutable std::vector<const RA3UpgradeTemplate *> m_forbiddenUpgrades;	///< none of them
	UnsignedInt m_delay = 0;					///< logic frames, its milliseconds rounded up (GGC_RA3_NUGGET_FRAMES_OLD=1)
	Int m_delayFrames = -1;						///< the original's frames (-1: none given)
	Real m_damageSpeed = 0.0f;					///< DamageSpeed
	/// (75B330) each it reaches has its damage later by how far it is
	Bool spreads() const;
	UnsignedInt spreadOf(const RA3WeaponHitContext &hit, const RA3FixedVictim &victim, UnsignedInt frames) const;
};

// --- one victim a delayed nugget reaches, fixed at the hit ---------------------------------------------
/// (R44C-15, R49-14: 75B330 / 7ADC50 / 742E30 fill the record whole at the hit, E1) the nugget, the victim (INVALID_ID: the nugget's
/// mark, that its victims were fixed), the distance and the point handed on, and what the hit fixed of it
struct RA3FixedVictim
{
	const void *effect;
	ObjectID id;
	Real dist;
	Coord3D at;
	Bool hasAt;
	/// REC_NONE who only (the rest at the frame), REC_REFUSED nothing at the frame (refused at the hit), REC_KILL killed at the hit (a
	/// KillObjectFilter's), REC_DAMAGE the amount (its multipliers in; the armour at the frame), REC_THROW the throw
	enum { REC_NONE = 0, REC_REFUSED = 1, REC_KILL = 2, REC_DAMAGE = 3, REC_THROW = 4 };
	Int rec = REC_NONE;
	Real amount = 0.0f;	///< (REC_DAMAGE) the amount
	Coord3D vel = { 0.0f, 0.0f, 0.0f };	///< (REC_THROW) its velocity
	Real wayX = 0.0f;	///< (REC_THROW) its way (infantry turns back to it)
	Real wayY = 0.0f;
	Bool ballistic = FALSE;	///< (REC_THROW) launched along its curve
};

// --- whom a landing shot reaches -------------------------------------------------------------------------
namespace RA3WeaponVictims
{

const Int MAX_WARHEAD_DEPTH = 8;

/// the victim, its distance, the source, who the damage is credited to, where the shot landed
typedef std::function<void(Object *, Real, Object *, ObjectID, const Coord3D *)> Callback;

/// damage done by a projectile counts as done by its launcher (as for the engine's weapons)
ObjectID creditOf(Object *source, ObjectID sourceID);
/// whether the weapon's RadiusDamageAffects lets it reach `victim` (the targeted object always)
Bool weaponAffects(const RA3WeaponHitContext &hit, const Object *source, const Object *victim, const Object *primaryVictim);
/// how far a point is from an object with Red Alert 3 shapes (squared); without shapes distSqr as it came
Real ra3ShapeDistSqr(const Object *victim, const Coord3D *pos, Real distSqr);

/// Red Alert 3's data with the physics or the state machine of rules 4; then each way of the damage has its switch
Bool ra3DamageRules4();
Bool ra3TaperNew();			///< GGC_RA3_TAPER_OLD (6F9FC0's damage over the distance)
Bool ra3RadiusTestNew();	///< GGC_RA3_RADIUS_TEST_OLD (7BE800 / 7BE8D0 / 9970F0: whom a blast reaches)
Bool ra3DamageArcNew();		///< GGC_RA3_DAMAGEARC_OLD (7BE8D0's arc)
Bool ra3LineDamageNew();	///< GGC_RA3_LINEDMG_OLD (726090's LineDamage)

/// what the damage nuggets hand forEachVictim of the original's ways (rules 4)
struct RA3DamageWays
{
	Bool radiusNew = FALSE;   ///< GGC_RA3_RADIUS_TEST_OLD=0: the original's blast
	Bool arcNew = FALSE;      ///< GGC_RA3_DAMAGEARC_OLD=0: ra3DamageInArc
	Real radius = 0.0f;       ///< the blast's radius (ra3BlastRadius)
	Real minRadius = 0.0f;
	Int testType = 4;         ///< PartitionFilterTestType (4: EXTENTS_3D)
	const RA3ObjectFilter *invalidStatus = nullptr;	///< InvalidTargetStatus ("ALL -STATUS:...")
	Real maxHeight = -1.0f;              ///< DamageMaxHeight (-1: none)
	Real maxHeightAboveTerrain = -1.0f;  ///< DamageMaxHeightAboveTerrain (-1: none)
	Object *shieldOwner = nullptr;	///< (742A60) a shield caught the shot: its owner, alone, for the blast
	Bool bridgesToo = FALSE;	///< RadiusAffectsBridges
};

Bool ra3HeightsAllow(Real maxHeight, Real maxAboveTerrain, const Object *source, const Object *victim);
Real ra3BlastRadius(const RA3WeaponHitContext &hit, Real radius);
Real ra3TaperedDamage(Real damage, Real taperOff, Real minRadius, Real r, const Object *victim, const Coord3D *at, Bool direct);
Bool ra3DamageInArc(const Object *source, const Coord3D *at, const Object *victim, Real arc, Bool inverted, const Coord3D *aim = nullptr);
/// (9970F0) those in range of a place, however it measures; unsorted
std::vector<Object *> ra3AllWithin(const Coord3D &at, Real r, Int testType);
/// (725E20, 7D78E0, E1) within `arc` degrees of the way the source faces, in 3D; the arc is a half angle; none given: all
Bool ra3InFrontOf(const Object *source, const Object *victim, Real arc);
/// (9970F0's five ways, by PartitionFilterTestType) whether a blast of radius r at `at` reaches the victim
Bool ra3BlastReaches(Int testType, const Object *victim, const Coord3D &at, Real r);

/// (NUGGET_TESTTYPE; NUG-15) the PartitionFilterTestType the next forEachVictim measures by (-1: its own ways); taken by the first
/// forEachVictim after and cleared then (what runs inside for its victims does not see it)
struct RA3VictimTestScope
{
	explicit RA3VictimTestScope(Int testType);
	~RA3VictimTestScope();
};
/// (SHOCK_CENTRE: 7BEF50's one centre) the place the next forEachVictim searches about instead of where it hit; taken once, too
struct RA3VictimCentreScope
{
	explicit RA3VictimCentreScope(const Coord3D *at);
	~RA3VictimCentreScope();
};
/// (SHOCK_QUERY: 7BEEF0 / 7BEF50, kind 3 = 994770, E2) the next forEachVictim about where it hit by the SPHERE test; taken once, too
struct RA3VictimQueryScope
{
	explicit RA3VictimQueryScope(Bool on);
	~RA3VictimQueryScope();
	const Bool m_on;
};

/** The objects a nugget reaches where a shot lands, and their distance from it: those within `radius` of the hit (from their bounding
	* spheres, as the engine's weapons), or without a radius the targeted object (a warhead: the nearest object it touches, the launcher
	* and the projectile excepted). Then by the weapon's RadiusDamageAffects (the targeted object always), the filter and the arc about
	* the shooter's facing. `ways`: the damage nuggets'. For a delayed nugget the victims are recorded at the hit and handed on at the
	* frame */
void forEachVictim(const RA3WeaponHitContext &hit, Real radius, const RA3ObjectFilter &filter, Real arc, Bool arcInverted, const Callback &f,
	const RA3DamageWays *ways = nullptr);

/// those `gather` hands on, each to `f`; for a delayed nugget as forEachVictim: recorded at the hit, handed on at the frame
void reachEach(const RA3WeaponHitContext &hit, const std::function<void(const Callback &)> &gather, const Callback &f);

/// (DELAY_RECORD) the record a callback fills now (nothing done to the victim then), or nullptr
RA3FixedVictim *ra3RecordingNow();
/// (DELAY_RECORD) the record the callback is handed at the frame, taken once, or nullptr
const RA3FixedVictim *ra3TakePlaying();
Bool ra3DelayRecordLog();	///< GGC_RA3_DELAY_RECORD_LOG=1: [delayrec] lines (prints only)

} // namespace RA3WeaponVictims
