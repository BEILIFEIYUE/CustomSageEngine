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

// SageObjectImport.cpp -- see SageObjectImport.h.

#include "Common/SageObjectImport.h"
#include "Common/SageEnums.h"
#include "Common/SageTokenized.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace Sage
{

namespace
{

const float kPi = 3.14159265358979f;

std::string num(float v)
{
	char b[32];
	if (fabsf(v - roundf(v)) < 1e-4f)
		snprintf(b, sizeof(b), "%d", (int)roundf(v));
	else
	{
		snprintf(b, sizeof(b), "%.4f", v);
		char *e = b + strlen(b) - 1;
		while (*e == '0')
			*e-- = 0;
		if (*e == '.')
			*e = 0;
	}
	return b;
}

std::string hex(uint32_t h)
{
	char b[16];
	snprintf(b, sizeof(b), "#%08X", h);
	return b;
}

bool flagSet(const std::vector<uint32_t> &words, int bit)
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && (words[bit / 32] >> (bit % 32) & 1) != 0;
}

bool allZero(const std::vector<uint32_t> &words)
{
	for (uint32_t w : words)
		if (w)
			return false;
	return true;
}

int enumValue(const EnumName *table, const char *name)
{
	for (; table->name; ++table)
		if (strcmp(table->name, name) == 0)
			return table->value;
	return -1;
}

/// module type names, so the list of skipped modules is readable
const char *const MODULE_NAMES[] = {
	"TruckDraw", "TankDraw", "ScriptedModelDraw", "W3DModelDraw", "W3DScriptedModelDraw", "LaserDraw",
	"W3DLaserDraw", "W3DTruckDraw", "W3DTankDraw", "W3DDefaultDraw", "W3DHordeModelDraw", "InfantryDraw",
	"ObjectSMCHelper", "ObjectDefectionHelper", "AttributeModifierPoolUpdate", "SquishCollide", "DynamicsUpdate",
	"FireWeaponWhenDead", "AutoHealBehavior", "StancesBehavior", "LevelUpUpgrade", "SecondaryDamageTracker",
	"RunOffMapBehavior", "WeaponSetUpdate", "LaserState", "Physics", "PhysicsBehavior", "CreateObjectDie",
	"DestroyDie", "FXListBehavior", "SpecialPower", "ToggleStatusSpecialAbilityUpdate", "AttributeModifierUpgrade",
	"StatusBitsUpgrade", "AIUpdate", "ActiveBody", "ModelConditionAudioLoopClientBehavior",
	"ModelConditionSoundSelectorClientBehavior", "SlowDeathBehavior", "ExperienceLevelCreate", "HordeContain",
	"TransportContain", "GarrisonContain", "AnimationSoundClientBehavior", "BezierProjectileBehavior",
	"InfantryDeathBehavior", "VeterancyGainCreate", "ProjectileUpdate", "PropBody",
};

/// a module container: a list of modules, or a single one
std::vector<TokenObject> modules(const TokenObject &t, const char *field)
{
	std::vector<TokenObject> l = t.list(field);
	if (l.empty())
	{
		const TokenObject o = t.object(field);
		if (o.valid() && o.type())
			l.push_back(o);
	}
	return l;
}

std::string moduleName(uint32_t typeHash)
{
	for (const char *n : MODULE_NAMES)
		for (const char *suffix : {"", "ModuleData", "Type", "Data"})
			if (hash((std::string(n) + suffix).c_str()) == typeHash)
				return n;
	return hex(typeHash);
}

/// RA3 damage types are engine damage types (Damage.h): the same name
const char *damageType(int ra3)
{
	const char *n = enumName(DamageTypeNames, ra3);
	return n && strcmp(n, "ALL") != 0 ? n : "EXPLOSION";
}

const char *deathType(int ra3)
{
	const char *n = enumName(DeathTypeNames, ra3);
	static const char *const SAME[] = {"NORMAL", "CRUSHED", "BURNED", "EXPLODED", "POISONED", "TOPPLED",
	                                   "FLOODED", "SUICIDED", "LASERED", "DETONATED", "SPLATTED"};
	if (n)
		for (const char *s : SAME)
			if (strcmp(s, n) == 0)
				return s;
	return "NORMAL";
}

class Importer
{
public:
	Importer(const ImportOptions &o, std::set<std::string> &done, ImportResult &r) : opt(o), done(done), res(r) {}

	bool run(const Asset &go);

private:
	const ImportOptions &opt;
	std::set<std::string> &done;
	ImportResult &res;

	const Asset *ref(const TokenObject &o, const char *field, const char *type)
	{
		if (const Asset *a = o.getRef(field))
			return a;
		const uint32_t h = o.getU32(field);
		return h && opt.find ? opt.find(type, h) : nullptr;
	}
	/// a name stored either as a string or as its hash
	std::string nameOrHash(const TokenObject &o, const char *field)
	{
		std::string s = o.getString(field);
		bool printable = !s.empty();
		for (char c : s)
			if ((unsigned char)c < 32 || (unsigned char)c > 126)
				printable = false;
		if (printable)
			return s;
		const uint32_t h = o.getU32(field);
		return h ? hex(h) : std::string();
	}

	std::string weapon(const Asset &w, int depth = 0);
	std::string fxList(const Asset &fx);
	std::string projectile(const Asset &go);
	std::string kindOf(const TokenObject &t, bool *vehicle = nullptr, bool *infantry = nullptr, bool *structure = nullptr);
	std::string modelDraw(const TokenObject &t);
	std::string sounds(const TokenObject &t);
	std::string armor(const Asset &a);
	std::string locomotor(const Asset &l, float speed);
	bool damageOf(const Asset &w, float &damage, float &radius, int &dtype, int &death, int depth);
};

bool Importer::damageOf(const Asset &w, float &damage, float &radius, int &dtype, int &death, int depth)
{
	if (depth > 4)
		return false;
	const TokenObject t = TokenObject::root(w);
	for (const TokenObject &n : t.list("Nuggets"))
	{
		if (n.isType("DamageNugget"))
		{
			damage = n.getFloat("Damage");
			radius = n.getFloat("Radius");
			dtype = n.getInt("DamageType");
			death = n.getInt("DeathType", 1);
			return true;
		}
		if (n.isType("ProjectileNugget") || n.isType("DOTNugget") || n.isType("ActivateStreamNugget"))
		{
			if (const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate"))
				if (damageOf(*wh, damage, radius, dtype, death, depth + 1))
					return true;
		}
	}
	return false;
}

// A RA3 weapon keeps its firing (range, aim, delays, clip, speed, projectile) and describes
// what it does where it hits with Effect blocks (GameLogic/WeaponEffect.h), one per nugget.
std::string Importer::weapon(const Asset &w, int depth)
{
	const std::string name = opt.prefix + w.instanceName();
	if (done.count("W:" + name) || depth > 4)
		return name;
	done.insert("W:" + name);
	const TokenObject t = TokenObject::root(w);
	float damage = 0, radius = 0;
	int dtype = -1, death = 1;
	damageOf(w, damage, radius, dtype, death, 0);   // the direct damage, for the AI's estimates

	std::string effects, projectileName;
	for (const TokenObject &n : t.list("Nuggets"))
	{
		if (n.isType("DamageNugget"))
		{
			effects += "  Effect = Damage\n";
			effects += "    Amount = " + num(n.getFloat("Damage")) + "\n";
			effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			effects += "    TaperOff = " + num(n.getFloat("DamageTaperOff", -1)) + "\n";
			effects += std::string("    DamageType = ") + damageType(n.getInt("DamageType")) + "\n";
			effects += std::string("    DeathType = ") + deathType(n.getInt("DeathType", 1)) + "\n";
			effects += "  End\n";
		}
		else if (n.isType("ProjectileNugget"))
		{
			const Asset *wh = ref(n, "WarheadTemplate", "WeaponTemplate");
			const Asset *pr = ref(n, "ProjectileTemplate", "GameObject");
			if (pr && projectileName.empty())
				projectileName = projectile(*pr);
			else if (pr)
				res.skipped.push_back(std::string(w.name) + ": a second ProjectileNugget (one projectile per weapon)");
			if (wh)
				effects += "  Effect = Warhead\n    Weapon = " + weapon(*wh, depth + 1) + "\n  End\n";
		}
		else if (n.isType("SuppressionNugget"))
		{
			effects += "  Effect = Suppression\n";
			effects += "    Radius = " + num(n.getFloat("Radius")) + "\n";
			effects += "    Amount = " + num(n.getFloat("Suppression")) + "\n";
			effects += "    Duration = " + num(n.getFloat("DurationSeconds")) + "\n";
			effects += "  End\n";
		}
		else if (n.isType("InformTargetNugget"))
			effects += "  Effect = InformTarget\n  End\n";
		else
			res.skipped.push_back(std::string(w.name) + ": nugget " + hex(n.type()));
	}
	// FireFX: where the weapon fires (muzzle flash, sound); a warhead's is where its shot lands
	std::string fireFX;
	if (const Asset *fx = ref(t, "FireFX", "FXList"))
	{
		if (depth == 0)
			fireFX = fxList(*fx);
		else
			effects += "  Effect = FX\n    FXList = " + fxList(*fx) + "\n  End\n";
	}
	if (effects.empty())
		res.notes.push_back(std::string(w.name) + ": no effect the engine knows, the weapon does nothing where it hits");

	const float range = t.getFloat("AttackRange");
	const float minRange = t.getFloat("MinimumAttackRange");
	const float aim = t.getFloat("AcceptableAimDelta") * 180.0f / kPi;
	const int clip = t.getInt("ClipSize");
	const TokenObject reload = t.object("ClipReloadTime"), firing = t.object("FiringDuration");
	const float reloadS = reload.valid() ? reload.getFloat("MinSeconds") : 0;
	const float firingS = firing.valid() ? firing.getFloat("MinSeconds") : 0;
	std::string affects;
	const std::vector<uint32_t> aff = t.getFlags("RadiusDamageAffects", 1);
	for (const EnumName *e = WeaponAffectsNames; e->name; ++e)
		if (e->value < 7 && flagSet(aff, e->value))     // SELF .. NOT_AIRBORNE: the engine's names and order
			affects += std::string(affects.empty() ? "" : " ") + e->name;
	std::string s = "Weapon " + name + "\n";
	s += "  PrimaryDamage = " + num(damage) + "\n";
	s += "  PrimaryDamageRadius = " + num(radius) + "\n";
	if (range > 0)
		s += "  AttackRange = " + num(range) + "\n";
	if (minRange > 0)
		s += "  MinimumAttackRange = " + num(minRange) + "\n";
	s += "  AcceptableAimDelta = " + num(aim) + "\n";
	s += std::string("  DamageType = ") + damageType(dtype) + "\n";
	s += std::string("  DeathType = ") + deathType(death) + "\n";
	s += "  WeaponSpeed = " + num(t.getFloat("WeaponSpeed", 999999)) + "\n";
	if (!projectileName.empty())
		s += "  ProjectileObject = " + projectileName + "\n";
	s += "  RadiusDamageAffects = " + (affects.empty() ? std::string("ENEMIES") : affects) + "\n";
	if (clip > 0)
	{
		s += "  DelayBetweenShots = " + num(roundf(firingS * 1000)) + "\n";
		s += "  ClipSize = " + std::to_string(clip) + "\n";
		s += "  ClipReloadTime = " + num(roundf(reloadS * 1000)) + "\n";
	}
	else
		s += "  DelayBetweenShots = " + num(roundf((firingS + reloadS) * 1000)) + "\n";
	// RA3 audio events become engine audio events of the same name (Common/SageAudio.h)
	if (const Asset *fire = t.getRef("FireSound"))
		s += std::string("  FireSound = ") + fire->instanceName() + "\n";
	if (!fireFX.empty())
		s += "  FireFX = " + fireFX + "\n";
	s += effects;
	s += "End\n\n";
	res.weaponIni += s;
	return name;
}

/// a Red Alert 3 FXList as an engine FXList with one RA3FXList nugget: the Red Alert 3 effects code
/// plays it (its particle systems, sounds, view shakes)
std::string Importer::fxList(const Asset &fx)
{
	const std::string name = "RA3FX_" + std::string(fx.instanceName());
	if (done.count("F:" + name))
		return name;
	done.insert("F:" + name);
	res.fxListIni += "FXList " + name + "\n  RA3FXList\n    FXList = " + hex(fx.instanceId) + "\n  End\nEnd\n\n";
	return name;
}

// A RA3 projectile (a GameObject with ProjectileUpdate) becomes an engine projectile that
// flies to the target (DumbProjectileBehavior) and detonates there; the firing weapon's
// effects (its warhead) then run.
std::string Importer::projectile(const Asset &go)
{
	const std::string name = go.instanceName();
	if (done.count("P:" + name))
		return name;
	done.insert("P:" + name);
	const TokenObject t = TokenObject::root(go);
	std::string s = "Object " + name + "\n";
	s += modelDraw(t);
	std::string kinds = kindOf(t);
	if (kinds.find("PROJECTILE") == std::string::npos)
		kinds += std::string(kinds.empty() ? "" : " ") + "PROJECTILE";
	s += "  KindOf = " + kinds + "\n";
	s += "  EditorSorting = SYSTEM\n";
	s += "  VisionRange = 0\n";
	for (const TokenObject &as : t.list("ArmorSet"))
	{
		if (!allZero(as.getFlags("Conditions", 1)))
			continue;
		if (const Asset *a = ref(as, "Armor", "ArmorTemplate"))
			s += "  ArmorSet\n    Conditions = None\n    Armor = " + armor(*a) + "\n  End\n";
		break;
	}
	s += "  Body = ActiveBody ModuleTag_RA3Body\n    MaxHealth = 100\n    InitialHealth = 100\n  End\n";
	s += "  Behavior = DestroyDie ModuleTag_RA3Die\n  End\n";
	bool flies = false;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (m.isType("ProjectileUpdate"))
			flies = true;
		else if (!m.isType("DestroyDie"))
			res.skipped.push_back(name + ": Behaviors/" + moduleName(m.type()));
	}
	if (!flies)
		res.notes.push_back(name + ": no ProjectileUpdate, flown in a straight line anyway");
	// a straight flight (StraightLineProjectile); RA3's arcs are not read yet
	s += "  Behavior = DumbProjectileBehavior ModuleTag_RA3Projectile\n";
	s += "    FirstHeight = 0\n    SecondHeight = 0\n";
	s += "    FirstPercentIndent = 30%\n    SecondPercentIndent = 70%\n";
	s += "    FlightPathAdjustDistPerSecond = 1000\n";
	s += "  End\n";
	s += "  Behavior = PhysicsBehavior ModuleTag_RA3Physics\n    Mass = 0.01\n  End\n";
	s += "  Geometry = SPHERE\n  GeometryIsSmall = Yes\n  GeometryMajorRadius = 1\n";
	s += "End\n\n";
	res.projectileIni += s;
	return name;
}

std::string Importer::armor(const Asset &a)
{
	const std::string name = opt.prefix + a.instanceName();
	if (done.count("A:" + name))
		return name;
	done.insert("A:" + name);
	const TokenObject t = TokenObject::root(a);
	std::string s = "Armor " + name + "\n";
	s += "  Armor = DEFAULT " + num(t.getFloat("Default", 1) * 100) + "%\n";
	for (const TokenObject &e : t.list("Armor"))
		s += std::string("  Armor = ") + damageType(e.getInt("Damage")) + " " + num(e.getFloat("Percent", 1) * 100) + "%\n";
	if (t.getFloat("DamageScalar", 1) != 1)
		s += "  DamageScalar = " + num(t.getFloat("DamageScalar", 1) * 100) + "%\n";
	if (t.getFloat("SideDamageScalar", 1) != 1)
		s += "  SideDamageScalar = " + num(t.getFloat("SideDamageScalar", 1) * 100) + "%\n";
	if (t.getFloat("RearDamageScalar", 1) != 1)
		s += "  RearDamageScalar = " + num(t.getFloat("RearDamageScalar", 1) * 100) + "%\n";
	s += "End\n\n";
	res.armorIni += s;
	return name;
}

// LocomotorTemplate is an "Xml"-group type (plain structure): fixed offsets, see
// tools/sage/layout.py LocomotorTemplate
std::string Importer::locomotor(const Asset &l, float speed)
{
	char suffix[32];
	snprintf(suffix, sizeof(suffix), "_%d", (int)roundf(speed));
	const std::string name = opt.prefix + l.instanceName() + suffix;
	if (done.count("L:" + name))
		return name;
	done.insert("L:" + name);
	auto f = [&](uint32_t off) { float v = 0; if (off + 4 <= l.size) memcpy(&v, l.data + off, 4); return v; };
	auto b = [&](uint32_t off) { return off < l.size && l.data[off] != 0; };
	const uint32_t surfaces = l.size >= 8 ? l.u32(4) : 1;
	const int appearance = l.size >= 104 ? (int)l.u32(100) : 1;
	const float damagedPct = f(12), turnTime = f(20), turnTimeDamaged = f(24), accelS = f(52), brakeS = f(64);
	std::string surf;
	static const char *const ENGINE_SURFACES[] = {"GROUND", "WATER", "CLIFF", "AIR", "RUBBLE"};
	for (int bit = 0; bit < 5; ++bit)
		if (surfaces >> bit & 1)
			surf += std::string(surf.empty() ? "" : " ") + ENGINE_SURFACES[bit];
	if (surf.empty())
		surf = "GROUND";
	const char *app = enumName(AppearanceNames, appearance);
	const char *engineApp = "TREADS";
	if (app)
	{
		if (!strcmp(app, "TWO_LEGS") || !strcmp(app, "HUGE_TWO_LEGS") || !strcmp(app, "HORDE")) engineApp = "TWO_LEGS";
		else if (!strcmp(app, "FOUR_WHEELS")) engineApp = "FOUR_WHEELS";
		else if (!strcmp(app, "HOVER") || !strcmp(app, "HOVER_TANK") || !strcmp(app, "SHIP")) engineApp = "HOVER";
		else if (!strcmp(app, "WINGS")) engineApp = "WINGS";
		else if (!strcmp(app, "OTHER")) engineApp = "OTHER";
	}
	// RA3 gives the time for a half turn; the engine wants degrees per second
	const float turnRate = turnTime > 0.01f ? 180.0f / turnTime : 360.0f;
	const float turnRateDamaged = turnTimeDamaged > 0.01f ? 180.0f / turnTimeDamaged : turnRate;
	const float accel = speed / (accelS > 0.05f ? accelS : 0.05f);
	const float brake = speed / (brakeS > 0.05f ? brakeS : 0.05f);
	std::string s = "Locomotor " + name + "\n";
	s += "  Surfaces = " + surf + "\n";
	s += "  Speed = " + num(speed) + "\n";
	s += "  SpeedDamaged = " + num(speed * (damagedPct > 0 ? damagedPct : 1)) + "\n";
	s += "  TurnRate = " + num(turnRate) + "\n";
	s += "  TurnRateDamaged = " + num(turnRateDamaged) + "\n";
	s += "  Acceleration = " + num(accel) + "\n";
	s += "  AccelerationDamaged = " + num(accel) + "\n";
	s += "  Braking = " + num(brake) + "\n";
	s += "  MinTurnSpeed = " + num(speed * f(68)) + "\n";
	s += "  ZAxisBehavior = NO_Z_MOTIVE_FORCE\n";
	s += std::string("  Appearance = ") + engineApp + "\n";
	s += "  AccelerationPitchLimit = " + num(f(136) * 180.0f / kPi) + "\n";
	s += "  PitchStiffness = " + num(f(144)) + "\n";
	s += "  RollStiffness = " + num(f(148)) + "\n";
	s += "  PitchDamping = " + num(f(152)) + "\n";
	s += "  RollDamping = " + num(f(156)) + "\n";
	s += "  ForwardAccelerationPitchFactor = " + num(f(184)) + "\n";
	s += "  LateralAccelerationRollFactor = " + num(f(188)) + "\n";
	s += "  TurnPivotOffset = " + num(f(196)) + "\n";
	s += std::string("  HasSuspension = ") + (b(379) ? "Yes" : "No") + "\n";
	s += std::string("  CanMoveBackwards = ") + (b(376) ? "Yes" : "No") + "\n";
	s += "End\n\n";
	res.locomotorIni += s;
	return name;
}

/// One RA3ModelDraw per draw module with model condition states (ScriptedModelDraw and the draw
/// modules built on it). The draw module reads its states, animations and sub-object scripts
/// from the GameObject itself (GameObject + DrawModule); the default state's model and turret are
/// written too, for when the states cannot be read. "" when no draw module has states.
std::string Importer::modelDraw(const TokenObject &t)
{
	std::string out;
	const std::vector<TokenObject> draws = t.list("Draws");
	for (size_t i = 0; i < draws.size(); ++i)
	{
		const TokenObject &d = draws[i];
		const std::vector<TokenObject> states = d.list("ModelConditionState");
		if (states.empty())
		{
			res.skipped.push_back("Draws/" + moduleName(d.type()));
			continue;
		}
		std::string model, turretBone, pitchBone;
		for (const TokenObject &st : states)
		{
			if (!allZero(st.getFlags("ConditionsYes", ModelConditionWords)))
				continue;
			const TokenObject m = st.object("Model");
			if (m.valid())
				if (const Asset *c = ref(m, "Name", "W3DContainer"))
					model = hex(c->instanceId);
			const TokenObject tu = st.object("Turret");
			if (tu.valid())
			{
				turretBone = nameOrHash(tu, "TurretNameKey");
				pitchBone = nameOrHash(tu, "TurretPitch");
			}
			break;
		}
		std::string s = "  Draw = RA3ModelDraw ModuleTag_RA3Draw" + std::to_string(i) + "\n";
		s += "    GameObject = " + hex(t.asset()->instanceId) + "\n";
		s += "    DrawModule = " + std::to_string(i) + "\n";
		if (!model.empty())
			s += "    Model = " + model + "\n";
		if (!turretBone.empty())
			s += "    TurretBone = " + turretBone + "\n";
		if (!pitchBone.empty())
			s += "    TurretPitchBone = " + pitchBone + "\n";
		s += "  End\n";
		out += s;
	}
	return out;
}

/// the KindOf names the engine knows
std::string Importer::kindOf(const TokenObject &t, bool *vehicle, bool *infantry, bool *structure)
{
	const std::vector<uint32_t> kind = t.getFlags("KindOf", KindOfWords);
	std::string kinds;
	for (const EnumName *e = KindOfNames; e->name; ++e)
		if (flagSet(kind, e->value))
		{
			if (vehicle && !strcmp(e->name, "VEHICLE")) *vehicle = true;
			if (infantry && !strcmp(e->name, "INFANTRY")) *infantry = true;
			if (structure && !strcmp(e->name, "STRUCTURE")) *structure = true;
			if (opt.knowsKindOf && !opt.knowsKindOf(e->name))
			{
				res.skipped.push_back(std::string("KindOf ") + e->name);
				continue;
			}
			kinds += std::string(kinds.empty() ? "" : " ") + e->name;
		}
	// the engine's skirmish victory counts the structures marked MP_COUNT_FOR_VICTORY; Red Alert 3 counts
	// every structure except the ones marked IGNORE_FOR_VICTORY (R6 has the full rule)
	bool isStructure = false, ignored = false, counted = false;
	for (const EnumName *e = KindOfNames; e->name; ++e)
		if (flagSet(kind, e->value))
		{
			isStructure |= !strcmp(e->name, "STRUCTURE");
			ignored |= !strcmp(e->name, "IGNORE_FOR_VICTORY");
			counted |= !strcmp(e->name, "MP_COUNT_FOR_VICTORY");
		}
	if (isStructure && !ignored && !counted && (!opt.knowsKindOf || opt.knowsKindOf("MP_COUNT_FOR_VICTORY")))
		kinds += std::string(kinds.empty() ? "" : " ") + "MP_COUNT_FOR_VICTORY";
	return kinds;
}

// AudioArrayVoice / AudioArraySound: {Sound, AudioType} entries. The sounds are RA3 audio events,
// which the engine knows by the same name (Common/SageAudio.h); the types the engine has a field
// for are kept. AudioType values follow ThingTemplateVoiceType / ThingTemplateSoundType.
std::string Importer::sounds(const TokenObject &t)
{
	struct Field
	{
		int type;
		const char *name;
	};
	static const Field voices[] = {
		{0, "VoiceSelect"}, {5, "VoiceMove"}, {15, "VoiceCreated"}, {17, "VoiceAttack"}, {22, "VoiceAttackAir"},
		{26, "VoiceFear"}, {28, "VoiceTaskComplete"}, {29, "VoiceDefect"}, {31, "VoiceGuard"}, {39, "VoiceEnter"},
		{42, "VoiceGarrison"}, {-1, nullptr}};
	static const Field soundTypes[] = {
		{0, "SoundMoveStart"}, {1, "SoundMoveStartDamaged"}, {2, "SoundMoveLoop"}, {3, "SoundMoveLoopDamaged"},
		{4, "SoundAmbient"}, {5, "SoundAmbientDamaged"}, {6, "SoundAmbientReallyDamaged"}, {7, "SoundAmbientRubble"},
		{9, "SoundStealthOn"}, {10, "SoundStealthOff"}, {11, "SoundCreated"}, {15, "SoundOnDamaged"},
		{16, "SoundOnReallyDamaged"}, {17, "SoundEnter"}, {18, "SoundExit"}, {19, "SoundPromotedVeteran"},
		{20, "SoundPromotedElite"}, {21, "SoundPromotedHero"}, {22, "SoundFallingFromPlane"}, {-1, nullptr}};
	std::string out;
	const struct
	{
		const char *array;
		const Field *fields;
	} arrays[] = {{"AudioArrayVoice", voices}, {"AudioArraySound", soundTypes}};
	for (const auto &arr : arrays)
	{
		const TokenObject a = t.object(arr.array);
		if (!a.valid())
			continue;
		std::set<std::string> written;
		for (const TokenObject &e : a.list("AudioEntry"))
		{
			const Asset *ev = e.getRef("Sound");
			const int type = e.getInt("AudioType", -1);
			const char *field = nullptr;
			for (const Field *f = arr.fields; f->name; ++f)
				if (f->type == type)
					field = f->name;
			if (!ev || !field || !written.insert(field).second)
			{
				if (ev && !field)
					res.skipped.push_back(std::string(arr.array) + ": type " + std::to_string(type) + " (" + ev->instanceName() + ")");
				continue;
			}
			out += std::string("  ") + field + " = " + ev->instanceName() + "\n";
		}
	}
	return out;
}

bool Importer::run(const Asset &go)
{
	const TokenObject t = TokenObject::root(go);
	const std::string id = go.instanceName();
	std::string s = "Object " + id + "\n";
	// the name the game shows: RA3's string file has NAME:<object> (GameText adds it)
	s += "  DisplayName = NAME:" + id + "\n";

	// --- draw ---
	const std::string draw = modelDraw(t);
	if (draw.empty())
		res.notes.push_back(id + ": no draw module with model states (imported without one: not drawn)");
	s += draw;

	// --- sounds ---
	s += sounds(t);

	// --- KindOf ---
	bool vehicle = false, infantry = false, structure = false;
	const std::string kinds = kindOf(t, &vehicle, &infantry, &structure);
	if (!kinds.empty())
		s += "  KindOf = " + kinds + "\n";
	// (the engine has no "UNIT" sorting: everything else is filed as man-made)
	s += std::string("  EditorSorting = ") + (structure ? "STRUCTURE" : infantry ? "INFANTRY" : vehicle ? "VEHICLE" : "MISC_MAN_MADE") + "\n";
	if (vehicle)
		s += "  CrusherLevel = 2\n  CrushableLevel = 2\n";
	else if (infantry)
		s += "  CrusherLevel = 0\n  CrushableLevel = 0\n";
	s += "  BuildTime = " + num(t.getFloat("BuildTime", 1)) + "\n";
	const TokenObject resInfo = t.object("ObjectResourceInfo");
	if (resInfo.valid())
	{
		const std::vector<TokenObject> costs = resInfo.list("BuildCost");
		if (!costs.empty())
			s += "  BuildCost = " + num(costs[0].getNumber("Amount")) + "\n";
	}
	const TokenObject vision = t.object("VisionInfo");
	if (vision.valid())
	{
		s += "  VisionRange = " + num(vision.getFloat("VisionRange")) + "\n";
		s += "  ShroudClearingRange = " + num(vision.getFloat("ShroudClearingRange")) + "\n";
	}

	// --- armor: the set without conditions ---
	for (const TokenObject &as : t.list("ArmorSet"))
	{
		if (!allZero(as.getFlags("Conditions", 1)))
			continue;
		if (const Asset *a = ref(as, "Armor", "ArmorTemplate"))
			s += "  ArmorSet\n    Conditions = None\n    Armor = " + armor(*a) + "\n  End\n";
		break;
	}

	// --- locomotor: the NORMAL set (written after the AI module, which owns the locomotor sets) ---
	std::string locoLine;
	const int NORMAL = enumValue(LocomotorSetTypeNames, "NORMAL");
	for (const TokenObject &ls : t.list("LocomotorSet"))
	{
		if (ls.getInt("Condition", NORMAL) != NORMAL)
			continue;
		if (const Asset *l = ref(ls, "Locomotor", "LocomotorTemplate"))
			locoLine = "  Locomotor = SET_NORMAL " + locomotor(*l, ls.getFloat("Speed", 30)) + "\n";
		break;
	}

	// --- weapons and turret (WeaponSetUpdate); weapons that need a status (abilities) are left out ---
	std::string weaponSet, turret;
	static const char *const SLOTS[] = {"PRIMARY", "SECONDARY", "TERTIARY"};
	int used = 0;
	// --- behaviours ---
	std::string behaviors;
	int fxDies = 0;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (m.isType("WeaponSetUpdate"))
		{
			for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret"})
				for (const TokenObject &slot : m.list(slotKind))
				{
					for (const TokenObject &w : slot.list("Weapon"))
					{
						if (!allZero(w.getFlags("ObjectStatus", 4)))
						{
							const Asset *wt = ref(w, "Template", "WeaponTemplate");
							res.skipped.push_back(std::string("Weapon ") + (wt ? wt->instanceName() : "?") + " (needs an ability's status)");
							continue;
						}
						const Asset *wt = ref(w, "Template", "WeaponTemplate");
						if (!wt || used >= 3)
							continue;
						weaponSet += std::string("    Weapon = ") + SLOTS[used] + " " + weapon(*wt) + "\n";
						++used;
					}
					const TokenObject ts = slot.object("TurretSettings");
					if (ts.valid() && turret.empty() && strcmp(slotKind, "WeaponSlotHardpoint") != 0)
					{
						turret = "    Turret\n";
						turret += "      TurretTurnRate = " + num(ts.getFloat("TurretTurnRate", 180)) + "\n";
						if (ts.getBool("AllowsPitch"))
						{
							turret += "      AllowsPitch = Yes\n";
							turret += "      TurretPitchRate = " + num(ts.getFloat("TurretPitchRate", 180)) + "\n";
							turret += "      MinPhysicalPitch = " + num(ts.getFloat("MinimumPitch") * 180.0f / kPi) + "\n";
						}
						turret += "      ControlledWeaponSlots = @SLOTS@\n";
						turret += "    End\n";
					}
				}
		}
		else if (m.isType("Physics") || m.isType("PhysicsBehavior"))
			behaviors += "  Behavior = PhysicsBehavior ModuleTag_RA3Physics\n    Mass = 50.0\n  End\n";
		else if (m.isType("DestroyDie"))
			behaviors += "  Behavior = DestroyDie ModuleTag_RA3Die\n  End\n";
		else if (m.isType("FXListBehavior"))
		{
			// its onDeath events: the engine's FXListDie (the other events: not yet)
			for (const TokenObject &ev : m.list("Event"))
			{
				const Asset *fx = ref(ev, "FX", "FXList");
				if (!fx || ev.getInt("Index") != 0)
					continue;
				behaviors += "  Behavior = FXListDie ModuleTag_RA3FXDie" + std::to_string(++fxDies) + "\n";
				behaviors += "    DeathFX = " + fxList(*fx) + "\n";
				behaviors += std::string("    OrientToObject = ") + (ev.getBool("OrientToObject", true) ? "Yes" : "No") + "\n";
				behaviors += "  End\n";
			}
		}
		else
			res.skipped.push_back("Behaviors/" + moduleName(m.type()));
	}
	{
		std::string slots;
		for (int k = 0; k < (used ? used : 1); ++k)
			slots += std::string(k ? " " : "") + SLOTS[k];
		const size_t at = turret.find("@SLOTS@");
		if (at != std::string::npos)
			turret.replace(at, 7, slots);
	}
	if (!weaponSet.empty())
		s += "  WeaponSet\n    Conditions = None\n" + weaponSet + "  End\n";

	// --- body: every engine object needs one ---
	bool hasBody = false;
	for (const TokenObject &b : modules(t, "Body"))
	{
		// the bodies that can be hurt become the engine's ActiveBody (StructureBody and PropBody are
		// ActiveBody with a few more fields in RA3); immortal and highlander bodies keep their names
		const char *engineBody = nullptr;
		if (b.isType("ActiveBody") || b.isType("StructureBody") || b.isType("PropBody"))
			engineBody = "ActiveBody";
		else if (b.isType("HighlanderBody"))
			engineBody = "HighlanderBody";
		else if (b.isType("ImmortalBody"))
			engineBody = "ImmortalBody";
		if (!engineBody)
		{
			res.skipped.push_back("Body/" + moduleName(b.type()));
			continue;
		}
		const float maxHealth = b.getFloat("MaxHealth", 100);
		float initial = b.getFloat("InitialHealth", -1);
		if (initial <= 0)
			initial = maxHealth;
		s += std::string("  Body = ") + engineBody + " ModuleTag_RA3Body\n";
		s += "    MaxHealth = " + num(maxHealth) + "\n    InitialHealth = " + num(initial) + "\n  End\n";
		hasBody = true;
		break;
	}
	if (!hasBody)
		s += "  Body = InactiveBody ModuleTag_RA3Body\n  End\n";

	// --- AI ---
	bool ai = false;
	for (const TokenObject &a : modules(t, "AI"))
	{
		if (!a.isType("AIUpdate"))
		{
			res.skipped.push_back("AI/" + moduleName(a.type()));
			continue;
		}
		ai = true;
	}
	if (ai || !weaponSet.empty())
	{
		s += "  Behavior = AIUpdateInterface ModuleTag_RA3AI\n";
		s += turret;
		s += "    AutoAcquireEnemiesWhenIdle = Yes\n";
		s += "  End\n";
	}
	if (!locoLine.empty())
	{
		if (ai || !weaponSet.empty())
			s += locoLine;
		else
			res.notes.push_back(id + ": a locomotor without an AI module is left out");
	}
	s += behaviors;

	// --- geometry ---
	const TokenObject geo = t.object("Geometry");
	if (geo.valid())
	{
		const std::vector<TokenObject> shapes = geo.list("Shape");
		if (!shapes.empty())
		{
			const TokenObject &sh = shapes[0];
			const char *type = enumName(GeometryTypeNames, sh.getInt("Type"));
			s += std::string("  Geometry = ") + (type && !strcmp(type, "BOX") ? "BOX" : type && !strcmp(type, "CYLINDER") ? "CYLINDER" : "SPHERE") + "\n";
			s += "  GeometryMajorRadius = " + num(sh.getFloat("MajorRadius", 10)) + "\n";
			s += "  GeometryMinorRadius = " + num(sh.getFloat("MinorRadius", 10)) + "\n";
			s += "  GeometryHeight = " + num(sh.getFloat("Height", 10)) + "\n";
			s += std::string("  GeometryIsSmall = ") + (geo.getBool("IsSmall") ? "Yes" : "No") + "\n";
		}
	}
	for (const char *list : {"ClientBehaviors"})
		for (const TokenObject &m : t.list(list))
			res.skipped.push_back(std::string(list) + "/" + moduleName(m.type()));
	s += "End\n\n";
	res.objectIni = s;
	return true;
}

} // namespace

