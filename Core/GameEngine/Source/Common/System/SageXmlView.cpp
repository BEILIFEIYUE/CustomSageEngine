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

// SageXmlView.cpp -- CustomSageEngine (R8.1): Red Alert 3's "Xml"-group assets by field name. See SageXmlView.h.

#include "Common/SageXmlView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Sage
{

namespace
{

const int LOGIC_FPS = 5;	// (Velocity values are stored per logic frame)

float f32(const Asset &a, uint32_t at)
{
	float v = 0.0f;
	if (a.data && (uint64_t)at + 4 <= a.size)
		memcpy(&v, a.data + at, 4);
	return v;
}

/// a number as tools/sage/decode.py writes it: a whole number without decimals, else up to 6 decimals
std::string fmt(double v)
{
	char buf[64];
	if (!std::isfinite(v))
		return v != v ? "nan" : (v > 0 ? "inf" : "-inf");
	const double r = std::floor(v + 0.5);
	if (std::fabs(v - r) < 1e-4)
	{
		if (r == 0.0)
			return "0";
		snprintf(buf, sizeof(buf), "%.0f", r);
		return buf;
	}
	snprintf(buf, sizeof(buf), "%.6f", v);
	std::string s = buf;
	while (!s.empty() && s.back() == '0')
		s.pop_back();
	if (!s.empty() && s.back() == '.')
		s.pop_back();
	return s;
}

std::string hex(uint32_t v)
{
	char buf[16];
	snprintf(buf, sizeof(buf), "0x%08X", v);
	return buf;
}

std::string nameOf(uint32_t id, const XmlView::Names &names)
{
	const char *n = names ? names(id) : nullptr;
	return n ? std::string(n) : hex(id);
}

/// XML-escaped, latin-1 to UTF-8; a control character (not allowed in XML, a misread string) as \xNN
void escape(std::string &out, const std::string &s, bool attribute)
{
	for (unsigned char c : s)
	{
		switch (c)
		{
		case '&': out += "&amp;"; break;
		case '<': out += "&lt;"; break;
		case '>': out += "&gt;"; break;
		case '"':
			if (attribute)
				out += "&quot;";
			else
				out += '"';
			break;
		case '\n':
			if (attribute)
				out += "&#10;";
			else
				out += '\n';
			break;
		default:
			if (c >= 0x80)
			{
				out += static_cast<char>(0xC0 | (c >> 6));
				out += static_cast<char>(0x80 | (c & 0x3F));
			}
			else if (c < 0x20 && c != '\t' && c != '\r')
			{
				char buf[8];
				snprintf(buf, sizeof(buf), "\\x%02X", c);
				out += buf;
			}
			else
				out += static_cast<char>(c);
		}
	}
}

} // namespace

// ---- the layout ----------------------------------------------------------------------------------------------------

const XmlType *XmlLayout::type(const char *name) const
{
	for (int i = 0; i < typeCount; ++i)
		if (strcmp(types[i].name, name) == 0)
			return &types[i];
	return nullptr;
}

const XmlType *XmlLayout::typeByHash(uint32_t h) const
{
	for (int i = 0; i < typeCount; ++i)
		if (types[i].hash == h)
			return &types[i];
	return nullptr;
}

const char *XmlLayout::enumName(int enumIndex, int value) const
{
	if (enumIndex < 0)
		return nullptr;
	const XmlEnum &e = enums[enumIndex];
	for (int i = 0; i < e.count; ++i)
		if (enumNames[e.first + i].value == value)
			return enumNames[e.first + i].name;
	return nullptr;
}

int XmlLayout::enumValue(const char *enumeration, const char *name) const
{
	for (int ei = 0; ei < enumCount; ++ei)
	{
		if (strcmp(enums[ei].name, enumeration) != 0)
			continue;
		const XmlEnum &e = enums[ei];
		for (int i = 0; i < e.count; ++i)
			if (strcmp(enumNames[e.first + i].name, name) == 0)
				return enumNames[e.first + i].value;
		return -1;
	}
	return -1;
}

// ---- the view ------------------------------------------------------------------------------------------------------

XmlView XmlView::of(const Asset *asset, const XmlLayout &layout)
{
	if (!asset || !asset->data)
		return XmlView();
	const XmlType *t = layout.typeByHash(asset->typeId);
	if (!t)
		return XmlView();
	return XmlView(asset, 0, t, &layout, nullptr);
}

uint32_t XmlView::u32(uint32_t at) const
{
	if (!m_asset || !m_asset->data || (uint64_t)at + 4 > m_asset->size)
		return 0;
	return m_asset->u32(at);
}

uint32_t XmlView::ptr(uint32_t slot) const
{
	const uint32_t v = u32(slot);
	return v && v < m_asset->size ? v : 0;
}

const XmlField *XmlView::field(const char *name) const
{
	if (!m_type || !m_layout)
		return nullptr;
	for (uint16_t i = 0; i < m_type->fieldCount; ++i)
	{
		const XmlField &f = m_layout->fields[m_type->firstField + i];
		if (strcmp(f.name, name) == 0)
			return &f;
	}
	return nullptr;
}

const XmlEnum *XmlView::enumOf(const XmlField &f) const
{
	return f.enumIndex >= 0 ? &m_layout->enums[f.enumIndex] : nullptr;
}

bool XmlView::has(const char *name) const
{
	const XmlField *f = field(name);
	if (!f)
		return false;
	const uint32_t at = m_offset + f->offset;
	switch (f->kind)
	{
	case XF_ATTR_PTR:
	case XF_SIMPLE_PTR:
	case XF_STRUCT_PTR:
	case XF_POLY_PTR:
	case XF_POLY_WRAPPED:
	case XF_CHOICELIST_PTR:
		return ptr(at) != 0;
	case XF_SIMPLE_LIST:
	case XF_STRUCT_LIST:
	case XF_POLY_LIST:
	case XF_CHOICE:
	case XF_CHOICELIST:
		return u32(at) != 0;
	case XF_REFCHOICE:
		return u32(at) != 0;
	default:
		if (f->value == XV_LIST)
			return u32(at) != 0;
		return true;
	}
}

uint32_t XmlView::valueAt(const XmlField *f) const
{
	if (!f)
		return 0;
	const uint32_t at = m_offset + f->offset;
	switch (f->kind)
	{
	case XF_ATTR:
	case XF_TEXT:
	case XF_SIMPLE:
		return at;
	case XF_ATTR_PTR:
	case XF_SIMPLE_PTR:
		return ptr(at);
	default:
		return 0;
	}
}

float XmlView::real(const char *name, float def) const
{
	const XmlField *f = field(name);
	const uint32_t at = valueAt(f);
	if (!f || !at)
		return def;
	switch (f->value)
	{
	case XV_REAL:
	case XV_VELOCITY:
	case XV_ANGLE:
	case XV_TIME:
	case XV_PERCENT:
		return f32(*m_asset, at);
	case XV_INT:
	case XV_ENUM:
		return static_cast<float>(static_cast<int32_t>(u32(at)));
	case XV_UINT:
		return static_cast<float>(u32(at));
	case XV_BOOL:
	case XV_BYTE:
	case XV_USHORT:
	case XV_SHORT:
		// (0.4: a small integer: Command & Conquer 3's BuildCost is an unsigned short)
		return static_cast<float>(integer(name, static_cast<int32_t>(def)));
	default:
		return def;
	}
}

int32_t XmlView::integer(const char *name, int32_t def) const
{
	const XmlField *f = field(name);
	const uint32_t at = valueAt(f);
	if (!f || !at)
		return def;
	switch (f->value)
	{
	case XV_INT:
	case XV_UINT:
	case XV_ENUM:
		return static_cast<int32_t>(u32(at));
	case XV_BOOL:
	case XV_BYTE:
		return at < m_asset->size ? m_asset->data[at] : def;
	case XV_USHORT:
	case XV_SHORT:
	{
		if ((uint64_t)at + 2 > m_asset->size)
			return def;
		uint16_t s;
		memcpy(&s, m_asset->data + at, 2);
		return f->value == XV_SHORT ? static_cast<int16_t>(s) : s;
	}
	case XV_REAL:
	case XV_VELOCITY:
	case XV_ANGLE:
	case XV_TIME:
	case XV_PERCENT:
		return static_cast<int32_t>(f32(*m_asset, at));
	default:
		return def;
	}
}

bool XmlView::boolean(const char *name, bool def) const
{
	const XmlField *f = field(name);
	const uint32_t at = valueAt(f);
	if (!f || !at || at >= m_asset->size)
		return def;
	if (f->value == XV_BOOL || f->value == XV_BYTE)
		return m_asset->data[at] != 0;
	return integer(name, def ? 1 : 0) != 0;
}

uint32_t XmlView::id(const char *name) const
{
	const XmlField *f = field(name);
	if (f && f->kind == XF_REFCHOICE)
	{
		const uint32_t idx = u32(m_offset + f->offset);
		return idx >= 1 && idx <= m_asset->refCount ? m_asset->refs[idx - 1].instanceId : 0;
	}
	const uint32_t at = valueAt(f);
	if (!f || !at)
		return 0;
	if (f->value == XV_HASH || f->value == XV_WEAKREF)
		return u32(at);
	if (f->value == XV_REF)
	{
		const uint32_t idx = u32(at);
		return idx >= 1 && idx <= m_asset->refCount ? m_asset->refs[idx - 1].instanceId : 0;
	}
	return 0;
}

const Asset *XmlView::ref(const char *name) const
{
	const XmlField *f = field(name);
	if (f && f->kind == XF_REFCHOICE)
		return m_asset->reference(m_offset + f->offset);
	const uint32_t at = valueAt(f);
	if (!f || !at || f->value != XV_REF)
		return nullptr;
	return m_asset->reference(at);
}

std::string XmlView::string(const char *name) const
{
	const XmlField *f = field(name);
	const uint32_t at = valueAt(f);
	if (!f || !at || f->value != XV_STRING)
		return std::string();
	const uint32_t n = u32(at), p = u32(at + 4);
	if (!p || (uint64_t)p + n > m_asset->size)
		return std::string();
	return std::string(reinterpret_cast<const char *>(m_asset->data + p), n);
}

bool XmlView::flag(const char *name, int bit) const
{
	const XmlField *f = field(name);
	const uint32_t at = valueAt(f);
	if (!f || !at || f->value != XV_FLAGS || bit < 0)
		return false;
	return (u32(at + 4 * (bit / 32)) >> (bit % 32)) & 1;
}

std::vector<uint32_t> XmlView::flagWords(const char *name) const
{
	std::vector<uint32_t> out;
	const XmlField *f = field(name);
	const uint32_t at = valueAt(f);
	if (!f || !at || f->value != XV_FLAGS)
		return out;
	const XmlEnum *e = enumOf(*f);
	int maxValue = 0;
	for (int i = 0; e && i < e->count; ++i)
		maxValue = std::max(maxValue, m_layout->enumNames[e->first + i].value);
	for (int w = 0; w < (maxValue + 32) / 32; ++w)
		out.push_back(u32(at + 4 * w));
	return out;
}

const char *XmlView::enumName(const char *name) const
{
	const XmlField *f = field(name);
	const uint32_t at = valueAt(f);
	if (!f || !at || f->value != XV_ENUM)
		return "";
	const char *n = m_layout->enumName(f->enumIndex, static_cast<int32_t>(u32(at)));
	return n ? n : "";
}

std::vector<uint32_t> XmlView::ids(const char *name) const
{
	std::vector<uint32_t> out;
	const XmlField *f = field(name);
	if (!f)
		return out;
	const uint32_t at = m_offset + f->offset;
	XmlValueKind kind = XV_NONE;
	uint32_t n = 0, p = 0;
	if (f->kind == XF_SIMPLE_LIST)
	{
		kind = f->value;
		n = u32(at);
		p = ptr(at + 4);
	}
	else if (f->value == XV_LIST)
	{
		const uint32_t v = valueAt(f);
		if (!v)
			return out;
		kind = f->itemValue;
		n = u32(v);
		p = ptr(v + 4);
	}
	const uint64_t stride = f->itemSize ? f->itemSize : 1u;
	if (!m_asset || !p || n > 65536u || static_cast<uint64_t>(p) + static_cast<uint64_t>(n) * stride > m_asset->size)
		return out;
	for (uint32_t i = 0; p && i < n; ++i)
	{
		const uint32_t q = p + i * f->itemSize;
		uint32_t v = u32(q);
		if (kind == XV_REF)
			v = v >= 1 && v <= m_asset->refCount ? m_asset->refs[v - 1].instanceId : 0;
		else if (kind == XV_REAL || kind == XV_TIME || kind == XV_PERCENT)
			v = static_cast<uint32_t>(f32(*m_asset, q));
		else if (kind == XV_BOOL || kind == XV_BYTE)
			v = q < m_asset->size ? m_asset->data[q] : 0;
		out.push_back(v);
	}
	return out;
}

uint32_t XmlView::valueOffset(const char *name) const
{
	const XmlField *f = field(name);
	if (!f)
		return 0;
	const uint32_t at = m_offset + f->offset;
	switch (f->kind)
	{
	case XF_ATTR:
	case XF_TEXT:
	case XF_SIMPLE:
		return f->value == XV_LIST && !u32(at) ? 0 : at;
	case XF_ATTR_PTR:
	case XF_SIMPLE_PTR:
	{
		const uint32_t p = ptr(at);
		return p && f->value == XV_LIST && !u32(p) ? 0 : p;
	}
	case XF_STRUCT:
		return at;
	case XF_STRUCT_PTR:
	case XF_POLY_PTR:
	case XF_POLY_WRAPPED:
	case XF_CHOICELIST_PTR:
		return ptr(at);
	default:	// lists, a reference choice
		return u32(at) ? at : 0;
	}
}

std::vector<uint32_t> XmlView::itemOffsets(const char *name) const
{
	std::vector<uint32_t> out;
	const XmlField *f = field(name);
	if (!f)
		return out;
	uint32_t n = 0, p = 0;
	if (f->kind == XF_SIMPLE_LIST)
	{
		n = u32(m_offset + f->offset);
		p = ptr(m_offset + f->offset + 4);
	}
	else if (f->value == XV_LIST)
	{
		const uint32_t v = valueAt(f);
		if (!v)
			return out;
		n = u32(v);
		p = ptr(v + 4);
	}
	const uint64_t stride = f->itemSize ? f->itemSize : 1u;
	if (!m_asset || !p || n > 65536u || static_cast<uint64_t>(p) + static_cast<uint64_t>(n) * stride > m_asset->size)
		return out;
	for (uint32_t i = 0; p && i < n; ++i)
		out.push_back(p + i * f->itemSize);
	return out;
}

XmlView XmlView::poly(uint32_t at, const XmlField &f, std::vector<std::string> *warnings) const
{
	if (!at)
		return XmlView();
	const uint32_t h = u32(at);
	for (uint16_t i = 0; i < f.optionCount; ++i)
	{
		const XmlOption &o = m_layout->options[f.firstOption + i];
		if (o.typeHash == h && o.type >= 0)
			return XmlView(m_asset, at, &m_layout->types[o.type], m_layout, o.element);
	}
	if (warnings)
	{
		char buf[128];
		snprintf(buf, sizeof(buf), "%s: unknown polymorphic type %08x", f.name, h);
		warnings->push_back(buf);
	}
	return XmlView();
}

void XmlView::choiceItems(uint32_t listAt, const XmlField &f, std::vector<XmlView> &out,
                          std::vector<std::string> *warnings) const
{
	const uint32_t n = u32(listAt), p = ptr(listAt + 4);
	if (!m_asset || !p || n > 65536u || static_cast<uint64_t>(p) + static_cast<uint64_t>(n) * 4ull > m_asset->size)
		return;
	for (uint32_t i = 0; p && i < n; ++i)
	{
		const uint32_t q = ptr(p + 4 * i);
		const uint32_t h = u32(q);
		bool found = false;
		for (uint16_t k = 0; q && k < f.optionCount; ++k)
		{
			const XmlOption &o = m_layout->options[f.firstOption + k];
			if (o.typeHash == h && o.type >= 0)
			{
				out.push_back(XmlView(m_asset, q, &m_layout->types[o.type], m_layout, o.element));
				found = true;
				break;
			}
		}
		if (!found && warnings)
		{
			char buf[128];
			snprintf(buf, sizeof(buf), "choice item: unknown type %08x", h);
			warnings->push_back(buf);
		}
	}
}

void XmlView::items(const XmlField &f, std::vector<XmlView> &out, std::vector<std::string> *warnings) const
{
	const uint32_t at = m_offset + f.offset;
	switch (f.kind)
	{
	case XF_STRUCT:
		out.push_back(XmlView(m_asset, at, &m_layout->types[f.type], m_layout, f.name));
		break;
	case XF_STRUCT_PTR:
		if (const uint32_t p = ptr(at))
			out.push_back(XmlView(m_asset, p, &m_layout->types[f.type], m_layout, f.name));
		break;
	case XF_STRUCT_LIST:
	{
		const uint32_t n = u32(at), p = ptr(at + 4);
		const XmlType &t = m_layout->types[f.type];
		const uint64_t stride = t.size ? t.size : 1u;
		if (!m_asset || !p || n > 65536u || static_cast<uint64_t>(p) + static_cast<uint64_t>(n) * stride > m_asset->size)
			break;
		for (uint32_t i = 0; p && i < n; ++i)
			out.push_back(XmlView(m_asset, p + i * t.size, &t, m_layout, f.name));
		break;
	}
	case XF_POLY_PTR:
	case XF_POLY_WRAPPED:
	{
		XmlView v = poly(ptr(at), f, warnings);
		if (v.valid())
			out.push_back(v);
		break;
	}
	case XF_POLY_LIST:
	{
		const uint32_t n = u32(at), p = ptr(at + 4);
		if (!m_asset || !p || n > 65536u)
			break;
		if (f.type >= 0 && !m_asset->isPointerSlot(p))
		{
			// (version 5) an array that holds no pointers holds the items themselves, of the declared type
			const XmlType &t = m_layout->types[f.type];
			const uint64_t stride = t.size ? t.size : 1u;
			if (static_cast<uint64_t>(p) + static_cast<uint64_t>(n) * stride > m_asset->size)
				break;
			for (uint32_t i = 0; i < n; ++i)
				out.push_back(XmlView(m_asset, p + i * t.size, &t, m_layout, f.name));
			break;
		}
		if (static_cast<uint64_t>(p) + static_cast<uint64_t>(n) * 4ull > m_asset->size)
			break;
		for (uint32_t i = 0; p && i < n; ++i)
		{
			XmlView v = poly(ptr(p + 4 * i), f, warnings);
			if (v.valid())
				out.push_back(v);
		}
		break;
	}
	case XF_CHOICE:
	case XF_CHOICELIST:
		choiceItems(at, f, out, warnings);
		break;
	case XF_CHOICELIST_PTR:
		if (const uint32_t p = ptr(at))
			choiceItems(p, f, out, warnings);
		break;
	default:
		break;
	}
}

XmlView XmlView::child(const char *name) const
{
	const XmlField *f = field(name);
	if (!f)
		return XmlView();
	std::vector<XmlView> v;
	items(*f, v, nullptr);
	return v.empty() ? XmlView() : v.front();
}

std::vector<XmlView> XmlView::list(const char *name) const
{
	std::vector<XmlView> v;
	if (const XmlField *f = field(name))
		items(*f, v, nullptr);
	return v;
}

// ---- the dump ------------------------------------------------------------------------------------------------------

bool XmlView::simpleText(uint32_t at, XmlValueKind kind, int enumIndex, uint16_t itemSize, XmlValueKind itemKind,
                         const Names &names, std::string &text) const
{
	const Asset &a = *m_asset;
	char buf[32];
	switch (kind)
	{
	case XV_REAL: text = fmt(f32(a, at)); return true;
	case XV_VELOCITY: text = fmt(static_cast<double>(f32(a, at)) * LOGIC_FPS); return true;
	case XV_ANGLE: text = fmt(static_cast<double>(f32(a, at)) * 180.0 / 3.14159265358979323846) + "d"; return true;
	case XV_TIME: text = fmt(f32(a, at)) + "s"; return true;
	case XV_PERCENT: text = fmt(static_cast<double>(f32(a, at)) * 100.0) + "%"; return true;
	case XV_INT: snprintf(buf, sizeof(buf), "%d", static_cast<int32_t>(u32(at))); text = buf; return true;
	case XV_UINT: snprintf(buf, sizeof(buf), "%u", u32(at)); text = buf; return true;
	case XV_BOOL: text = at < a.size && a.data[at] ? "true" : "false"; return true;
	case XV_BYTE: snprintf(buf, sizeof(buf), "%u", at < a.size ? a.data[at] : 0u); text = buf; return true;
	case XV_USHORT:
	case XV_SHORT:
	{
		uint16_t s = 0;
		if ((uint64_t)at + 2 <= a.size)
			memcpy(&s, a.data + at, 2);
		snprintf(buf, sizeof(buf), "%d", kind == XV_SHORT ? static_cast<int>(static_cast<int16_t>(s)) : static_cast<int>(s));
		text = buf;
		return true;
	}
	case XV_HASH:
	case XV_WEAKREF:
	{
		const uint32_t v = u32(at);
		if (!v)
			return false;
		text = nameOf(v, names);
		return true;
	}
	case XV_REF:
	{
		const uint32_t idx = u32(at);
		if (!idx)
			return false;
		if (idx > a.refCount)
		{
			snprintf(buf, sizeof(buf), "?ref%u", idx);
			text = buf;
			return true;
		}
		const Asset *r = a.resolved ? a.resolved[idx - 1] : nullptr;
		text = r ? std::string(r->instanceName()) : nameOf(a.refs[idx - 1].instanceId, names);
		return true;
	}
	case XV_STRING:
	{
		const uint32_t n = u32(at), p = u32(at + 4);
		if (!p || (uint64_t)p + n > a.size)
			return false;
		text.assign(reinterpret_cast<const char *>(a.data + p), n);
		return true;
	}
	case XV_LIST:
	{
		const uint32_t n = u32(at), p = ptr(at + 4);
		text.clear();
		const uint64_t stride = itemSize ? itemSize : 1u;
		if (!p || n > 65536u || static_cast<uint64_t>(p) + static_cast<uint64_t>(n) * stride > a.size)
			return false;
		for (uint32_t i = 0; i < n; ++i)
		{
			std::string item;
			if (p)
				simpleText(p + i * itemSize, itemKind, enumIndex, 0, XV_NONE, names, item);
			if (i)
				text += ' ';
			text += item;
		}
		return true;
	}
	case XV_ENUM:
	{
		const int32_t v = static_cast<int32_t>(u32(at));
		const char *n = m_layout->enumName(enumIndex, v);
		if (n)
			text = n;
		else
		{
			snprintf(buf, sizeof(buf), "?%d", v);
			text = buf;
		}
		return true;
	}
	case XV_FLAGS:
	{
		const XmlEnum *e = enumIndex >= 0 ? &m_layout->enums[enumIndex] : nullptr;
		int maxValue = 0;
		for (int i = 0; e && i < e->count; ++i)
			maxValue = std::max(maxValue, m_layout->enumNames[e->first + i].value);
		text.clear();
		int bits = 0;
		for (int w = 0; w < (maxValue + 32) / 32; ++w)
		{
			const uint32_t v = u32(at + 4 * w);
			for (int b = 0; b < 32; ++b)
				if ((v >> b) & 1)
				{
					const char *n = m_layout->enumName(enumIndex, w * 32 + b);
					if (bits++)
						text += ' ';
					if (n)
						text += n;
					else
					{
						snprintf(buf, sizeof(buf), "?%d", w * 32 + b);
						text += buf;
					}
				}
		}
		if (e && e->hasAll && bits >= e->nonNegative - 1)
			text = "ALL";
		return true;
	}
	default:
		return false;
	}
}

void XmlView::dump(std::string &out, const Names &names, std::vector<std::string> *warnings, int indent) const
{
	if (!valid())
		return;
	const std::string pad(static_cast<size_t>(indent), '\t');
	out += pad;
	out += '<';
	out += element();
	if (indent == 0 && m_asset)
	{
		out += " id=\"";
		escape(out, m_asset->instanceName(), true);
		out += '"';
	}
	std::string text, body;
	bool hasText = false;
	for (uint16_t i = 0; i < m_type->fieldCount; ++i)
	{
		const XmlField &f = m_layout->fields[m_type->firstField + i];
		const uint32_t at = m_offset + f.offset;
		std::string v;
		switch (f.kind)
		{
		case XF_ATTR:
		case XF_ATTR_PTR:
		{
			const uint32_t p = f.kind == XF_ATTR ? at : ptr(at);
			if (p && simpleText(p, f.value, f.enumIndex, f.itemSize, f.itemValue, names, v) && !v.empty())
			{
				out += ' ';
				out += f.name;
				out += "=\"";
				escape(out, v, true);
				out += '"';
			}
			break;
		}
		case XF_TEXT:
			if (simpleText(at, f.value, f.enumIndex, f.itemSize, f.itemValue, names, v))
			{
				text = v;
				hasText = true;
			}
			break;
		case XF_SIMPLE:
		case XF_SIMPLE_PTR:
		case XF_SIMPLE_LIST:
		{
			std::vector<uint32_t> at2;
			if (f.kind == XF_SIMPLE)
				at2.push_back(at);
			else if (f.kind == XF_SIMPLE_PTR)
			{
				if (const uint32_t p = ptr(at))
					at2.push_back(p);
			}
			else
			{
				const uint32_t n = u32(at), p = ptr(at + 4);
				for (uint32_t k = 0; p && k < n; ++k)
					at2.push_back(p + k * f.itemSize);
			}
			for (uint32_t q : at2)
				if (simpleText(q, f.value, f.enumIndex, f.itemSize, f.itemValue, names, v))
				{
					body += pad + '\t' + '<' + f.name + '>';
					escape(body, v, false);
					body += std::string("</") + f.name + ">\n";
				}
			break;
		}
		case XF_STRUCT:
		case XF_STRUCT_PTR:
		case XF_STRUCT_LIST:
		case XF_POLY_PTR:
		case XF_POLY_LIST:
		case XF_CHOICE:
		{
			std::vector<XmlView> children;
			items(f, children, warnings);
			for (const XmlView &c : children)
				c.dump(body, names, warnings, indent + 1);
			break;
		}
		case XF_POLY_WRAPPED:
		case XF_CHOICELIST:
		case XF_CHOICELIST_PTR:
		{
			if ((f.kind == XF_POLY_WRAPPED || f.kind == XF_CHOICELIST_PTR) && !ptr(at))
				break;
			std::vector<XmlView> children;
			items(f, children, warnings);
			if (children.empty())
			{
				body += pad + '\t' + '<' + f.name + " />\n";
				break;
			}
			body += pad + '\t' + '<' + f.name + ">\n";
			for (const XmlView &c : children)
				c.dump(body, names, warnings, indent + 2);
			body += pad + '\t' + "</" + f.name + ">\n";
			break;
		}
		case XF_REFCHOICE:
		{
			const uint32_t idx = u32(at);
			if (idx < 1 || idx > m_asset->refCount)
				break;
			const AssetId &r = m_asset->refs[idx - 1];
			const char *ename = "Ref";
			for (uint16_t k = 0; k < f.optionCount; ++k)
				if (m_layout->options[f.firstOption + k].typeHash == r.typeId)
					ename = m_layout->options[f.firstOption + k].element;
			const Asset *ra = m_asset->resolved ? m_asset->resolved[idx - 1] : nullptr;
			body += pad + '\t' + '<' + f.name + ">\n" + pad + "\t\t<" + ename + '>';
			escape(body, ra ? std::string(ra->instanceName()) : nameOf(r.instanceId, names), false);
			body += std::string("</") + ename + ">\n" + pad + "\t</" + f.name + ">\n";
			break;
		}
		}
	}
	if (body.empty() && !hasText)
	{
		out += " />\n";
		return;
	}
	out += '>';
	if (hasText)
		escape(out, text, false);
	if (!body.empty())
	{
		out += '\n';
		out += body;
		out += pad;
	}
	out += "</";
	out += element();
	out += ">\n";
}

} // namespace Sage
