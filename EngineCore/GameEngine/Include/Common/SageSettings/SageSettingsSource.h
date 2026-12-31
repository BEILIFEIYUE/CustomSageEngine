// ---------------------------------------------------------------------------
// SageSettingsSource.h -- reads one global settings asset of a SAGE game (CustomSageEngine).
//
// The games of the SAGE 2 line (Red Alert 3, Uprising, Command & Conquer 3, Kane's Wrath, Tiberian Twilight) keep their
// global constants in assets of their own (UnitAISettings, AIData, CameraSettings...), Zero Hour in GameData.ini. The
// classes in Common/SageSettings hold them, one class per schema, read by field name through the running game's compiled
// layout, so one class serves every game that has the asset. Their applyToEngine() is the only place their values go into
// the engine's own structures (GlobalData, TAiData, MultiplayerSettings), which the code shared with Zero Hour reads: that
// code knows nothing of these games. A game without the asset keeps the engine's values (RA3Base's INI files).
//
// The defaults given to the readers are the schema's (RA3 MODSDK Schemas/xsd).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageTokenized.h"

class RA3ObjectFilter;
class SageAssetManager;
namespace Sage { class AssetDatabase; }

/// a settings asset of an asset manager's game; fields it has not got read as the default
class SageSettingsSource
{
public:
	/// the asset of that type and name; anyName: else the first of the type
	SageSettingsSource(SageAssetManager *mgr, const char *type, const char *name, Bool anyName = FALSE);

	Bool isValid() const { return m_root.isStructure(); }
	const Sage::TokenObject &root() const { return m_root; }

	Real real(const char *field, Real def) const;
	Int integer(const char *field, Int def) const;
	UnsignedInt unsignedInt(const char *field, UnsignedInt def) const { return (UnsignedInt)integer(field, (Int)def); }
	Bool boolean(const char *field, Bool def) const;
	/// an ObjectFilter; cleared when the asset has none
	void filter(const char *field, RA3ObjectFilter &out) const;

	/// an ObjectFilter structure, judged by the objects' own (the game's) KindOfs
	static void readFilter(Sage::AssetDatabase &db, const Sage::TokenObject &f, RA3ObjectFilter &out);

private:
	/// CSE_RA3_SETTING_TEST=<type>.<field>=<number>[,...]: another value for a field (whether what reads it follows the data)
	Bool testValue(const char *field, Real &out) const;

	SageAssetManager *m_mgr;
	const char *m_type;
	Sage::TokenObject m_root;
};

namespace SageSettings
{

/// reads the settings of the game (its first asset manager's) and gives the engine its part; TheAI is not there yet
/// (SageAIDataSettings::applyToEngine is called once it is)
void loadAll(SageAssetManager *mgr);

/// CSE_RA3_SETTINGS_LOG=1: what the engine runs with
void logEngineValues();

} // namespace SageSettings
