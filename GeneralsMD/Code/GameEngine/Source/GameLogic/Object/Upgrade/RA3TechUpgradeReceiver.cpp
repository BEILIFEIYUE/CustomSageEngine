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

#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "GameLogic/Module/RA3TechUpgrade.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"	// (rules 4, E91 11-29, GD-5: RA3Pathfinder::ra3Rules4Game)
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
static Bool ra3TechRotatedRangeLinesOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TECH_ROTATED_RANGE_LINES_OLD");
	return (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	        !(v != nullptr && v[0] == '1')) ? TRUE : FALSE;
}

Bool named(const Object *obj, const std::vector<AsciiString> &names)
{
	const Bool equivOn = ra3TechRotatedRangeLinesOn();
	for (const AsciiString &n : names)
	{
		if (n.compareNoCase(obj->getTemplate()->getName()) == 0)
			return TRUE;
		if (equivOn && TheThingFactory)
			if (const ThingTemplate *nt = TheThingFactory->findTemplate(n, FALSE))
				if (obj->getTemplate()->isEquivalentTo(nt))
					return TRUE;
	}
	return FALSE;
}

struct TechQuery
{
	const Object *from;
	const std::vector<AsciiString> *names;
	Real radius;
	Bool rectangular;
	std::vector<Object *> found;
};

void findTech(Object *obj, void *userData)
{
	TechQuery *q = static_cast<TechQuery *>(userData);
	if (obj == q->from || obj->isEffectivelyDead() || !named(obj, *q->names))
		return;
	if (RA3TechUpgrade::within(q->from, *obj->getPosition(), q->radius, q->rectangular))
		q->found.push_back(obj);
}

/// those named, its own and its allies' (in the players' order: the same on every machine), within reach of it
std::vector<Object *> techNear(const Object *from, const std::vector<AsciiString> &names, Real radius, Bool rectangular)
{
	TechQuery q = {from, &names, radius, rectangular, {}};
	const Player *mine = from->getControllingPlayer();
	if (!mine || !ThePlayerList)
		return q.found;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && (p == mine || mine->getRelationship(p->getDefaultTeam()) == ALLIES))
			p->iterateObjects(findTech, &q);
	}
	return q.found;
}
} // namespace


//-------------------------------------------------------------------------------------------------
void RA3TechUpgradeReceiverModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Upgrade", INI::parseAsciiString, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_upgrade) },
		{ "Radius", INI::parseReal, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_radius) },
		{ "Rectangular", INI::parseBool, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_rectangular) },
		{ "FXLineBoneName", INI::parseAsciiString, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_fxLineBoneName) },
		{ "RadarDrawModule", INI::parseAsciiString, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_radarDrawModule) },
		{ "RadarRotateSpeed", INI::parseReal, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_radarRotateSpeed) },
		{ "RadarRotateOffset", INI::parseReal, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_radarRotateOffset) },
		{ "Sources", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3TechUpgradeReceiverModuleData, m_sources) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3TechUpgradeReceiver::RA3TechUpgradeReceiver( Thing *thing, const ModuleData *moduleData ) : CreateModule( thing, moduleData )
{
	m_ra3SourceID = INVALID_ID;
}

RA3TechUpgradeReceiver::~RA3TechUpgradeReceiver()
{
}

void RA3TechUpgradeReceiver::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11; 7A01E0 -> 79B840 -> 79B450, E1) a source looked for as the original's
	// (ra3FindSource: its own player's, not EMP'd or frozen, that has it) and noted. GGC_RA3_DEP_TECH_SOURCE_OLD=1: its own or
	// its allies', finished, as before (below)
	if (ra3TechSourceOn())
	{
		ra3FindSource();
		return;
	}
	const RA3TechUpgradeReceiverModuleData *d = getRA3TechUpgradeReceiverModuleData();
	Object *obj = getObject();
	const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(d->m_upgrade) : nullptr;
	if (!u || u->getUpgradeType() != RA3_UPGRADE_TYPE_OBJECT || RA3ObjectExtension::hasUpgrade(obj, u))
		return;
	// (a source that has it, near enough: within its reach of the source)
	for (const Object *src : techNear(obj, d->m_sources, d->m_radius, d->m_rectangular))
		if (RA3ObjectExtension::hasUpgrade(src, u) && !src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		{
			RA3ObjectExtension::giveUpgrade(obj, u);
			return;
		}
}

