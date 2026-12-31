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

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "GameLogic/Module/RA3OCLMonitorUpdate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

static const char *const RA3MonitorOptionNames[] = { "MASTER", "KILL_WHEN_RELEASED", "RELEASE_WHEN_MASTER_CHANGES_TARGET", nullptr };

static RA3OCLMonitorUpdate *findOCLMonitorModule(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3OCLMonitorUpdate");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3OCLMonitorUpdate *>(*m);
	return nullptr;
}

static Bool ra3MonitorWeaponTargetOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MONITOR_WEAPON_TARGET_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// the AI that has 1.12's target record; nullptr: none. CSE_RA3_MONITOR_CHOSEN_OLD=1: as if none had: its AI's victim, else what its weapons are aimed at
static const RA3AIUpdateInterface *ra3Chooses(const Object *master)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MONITOR_CHOSEN_OLD");
	const AIUpdateInterface *ai = master != nullptr && ra3MonitorWeaponTargetOn() && !(old != nullptr && old[0] == '1') ? master->getAI() : nullptr;
	const RA3AIUpdateInterface *own = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai) : nullptr;
	return own != nullptr && own->ra3TargetRecord() != nullptr ? own : nullptr;
}

/// (771170, 771310: 829810, 6F7D90; E1) whom it fights: its record's target, else the first of its turrets' that has one
static const Object *ra3MasterTarget(const Object *master)
{
	if (const RA3AIUpdateInterface *own = ra3Chooses(master))
		return own->ra3ChosenTarget();
	const AIUpdateInterface *ai = master != nullptr ? master->getAI() : nullptr;
	return ai != nullptr ? ai->getCurrentVictim() : nullptr;
}

static const Object *ra3WeaponsTarget(const Object *master, ObjectID kept)
{
	const Object *t = kept != INVALID_ID ? TheGameLogic->findObjectByID(kept) : nullptr;
	if (t == nullptr || t->isEffectivelyDead())
		return nullptr;
	for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
		if (const Weapon *w = master->getWeaponInWeaponSlot((WeaponSlotType)s))
			if (RA3Weapon::orNone(w).hasRA3AimedAt(t))
				return t;
	return nullptr;
}