bool importGameObject(const Asset &gameObject, const ImportOptions &options, std::set<std::string> &done,
                      ImportResult &out)
{
	Importer imp(options, done, out);
	out.ok = imp.run(gameObject);
	return out.ok;
}

// --- what Red Alert 3's data says about a unit (R5's reference values) -------------------------
namespace
{

std::string jsonString(const std::string &v)
{
	std::string s = "\"";
	for (char c : v)
	{
		if (c == '"' || c == '\\')
			s += '\\';
		if ((unsigned char)c >= 32)
			s += c;
	}
	return s + "\"";
}

std::string flagNames(const std::vector<uint32_t> &words, const EnumName *table)
{
	std::string s;
	for (const EnumName *e = table; e->name; ++e)
		if (flagSet(words, e->value))
			s += std::string(s.empty() ? "" : " ") + e->name;
	return s;
}

/// a RangeDuration (MinSeconds, MaxSeconds) as "[min, max]"; [0, 0] when absent
std::string duration(const TokenObject &t, const char *field)
{
	const TokenObject d = t.object(field);
	if (!d.valid())
		return "[0, 0]";
	return "[" + num(d.getFloat("MinSeconds")) + ", " + num(d.getFloat("MaxSeconds")) + "]";
}

const char *const NUGGET_NAMES[] = {
	"DamageNugget", "ProjectileNugget", "SuppressionNugget", "InformTargetNugget", "DOTNugget", "AttributeModifierNugget",
	"ActivateLaserNugget", "MetaImpactNugget", "WeaponOCLNugget", "SpecialPowerNugget", "LineDamageNugget", "AttachNugget",
	"ParalyzeNugget", "TintObjectsNugget", "LeechHealthDamageNugget", "ActivateLinearDamageNugget",
	"ActivateLiftObjectNugget", "SecondaryDamageNugget", "StripMaxHealthPercentNugget", "ActivateStreamNugget",
	"DamageFieldNugget", "FireLogicNugget", "GrabNugget", "HordeTransferNugget", "LuaEventNugget", "SlaveAttackNugget",
	"SpawnAndFadeNugget", "DamageContainedNugget", "ClearNuggets", "EmotionWeaponNugget", "CaptureNugget",
	"FlammableNugget", "HealthUpgradeNugget", "DecalNugget", "TeleportNugget", "TerrainMagicNugget",
};

std::string nuggetName(uint32_t typeHash)
{
	for (const char *n : NUGGET_NAMES)
		for (const char *suffix : {"", "Type", "Data"})
			if (hash((std::string(n) + suffix).c_str()) == typeHash)
				return n;
	return hex(typeHash);
}

const Asset *refOf(const TokenObject &o, const char *field, const char *type, const ImportOptions &opt)
{
	if (const Asset *a = o.getRef(field))
		return a;
	const uint32_t h = o.getU32(field);
	return h && opt.find ? opt.find(type, h) : nullptr;
}

/// the first DamageNugget the weapon reaches (through warheads): damage, radius, taper-off, type
bool firstDamage(const Asset &w, const ImportOptions &opt, TokenObject &out, int depth)
{
	if (depth > 4)
		return false;
	for (const TokenObject &n : TokenObject::root(w).list("Nuggets"))
	{
		if (n.isType("DamageNugget"))
		{
			out = n;
			return true;
		}
		if (const Asset *wh = refOf(n, "WarheadTemplate", "WeaponTemplate", opt))
			if (firstDamage(*wh, opt, out, depth + 1))
				return true;
	}
	return false;
}

std::string weaponFacts(const Asset &w, const ImportOptions &opt, int depth)
{
	const TokenObject t = TokenObject::root(w);
	std::string s = "{\"name\": " + jsonString(w.instanceName());
	s += ", \"range\": " + num(t.getFloat("AttackRange"));
	s += ", \"min_range\": " + num(t.getFloat("MinimumAttackRange"));
	s += ", \"aim_delta\": " + num(t.getFloat("AcceptableAimDelta") * 180.0f / kPi);
	s += ", \"clip\": " + std::to_string(t.getInt("ClipSize"));
	s += ", \"auto_reload\": " + std::to_string(t.getInt("AutoReloadsClip"));
	s += ", \"pre_attack\": " + duration(t, "PreAttackDelay");
	s += ", \"firing\": " + duration(t, "FiringDuration");
	s += ", \"cooldown\": " + duration(t, "CoolDownDelayBetweenShots");
	s += ", \"reload\": " + duration(t, "ClipReloadTime");
	s += ", \"anti\": " + jsonString(flagNames(t.getFlags("RequiredAntiMask", WeaponAntiWords), WeaponAntiNames));
	s += ", \"fire_while_moving\": " + std::string(t.getBool("CanFireWhileMoving") ? "true" : "false");
	s += ", \"speed\": " + num(t.getFloat("WeaponSpeed"));
	std::string nuggets;
	for (const TokenObject &n : t.list("Nuggets"))
		nuggets += std::string(nuggets.empty() ? "" : ", ") + jsonString(nuggetName(n.type()));
	s += ", \"nuggets\": [" + nuggets + "]";
	TokenObject d;
	if (firstDamage(w, opt, d, depth))
	{
		const char *type = enumName(DamageTypeNames, d.getInt("DamageType"));
		s += ", \"damage\": " + num(d.getFloat("Damage"));
		s += ", \"radius\": " + num(d.getFloat("Radius"));
		s += ", \"taper_off\": " + num(d.getFloat("DamageTaperOff"));
		s += ", \"damage_type\": " + jsonString(type ? type : "?");
	}
	return s + "}";
}

} // namespace

