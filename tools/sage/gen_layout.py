"""Generate SageLayout.h: the offsets of the fields the engine reads from "Xml"-group asset types, per game.

  python gen_layout.py --schemas <RA3 SDK Schemas dir> --uprising-schemas <Uprising Schemas dir> \\
                       --cc3-schemas <Tiberium Wars Schemas> --kw-schemas <Kanes Wrath Schemas> \\
                       --cc4-schemas <Tiberian Twilight Schemas> --out EngineCore/GameEngine/Include/Common/SageLayout.h

These types are plain structures (layout.py prints them), so the engine reads them at fixed offsets.
Uprising lays some of them out differently (a field inserted or removed: AttributeModifier,
SpecialPowerTemplate, RedAlertTemplate, PlayerTech, LocomotorTemplate; ObjectFilter's KindOf sets
are a word longer). The header has each field's offset in every game (Common/SageGame.h's order);
the code reads the current game's: Layout::AttributeModifier::StartFX(); StructSize is the
structure's size, Absent marks a field the game has not got (or a type: StructSize 0). Command & Conquer 3,
Kane's Wrath and Tiberian Twilight are laid out by their rules (decode.rule).

Only the fields listed in FIELDS are written: add one when the engine starts reading it.
"""
import argparse
import sys

import decode
from xsd import Schema
from xmldecode import XmlDecoder
from gen_enums import GAMES, OPTION, VERSION

# type -> the fields the engine reads (top-level fields of the structure)
FIELDS = [
    ('AttributeModifier', ['Category', 'Duration', 'RemoveWhenDisabledByTypes', 'StartFX', 'EndFX',
                           'ModelConditionsSet', 'ModelConditionsClear', 'ObjectStatusToSet', 'StackingLimit',
                           'ArmorSetType', 'Modifier', 'ReplaceInCategoryIfLongest', 'IgnoreIfAnticategoryActive']),
    ('SpecialPowerTemplate', ['Flags', 'ReloadTime', 'InitiateSound', 'InitiateAtLocationSound', 'PreventConditions',
                              'EvaEventToPlayOnSuccess', 'EvaEventToPlayWhenSelectingTarget',
                              'EvaEventToPlayOnInitiateOwner', 'EvaEventToPlayOnInitiateAlly',
                              'EvaEventToPlayOnInitiateEnemy', 'NameOfVoiceNameToUseAsInitiateIntendToDoVoice', 'Money',
                              'TimerImage', 'RequiredPlayerTech', 'GameDependency', 'ForbiddenPlayerTech']),
    ('ObjectFilterAsset', ['Filter']),
    ('ObjectFilter', ['Rule', 'Relationship', 'Include', 'Exclude', 'StatusBitFlags', 'StatusBitFlagsExclude',
                      'IncludeThing', 'ExcludeThing']),
    ('RedAlertTemplate', ['OrangeAreaThreatThreshold', 'RedAreaThreatThreshold', 'MaxAllowedThreat',
                          'KillThreatMultiplier', 'DeathThreatMultiplier', 'YellowAreaThreatDecayPerSecond',
                          'OrangeAreaThreatDecayPerSecond', 'RedAreaThreatDecayPerSecond',
                          'RedAlertBuildingDamagePerSecond', 'RedAlertUpdatedBuildingDamagePerSecond',
                          'RedAlertBuildingDamageIncreaseTime', 'EvaEventToPlayOnRedAlertInitiateOwner',
                          'EvaEventToPlayOnRedAlertInitiateAlly', 'EvaEventToPlayOnRedAlertInitiateEnemy',
                          'YellowAlertTechPointMultiplier', 'OrangeAlertTechPointMultiplier',
                          'RedAlertTechPointMultiplier', 'YellowAreaEffect', 'OrangeAreaEffect', 'RedAreaEffect',
                          'RedAlertEffect', 'RedAlertDisableStructureBuilding', 'RedAlertShowAllUnitsAndStructures']),
    ('PlayerTech', ['TechPointsRequired', 'TechDependency']),
    ('LocomotorTemplate', ['EasingTakeOffAndLanding']),
]