void RA3OCLMonitorUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3MonitorOptions", INI::parseBitString32, RA3MonitorOptionNames, offsetof(RA3OCLMonitorUpdateModuleData, m_options) },
		{ "RA3MonitorRequired", INI::parseAsciiStringVector, nullptr, offsetof(RA3OCLMonitorUpdateModuleData, m_requiredMasterStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3OCLMonitorUpdate::RA3OCLMonitorUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3OCLMonitorUpdate::~RA3OCLMonitorUpdate() {}

Bool RA3OCLMonitorUpdate::ra3MonitorOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_OCLMONITOR_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool RA3OCLMonitorUpdate::ra3MonitorTake(Object *owner, Object *made)
{
	RA3OCLMonitorUpdate *mod = findOCLMonitorModule(owner);
	if (mod == nullptr || made == nullptr || !ra3MonitorOn())
		return TRUE;
	if (!mod->m_watched.empty())
	{
		TheGameLogic->destroyObject(made);
		return FALSE;
	}
	mod->m_watched.push_back(made->getID());
	if (!owner->isEffectivelyDead())
		if (const Object *t = ra3MasterTarget(owner))
			mod->m_watchedTarget = t->getID();
	const UnsignedInt now = TheGameLogic->getFrame();
	mod->m_monitorDue = now + 1;
	TheGameLogic->friend_awakenUpdateModule(owner, mod, now + 1);
	return TRUE;
}

void RA3OCLMonitorUpdate::ra3MonitorFiringOff(Object *master)
{
	RA3OCLMonitorUpdate *mod = findOCLMonitorModule(master);
	if (mod == nullptr || mod->m_watched.empty() || mod->m_monitorDue == 0 || !ra3MonitorOn())
		return;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MONITOR_SAME_FRAME_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	mod->m_monitorDue = mod->monitorStep();
}

void RA3OCLMonitorUpdate::ra3Release(Object *o)
{
	RA3WeaponStatuses::set(o, "OCLMONITOR_MONITOR_RELEASED", TRUE);
	const RA3OCLMonitorUpdate *omod = findOCLMonitorModule(o);
	if (omod != nullptr && (omod->getRA3OCLMonitorUpdateModuleData()->m_options & 2u) != 0 && !o->isEffectivelyDead())
		o->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
}

/// (7575D0)
void RA3OCLMonitorUpdate::ra3ReleaseAll()
{
	const std::vector<ObjectID> held = m_watched;
	m_watched.clear();
	m_monitorDue = 0;
	for (ObjectID id : held)
		if (Object *o = TheGameLogic->findObjectByID(id))
			ra3Release(o);
}

/// by anything but being HELD (771250: what its update does not go on under, 6DB520)
Bool RA3OCLMonitorUpdate::ra3DisabledNow() const
{
	for (Int k = 0; k < DISABLED_COUNT; ++k)
		if (k != (Int)DISABLED_HELD && getObject()->isDisabledByType((DisabledType)k))
			return TRUE;
	return FALSE;
}

/// CSE_RA3_MONITOR_AT_ONCE_OLD=1: what it made is let go when it looks next, a frame later; not at all once it is gone itself
static Bool ra3LetsGoAtOnce()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_MONITOR_AT_ONCE_OLD");
	return RA3OCLMonitorUpdate::ra3MonitorOn() && !(old != nullptr && old[0] == '1');
}

/** (7576B0, 771250, 7576D0, E2) its object dies, is disabled, or is taken out of the world: what it made is let go in that moment */
void RA3OCLMonitorUpdate::onDie( const DamageInfo * )
{
	if (ra3LetsGoAtOnce())
		ra3ReleaseAll();
}

void RA3OCLMonitorUpdate::onDisabledEdge( Bool nowDisabled )
{
	UpdateModule::onDisabledEdge( nowDisabled );
	if (nowDisabled && !m_watched.empty() && ra3LetsGoAtOnce() && ra3DisabledNow())
		ra3ReleaseAll();
}

void RA3OCLMonitorUpdate::ra3NoteBusy( Object *obj )
{
	RA3OCLMonitorUpdate *monitor = findOCLMonitorModule( obj );
	if (monitor != nullptr && !monitor->m_watched.empty() && ra3LetsGoAtOnce())
		monitor->ra3ReleaseAll();
}

void RA3OCLMonitorUpdate::onDelete()
{
	if (!m_watched.empty() && !TheGameLogic->isClearingGameData() && ra3LetsGoAtOnce())
		ra3ReleaseAll();
	UpdateModule::onDelete();
}

UnsignedInt RA3OCLMonitorUpdate::monitorStep()
{
	Object *master = getObject();
	const RA3OCLMonitorUpdateModuleData *d = getRA3OCLMonitorUpdateModuleData();
	if (!ra3MonitorOn() || m_watched.empty())
	{
		m_watched.clear();
		return 0;
	}
	Bool release = FALSE;
	if (!d->m_requiredMasterStatus.empty())
	{
		Bool any = FALSE;
		for (const AsciiString &s : d->m_requiredMasterStatus)
			any = any || RA3WeaponStatuses::isOn(master, s.str());
		release = !any;
	}
	const Object *target = master->isEffectivelyDead() ? nullptr : ra3MasterTarget(master);
	if (target == nullptr && !master->isEffectivelyDead() && ra3MonitorWeaponTargetOn() && ra3Chooses(master) == nullptr)
		target = ra3WeaponsTarget(master, m_watchedTarget);
	if ((d->m_options & 4u) != 0 && (target == nullptr || target->getID() != m_watchedTarget))
		release = TRUE;
	if (!RA3WeaponStatuses::isOn(master, "IS_FIRING_WEAPON") || master->isEffectivelyDead())
		release = TRUE;
	release = release || ra3DisabledNow();
	if (release)
	{
		for (ObjectID id : m_watched)
			if (Object *o = TheGameLogic->findObjectByID(id))
				ra3Release(o);
		m_watched.clear();
		return 0;
	}
	for (size_t i = 0; i < m_watched.size();)
	{
		const Object *o = TheGameLogic->findObjectByID(m_watched[i]);
		if (o == nullptr || o->isEffectivelyDead() || RA3WeaponStatuses::isOn(o, "OCLMONITOR_COMPLETED_TASK"))
			m_watched.erase(m_watched.begin() + i);
		else
			++i;
	}
	return m_watched.empty() ? 0 : TheGameLogic->getFrame() + 1;
}

UpdateSleepTime RA3OCLMonitorUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_monitorDue != 0 && m_monitorDue <= now)
		m_monitorDue = monitorStep();
	if (m_monitorDue == 0)
		return UPDATE_SLEEP_FOREVER;
	return m_monitorDue > now ? UPDATE_SLEEP(m_monitorDue - now) : UPDATE_SLEEP_NONE;
}

DisabledMaskType RA3OCLMonitorUpdate::getDisabledTypesToProcess() const
{
	return m_monitorDue != 0 ? DISABLEDMASK_ALL : UpdateModule::getDisabledTypesToProcess();
}

void RA3OCLMonitorUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3OCLMonitorUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	UpdateModule::xfer( xfer );
	UnsignedShort count = (UnsignedShort)m_watched.size();
	xfer->xferUnsignedShort( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		m_watched.assign(count, INVALID_ID);
	for (ObjectID &id : m_watched)
		xfer->xferObjectID( &id );
	xfer->xferObjectID( &m_watchedTarget );
	xfer->xferUnsignedInt( &m_monitorDue );
}

void RA3OCLMonitorUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
