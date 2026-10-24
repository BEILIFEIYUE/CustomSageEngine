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

// SageTokenized.cpp -- see SageTokenized.h.

#include "Common/SageTokenized.h"
#include "Common/SageEnums.h"

#include <cctype>
#include <cstring>

namespace Sage
{

namespace
{
const uint32_t ITEM = 0xB151A0EB;

uint32_t countHash()
{
	static const uint32_t h = hash("Count");
	return h;
}

/// the first n characters equal, ignoring case
bool sameIgnoringCase(const char *a, const char *b, size_t n)
{
	for (size_t i = 0; i < n; ++i)
		if (toupper((unsigned char)a[i]) != toupper((unsigned char)b[i]))
			return false;
	return true;
}
} // namespace

TokenObject::TokenObject(const XmlView &view)
	: m_asset(view.valid() ? view.asset() : nullptr), m_table(view.offset()), m_type(view.type() ? view.type()->hash : 0),
	  m_view(view)
{
}

TokenObject TokenObject::root(const Asset &asset)
{
	if (const XmlLayout *layout = structLayout())
	{
		const XmlView v = XmlView::of(&asset, *layout);
		if (v.valid())
			return TokenObject(v);
	}
	return TokenObject(asset, 0, asset.typeId);
}

uint32_t TokenObject::find(uint32_t table, uint32_t fieldHash, int depth, uint32_t *type) const
{
	if (depth > 16)
		return 0;
	uint32_t p = table;
	while (inside(p, 12))
	{
		const uint32_t f = m_asset->u32(p), t = m_asset->u32(p + 4), off = m_asset->u32(p + 8);
		if (f == 0 && t == 0 && off == 0)
			return 0;
		if (f == 1 && p == table && t != 0 && off != 0 && off != table)
		{
			// base type header: its fields first
			const uint32_t r = find(off, fieldHash, depth + 1, type);
			if (r)
				return r;
		}
		else if (f == fieldHash)
		{
			if (type)
				*type = t;
			return off;
		}
		p += 12;
	}
	return 0;
}

uint32_t TokenObject::offset(const char *field) const
{
	if (!m_asset)
		return 0;
	if (m_view.valid())
		return m_view.valueOffset(field);
	return find(m_table, hash(field), 0);
}

uint32_t TokenObject::fieldType(const char *field) const
{
	uint32_t type = 0;
	if (m_view.valid())
	{
		// (a structure: the enumeration's or flag set's type name, the only ones asked for)
		const XmlField *f = m_view.field(field);
		if (f && f->enumIndex >= 0 && (f->value == XV_ENUM || f->value == XV_FLAGS))
			type = hash(m_view.layout()->enums[f->enumIndex].name);
		return type;
	}
	if (m_asset)
		find(m_table, hash(field), 0, &type);
	return type;
}

void TokenObject::fields(std::vector<std::pair<uint32_t, uint32_t>> &out) const
{
	if (!m_asset)
		return;
	if (m_view.valid())
	{
		const XmlType *t = m_view.type();
		for (uint16_t i = 0; i < t->fieldCount; ++i)
		{
			const char *name = m_view.layout()->fields[t->firstField + i].name;
			out.push_back(std::make_pair(hash(name), m_view.valueOffset(name)));
		}
		return;
	}
	uint32_t p = m_table;
	while (inside(p, 12))
	{
		const uint32_t f = m_asset->u32(p), t = m_asset->u32(p + 4), off = m_asset->u32(p + 8);
		if (f == 0 && t == 0 && off == 0)
			return;
		if (f == 1 && p == m_table && t != 0)
			TokenObject(*m_asset, off).fields(out);
		else
			out.push_back(std::make_pair(f, off));
		p += 12;
	}
}

float TokenObject::floatAt(uint32_t off) const
{
	if (!inside(off, 4))
		return 0;
	float v;
	memcpy(&v, m_asset->data + off, 4);
	return v;
}

uint32_t TokenObject::u32At(uint32_t off) const
{
	return inside(off, 4) ? m_asset->u32(off) : 0;
}

bool TokenObject::isType(const char *typeName) const
{
	// the element name, or its type: ActiveBody -> ActiveBodyModuleData, DamageNugget -> DamageNuggetType
	for (const char *suffix : {"", "ModuleData", "Type", "Data"})
		if (m_type == hash((std::string(typeName) + suffix).c_str()))
			return true;
	return m_view.valid() && strcmp(m_view.element(), typeName) == 0;
}

float TokenObject::getNumber(const char *field, float fallback) const
{
	if (m_view.valid())
		return m_view.real(field, fallback);	// (the layout says whether it is an integer)
	const uint32_t o = offset(field);
	if (!o || !inside(o, 4))
		return fallback;
	const uint32_t bits = m_asset->u32(o);
	if (bits != 0 && (bits & 0x7F800000u) == 0 && bits < 0x01000000u)
		return (float)(int32_t)bits;     // a small integer, not a (denormal) float
	return floatAt(o);
}

// (0.4) a structure's numbers by the layout's type (a byte, a short, an integer where a Tokenized type has a float:
// Command & Conquer 3's and Kane's Wrath's times in milliseconds); a Tokenized value as it is
float TokenObject::getFloat(const char *field, float fallback) const
{
	if (m_view.valid())
		return m_view.real(field, fallback);
	const uint32_t o = offset(field);
	return o && inside(o, 4) ? floatAt(o) : fallback;
}

int32_t TokenObject::getInt(const char *field, int32_t fallback) const
{
	if (m_view.valid())
		return m_view.integer(field, fallback);
	const uint32_t o = offset(field);
	return o && inside(o, 4) ? (int32_t)m_asset->u32(o) : fallback;
}

uint32_t TokenObject::getU32(const char *field, uint32_t fallback) const
{
	// (a structure's number by its type; its ids, hashes, flag words and the like as they are)
	if (m_view.valid())
		if (const XmlField *f = m_view.field(field))
			switch (f->value)
			{
			case XV_INT:
			case XV_UINT:
			case XV_ENUM:
			case XV_BOOL:
			case XV_BYTE:
			case XV_USHORT:
			case XV_SHORT:
			case XV_REAL:
			case XV_VELOCITY:
			case XV_ANGLE:
			case XV_TIME:
			case XV_PERCENT:
				return static_cast<uint32_t>(m_view.integer(field, static_cast<int32_t>(fallback)));
			default:
				break;
			}
	const uint32_t o = offset(field);
	return o && inside(o, 4) ? m_asset->u32(o) : fallback;
}

bool TokenObject::getBool(const char *field, bool fallback) const
{
	if (m_view.valid())
		return m_view.boolean(field, fallback);
	const uint32_t o = offset(field);
	return o && inside(o, 1) ? m_asset->data[o] != 0 : fallback;
}

std::string TokenObject::getString(const char *field) const
{
	if (m_view.valid())
		return m_view.string(field);
	const uint32_t o = offset(field);
	if (!o || !inside(o, 8))
		return std::string();
	const uint32_t len = m_asset->u32(o), p = m_asset->u32(o + 4);
	if (!p || !inside(p, len))
		return std::string();
	return std::string((const char *)m_asset->data + p, len);
}

std::string TokenObject::stringAt(uint32_t off) const
{
	if (!off || !inside(off, 8))
		return std::string();
	const uint32_t len = m_asset->u32(off), p = m_asset->u32(off + 4);
	if (!p || !inside(p, len))
		return std::string();
	return std::string((const char *)m_asset->data + p, len);
}

const Asset *TokenObject::getRef(const char *field) const
{
	const uint32_t o = offset(field);
	return o && inside(o, 4) ? m_asset->reference(o) : nullptr;
}

uint32_t TokenObject::getId(const char *field) const
{
	if (m_view.valid())
		return m_view.id(field);
	return getU32(field);
}

bool TokenObject::flagNamed(const char *field, const char *flag) const
{
	if (!m_view.valid())
		return false;
	const XmlField *f = m_view.field(field);
	if (!f || f->value != XV_FLAGS || f->enumIndex < 0)
		return false;
	const XmlLayout &l = *m_view.layout();
	const XmlEnum &e = l.enums[f->enumIndex];
	for (int i = 0; i < e.count; ++i)
		if (strcmp(l.enumNames[e.first + i].name, flag) == 0)
			return m_view.flag(field, l.enumNames[e.first + i].value);
	return false;
}

std::vector<uint32_t> TokenObject::getFlags(const char *field, unsigned words) const
{
	if (m_view.valid())
	{
		// (a structure: the words its flag set has; a field of another kind has none)
		std::vector<uint32_t> w = m_view.flagWords(field);
		w.resize(words, 0);
		return w;
	}
	std::vector<uint32_t> out(words, 0);
	const uint32_t o = offset(field);
	if (o && inside(o, words * 4))
		for (unsigned w = 0; w < words; ++w)
			out[w] = m_asset->u32(o + 4 * w);
	return out;
}

std::vector<uint32_t> TokenObject::getFlags(const char *field, unsigned words, const EnumName *names) const
{
	const XmlField *f = m_view.valid() && names ? m_view.field(field) : nullptr;
	if (!f || f->value != XV_STRING)
		return getFlags(field, words);
	std::vector<uint32_t> out(words, 0);
	const std::string s = m_view.string(field);
	for (size_t i = 0; i < s.size();)
	{
		while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n'))
			++i;
		size_t j = i;
		while (j < s.size() && !(s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n'))
			++j;
		if (j > i)
			for (const EnumName *e = names; e->name; ++e)
				if (strlen(e->name) == j - i && sameIgnoringCase(e->name, s.data() + i, j - i))
				{
					if (e->value >= 0 && (unsigned)e->value < words * 32)
						out[e->value / 32] |= 1u << (e->value % 32);
					break;
				}
		i = j;
	}
	return out;
}

TokenObject TokenObject::itemAt(uint32_t off) const
{
	// polymorphic value: {kind (small), concrete type hash, table offset}
	if (inside(off, 12))
	{
		const uint32_t k = m_asset->u32(off), t = m_asset->u32(off + 4), p = m_asset->u32(off + 8);
		// {1, base type, base table} followed by the derived type's own fields is a table with a
		// base type header (find() follows it); larger kinds are polymorphic descriptors
		if (k == 1 && t != 0 && p > 0 && p < m_asset->size)
			return TokenObject(*m_asset, off, t);
		if (k > 1 && k < 16 && t != 0 && p > 0 && p < m_asset->size)
			return TokenObject(*m_asset, p, t);
	}
	return TokenObject(*m_asset, off);
}

TokenObject TokenObject::object(const char *field) const
{
	if (m_view.valid())
	{
		const XmlView c = m_view.child(field);
		return c.valid() ? TokenObject(c) : TokenObject();
	}
	const uint32_t o = offset(field);
	if (!o || !inside(o, 12))
		return TokenObject();
	// a single polymorphic value {kind, type, table}; kind 1 would read as a base type
	// header, which find() follows the same way
	const uint32_t k = m_asset->u32(o);
	if (k > 1 && k < 16)
		return itemAt(o);
	return TokenObject(*m_asset, o);
}

std::vector<TokenObject> TokenObject::list(const char *field) const
{
	std::vector<TokenObject> out;
	if (m_view.valid())
	{
		for (const XmlView &v : m_view.list(field))
			out.push_back(TokenObject(v));
		return out;
	}
	const uint32_t o = offset(field);
	if (!o || !inside(o, 12) || m_asset->u32(o) != countHash())
		return out;
	const uint32_t n = u32At(m_asset->u32(o + 8));
	uint32_t p = o + 12;
	for (uint32_t i = 0; i < n && inside(p, 12); ++i, p += 12)
	{
		if (m_asset->u32(p) != ITEM)
			break;
		const uint32_t th = m_asset->u32(p + 4), io = m_asset->u32(p + 8);
		if (th == 0)
			out.push_back(itemAt(io));     // polymorphic item
		else
			out.push_back(TokenObject(*m_asset, io));
	}
	return out;
}

std::vector<uint32_t> TokenObject::ids(const char *field) const
{
	if (m_view.valid())
		return m_view.ids(field);
	std::vector<uint32_t> out;
	for (uint32_t off : valueList(field))
		out.push_back(u32At(off));
	return out;
}

std::vector<uint32_t> TokenObject::valueList(const char *field) const
{
	std::vector<uint32_t> out;
	if (m_view.valid())
		return m_view.itemOffsets(field);
	const uint32_t o = offset(field);
	if (!o || !inside(o, 12) || m_asset->u32(o) != countHash())
		return out;
	const uint32_t n = u32At(m_asset->u32(o + 8));
	uint32_t p = o + 12;
	for (uint32_t i = 0; i < n && inside(p, 12); ++i, p += 12)
	{
		if (m_asset->u32(p) != ITEM)
			break;
		out.push_back(m_asset->u32(p + 8));
	}
	return out;
}

} // namespace Sage