std::string unitFacts(const Asset &go, const ImportOptions &opt, std::vector<const Asset *> &armors)
{
	const TokenObject t = TokenObject::root(go);
	std::string s = "{\"name\": " + jsonString(go.instanceName());
	s += ", \"source\": " + jsonString(go.source ? go.source : "");
	s += ", \"side\": " + jsonString(t.getString("Side"));
	s += ", \"kind\": " + jsonString(flagNames(t.getFlags("KindOf", KindOfWords), KindOfNames));
	const TokenObject resInfo = t.object("ObjectResourceInfo");
	const std::vector<TokenObject> costs = resInfo.valid() ? resInfo.list("BuildCost") : std::vector<TokenObject>();
	s += ", \"cost\": " + num(costs.empty() ? 0 : costs[0].getNumber("Amount"));
	s += ", \"build_time\": " + num(t.getFloat("BuildTime"));
	const TokenObject vision = t.object("VisionInfo");
	s += ", \"vision\": " + num(vision.valid() ? vision.getFloat("VisionRange") : 0);
	float health = 0;
	for (const TokenObject &b : modules(t, "Body"))
		if ((health = b.getFloat("MaxHealth")) > 0)
			break;
	s += ", \"health\": " + num(health);
	// the first shape of the geometry (weapons reach to its edge)
	const TokenObject geo = t.object("Geometry");
	const std::vector<TokenObject> shapes = geo.valid() ? geo.list("Shape") : std::vector<TokenObject>();
	if (!shapes.empty())
	{
		const char *type = enumName(GeometryTypeNames, shapes[0].getInt("Type"));
		s += ", \"geometry\": {\"type\": " + jsonString(type ? type : "?") + ", \"major\": " + num(shapes[0].getFloat("MajorRadius")) +
		     ", \"minor\": " + num(shapes[0].getFloat("MinorRadius")) + ", \"height\": " + num(shapes[0].getFloat("Height")) + "}";
	}
	// armor: the set without conditions
	std::string armor;
	for (const TokenObject &as : t.list("ArmorSet"))
	{
		if (!allZero(as.getFlags("Conditions", 1)))
			continue;
		if (const Asset *a = refOf(as, "Armor", "ArmorTemplate", opt))
		{
			armor = a->instanceName();
			if (std::find(armors.begin(), armors.end(), a) == armors.end())
				armors.push_back(a);
		}
		break;
	}
	s += ", \"armor\": " + jsonString(armor);
	// movement: the NORMAL locomotor set (speed) and its locomotor (turn and acceleration times)
	const int NORMAL = enumValue(LocomotorSetTypeNames, "NORMAL");
	for (const TokenObject &ls : t.list("LocomotorSet"))
	{
		if (ls.getInt("Condition", NORMAL) != NORMAL)
			continue;
		s += ", \"speed\": " + num(ls.getFloat("Speed"));
		if (const Asset *l = refOf(ls, "Locomotor", "LocomotorTemplate", opt))
		{
			auto f = [&](uint32_t off) { float v = 0; if (off + 4 <= l->size) memcpy(&v, l->data + off, 4); return v; };
			s += ", \"locomotor\": " + jsonString(l->instanceName());
			s += ", \"turn_time\": " + num(f(20)) + ", \"accel_time\": " + num(f(52)) + ", \"brake_time\": " + num(f(64));
		}
		break;
	}
	// weapons: every slot of the weapon set modules, with the conditions a weapon needs
	std::string weapons;
	for (const TokenObject &m : t.list("Behaviors"))
	{
		if (!m.isType("WeaponSetUpdate"))
			continue;
		for (const char *slotKind : {"WeaponSlotTurret", "WeaponSlotHardpoint", "WeaponSlotHierarchicalTurret", "WeaponSlotContained"})
			for (const TokenObject &slot : m.list(slotKind))
				for (const TokenObject &w : slot.list("Weapon"))
				{
					const Asset *wt = refOf(w, "Template", "WeaponTemplate", opt);
					if (!wt)
						continue;
					const char *ordering = enumName(WeaponSlotTypeNames, w.getInt("Ordering"));
					std::string e = "{\"slot\": " + jsonString(slotKind + 10) + ", \"slot_id\": " + std::to_string(slot.getU32("ID"));
					e += ", \"ordering\": " + jsonString(ordering ? ordering : "?");
					e += ", \"status\": " + jsonString(flagNames(w.getFlags("ObjectStatus", ObjectStatusWords), ObjectStatusNames));
					const Asset *up = refOf(w, "Upgrade", "UpgradeTemplate", opt);
					e += ", \"upgrade\": " + jsonString(up ? up->instanceName() : "");
					e += ", \"weapon\": " + weaponFacts(*wt, opt, 0) + "}";
					weapons += std::string(weapons.empty() ? "" : ", ") + e;
				}
	}
	s += ", \"weapons\": [" + weapons + "]";
	return s + "}";
}

std::string armorFacts(const Asset &a)
{
	const TokenObject t = TokenObject::root(a);
	std::string s = "{\"name\": " + jsonString(a.instanceName());
	s += ", \"default\": " + num(t.getFloat("Default", 1));
	std::string types;
	for (const TokenObject &e : t.list("Armor"))
	{
		const char *type = enumName(DamageTypeNames, e.getInt("Damage"));
		types += std::string(types.empty() ? "" : ", ") + jsonString(type ? type : "?") + ": " + num(e.getFloat("Percent", 1));
	}
	s += ", \"types\": {" + types + "}";
	s += ", \"front\": " + num(t.getFloat("DamageScalar", 1));
	s += ", \"side\": " + num(t.getFloat("SideDamageScalar", 1));
	s += ", \"rear\": " + num(t.getFloat("RearDamageScalar", 1));
	s += ", \"flanked\": " + num(t.getFloat("FlankedPenalty", 0));
	return s + "}";
}

} // namespace Sage
