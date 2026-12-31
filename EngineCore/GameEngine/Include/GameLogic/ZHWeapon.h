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

// FILE: ZHWeapon.h ///////////////////////////////////////////////////////////////////////////////
// Desc:   Zero Hour's own weapon, weapon template and weapon store (Weapon.h has what every game's share)
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
struct HistoricWeaponDamageInfo
{
	// The time and location this weapon was fired
	UnsignedInt						frame;
	Coord3D								location;
	UnsignedInt						triggerId; ///< Unique Id assigned to any grouped damage instances

	HistoricWeaponDamageInfo(UnsignedInt f, const Coord3D& l) :
		frame(f), location(l), triggerId(0)
	{
	}
};

typedef std::list<HistoricWeaponDamageInfo> HistoricWeaponDamageList;

//-------------------------------------------------------------------------------------------------
/** A weapon template from Zero Hour's INI files */
//-------------------------------------------------------------------------------------------------
class ZHWeaponTemplate : public WeaponTemplate
{
	friend class ZHWeaponStore;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHWeaponTemplate, "WeaponTemplate" )

public:

	enum { TEMPLATE_CLASS = 0 };

	ZHWeaponTemplate();

	virtual void reset() override;

	/// field table for loading the values from an INI
	const FieldParse *getFieldParse() const { return TheWeaponTemplateFieldParseTable; }

	virtual UnsignedInt fireWeaponTemplate
	(
		const Object *sourceObj,
		WeaponSlotType wslot,
		Int specificBarrelToUse,
		Object *victimObj,
		const Coord3D* victimPos,
		const WeaponBonus& bonus,
		Bool isProjectileDetonation,
		Bool ignoreRanges,
		Weapon *firingWeapon,
		ObjectID* projectileID,
		Bool inflictDamage
	) const override;

	virtual Real estimateWeaponTemplateDamage(
		const Object *sourceObj,
		const Object *victimObj,
		const Coord3D* victimPos,
		const WeaponBonus& bonus
	) const override;

	virtual Real getAttackRange(const WeaponBonus& bonus) const override;
	virtual Real getMinimumAttackRange() const override;
	virtual Int getDelayBetweenShots(const WeaponBonus& bonus) const override;
	virtual Int getClipReloadTime(const WeaponBonus& bonus) const override;
	virtual Int getPreAttackDelay(const WeaponBonus& bonus) const override;
	virtual Bool isContactWeapon() const override;

	virtual Bool shouldProjectileCollideWith(
		const Object* projectileLauncher,
		const Object* projectile,
		const Object* thingWeCollidedWith,
		ObjectID intendedVictimID	// could be INVALID_ID for a position-shot
	) const override;

	virtual void postProcessLoad() override;

	virtual Weapon *createWeapon(WeaponSlotType wslot) const override;
	virtual WeaponTemplate *createCopy() const override;
	virtual Int getTemplateClass() const override { return TEMPLATE_CLASS; }

	virtual void applyEffects(const struct WeaponHit &hit) const override;
	virtual void dealStandardDamage(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const override;

protected:

	// actually deal out the damage.
	virtual void dealDamageInternal(ObjectID sourceID, ObjectID victimID, const Coord3D *pos, const WeaponBonus& bonus, Bool isProjectileDetonation) const override;
	void trimOldHistoricDamage() const;
	void trimTriggeredHistoricDamage() const;
	void processHistoricDamage(const Object* source, const Coord3D* pos) const;

	static void parseWeaponBonusSet( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseScatterTarget( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseShotDelay( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseEffect( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );

	static const FieldParse TheWeaponTemplateFieldParseTable[];		///< the parse table for INI definition

	UnsignedInt m_historicBonusTime;				///< if 'count' instances of this weapon do damage within 'time' and 'radius' from each other, fire the historic bonus weapon
	Real m_historicBonusRadius;							///< see above
	Int m_historicBonusCount;								///< see above
	const WeaponTemplate* m_historicBonusWeapon;	///< see above

	mutable HistoricWeaponDamageList m_historicDamage;
	mutable UnsignedInt m_historicDamageTriggerId;
};

//-------------------------------------------------------------------------------------------------
/** A weapon of a ZHWeaponTemplate */
//-------------------------------------------------------------------------------------------------
class ZHWeapon : public Weapon
{
	friend class ZHWeaponTemplate;

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ZHWeapon, "Weapon" )

protected:

	ZHWeapon(const WeaponTemplate* tmpl, WeaponSlotType wslot);

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:

	virtual void preFireWeapon( const Object *source, const Object *victim ) override;
	virtual void onWeaponBonusChange(const Object *source) override;
	virtual Bool isWithinAttackRange(const Object *source, const Object *target) const override;
	virtual Bool isWithinAttackRange(const Object *source, const Coord3D* pos) const override;
	virtual Bool isTooClose(const Object *source, const Object *target) const override;
	virtual Bool isTooClose(const Object *source, const Coord3D *pos) const override;
	virtual Bool isGoalPosWithinAttackRange(const Object *source, const Coord3D* goalPos, const Object *target, const Coord3D* targetPos) const override;
	virtual Bool isSourceObjectWithGoalPositionWithinAttackRange(const Object *source, const Coord3D *goalPos, const Object *target, const Coord3D *targetPos) const override;
	virtual Bool computeApproachTarget(const Object *source, const Object *target, const Coord3D *pos, Real angleOffset, Coord3D& approachTargetPos) const override;
	virtual WeaponStatus getStatus() const override;
	virtual Real getPercentReadyToFire() const override;
	virtual void transferNextShotStatsFrom( const Weapon &weapon ) override;
	virtual Real getAttackRange(const Object *source) const override;
	virtual Real getAttackDistance(const Object *source, const Object *victim, const Coord3D* victimPos) const override;
	virtual Int getPreAttackDelay( const Object *source, const Object *victim ) const override;
	virtual Bool isDamageWeapon() const override;
	virtual Bool isWithinTargetPitch(const Object *source, const Object *victim) const override;
	virtual Bool isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Object* victim) const override;
	virtual Bool isClearGoalFiringLineOfSightTerrain(const Object* source, const Coord3D& goalPos, const Coord3D& victimPos) const override;
	virtual void setClipPercentFull(Real percent, Bool allowReduction) override;

	Bool isClearFiringLineOfSightTerrain(const Object* source, const Object* victim) const;
	Bool isClearFiringLineOfSightTerrain(const Object* source, const Coord3D& victimPos) const;

	void newProjectileFired( const Object *sourceObj, const Object *projectile, const Object *victimObj, const Coord3D *victimPos );///<I just made this projectile and may need to keep track of it
	void createLaser( const Object *sourceObj, const Object *victimObj, const Coord3D *victimPos );

	static void calcProjectileLaunchPosition(
		const Object* launcher,
		WeaponSlotType wslot,
		Int specificBarrelToUse,
		Matrix3D& worldTransform,
		Coord3D& worldPos
	);

	static void positionProjectileForLaunch(
		Object* projectile,
		const Object *launcher,
		WeaponSlotType wslot,
		Int specificBarrelToUse
	);

protected:

	// return true if we auto-reloaded our clip after firing.
	virtual Bool privateFireWeapon(
		const Object *sourceObj,
		Object *victimObj,
		const Coord3D* victimPos,
		Bool isProjectileDetonation,
		Bool ignoreRanges,
		WeaponBonusConditionFlags extraBonusFlags,
		ObjectID* projectileID,
		Bool inflictDamage
	) override;
	using Weapon::estimateWeaponDamage;
	virtual Real estimateWeaponDamage(const Object *sourceObj, const Object *victimObj, const Coord3D* victimPos) override;
	virtual void reloadWithBonus(const Object *source, const WeaponBonus& bonus, Bool loadInstantly) override;
	virtual void computeBonus(const Object *source, WeaponBonusConditionFlags extraBonusFlags, WeaponBonus& bonus) const override;

	void processRequestAssistance( const Object *requestingObject, Object *victimObject ); ///< Weapons can call for extra attacks from nearby objects
	void getFiringLineOfSightOrigin(const Object* source, Coord3D& origin) const;
	void rebuildScatterTargets();
};

//-------------------------------------------------------------------------------------------------
/** Zero Hour's store: the weapons of its INI files and their delayed damage */
//-------------------------------------------------------------------------------------------------
class ZHWeaponStore : public WeaponStore
{
public:

	ZHWeaponStore();
	virtual ~ZHWeaponStore() override;

	virtual void update() override;

	virtual void createAndFireTempWeapon(const WeaponTemplate* w, const Object *source, const Coord3D* pos) override;
	virtual void createAndFireTempWeapon(const WeaponTemplate* w, const Object *source, Object *target) override;
	virtual void handleProjectileDetonation( const WeaponTemplate* w, const Object *source, const Coord3D* pos, WeaponBonusConditionFlags extraBonusFlags, Bool inflictDamage = TRUE ) override;
	virtual void setDelayedDamage(const WeaponTemplate *weapon, const Coord3D* pos, UnsignedInt whichFrame, ObjectID sourceID, ObjectID victimID, const WeaponBonus& bonus) override;

	/// an INI "Weapon" block, into whichever store the game has
	static void parseWeaponTemplateDefinition(INI* ini);

protected:

	virtual WeaponTemplate *createTemplate() const override;
	virtual void deleteAllDelayedDamage() override;

private:

	/**
		WeaponDelayedDamageInfo is a utility class used by the WeaponStore to keep track
		of what damage will need to be dealt in the future. It is never used for Projectile
		weaponry, but rather for weapons that do damage in the short-term future without
		instantiating full-fledged Objects as a bullet. (e.g., tank shells do this.)
	*/
	struct WeaponDelayedDamageInfo
	{
		const WeaponTemplate *m_delayedWeapon;			///< if delayed damage is pending, the weapon to deal the damage
		Coord3D m_delayDamagePos;										///< where to do the delay damage when it's time
		UnsignedInt m_delayDamageFrame;							///< frames we do the damage
		ObjectID m_delaySourceID;										///< who dealt the damage (by ID since it might be dead due to delay)
		ObjectID m_delayIntendedVictimID;						///< who the damage was intended for (or zero if no specific target)
		WeaponBonus m_bonus;												///< the weapon bonus to use
	};

	std::list<WeaponDelayedDamageInfo> m_weaponDDI;
};