void RA3TechUpgradeReceiver::crc( Xfer *xfer )
{
	CreateModule::crc( xfer );
}

void RA3TechUpgradeReceiver::xfer( Xfer *xfer )
{
	// (rules 4, E91 11-29, GD-5) 2: its source
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CreateModule::xfer( xfer );
	if (version >= 2)
		xfer->xferObjectID(&m_ra3SourceID);
}

void RA3TechUpgradeReceiver::loadPostProcess()
{
	CreateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11; 4D7C00 / 741E70 / 6F8620 / 79B450 / 79B240 / 79B360 / 79B7D0 / 7ACFD0 / 7AD0D0,
// E1; which module slot is which, E0) the Allied tech's source (claude_docs/r42_result_C.md three-(b), (continued) six-1; prodq2_1129.md)
//-------------------------------------------------------------------------------------------------
namespace
{
void collectObject(Object *obj, void *userData)
{
	static_cast<std::vector<Object *> *>(userData)->push_back(obj);
}

/// the objects of `player`, in its objects' order (the same on every machine)
std::vector<Object *> objectsOf(const Player *player)
{
	std::vector<Object *> v;
	if (player)
		player->iterateObjects(collectObject, &v);
	return v;
}

/// each of its receivers (a factory has one for each clearance)
template <class F> void eachReceiver(const Object *obj, F f)
{
	static const NameKeyType key = NAMEKEY("RA3TechUpgradeReceiver");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			f(static_cast<RA3TechUpgradeReceiver *>(*m));
}

/// (79B450: EMP, status 141 POWERED_DOWN_EMP or 206 UNDER_FROZEN; under GGC_RA3_TECH_ROTATED_RANGE_LINES_OLD also UNDER_CONSTRUCTION / SOLD)
Bool cannotSource(const Object *src)
{
	if (ra3TechRotatedRangeLinesOn() &&
	    (src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || src->testStatus(OBJECT_STATUS_SOLD)))
		return TRUE;
	return src->isDisabledByType(DISABLED_EMP) || RA3WeaponStatuses::isOn(src, "POWERED_DOWN_EMP") ||
	       RA3WeaponStatuses::isOn(src, "UNDER_FROZEN");
}
} // namespace

Bool RA3TechUpgradeReceiver::ra3TechSourceOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEP_TECH_SOURCE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

const RA3UpgradeTemplate *RA3TechUpgradeReceiver::ra3Upgrade() const
{
	const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(getRA3TechUpgradeReceiverModuleData()->m_upgrade) : nullptr;
	return u && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT ? u : nullptr;
}

RA3TechUpgradeReceiver *RA3TechUpgradeReceiver::ra3ReceiverFor(const Object *obj, const RA3UpgradeTemplate *u)
{
	RA3TechUpgradeReceiver *found = nullptr;
	if (obj && u)
		eachReceiver(obj, [&](RA3TechUpgradeReceiver *r) { if (!found && r->ra3Upgrade() == u) found = r; });
	return found;
}

Bool RA3TechUpgradeReceiver::ra3SourceBroken() const
{
	if (m_ra3SourceID == INVALID_ID)
		return TRUE;
	const Object *src = TheGameLogic->findObjectByID(m_ra3SourceID);
	if (!src || src->isEffectivelyDead())
		return TRUE;
	if (ra3TechRotatedRangeLinesOn() &&
	    (src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || src->testStatus(OBJECT_STATUS_SOLD)))
		return TRUE;
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) frozen (type 1) too
	return src->isDisabledByType(DISABLED_EMP) || src->isDisabledByType(DISABLED_PARALYZED) ||
		(src->isDisabledByType(DISABLED_SUBDUED) && RA3ObjectExtension::freezeTypeOn());
}

Bool RA3TechUpgradeReceiver::ra3SourceBrokenFor(const Object *obj, const RA3UpgradeTemplate *u)
{
	if (!obj || !u || u->getUpgradeType() != RA3_UPGRADE_TYPE_OBJECT || (u->getOptions() & 3) == 0 || !RA3ObjectExtension::hasUpgrade(obj, u) ||
	    !ra3TechSourceOn())
		return FALSE;
	const RA3TechUpgradeReceiver *r = ra3ReceiverFor(obj, u);
	return r && r->ra3SourceBroken();
}

