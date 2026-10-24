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
// SageTokenized.h -- reading the "Tokenized" Red Alert 3 asset types
// (GameObject, WeaponTemplate, ArmorTemplate) by field name.
//
// These instances describe themselves (tools/sage/README.md, the section on Tokenized instances):
//
//   table      entries of 12 bytes {field name hash, field type hash, value offset},
//              ended by an all-zero entry; offset 0 = not set. A type with a base
//              type starts with {1, base type hash, base table offset}.
//   value      at the offset, relative to the start of the instance:
//                float / int32 / 1-byte bool / int32 enum / 32-bit flag words;
//                strong reference = 1-based index into the asset's references;
//                weak reference and StringHash = hash of the name;
//                string = {length, offset};
//                complex value = its own table;
//                list = a table {"Count", size_t, offset of the count}, then one
//                       entry per item with the field hash 0xB151A0EB;
//                polymorphic value (modules, nuggets) = {kind, type hash, table offset}.
//   units      Angle in radians, Time in seconds, Percentage as a fraction,
//              Velocity per logic frame (source value / 5).
//
// Only the standard library is used (tools/sage/stream_test.cpp links it too).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetStream.h"

#include <string>
#include <vector>

namespace Sage
{

class TokenObject
{
public:
	TokenObject() = default;
	TokenObject(const Asset &asset, uint32_t table, uint32_t type = 0) : m_asset(&asset), m_table(table), m_type(type) {}

	/// the whole instance of a Tokenized asset
	static TokenObject root(const Asset &asset) { return TokenObject(asset, 0, asset.typeId); }

	bool valid() const { return m_asset != nullptr; }
	const Asset *asset() const { return m_asset; }
	/// hash of the concrete type name for polymorphic values (modules, nuggets), else 0
	uint32_t type() const { return m_type; }
	/// the module's type: "ActiveBody" matches ActiveBody and ActiveBodyModuleData
	bool isType(const char *typeName) const;

	/// offset of the field's value inside the instance, 0 when absent or not set
	uint32_t offset(const char *field) const;
	/// hash of the field's type name (its table entry's), 0 when absent: a field can change type between games
	/// (ExtraCrushLevels ModelConditionMatch: ModelConditionFlagType in Red Alert 3, ModelConditionBitFlags in Uprising)
	uint32_t fieldType(const char *field) const;
	bool has(const char *field) const { return offset(field) != 0; }

	float getFloat(const char *field, float fallback = 0) const;
	/// a number stored either as float or as int32 (SageInt and SageReal fields look alike)
	float getNumber(const char *field, float fallback = 0) const;
	int32_t getInt(const char *field, int32_t fallback = 0) const;
	uint32_t getU32(const char *field, uint32_t fallback = 0) const;
	bool getBool(const char *field, bool fallback = false) const;
	std::string getString(const char *field) const;
	/// a string value at an offset (a list item of xs:string: AudioEventInfoRefList)
	std::string stringAt(uint32_t off) const;
	/// strong reference: the referenced asset (nullptr when not set or not loaded)
	const Asset *getRef(const char *field) const;
	/// flag words (bit n of the enumeration = bit n%32 of word n/32)
	std::vector<uint32_t> getFlags(const char *field, unsigned words) const;

	/// a complex value: its table
	TokenObject object(const char *field) const;
	/// a list: one TokenObject per item (polymorphic items resolved to their concrete type)
	std::vector<TokenObject> list(const char *field) const;
	/// a list of simple values: the offset of each item's value
	std::vector<uint32_t> valueList(const char *field) const;

	/// every field: name hash and value offset (debugging)
	void fields(std::vector<std::pair<uint32_t, uint32_t>> &out) const;

	/// reads a value at an offset returned by offset()/valueList()
	float floatAt(uint32_t off) const;
	uint32_t u32At(uint32_t off) const;

private:
	uint32_t find(uint32_t table, uint32_t fieldHash, int depth, uint32_t *type = nullptr) const;
	TokenObject itemAt(uint32_t off) const;
	bool inside(uint32_t off, uint32_t bytes) const { return m_asset && off + bytes <= m_asset->size && off + bytes >= off; }

	const Asset *m_asset = nullptr;
	uint32_t m_table = 0;
	uint32_t m_type = 0;
};

} // namespace Sage
