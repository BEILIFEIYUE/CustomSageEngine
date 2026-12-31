"""Generate SageEnums.h: names of the SAGE enumerations the engine reads, one set of tables per game.

  python gen_enums.py --schemas <RA3 SDK Schemas dir> --uprising-schemas <Uprising Schemas dir> \\
                      --cc3-schemas <Tiberium Wars Schemas> --kw-schemas <Kanes Wrath Schemas> \\
                      --cc4-schemas <Tiberian Twilight Schemas> --out EngineCore/GameEngine/Include/Common/SageEnums.h

Compiled data stores enumerations as numbers and bit flags as bit numbers; the XSD only has
the names. The numbering rules (and their exceptions) are the ones decode.py uses.

Uprising numbers some of them differently (values inserted in the middle: KindOf, ObjectStatus,
DamageType, the sound slots...), so the header has a table per game (Sage::Enums::RedAlert3,
Sage::Enums::Uprising) and the names the engine uses (KindOfNames, KindOfWords...) point at the
current game's: Sage::selectGame (Common/SageGame.h). Command & Conquer 3, Kane's Wrath and Tiberian
Twilight have tables of their own too, numbered by their rules (decode.rule: version 5 counts from 0,
Tiberian Twilight has a few exceptions); an enumeration a game has not got gets an empty table. A game
whose schemas are not given gets Red Alert 3's tables (and a warning).
"""
import argparse
import sys

import decode
from xsd import Schema
from decode import SimpleTypes

ENUMS = [
    ('KindOf', 'KindOfBitFlags'),
    ('DamageType', 'DamageType'),
    ('DeathType', 'DeathType'),
    ('LocomotorSurface', 'LocomotorSurfaceBitFlags'),
    ('Appearance', 'Appearance'),
    ('WeaponSlotType', 'WeaponSlotType'),
    ('ModelCondition', 'ModelConditionBitFlags'),
    ('GeometryType', 'GeometryType'),
    ('LocomotorSetType', 'LocomotorSetType'),
    ('WeaponAffects', 'WeaponAffectsBitFlags'),
    ('AnimationMode', 'AnimationMode'),
    ('AnimationStateFlag', 'AnimationStateBitFlag'),
    ('WeaponAnti', 'WeaponAntiBitFlags'),
    ('ObjectStatus', 'ObjectStatusBitFlags'),
    ('BezierProjectileFlag', 'BezierProjectileBitFlag'),
    ('ProjectileStateMachine', 'ProjectileStateMachineType'),
    ('OCNuggetOption', 'OCNuggetOptionFlag'),
    ('Disposition', 'DispositionTypeFlag'),
    ('AttributeType', 'AttributeType'),
    ('AttributeModifierCategory', 'AttributeModifierCategoryType'),
    ('DisabledType', 'DisabledBitFlags'),
    ('ArmorSet', 'ArmorSetBitFlags'),
    ('LocoZ', 'LocoZ'),
    ('AttachUpdateFlags', 'AttachUpdateFlagsBitFlags'),
    ('FireWeaponFlags', 'FireWeaponFlagsBitFlags'),
    ('WhereToFire', 'WhereToFireType'),
    ('WeaponCollide', 'WeaponCollideBitFlags'),
    ('LogicCommandType', 'LogicCommandType'),
    ('ProductionQueueType', 'ProductionQueueType'),
    ('BuildPlacementType', 'BuildPlacementType'),
    ('BuildPlacementTypeFlags', 'BuildPlacementTypeBitFlags'),
    # the code used to number these itself (Uprising inserts values in the middle of each)
    ('ThingTemplateSound', 'ThingTemplateSoundType'),
    ('ParalyzeEffect', 'ParalyzeEffectType'),
    ('Faction', 'FactionType'),
]

# the column order of Common/SageGame.h (Game): name, option, the numbering rules (decode.GAME_VERSION)
GAMES = ['RedAlert3', 'Uprising', 'TiberiumWars', 'KanesWrath', 'TiberianTwilight']
OPTION = {'RedAlert3': 'schemas', 'Uprising': 'uprising_schemas', 'TiberiumWars': 'cc3_schemas',
          'KanesWrath': 'kw_schemas', 'TiberianTwilight': 'cc4_schemas'}