void RA3TechUpgradeReceiver::collectActiveConnectionLines(std::vector<TechConnectionLine> &out)
{
	out.clear();
	if (!TheGameLogic || !ThePlayerList || !ra3TechSourceOn())
		return;
	const Bool cleanLines = ra3TechRotatedRangeLinesOn();
	// Retail RA3 1.12 IDA:
	// - TheConnectionLineManager (dword_CE1364, vtable 0x00C0A780: +0x04=0x005EEE50 deduplicated sync, +0x08=0x005EEF50 add,
	//   +0x10=0x005EEFF0 remove, +0x14=0x005F7260 -> 0x005F3D40 render validation) only registers tech lines while an
	//   endpoint is selected:
	//   * Broadcaster/sender TechUpgrade: onSelected 0x00741990 / addLinkedReceiver 0x007763B0 -> 0x00725290 checks
	//     (draw->flags+317 & 0x40) != 0 (draw->isSelected()) and adds ALL outgoing linked receiver lines; onUnselected
	//     0x006F85D0 / removeLinkedReceiver 0x00759C90 removes them.
	//   * Receiver TechUpgradeReceiver: onSelected 0x00741AB0 / setSourceID 0x0078B520 checks m_sourceID != 0 and
	//     draw->isSelected() and adds ONLY its single incoming line (m_sourceID, receiverID); onUnselected 0x006DBD80 removes it.
	//   * 0x005F3D40 (5F3E01-5F3E48) skips a line if either object is missing or dead (+1137 & 1), or if its first one, the
	//     source, has status 206 UNDER_FROZEN (+152 & 0x4000) or 141 POWERED_DOWN_EMP (+144 & 0x2000): nothing else, not
	//     under construction, not sold. GGC_RA3_TECH_LINE_HIDE_OLD=1: those two read as under construction and sold, as before
	const char *hideOldEnv = GGC_LOGIC_ENV("GGC_RA3_TECH_LINE_HIDE_OLD");
	const Bool hideOld = hideOldEnv != nullptr && hideOldEnv[0] == '1';
	const char *selectOnlyOldEnv = GGC_LOGIC_ENV("GGC_RA3_TECH_LINE_SELECT_ONLY_OLD");
	const Bool selectOnly = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(selectOnlyOldEnv != nullptr && selectOnlyOldEnv[0] == '1');
	struct PairCollector
	{
		std::vector<TechConnectionLine> *out;
		Bool cleanLines;
		Bool selectOnly;
		Bool hideOld;
		static Bool endpointMakesLineVisible(const Object *src, const Object *dst, Bool selectOnlyRule, Bool hideOldRule)
		{
			if (!src || !dst || src->isEffectivelyDead() || dst->isEffectivelyDead())
				return FALSE;
			if (selectOnlyRule)
			{
				if (!hideOldRule)
				{
					if (RA3WeaponStatuses::isOn(src, "UNDER_FROZEN") || RA3WeaponStatuses::isOn(src, "POWERED_DOWN_EMP"))
						return FALSE;
				}
				else if (src->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || src->testStatus(OBJECT_STATUS_SOLD) ||
				    dst->testStatus(OBJECT_STATUS_SOLD))
					return FALSE;
				const Drawable *srcDraw = src->getDrawable();
				const Drawable *dstDraw = dst->getDrawable();
				const Bool srcSel = srcDraw && srcDraw->isSelected();
				const Bool dstSel = dstDraw && dstDraw->isSelected();
				if (!srcSel && !dstSel)
					return FALSE;
			}
			return TRUE;
		}
		static void visit(Object *obj, void *userData)
		{
			PairCollector *pc = static_cast<PairCollector *>(userData);
			const Bool linkOnly = pc->selectOnly && !pc->hideOld;	// (a noted source is enough, whatever state it is in)
			if (!obj || obj->isEffectivelyDead() || (!linkOnly && obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)))
				return;
			if (pc->cleanLines)
			{
				RA3TechUpgradeReceiver *bestR = nullptr;
				const Object *bestSrc = nullptr;
				eachReceiver(obj, [&](RA3TechUpgradeReceiver *r)
				{
					const ObjectID srcID = r->ra3SourceID();
					const RA3UpgradeTemplate *u = r->ra3Upgrade();
					if (srcID == INVALID_ID || !u || !RA3ObjectExtension::hasUpgrade(obj, u) || (!linkOnly && r->ra3SourceBroken()))
						return;
					const Object *src = TheGameLogic->findObjectByID(srcID);
					if (!endpointMakesLineVisible(src, obj, pc->selectOnly, pc->hideOld))
						return;
					bestR = r;
					bestSrc = src;
				});
				if (bestR && bestSrc)
				{
					TechConnectionLine line;
					line.sourceID = bestSrc->getID();
					line.receiverID = obj->getID();
					line.sourceBone = RA3TechUpgrade::sourceBoneNameFor(bestSrc, bestR->ra3Upgrade());
					line.receiverBone = bestR->fxLineBoneName();
					pc->out->push_back(line);
				}
				return;
			}
			eachReceiver(obj, [&](RA3TechUpgradeReceiver *r)
			{
				const ObjectID srcID = r->ra3SourceID();
				if (srcID == INVALID_ID || (!linkOnly && r->ra3SourceBroken()))
					return;
				const Object *src = TheGameLogic->findObjectByID(srcID);
				if (!endpointMakesLineVisible(src, obj, pc->selectOnly, pc->hideOld))
					return;
				for (const TechConnectionLine &existing : *pc->out)
					if (existing.sourceID == srcID && existing.receiverID == obj->getID())
						return;
				TechConnectionLine line;
				line.sourceID = srcID;
				line.receiverID = obj->getID();
				line.sourceBone = RA3TechUpgrade::sourceBoneNameFor(src, r->ra3Upgrade());
				line.receiverBone = r->fxLineBoneName();
				pc->out->push_back(line);
			});
		}
	};
	PairCollector pc = { &out, cleanLines, selectOnly, hideOld };
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (Player *p = ThePlayerList->getNthPlayer(i))
			p->iterateObjects(PairCollector::visit, &pc);
}