NONE = 0xFFFF


class _NoStream:
    manifest = None
    names = {}


def layouts(schemas, game):
    decode.GAME_VERSION['manifest'], decode.GAME_VERSION['game'] = VERSION[game]
    dec = XmlDecoder(Schema(schemas), _NoStream())
    out = {}
    for t, names in FIELDS:
        if t not in dec.S.complex:
            out[t] = (0, {n: NONE for n in names}, {n: None for n in names})
            continue
        fields, size, align = dec.layout(t)
        by = {f.name: f for f in fields}
        out[t] = (size, {n: (by[n].offset if n in by else NONE) for n in names},
                  {n: (by[n].type if n in by else None) for n in names})
    decode.GAME_VERSION['manifest'], decode.GAME_VERSION['game'] = 6, None
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--schemas', required=True, help="Red Alert 3's SDK Schemas folder")
    ap.add_argument('--uprising-schemas', help="Uprising's Schemas folder")
    ap.add_argument('--cc3-schemas', help="Command & Conquer 3's (Tiberium Wars) Schemas folder")
    ap.add_argument('--kw-schemas', help="Kane's Wrath's Schemas folder")
    ap.add_argument('--cc4-schemas', help="Tiberian Twilight's Schemas folder")
    ap.add_argument('--out', required=True)
    args = ap.parse_args()
    per_game = {'RedAlert3': layouts(args.schemas, 'RedAlert3')}
    for game in GAMES[1:]:
        schemas = getattr(args, OPTION[game])
        if schemas:
            per_game[game] = layouts(schemas, game)
        else:
            print('warning: no --%s: %s gets the Red Alert 3 offsets' % (OPTION[game].replace('_', '-'), game),
                  file=sys.stderr)
            per_game[game] = per_game['RedAlert3']
    for t, names in FIELDS:
        if per_game['RedAlert3'][t][1][names[0]] == NONE and all(per_game[g][t][1][n] == NONE for g in GAMES for n in names):
            raise SystemExit('%s: none of its fields found' % t)

    out = ['// GENERATED by tools/sage/gen_layout.py from the SDK schemas of each game. Do not edit.',
           '// Offsets of the fields the engine reads from "Xml"-group asset types (plain structures, tools/sage/layout.py),',
           '// one column per game (Common/SageGame.h); Layout::<type>::<field>() is the current game\'s, has() whether',
           '// the game has the field. StructSize: the structure\'s size; Absent: the game has no such field.',
           '#pragma once', '', '#include "Common/SageGame.h"', '', '#include <cstdint>', '', 'namespace Sage', '{',
           'namespace Layout', '{', '', 'inline constexpr uint16_t Absent = 0x%04X;' % NONE, '',
           'struct Offset', '{', '\tuint16_t at[GameCount];', '',
           "\t/// the offset in the current game's structure (Absent when it has no such field)",
           '\tuint32_t operator()() const { return at[gameIndex()]; }',
           '\tbool has() const { return at[gameIndex()] != Absent; }', '};', '']
    for t, names in FIELDS:
        sizes = [per_game[g][t][0] for g in GAMES]
        out += ['namespace %s' % t, '{',
                'inline constexpr Offset StructSize = {{%s}};' % ', '.join(str(s) for s in sizes)]
        for n in names:
            offs = [per_game[g][t][1][n] for g in GAMES]
            typ = next((per_game[g][t][2][n] for g in GAMES if per_game[g][t][2][n]), '')
            cols = ', '.join('Absent' if o == NONE else str(o) for o in offs)
            changed = '' if len(set(offs)) == 1 else '   // differs'
            out.append('inline constexpr Offset %s = {{%s}};   // %s%s' % (n, cols, typ, changed))
        out += ['} // namespace %s' % t, '']
    out += ['} // namespace Layout', '} // namespace Sage', '']
    with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out))
    print('wrote %s' % args.out)


if __name__ == '__main__':
    main()
