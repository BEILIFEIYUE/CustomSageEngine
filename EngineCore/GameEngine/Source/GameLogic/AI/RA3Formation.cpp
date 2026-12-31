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

// RA3Formation.cpp -- see RA3Formation.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "GameLogic/RA3Formation.h"

#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageXmlView.h"
#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Pathfinder.h"	// (SG2: RA3Pathfinder::ra3PickAskedZOld)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace
{

struct UnitDef
{
	std::vector<RA3AI::ObjectFilter> include, exclude;
	/// (546990, E1) none of those left out, and one of those it names: a definition that names nobody takes nobody (the data has none).
	/// CSE_RA3_FORMATION_STEPS_OLD=1: everybody, as before
	Bool takes(const Object *obj) const
	{
		for (const RA3AI::ObjectFilter &f : exclude)
			if (f.matches(obj, nullptr))
				return FALSE;
		for (const RA3AI::ObjectFilter &f : include)
			if (f.matches(obj, nullptr))
				return TRUE;
		return include.empty() && !RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_FORMATION_STEPS_OLD") );
	}
};

struct Cell
{
	std::vector<UnsignedInt> defs;	///< the unit definitions it takes (instance ids)
};

typedef std::vector<Cell> Row;

struct Template
{
	std::string name;
	Real maxDrag = 0.0f;
	UnsignedInt maxUnits = 0;
	std::vector<Row> rows;
	Int width() const
	{
		size_t w = 1;
		for (const Row &r : rows)
			w = std::max(w, r.size());
		return (Int)w;
	}
};

struct Data
{
	Bool loaded = FALSE;
	Real rowPadding = 20.0f;
	Real columnPadding = 20.0f;
	Real activateDragDistance = 0.0f;
	std::map<UnsignedInt, UnitDef> defs;
	std::vector<Template> selection;	///< by MaxDragLength
};

Data s_data;

Bool logOn()
{
	static const Bool on = getenv("CSE_RA3_FORMATION_LOG") != nullptr;
	return on;
}

const Sage::Asset *newest(const Sage::Asset *listed)
{
	if (!TheSageAssetManager || !listed)
		return nullptr;
	Sage::AssetDatabase &db = TheSageAssetManager->database();
	const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
	if (a && !db.ensureData(a))
		return nullptr;
	return a;
}

std::vector<Sage::XmlView> allOf(const char *type, const Sage::XmlLayout &layout)
{
	std::vector<Sage::XmlView> out;
	for (const Sage::Asset *listed : TheSageAssetManager->database().all(Sage::hash(type)))
	{
		Sage::XmlView v = Sage::XmlView::of(newest(listed), layout);
		if (v.valid() && std::find_if(out.begin(), out.end(), [&v](const Sage::XmlView &o) { return o.asset() == v.asset(); }) == out.end())
			out.push_back(v);
	}
	return out;
}

void load()
{
	if (s_data.loaded)
		return;
	s_data.loaded = TRUE;
	if (!TheSageAssetManager)
		return;
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return;
	for (const Sage::XmlView &fa : allOf("FormationAssistant", *layout))
		if (_stricmp(fa.asset()->instanceName(), "FormationAssistant_Main") == 0)
		{
			s_data.rowPadding = fa.real("RowPadding", 20.0f);
			s_data.columnPadding = fa.real("ColumnPadding", 20.0f);
			s_data.activateDragDistance = fa.real("ActivateDragDistance", 0.0f);
		}
	for (const Sage::XmlView &d : allOf("FormationAssistantUnitDefinition", *layout))
	{
		UnitDef def;
		for (const Sage::XmlView &f : d.list("IncludeObjectFilter"))
			def.include.push_back(RA3AI::ObjectFilter(f));
		for (const Sage::XmlView &f : d.list("ExcludeObjectFilter"))
			def.exclude.push_back(RA3AI::ObjectFilter(f));
		s_data.defs[d.asset()->instanceId] = def;
	}
	for (const Sage::XmlView &s : allOf("FormationSelectionTemplate", *layout))
	{
		Template t;
		t.name = s.asset()->instanceName();
		t.maxDrag = s.real("MaxDragLength");
		t.maxUnits = (UnsignedInt)s.integer("MaxUnitsSelected");
		const Sage::XmlView ft = Sage::XmlView::of(newest(s.ref("FormationAssistantTemplate")), *layout);
		if (!ft.valid())
			continue;
		for (const Sage::XmlView &r : ft.list("Row"))
		{
			Row row;
			for (const Sage::XmlView &c : r.list("Cell"))
			{
				Cell cell;
				cell.defs = c.ids("Definition");
				row.push_back(cell);
			}
			if (!row.empty())
				t.rows.push_back(row);
		}
		if (!t.rows.empty())
			s_data.selection.push_back(t);
	}
	std::stable_sort(s_data.selection.begin(), s_data.selection.end(), [](const Template &a, const Template &b) {
		return a.maxDrag != b.maxDrag ? a.maxDrag < b.maxDrag : _stricmp(a.name.c_str(), b.name.c_str()) < 0;
	});
	if (logOn())
		fprintf(stderr, "[ra3formation] %u unit definitions, %u templates, padding %.1f / %.1f\n", (unsigned)s_data.defs.size(),
			(unsigned)s_data.selection.size(), s_data.rowPadding, s_data.columnPadding);
}

/// does this unit go in this cell (one of its definitions takes it)? which definition (0: none)
UnsignedInt takenBy(const Cell &cell, const Object *obj)
{
	for (UnsignedInt id : cell.defs)
	{
		std::map<UnsignedInt, UnitDef>::const_iterator d = s_data.defs.find(id);
		if (d != s_data.defs.end() && d->second.takes(obj))
			return id;
	}
	return 0;
}

/// 549DF0: the smallest selection template that takes so many, else the largest
Int templateFor(size_t n)
{
	Int k = -1, largest = 0;
	for (Int i = 0; i < (Int)s_data.selection.size(); ++i)
	{
		const UnsignedInt units = s_data.selection[i].maxUnits;
		if (units >= n && (k < 0 || units < s_data.selection[k].maxUnits))
			k = i;
		if (units > s_data.selection[largest].maxUnits)
			largest = i;
	}
	return k < 0 ? largest : k;
}

/// (550C00, 554D40; E1 + E2) the last bits of a turned place, a LARGE_RECTANGLE_PATHFIND's room, and who changes places with whom when there are more than
/// 28. CSE_RA3_FORMATION_STEPS_OLD=1: as before
Bool stepsAsTheirs()
{
	return RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_FORMATION_STEPS_OLD") );
}

/// 546890 (E1): the room a unit has in its row, across and behind
void roomOf(const Object *obj, Int &across, Int &behind)
{
	across = behind = (Int)(obj->getGeometryInfo().getBoundingCircleRadius() * 2.0f + 1.0f);
	if (!stepsAsTheirs() || !RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(RA3GameObjectTemplate::kindOfBit("LARGE_RECTANGLE_PATHFIND")))
		return;
	const GeometryInfo &geom = obj->getGeometryInfo();
	GeometryType type = geom.getGeomType();
	Real major = geom.getMajorRadius(), minor = geom.getMinorRadius();
	RA3GeometryInfo::asOneShape(geom, type, major, minor);
	behind = (Int)(major * 2.0f + 8.0f);
	across = (Int)(minor * 2.0f + 8.0f);
}

/// (54E640, E1) which of two comes first: by the template's id (its name's hash), then the one that is not TRANSFORMATION_TOGGLE_STATE
struct Sorted
{
	UnsignedInt id;
	Bool toggled;
	size_t slot;
	Bool operator<(const Sorted &o) const { return id != o.id ? id < o.id : !toggled && o.toggled; }
};

void insertInPlace(Sorted *first, Sorted *from, Sorted *last)	///< 54F550; 54F5A0 the same, sure of a smaller one in front
{
	for (Sorted *i = from; i != last; ++i)
	{
		const Sorted v = *i;
		Sorted *p = i;
		for (; p != first && v < p[-1]; --p)
			*p = p[-1];
		*p = v;
	}
}

/** (554C20, 554290, 54F600, 54F690, E1) the original's library sort: halves down to 28 by the middle one of three, then each put into its place. Those alike do
	not keep their order, and 554D40 looks at them in the order this leaves. (552590, its way out when the halves come out bad 2 log2 n times:
	not reached with what a player can select; the standard library's) */
void sortAsTheirs(std::vector<Sorted> &v)
{
	const Int LEAF = 28;
	if (v.empty())
		return;
	Int bits = 0;
	for (size_t n = v.size(); n != 0; n >>= 1)
		++bits;
	struct Halves
	{
		static const Sorted *middle(const Sorted *a, const Sorted *b, const Sorted *c)
		{
			if (*a < *b)
				return *b < *c ? b : *a < *c ? c : a;
			return *a < *c ? a : *b < *c ? c : b;
		}
		static void of(Sorted *first, Sorted *last, Int depth)
		{
			while (last - first > LEAF && depth > 0)
			{
				const Sorted pivot = *middle(first, first + (last - first) / 2, last - 1);
				--depth;
				Sorted *a = first, *b = last;
				for (;; ++a)
				{
					while (*a < pivot)
						++a;
					--b;
					while (pivot < *b)
						--b;
					if (a >= b)
						break;
					std::swap(*a, *b);
				}
				of(a, last, depth);
				last = a;
			}
			if (depth == 0 && last - first > 1)
			{
				std::make_heap(first, last);
				std::sort_heap(first, last);
			}
		}
	};
	Sorted *first = &v[0], *last = first + v.size();
	Halves::of(first, last, 2 * bits - 2);
	insertInPlace(first, first + 1, (Int)v.size() <= LEAF ? last : first + LEAF);
	if ((Int)v.size() > LEAF)
		insertInPlace(first, first + LEAF, last);
}

/// 554D40 (E1 + E2: 554F00-5550D5): units alike change places when that makes the two's squared distances smaller, at most n^2 times
void changePlaces(std::vector<RA3Formation::Slot> &out)
{
	static const Int s_toggled = RA3WeaponStatuses::statusIndex("TRANSFORMATION_TOGGLE_STATE");
	std::vector<Sorted> in;
	for (size_t i = 0; i < out.size(); ++i)
	{
		const Sorted s = { Sage::instanceHash(out[i].unit->getTemplate()->getName().str()),
			s_toggled >= 0 && RA3WeaponStatuses::isOn(out[i].unit, s_toggled) ? TRUE : FALSE, i };
		in.push_back(s);
	}
	sortAsTheirs(in);
	Int left = (Int)(out.size() * out.size());
	for (size_t from = 0, to = 0; from < in.size(); from = to)
	{
		while (to < in.size() && !(in[from] < in[to]))
			++to;
		for (size_t a = from; a < to; ++a)
		{
			RA3Formation::Slot &A = out[in[a].slot];
			const Coord3D *one = A.unit->getPosition();
			Real mine = sqr(one->x - A.place.x) + sqr(one->y - A.place.y);
			for (size_t b = a + 1; b < to; ++b)
			{
				RA3Formation::Slot &B = out[in[b].slot];
				const Coord3D *other = B.unit->getPosition();
				if (!(sqr(other->x - B.place.x) + sqr(other->y - B.place.y) + mine >
				      sqr(one->x - B.place.x) + sqr(other->x - A.place.x) + sqr(one->y - B.place.y) + sqr(other->y - A.place.y)))
					continue;
				if (--left < 0)
					return;
				std::swap(A.unit, B.unit);
				one = A.unit->getPosition();
				mine = sqr(one->x - A.place.x) + sqr(one->y - A.place.y);
				b = a;	// (from the next one again)
			}
		}
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3Formation::on()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_FORMATION_OLD") && CSE_LOGIC_ENV("CSE_RA3_FORMATION_OLD")[0] == '1';
	const Sage::Game game = Sage::currentGame();
	// (11-02 audit) only with SAGE data: Sage::currentGame() is Red Alert 3 by default, also in a Generals game (with
	// -ra3game in a Generals folder its groups would take Red Alert 3's formations)
	return !old && TheGlobalData && TheGlobalData->m_ra3Only && (game == Sage::Game::RedAlert3 || game == Sage::Game::Uprising);
}

//-------------------------------------------------------------------------------------------------
Int RA3Formation::draggedTemplate(Real length, size_t units)
{
	load();
	const Int all = static_cast<Int>(s_data.selection.size());
	if (stepsAsTheirs() && all > 0 && s_data.activateDragDistance > length)
		return templateFor(units);
	for (Int i = 0; i < all; ++i)
		if (s_data.selection[i].maxDrag >= length)
			return i;
	return all - 1;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Formation::layout(const std::vector<Object *> &objs, const Coord3D &at, Real angle, Int templateIndex,
	std::vector<Coord3D> &out, std::vector<Int> *slotPriority)
{
	load();
	if (s_data.selection.empty() || objs.empty())
		return FALSE;
	const Int n = (Int)objs.size();
	Int k = templateIndex;
	if (k < 0)
	{
		k = (Int)s_data.selection.size() - 1;
		for (Int i = 0; i < (Int)s_data.selection.size(); ++i)
			if (s_data.selection[i].maxUnits >= (UnsignedInt)n)
			{
				k = i;
				break;
			}
	}
	if (k >= (Int)s_data.selection.size())
		k = (Int)s_data.selection.size() - 1;
	const Template &t = s_data.selection[k];

	// the rows: each of the template's, again while it takes units; then what is left, as wide as the template
	struct Placed
	{
		Int unit;
		UnsignedInt def;
	};
	std::vector<std::vector<Placed> > rows;
	std::vector<Bool> taken(n, FALSE);
	Int left = n;
	for (const Row &row : t.rows)
		while (left > 0)
		{
			std::vector<Placed> placed;
			for (const Cell &cell : row)
				for (Int u = 0; u < n; ++u)
				{
					if (taken[u])
						continue;
					const UnsignedInt def = takenBy(cell, objs[u]);
					if (def)
					{
						taken[u] = TRUE;
						--left;
						placed.push_back({u, def});
						break;
					}
				}
			if (placed.empty())
				break;
			rows.push_back(placed);
		}
	const Int width = t.width();
	for (Int u = 0; u < n; ++u)
		if (!taken[u])
		{
			if (rows.empty() || rows.back().empty() || rows.back().front().def != 0 || (Int)rows.back().size() >= width)
				rows.push_back(std::vector<Placed>());
			rows.back().push_back({u, 0});
		}

	// the places: across centred, rows deeper by the deepest cell before and RowPadding
	struct Slot
	{
		Real x, y;
		UnsignedInt def;
		Int unit;
		Int row;	// (M3 commit D) its row (0: the first): the slot priority
	};
	std::vector<Slot> slots;
	Real depth = 0.0f;
	Int rowIndex = 0;
	for (const std::vector<Placed> &row : rows)
	{
		std::vector<Real> size;
		Real across = 0.0f, deepest = 0.0f;
		for (const Placed &p : row)
		{
			const Real s = (Real)(Int)(2.0f * objs[p.unit]->getGeometryInfo().getBoundingCircleRadius() + 1.0f);
			size.push_back(s);
			across += s;
			deepest = std::max(deepest, s);
		}
		across += s_data.columnPadding * (Real)(row.size() - 1);
		Real x = -0.5f * across;
		for (size_t i = 0; i < row.size(); ++i)
		{
			slots.push_back({x + 0.5f * size[i], depth, row[i].def, row[i].unit, rowIndex});
			x += size[i] + s_data.columnPadding;
		}
		depth += deepest + s_data.rowPadding;
		++rowIndex;
	}

	// turned by angle + pi/2: across is to the left of the facing, depth behind it
	const Real c = Cos(angle), s = Sin(angle);
	std::vector<Coord3D> world(slots.size());
	for (size_t i = 0; i < slots.size(); ++i)
	{
		world[i].x = at.x - slots[i].x * s - slots[i].y * c;
		world[i].y = at.y + slots[i].x * c - slots[i].y * s;
		world[i].z = at.z;
	}

	// who goes where: swaps within a definition that make the two's squared distances smaller, at most n^2
	auto cost = [&](Int unit, size_t slot) {
		const Real dx = world[slot].x - objs[unit]->getPosition()->x, dy = world[slot].y - objs[unit]->getPosition()->y;
		return dx * dx + dy * dy;
	};
	Int swaps = 0;
	for (Bool better = TRUE; better && swaps < n * n;)
	{
		better = FALSE;
		for (size_t i = 0; i < slots.size() && swaps < n * n; ++i)
			for (size_t j = i + 1; j < slots.size() && swaps < n * n; ++j)
			{
				if (slots[i].def != slots[j].def)
					continue;
				const Int a = slots[i].unit, b = slots[j].unit;
				if (cost(b, i) + cost(a, j) < cost(a, i) + cost(b, j))
				{
					slots[i].unit = b;
					slots[j].unit = a;
					++swaps;
					better = TRUE;
				}
			}
	}

	// (rules 4, M3 commit D; IDA round 21 B 21.5.4, E2 550C00 / E1 54E780) each one's slot priority, AI+324: a counter of
	// rows + 1, one less after each row (row r: rows + 1 - r; the front row the largest, the last 2), with the slot (54E810)
	if (slotPriority)
	{
		slotPriority->assign(n, 0);
		for (size_t i = 0; i < slots.size(); ++i)
			(*slotPriority)[slots[i].unit] = (Int)rows.size() + 1 - slots[i].row;
	}
	out.assign(n, at);
	for (size_t i = 0; i < slots.size(); ++i)
	{
		Coord3D p = world[i];
		if (TheTerrainLogic)
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		// CustomSageEngine (rules 4, SG2 11-22, E30; IDA r37 form37.c 145-185, 832C20, E1: R37-04 (d)) a slot's z is the click's, not the
		// ground's: pick's height (693A00) is the asked point's own. (The drag's is alike: 832836 to 832847, E2.)
		// CSE_RA3_PICK_ASKEDZ_OLD=1: the ground's height, as before
		if (RA3Pathfinder::ra3Rules4Game() && !RA3Pathfinder::ra3PickAskedZOld())
			p.z = at.z;
		out[slots[i].unit] = p;
	}
	if (logOn())
	{
		fprintf(stderr, "[ra3formation] frame %u: %d units, template %s (%d), %u rows, %d swaps, at %.1f %.1f angle %.4f\n",
			TheGameLogic ? TheGameLogic->getFrame() : 0u, n, t.name.c_str(), k, (unsigned)rows.size(), swaps, at.x, at.y, angle);
		for (Int u = 0; u < n; ++u)
			fprintf(stderr, "[ra3formation]   %u %s -> %.1f %.1f\n", (unsigned)objs[u]->getID(),
				objs[u]->getTemplate()->getName().str(), out[u].x, out[u].y);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Formation::layoutMove(const std::vector<Object *> &objs, const Coord3D &at, Bool reverse, std::vector<Coord3D> &out,
	std::vector<Int> *slotPriority, Real *facing)
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_AUTOFORM_OLD") && CSE_LOGIC_ENV("CSE_RA3_AUTOFORM_OLD")[0] == '1';
	if (old || !on() || objs.size() < 2)
		return FALSE;
	load();
	if (s_data.selection.empty())
		return FALSE;
	const Int n = (Int)objs.size();

	// the template (549DF0)
	Int k = -1;
	UnsignedInt best = 0xFFFFFFFFu;
	for (Int i = 0; i < (Int)s_data.selection.size(); ++i)
		if (s_data.selection[i].maxUnits < best && s_data.selection[i].maxUnits >= (UnsignedInt)n)
		{
			best = s_data.selection[i].maxUnits;
			k = i;
		}
	if (k < 0)
	{
		UnsignedInt most = 0;
		for (Int i = 0; i < (Int)s_data.selection.size(); ++i)
			if (s_data.selection[i].maxUnits > most)
			{
				most = s_data.selection[i].maxUnits;
				k = i;
			}
	}
	if (k < 0)
		return FALSE;
	const Template &t = s_data.selection[k];

	// the cell size (832C20, 688230; the data override at +272 taken as none) and the centre
	UnsignedInt cells = 0;
	Real cx = 0.0f, cy = 0.0f;
	for (const Object *obj : objs)
	{
		Real d = obj->getGeometryInfo().getBoundingCircleRadius() * 2.0f;
		if (d > 20.0f && d < 40.0f)
			d = 40.0f;
		Int c = (Int)(d * 0.05f + 0.3f);
		if (c == 0)
			c = 1;
		cells = std::max(cells, (UnsignedInt)c);
		cx += obj->getPosition()->x;
		cy += obj->getPosition()->y;
	}
	cx = (Real)(cx * (1.0 / (double)n));
	cy = (Real)(cy * (1.0 / (double)n));
	const Int size = (Int)ceil((double)(20 * cells));

	// the rows filled in order, each from its middle cell outwards (553CB0)
	std::vector<std::vector<Int> > rowUnits;	// per template row: the unit in each cell, -1 none
	Int next = 0;
	for (const Row &row : t.rows)
	{
		if (next >= n)
			break;
		const Int c = (Int)row.size();
		std::vector<Int> units(c, -1);
		Int idx = (c - 1) >> 1, sign = 1;
		for (Int step = 1, left = c; left > 0 && next < n; ++step, --left)
		{
			units[idx] = next++;
			idx += step * sign;
			sign = -sign;
		}
		rowUnits.push_back(units);
	}

	// the slots (550C00): across centred on the filled cells, in each row from the middle cell outwards
	struct Slot
	{
		Real x, y;
		Int unit;
		Int row;	// (M3 commit D) its row (0: the first): the slot priority
	};
	std::vector<Slot> slots;
	Int depth = 0;
	Int rowIndex = 0;
	for (const std::vector<Int> &units : rowUnits)
	{
		const Int c = (Int)units.size();
		std::vector<Int> centre(c, 0);
		Int x = 0, deepest = 0;
		for (Int i = 0; i < c; ++i)
			if (units[i] >= 0)
			{
				centre[i] = x + size / 2;
				x = (Int)((Real)size + s_data.columnPadding + (Real)x);
				deepest = std::max(deepest, size);
			}
		const Int half = (Int)(((Real)x - s_data.columnPadding) * 0.5f);
		Int idx = (c - 1) >> 1, sign = 1;
		for (Int step = 1, left = c; left > 0; ++step, --left)
		{
			if (units[idx] >= 0)
				slots.push_back({(Real)(centre[idx] - half), (Real)depth, units[idx], rowIndex});
			idx += step * sign;
			sign = -sign;
		}
		depth = (Int)((Real)deepest + s_data.rowPadding + (Real)depth);
		++rowIndex;
	}

	// turned (54CDE0) to face from the centre to the place
	Real angle = (Real)atan2(at.y - cy, at.x - cx);
	if (reverse)
		angle -= PI;
	if (facing)
		*facing = angle;
	const Real c = Cos(angle), s = Sin(angle);
	std::vector<Coord3D> world(slots.size());
	for (size_t i = 0; i < slots.size(); ++i)
	{
		world[i].x = at.x - slots[i].x * s - slots[i].y * c;
		world[i].y = at.y + slots[i].x * c - slots[i].y * s;
		world[i].z = at.z;
	}

	// who goes where (553990: up to 4 passes of 54E810 while one swaps; at most n^2 swaps a pass; after a swap the
	// slot's new unit is tried against the later slots again)
	auto dist2 = [&](Int unit, size_t slot) {
		const Real dx = objs[unit]->getPosition()->x - world[slot].x, dy = objs[unit]->getPosition()->y - world[slot].y;
		return dy * dy + dx * dx;
	};
	const Int m = (Int)slots.size();
	Int swaps = 0;
	for (Int pass = 0; pass < 4; ++pass)
	{
		Bool swapped = FALSE, out_of_swaps = FALSE;
		Int limit = m * m;
		for (Int i = 0; i < m && !out_of_swaps; ++i)
		{
			Int a = slots[i].unit;
			Real costA = dist2(a, i);
			for (Int j = i + 1; j < m; ++j)
			{
				const Int b = slots[j].unit;
				if (b == a || !(dist2(b, j) + costA > dist2(a, j) + dist2(b, i)))
					continue;
				if (--limit < 0)
				{
					out_of_swaps = TRUE;
					break;
				}
				slots[i].unit = b;
				slots[j].unit = a;
				swapped = TRUE;
				++swaps;
				a = b;
				costA = dist2(a, i);
				j = i;	// (the loop's ++j: the slots after i again)
			}
		}
		if (!swapped)
			break;
	}

	// (rules 4, M3 commit D; IDA round 21 B 21.5.4) each one's slot priority, AI+324: row r of rows gets rows + 1 - r
	// (550C00), with the slot (54E810); one no cell takes: 0
	if (slotPriority)
	{
		slotPriority->assign(n, 0);
		for (size_t i = 0; i < slots.size(); ++i)
			(*slotPriority)[slots[i].unit] = (Int)rowUnits.size() + 1 - slots[i].row;
	}
	out.assign(n, at);
	for (size_t i = 0; i < slots.size(); ++i)
	{
		Coord3D p = world[i];
		if (TheTerrainLogic)
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		// CustomSageEngine (rules 4, SG2 11-22, E30; IDA r37 form37.c 145-185, 832C20, E1: R37-04 (d)) a slot's z is the click's, not the
		// ground's: pick's height (693A00) is the asked point's own. (The drag's is alike: 832836 to 832847, E2.)
		// CSE_RA3_PICK_ASKEDZ_OLD=1: the ground's height, as before
		if (RA3Pathfinder::ra3Rules4Game() && !RA3Pathfinder::ra3PickAskedZOld())
			p.z = at.z;
		out[slots[i].unit] = p;
	}
	if (logOn())
	{
		fprintf(stderr, "[ra3formation] frame %u: move of %d units, template %s (%d), cell %d, %u rows, %d swaps, at %.1f %.1f angle %.4f\n",
			TheGameLogic ? TheGameLogic->getFrame() : 0u, n, t.name.c_str(), k, size, (unsigned)rowUnits.size(), swaps, at.x, at.y,
			angle);
		for (Int u = 0; u < n; ++u)
			fprintf(stderr, "[ra3formation]   %u %s -> %.1f %.1f\n", (unsigned)objs[u]->getID(),
				objs[u]->getTemplate()->getName().str(), out[u].x, out[u].y);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Formation::layoutDragged(const std::vector<Object *> &objs, const Coord3D &at, Real angle, Int templateIndex,
	std::vector<Slot> &out)
{
	out.clear();
	load();
	if (s_data.selection.empty() || objs.empty())
		return FALSE;
	Int k = templateIndex < 0 ? templateFor(objs.size()) : templateIndex;
	if (k >= (Int)s_data.selection.size())
		k = (Int)s_data.selection.size() - 1;

	// (54D210) the nearest to the place first
	std::vector<Object *> left = objs;
	std::stable_sort(left.begin(), left.end(), [&at](const Object *a, const Object *b) {
		const Coord3D *p = a->getPosition(), *q = b->getPosition();
		return sqr(p->y - at.y) + sqr(p->x - at.x) < sqr(q->y - at.y) + sqr(q->x - at.x);
	});

	// (553FD0, 553A90) the rows, each again while it takes one; in a row the middle cell first, then outwards; a cell takes, by its
	// definitions in turn, the first unit left that passes. A unit no row takes has no place
	std::vector<std::vector<Object *> > rows;
	for (const Row &row : s_data.selection[k].rows)
		for (Bool took = TRUE; took && !left.empty();)
		{
			took = FALSE;
			std::vector<Object *> units(row.size(), nullptr);
			Int idx = ((Int)row.size() - 1) >> 1, sign = 1;
			for (Int step = 1; step <= (Int)row.size(); ++step)
			{
				for (size_t d = 0; d < row[idx].defs.size() && !units[idx]; ++d)
				{
					const std::map<UnsignedInt, UnitDef>::const_iterator def = s_data.defs.find(row[idx].defs[d]);
					if (def == s_data.defs.end())
						continue;
					const std::vector<Object *>::iterator u = std::find_if(left.begin(), left.end(),
						[def](const Object *obj) { return def->second.takes(obj) != FALSE; });
					if (u == left.end())
						continue;
					units[idx] = *u;
					left.erase(u);
					took = TRUE;
				}
				idx += step * sign;
				sign = -sign;
			}
			if (took)
				rows.push_back(units);
		}

	// (550C00) the filled cells across, centred, the rows one behind the other, in whole units; (546890) a cell is as wide and as deep
	// as its unit's circle. (54CDE0) turned by the angle + pi/2
	const Bool theirs = stepsAsTheirs();
	const Real c = Cos(angle), s = Sin(angle), turn = 1.5707964f + angle;	// (54CDE0, 547D00)
	const Real turnC = Cos(turn), turnS = Sin(turn);
	Int depth = 0;
	for (size_t r = 0; r < rows.size(); ++r)
	{
		const std::vector<Object *> &units = rows[r];
		std::vector<Int> centre(units.size(), 0);
		Int x = 0, deepest = 0;
		for (size_t i = 0; i < units.size(); ++i)
			if (units[i])
			{
				Int size = 0, deep = 0;
				roomOf(units[i], size, deep);
				centre[i] = x + size / 2;
				x = (Int)((Real)size + s_data.columnPadding + (Real)x);
				deepest = std::max(deepest, deep);
			}
		const Int half = (Int)(((Real)x - s_data.columnPadding) * 0.5f);
		Int idx = ((Int)units.size() - 1) >> 1, sign = 1;
		for (Int step = 1; step <= (Int)units.size(); ++step)
		{
			if (units[idx])
			{
				const Real across = (Real)(centre[idx] - half), behind = (Real)depth;
				Slot slot;
				slot.unit = units[idx];
				slot.place.x = at.x - across * s - behind * c;
				slot.place.y = at.y + across * c - behind * s;
				if (theirs)
				{
					slot.place.x = -turnS * behind + turnC * across + at.x;
					slot.place.y = turnC * behind + turnS * across + at.y;
				}
				slot.place.z = at.z;	// (832836 to 832847, E2: the place clicked's, not the ground's there)
				slot.priority = (Int)rows.size() + 1 - (Int)r;
				out.push_back(slot);
			}
			idx += step * sign;
			sign = -sign;
		}
		depth = (Int)((Real)deepest + s_data.rowPadding + (Real)depth);
	}

	if (theirs)
	{
		changePlaces(out);
		if (logOn())
			for (const Slot &slot : out)
				fprintf(stderr, "[ra3formation] frame %u: dragged, %u %s -> %.1f %.1f (%d)\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
					(unsigned)slot.unit->getID(), slot.unit->getTemplate()->getName().str(), slot.place.x, slot.place.y, slot.priority);
		return !out.empty();
	}
	// (554D40) units of one template (54E640: and alike in the status 195) change places when that makes the two's squared distances
	// smaller, at most n^2 times; after a change the place is compared with the later ones again
	static const Int s_toggled = RA3WeaponStatuses::statusIndex("TRANSFORMATION_TOGGLE_STATE");
	const auto kindOf = [](const Object *obj) {
		return std::make_pair((Int)obj->getTemplate()->getTemplateID(), s_toggled >= 0 && RA3WeaponStatuses::isOn(obj, s_toggled) ? 1 : 0);
	};
	std::map<std::pair<Int, Int>, std::vector<size_t> > groups;
	for (size_t i = 0; i < out.size(); ++i)
		groups[kindOf(out[i].unit)].push_back(i);
	const auto cost = [&out](const Object *obj, size_t slot) {
		return sqr(obj->getPosition()->x - out[slot].place.x) + sqr(obj->getPosition()->y - out[slot].place.y);
	};
	Int swapsLeft = (Int)(out.size() * out.size());
	for (const auto &group : groups)
	{
		const std::vector<size_t> &in = group.second;
		for (size_t a = 0; a + 1 < in.size() && swapsLeft >= 0; ++a)
			for (size_t b = a + 1; b < in.size(); ++b)
			{
				Object *one = out[in[a]].unit, *other = out[in[b]].unit;
				if (!(cost(other, in[b]) + cost(one, in[a]) > cost(one, in[b]) + cost(other, in[a])))
					continue;
				if (--swapsLeft < 0)
					break;
				out[in[a]].unit = other;
				out[in[b]].unit = one;
				b = a;	// (the loop's ++b)
			}
	}
	if (logOn())
		for (const Slot &slot : out)
			fprintf(stderr, "[ra3formation] frame %u: dragged, %u %s -> %.1f %.1f (%d)\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
				(unsigned)slot.unit->getID(), slot.unit->getTemplate()->getName().str(), slot.place.x, slot.place.y, slot.priority);
	return !out.empty();
}

//-------------------------------------------------------------------------------------------------
void RA3Formation::reset()
{
	s_data = Data();
}
