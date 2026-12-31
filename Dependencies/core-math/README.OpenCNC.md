# CORE-MATH in CustomSageEngine

CORE-MATH (https://core-math.gitlabpages.inria.fr/, MIT licence, `LICENSE`) gives **correctly rounded** math
functions: the exact result rounded once, so every correct build on every CPU returns the same bits. CustomSageEngine uses it
for the game logic's transcendental functions (`Core/Libraries/Source/WWVegas/WWMath/DetMath.h`), so that games
between different CPUs and different versions of the Windows C runtime stay in sync (the four-line plan, math line
M1/M2: `claude/单位底层四线施工计划.md`).

- Taken from: https://gitlab.inria.fr/core-math/core-math, commit `52bde5667d94765027606c5ac2f54c35bcffb27c`
  (2026-10-30).
- Only the functions the logic uses: binary32 `sinf cosf tanf asinf acosf atanf atan2f expf logf log10f powf`,
  binary64 `sin cos tan asin acos atan atan2 exp log pow` (`src/`, with the headers they include).
- Built by the xmake target `core_coremath`: every file compiled as C++ by MSVC with `port/cm_port.h` forced in front.

## Changes to the sources

Mechanical, made by `tools/detmath/port_core_math.py <checkout> Dependencies/core-math` (run it again to take a newer
CORE-MATH):

1. the `u128` typedef gets one more branch, `#elif defined(OCN_CM_PORT)`, that takes `cm_port.h`'s class (MSVC has no
   `unsigned __int128`);
2. the designated initializers of the multi-word number types (`dint64_t`, `qint64_t`, `tint_t`, `uint128_t`; 2292,
   nearly all in constant tables) are written positionally, in declaration order (C++ takes designators only in
   that order, and only one per union);
3. a constant division by zero (`0.0f/0.0f` to return NaN, `1.0 / -0.0` for -infinity; 10 places; MSVC refuses it, C2124) divides at run time:
   `ocn_cm::div_rt(0.0f, 0.0f)`;
4. `"%"PRIx64` in debug printfs gets a space (C++ would read a user-defined literal suffix);
5. six lines C allows and C++ does not: a conditional with a `u128` and `0`, a `goto` past an initialization (a block
   added around those declarations).

`port/cm_port.h` supplies the rest: `ocn_cm::u128` (arithmetic modulo 2^128 and conversions as C does them), the GCC
builtins (`__builtin_fma` is `fma`, which is correctly rounded with and without FMA3 hardware), `__attribute__`.

## Checks

- `tools/detmath/check_linux.sh`: builds the original sources with GCC and the port with clang++ in MSVC emulation,
  and compares their outputs over every float input of the one-argument float functions and 33.5 million inputs of
  each other function. 2026-10-31: all identical (`tools/detmath/reference_hashes.txt`).
- `detmath_check hash` (xmake target, Windows): the same inputs with the MSVC build; its lines must equal
  `reference_hashes.txt`, also with `DETMATH_FMA3_OFF=1` (the C runtime's FMA3 paths off).
- `detmath_check vslibm`: how many results differ from the C runtime's functions.