Bool RA3TechUpgradeReceiver::stepRadarForDrawModule( const Object *obj, const char *drawModuleTag, AsciiString &outBone, Real &outAngle )
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TECH_RADAR_TURN_OLD");
	if (!obj || !drawModuleTag || !drawModuleTag[0] || !TheGlobalData || !TheGlobalData->m_ra3Only ||
	    !RA3Pathfinder::ra3Rules4Game() || !TheGameLogic || (v != nullptr && v[0] == '1'))
		return FALSE;

	RA3TechUpgradeReceiver *holder = nullptr;
	RA3TechUpgradeReceiver *active = nullptr;
	const Object *activeSrc = nullptr;
	eachReceiver(obj, [&](RA3TechUpgradeReceiver *r)
	{
		const RA3TechUpgradeReceiverModuleData *d = r->getRA3TechUpgradeReceiverModuleData();
		if (d->m_radarDrawModule.isEmpty() || d->m_fxLineBoneName.isEmpty() ||
		    _stricmp(d->m_radarDrawModule.str(), drawModuleTag) != 0)
			return;
		if (!holder)
			holder = r;
		if (!active && r->ra3SourceID() != INVALID_ID && !r->ra3SourceBroken())
		{
			if (const Object *src = TheGameLogic->findObjectByID(r->ra3SourceID()))
				if (!src->isEffectivelyDead())
				{
					active = r;
					activeSrc = src;
				}
		}
	});
	if (!holder)
		return FALSE;

	const RA3TechUpgradeReceiverModuleData *d = (active ? active : holder)->getRA3TechUpgradeReceiverModuleData();
	outBone = d->m_fxLineBoneName;
	if (!activeSrc)
	{
		if (holder->m_radarStepFrame == 0)
			return FALSE;
		outAngle = holder->m_radarAngle;
		return TRUE;
	}

	// Retail 1.12 TechUpgradeReceiver::update (0x00741BA0): step FX_RADAR bone Z-rotation toward active tech source
	const UnsignedInt now = TheGameLogic->getFrame();
	if (holder->m_radarTrackID != activeSrc->getID())
	{
		holder->m_radarTrackID = activeSrc->getID();
		holder->m_radarPrevSign = 0.0f;
	}
	if (holder->m_radarStepFrame != now)
	{
		holder->m_radarStepFrame = now;
		const Coord3D *myPos = obj->getPosition();
		const Coord3D *srcPos = activeSrc->getPosition();
		const Real dx = srcPos->x - myPos->x;
		const Real dy = srcPos->y - myPos->y;
		const Real dz = srcPos->z - myPos->z;
		const Real lenSq = dx * dx + dy * dy + dz * dz;
		if (lenSq > 1e-6f)
		{
			const Real invLen = 1.0f / sqrtf(lenSq);
			const Real nx = dx * invLen;
			const Real ny = dy * invLen;
			const Real testAngle = d->m_radarRotateOffset + holder->m_radarAngle;
			const Real dot = -nx * sinf(testAngle) + ny * cosf(testAngle);
			const Real prev = holder->m_radarPrevSign;
			const Bool crossed = (prev < 0.0f && dot > 0.0f) || (prev > 0.0f && dot < 0.0f);
			if (!crossed)
			{
				if (dot < 0.0f)
				{
					holder->m_radarAngle += d->m_radarRotateSpeed;
					holder->m_radarPrevSign = -1.0f;
				}
				else
				{
					holder->m_radarAngle -= d->m_radarRotateSpeed;
					holder->m_radarPrevSign = 1.0f;
				}
			}
		}
	}
	outAngle = holder->m_radarAngle;
	return TRUE;
}

