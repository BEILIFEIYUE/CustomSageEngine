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
// SageXmlView.h -- CustomSageEngine (R8.1): reads the "Xml"-group assets of the SAGE
// games by field name, through a table of their compiled layout.
//
// An "Xml"-group asset is a plain structure laid out from the XSD (the rules:
// tools/sage/xmldecode.py). A layout table (XmlLayout: made by a generator from
// the SDK's schemas, e.g. tools/ra3/gen_ai_layout.py for the skirmish AI's
// assets) says, for each type, where each field is and how it is stored:
//
//   XF_ATTR          an attribute, inline              XF_ATTR_PTR   ... optional: behind a pointer (null: not set)
//   XF_TEXT          the value of a simple-content element
//   XF_SIMPLE(_PTR)  an element with a simple value (inline / behind a pointer)
//   XF_SIMPLE_LIST   repeated: {count, pointer to the packed values}
//   XF_STRUCT(_PTR)  an element of a complex type (inline / behind a pointer)
//   XF_STRUCT_LIST   repeated: {count, pointer to the packed structures}
//   XF_POLY_PTR      a pointer to an object of a polymorphic type (it starts with its concrete type's hash)
//   XF_POLY_WRAPPED  ... of a choice: the element holds the chosen one
//   XF_POLY_LIST     repeated: {count, pointer to pointers}; with a declared type (XmlField::type, version 5
//                    layouts) an array that is not a pointer slot holds the items by value
//   XF_CHOICE        a repeated choice inside the type: {count, pointer to pointers}, each item named by its choice
//   XF_CHOICELIST(_PTR)  an element whose type is a repeated choice: the same, inside the element (behind a pointer)
//   XF_REFCHOICE     a choice between references: one reference; its asset's type tells which
//
// XmlView is a view of one structure (an asset or a part of one): its simple values by field name, and its
// children as views. Nothing is copied. dump() writes it as XML the way tools/sage/xmldecode.py does, so the two can
// be compared (tools/ra3/aicheck.py).
//
// Command & Conquer 3 and Kane's Wrath compile every asset type this way (GameObject and the weapons too); Red Alert
// 3, Uprising and Tiberian Twilight all but GameObject, WeaponTemplate and ArmorTemplate (Tokenized:
// Common/SageTokenized.h). structLayout() is the current game's compiled layout of those types (SageXmlLayouts.cpp).
//
// Only the standard library, SageAssetStream.h and SageGame.h are used.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Sage
{

enum XmlFieldKind : uint8_t
{
	XF_ATTR,
	XF_ATTR_PTR,
	XF_TEXT,
	XF_SIMPLE,
	XF_SIMPLE_PTR,
	XF_SIMPLE_LIST,
	XF_STRUCT,
	XF_STRUCT_PTR,
	XF_STRUCT_LIST,
	XF_POLY_PTR,
	XF_POLY_WRAPPED,
	XF_POLY_LIST,
	XF_CHOICE,
	XF_CHOICELIST,
	XF_CHOICELIST_PTR,
	XF_REFCHOICE,
};

/// how a simple value is stored (tools/sage/decode.py: SimpleTypes)
enum XmlValueKind : uint8_t
{
	XV_NONE,
	XV_REAL,		///< float
	XV_VELOCITY,	///< float, per logic frame (RA3's 5 a second): dump() writes it per second
	XV_ANGLE,		///< float, radians
	XV_TIME,		///< float, seconds
	XV_PERCENT,		///< float, a fraction (50% = 0.5)
	XV_INT,
	XV_UINT,
	XV_BOOL,		///< 1 byte
	XV_BYTE,
	XV_USHORT,
	XV_SHORT,
	XV_HASH,		///< a string hash (case-sensitive)
	XV_WEAKREF,		///< an instance id (the hash of the lower-cased name)
	XV_REF,			///< a 1-based index into the asset's references
	XV_STRING,		///< {length, pointer}
	XV_ENUM,		///< int32
	XV_FLAGS,		///< bit n = the enumeration's value n; 32 a word
	XV_LIST,		///< {count, pointer to the packed items}
};

struct XmlEnumName
{
	int value;
	const char *name;
};

struct XmlEnum
{
	const char *name;
	bool flags;
	int first, count;	///< in XmlLayout::enumNames
	bool hasAll;		///< a flag set with an ALL value (dump: ALL when all are set)
	int nonNegative;	///< values >= 0
};

struct XmlOption
{
	uint32_t typeHash;		///< the concrete type's hash (XF_REFCHOICE: the referenced asset's type id); 0: the
							///< polymorphic root type itself (version 5 writes no hash for it)
	int type;				///< in XmlLayout::types (XF_REFCHOICE: -1)
	const char *element;	///< the element's name
};

struct XmlField
{
	const char *name;
	uint16_t offset;
	XmlFieldKind kind;
	XmlValueKind value;		///< simple fields
	int16_t enumIndex;		///< XV_ENUM, XV_FLAGS; XV_LIST of enums: the items'
	int16_t type;			///< XF_STRUCT*: in XmlLayout::types; XF_POLY_LIST: the declared type (-1: none)
	uint16_t itemSize;		///< XV_LIST, XF_SIMPLE_LIST: the size of an item
	XmlValueKind itemValue;	///< XV_LIST: the items' kind
	uint16_t firstOption, optionCount;	///< XF_POLY*, XF_CHOICE*, XF_REFCHOICE
};

struct XmlType
{
	const char *name;
	uint32_t hash;		///< of the name (a polymorphic object starts with it; an asset's type id)
	uint32_t size;
	uint16_t firstField, fieldCount;
};

struct XmlLayout
{
	const XmlType *types;
	int typeCount;
	const XmlField *fields;
	const XmlOption *options;
	const XmlEnum *enums;
	int enumCount;
	const XmlEnumName *enumNames;

	const XmlType *type(const char *name) const;
	const XmlType *typeByHash(uint32_t hash) const;
	/// an enumeration value's name; nullptr when it has none
	const char *enumName(int enumIndex, int value) const;
	/// an enumeration value by name; -1 when it has none (no enumeration of that name, or no such value)
	int enumValue(const char *enumeration, const char *name) const;
};

/// the compiled layout of a game's "Xml"-group asset types: all of Command & Conquer 3's and Kane's Wrath's
/// (Common/SageGame.h structuredGame), all but the Tokenized ones of the others
const XmlLayout *structLayout(Game game);
/// the current game's (Common/SageGame.h currentGame)
const XmlLayout *structLayout();

class XmlView
{
public:
	XmlView() {}
	XmlView(const Asset *asset, uint32_t offset, const XmlType *type, const XmlLayout *layout, const char *element)
		: m_asset(asset), m_offset(offset), m_type(type), m_layout(layout), m_element(element) {}

	/// an asset of a type in the layout (its type id is the type's hash); invalid when it is not
	static XmlView of(const Asset *asset, const XmlLayout &layout);

	bool valid() const { return m_asset && m_type && m_asset->data; }
	const Asset *asset() const { return m_asset; }
	uint32_t offset() const { return m_offset; }
	const XmlType *type() const { return m_type; }
	const XmlLayout *layout() const { return m_layout; }
	const char *typeName() const { return m_type ? m_type->name : ""; }
	/// the element's name (a polymorphic item's: the one of its choice)
	const char *element() const { return m_element ? m_element : typeName(); }
	const XmlField *field(const char *name) const;
	/// a field that is set: an optional one that is there, a pointer that is not null, a list that is not empty
	bool has(const char *name) const;

	// simple values (the default: the field is not there or not set)
	float real(const char *name, float def = 0.0f) const;		///< REAL, VELOCITY (per frame), ANGLE, TIME, PERCENT
	int32_t integer(const char *name, int32_t def = 0) const;	///< INT, UINT, ENUM, BYTE, SHORT, USHORT, BOOL
	bool boolean(const char *name, bool def = false) const;
	uint32_t id(const char *name) const;			///< HASH, WEAKREF (an instance id); REF: the instance id it names
	const Asset *ref(const char *name) const;		///< REF: the asset (nullptr: none, or not loaded)
	std::string string(const char *name) const;
	/// XV_FLAGS: whether bit n is set
	bool flag(const char *name, int bit) const;
	/// XV_FLAGS: the words (bit n of word n/32)
	std::vector<uint32_t> flagWords(const char *name) const;
	/// XV_ENUM: the value's name ("" when none)
	const char *enumName(const char *name) const;
	/// XV_LIST, XF_SIMPLE_LIST of numbers / ids: the values (as integers: ids, enums, ints; reals cast)
	std::vector<uint32_t> ids(const char *name) const;
	/// where a field's value is in the instance: a simple value (0: not set), a structure (inline or behind a pointer),
	/// a list's {count, pointer} (0: empty); 0 when there is no such field
	uint32_t valueOffset(const char *name) const;
	/// XV_LIST, XF_SIMPLE_LIST: where each item's value is
	std::vector<uint32_t> itemOffsets(const char *name) const;

	/// XF_STRUCT, XF_STRUCT_PTR, XF_POLY_PTR, XF_POLY_WRAPPED: the child (invalid when none)
	XmlView child(const char *name) const;
	/// XF_STRUCT_LIST, XF_POLY_LIST, XF_CHOICE, XF_CHOICELIST(_PTR): the items (with their element names); a single
	/// child also works (a list of one)
	std::vector<XmlView> list(const char *name) const;

	/// a name for an id (instance ids, string hashes); nullptr: written as 0x%08X
	typedef std::function<const char *(uint32_t id)> Names;
	/// writes the structure as XML (as tools/sage/xmldecode.py does: the same elements, attributes and values);
	/// problems found (unknown polymorphic types, pointers outside the data) go to warnings
	void dump(std::string &out, const Names &names, std::vector<std::string> *warnings, int indent = 0) const;

private:
	uint32_t u32(uint32_t at) const;
	/// the instance offset a pointer slot points at (0: null or outside)
	uint32_t ptr(uint32_t slot) const;
	/// where a simple field's value is (0: no such field, or not set)
	uint32_t valueAt(const XmlField *f) const;
	const XmlEnum *enumOf(const XmlField &f) const;
	bool simpleText(uint32_t at, XmlValueKind kind, int enumIndex, uint16_t itemSize, XmlValueKind itemKind,
	                const Names &names, std::string &text) const;
	void items(const XmlField &f, std::vector<XmlView> &out, std::vector<std::string> *warnings) const;
	XmlView poly(uint32_t at, const XmlField &f, std::vector<std::string> *warnings) const;
	void choiceItems(uint32_t listAt, const XmlField &f, std::vector<XmlView> &out, std::vector<std::string> *warnings) const;

	const Asset *m_asset = nullptr;
	uint32_t m_offset = 0;
	const XmlType *m_type = nullptr;
	const XmlLayout *m_layout = nullptr;
	const char *m_element = nullptr;
};

} // namespace Sage
