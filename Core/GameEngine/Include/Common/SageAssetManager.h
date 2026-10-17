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
// SageAssetManager.h -- loading layer for Red Alert 3 data.
//
// Started with  -ra3mod <path to .skudef>  on the command line:
//   1. the .skudef is read and every "add-big" archive (BIG4) is mounted into
//      the normal archive file system;
//   2. data\mod.manifest is loaded together with the manifests it depends on
//      (static/global/audio.manifest) when they can be found;
//   3. references between assets are resolved across all loaded streams.
// Nothing in the game uses the assets yet; this only makes them available
// through TheSageAssetManager->find().
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/SageAssetStream.h"

#include <map>
#include <vector>

class SageAssetManager
{
public:
	SageAssetManager();
	~SageAssetManager();

	/// mounts the archives of a .skudef and loads data\mod.manifest
	Bool loadSkuDef(const AsciiString &skuDefPath);

	/// loads a stream (path of its .manifest in the file system) and the streams it depends on
	Sage::AssetStream *loadStream(const AsciiString &manifestPath);

	const Sage::Asset *find(UnsignedInt typeId, UnsignedInt instanceId) const;
	const Sage::Asset *find(const char *typeName, const char *instanceName) const;

	/// writes a summary (streams, assets per type, unresolved references) to the debug log and stderr
	void report() const;

	size_t getStreamCount() const { return m_streams.size(); }
	size_t getAssetCount() const { return m_assets.size(); }

private:
	void resolveReferences();

	std::vector<Sage::AssetStream *> m_streams;
	std::map<unsigned long long, const Sage::Asset *> m_assets;  ///< (typeId << 32) | instanceId
	std::vector<AsciiString> m_mounted;      ///< archives mounted from the .skudef
	std::vector<AsciiString> m_missing;      ///< dependency manifests that were not found
};

extern SageAssetManager *TheSageAssetManager;