Bool RA3TechUpgradeReceiver::ra3FindSource()
{
	const RA3TechUpgradeReceiverModuleData *d = getRA3TechUpgradeReceiverModuleData();
	Object *obj = getObject();
	const RA3UpgradeTemplate *u = ra3Upgrade();
	if (!u)
		return FALSE;
	const Bool rotatedOn = ra3TechRotatedRangeLinesOn();
	if (rotatedOn)
	{
		Object *bestSrc = nullptr;
		Real bestDistSq = 1e30f;
		for (Object *src : objectsOf(obj->getControllingPlayer()))
		{
			if (src == obj || src->isEffectivelyDead() || !named(src, d->m_sources) || cannotSource(src) || !RA3ObjectExtension::hasUpgrade(src, u) ||
			    !RA3TechUpgrade::within(src, *obj->getPosition(), d->m_radius, d->m_rectangular))
				continue;
			const Real dx = src->getPosition()->x - obj->getPosition()->x;
			const Real dy = src->getPosition()->y - obj->getPosition()->y;
			const Real dsq = dx * dx + dy * dy;
			if (!bestSrc || dsq < bestDistSq)
			{
				bestSrc = src;
				bestDistSq = dsq;
			}
		}
		if (!bestSrc)
			return FALSE;
		if (!RA3ObjectExtension::hasUpgrade(obj, u))
			RA3ObjectExtension::giveUpgrade(obj, u);
		m_ra3SourceID = bestSrc->getID();
		if (getenv("GGC_RA3_TECH"))
			fprintf(stderr, "[ra3tech] frame %u %s %u: %s, source %s %u\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			        (unsigned)obj->getID(), u->getUpgradeName().str(), bestSrc->getTemplate()->getName().str(), (unsigned)bestSrc->getID());
		return TRUE;
	}
	for (Object *src : objectsOf(obj->getControllingPlayer()))
	{
		if (src == obj || src->isEffectivelyDead() || !named(src, d->m_sources) || cannotSource(src) || !RA3ObjectExtension::hasUpgrade(src, u) ||
		    !RA3TechUpgrade::within(obj, *src->getPosition(), d->m_radius, d->m_rectangular))
			continue;
		if (!RA3ObjectExtension::hasUpgrade(obj, u))
			RA3ObjectExtension::giveUpgrade(obj, u);
		m_ra3SourceID = src->getID();
		if (getenv("GGC_RA3_TECH"))
			fprintf(stderr, "[ra3tech] frame %u %s %u: %s, source %s %u\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			        (unsigned)obj->getID(), u->getUpgradeName().str(), src->getTemplate()->getName().str(), (unsigned)src->getID());
		return TRUE;
	}
	return FALSE;
}

void RA3TechUpgradeReceiver::onCapture( Player *oldOwner, Player *newOwner )
{
	if (!ra3TechSourceOn() || oldOwner == newOwner)
		return;
	const RA3UpgradeTemplate *u = ra3Upgrade();
	m_ra3SourceID = INVALID_ID;
	if (u && RA3ObjectExtension::hasUpgrade(getObject(), u))
		RA3ObjectExtension::removeUpgrade(getObject(), u);
	ra3FindSource();
}