VERSION = {'RedAlert3': (6, None), 'Uprising': (7, None), 'TiberiumWars': (5, None), 'KanesWrath': (5, None),
           'TiberianTwilight': (7, 'cc4')}


def tables(schemas, game, required):
    """-> [(cname, xname, kind, {value: name})] in ENUMS order (kind None: the game has no such enumeration)"""
    decode.GAME_VERSION['manifest'], decode.GAME_VERSION['game'] = VERSION[game]
    T = SimpleTypes(Schema(schemas))
    out = []
    for cname, xname in ENUMS:
        kind, info = T.kind(xname)
        if kind not in ('enum', 'flags'):
            if required or kind != 'unknown':
                raise SystemExit('%s: %s: not an enumeration (%s)' % (schemas, xname, kind))
            kind, info = None, {}
        out.append((cname, xname, kind, info))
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
    per_game = {'RedAlert3': tables(args.schemas, 'RedAlert3', True)}
    for game in GAMES[1:]:
        schemas = getattr(args, OPTION[game])
        if schemas:
            per_game[game] = tables(schemas, game, False)
        else:
            print('warning: no --%s: %s gets the Red Alert 3 tables' % (OPTION[game].replace('_', '-'), game),
                  file=sys.stderr)
            per_game[game] = per_game['RedAlert3']

    out = ['// GENERATED by tools/sage/gen_enums.py from the SDK schemas of each game. Do not edit.',
           '// Names of SAGE enumerations (enum value, or bit number for flag sets), one set of tables per game',
           "// (Sage::Enums::RedAlert3, Sage::Enums::Uprising...). KindOfNames, KindOfWords... are the current game's:",
           '// selectGame (Common/SageGame.h) points them at its tables; Red Alert 3 until then.',
           '#pragma once', '', '#include "Common/SageGame.h"', '', 'namespace Sage', '{', '',
           'struct EnumName', '{', '\tint value;', '\tconst char *name;', '};', '', 'namespace Enums', '{', '']
    for game in GAMES:
        out += ['namespace %s' % game, '{', '']
        for (cname, xname, kind, info), first in zip(per_game[game], per_game[GAMES[0]]):
            out.append('// %s (%s)' % (xname, kind or 'not in this game'))
            out.append('inline constexpr EnumName %sNames[] = {' % cname)
            for v in sorted(info):
                out.append('\t{%d, "%s"},' % (v, info[v]))
            out.append('\t{0, nullptr},')
            out.append('};')
            if first[2] == 'flags':
                out.append('inline constexpr unsigned %sWords = %d;' % (cname, (max(info) + 32) // 32 if info else 1))
            out.append('')
        out += ['} // namespace %s' % game, '']
    out += ['} // namespace Enums', '', "// --- the current game's tables (selectGame) ---", '']
    first = GAMES[0]
    for cname, xname, kind, info in per_game[first]:
        out.append('inline const EnumName *%sNames = Enums::%s::%sNames;' % (cname, first, cname))
        if kind == 'flags':
            out.append('inline unsigned %sWords = Enums::%s::%sWords;' % (cname, first, cname))
    out += ['', '/// the game whose data is loaded: its enumeration tables from now on (Common/SageGame.h)',
            'inline void selectGame(Game game)', '{', '\tdetail::currentGame = game;', '\tswitch (game)', '\t{']
    for game in GAMES:
        out.append('\tcase Game::%s:' % game)
        for cname, xname, kind, info in per_game[GAMES[0]]:
            out.append('\t\t%sNames = Enums::%s::%sNames;' % (cname, game, cname))
            if kind == 'flags':
                out.append('\t\t%sWords = Enums::%s::%sWords;' % (cname, game, cname))
        out.append('\t\tbreak;')
    out += ['\t}', '}', '',
            'inline const char *enumName(const EnumName *table, int value)', '{',
            '\tfor (; table->name; ++table)', '\t\tif (table->value == value)', '\t\t\treturn table->name;',
            '\treturn nullptr;', '}', '', '} // namespace Sage', '']
    with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out))
    print('wrote %s' % args.out)


if __name__ == '__main__':
    main()
