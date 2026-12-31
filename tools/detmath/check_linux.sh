#!/bin/sh
# CustomSageEngine (M1): checks the CORE-MATH port on Linux (gcc, clang++): the original sources built with GCC and the port
# (Dependencies/core-math) built with clang++ in MSVC emulation must give the same outputs.
#   check_linux.sh <core-math checkout> [threads]
# About 15 minutes with 2 threads. Writes ref_hash.txt and port_hash.txt in the current directory and compares them
# with tools/detmath/reference_hashes.txt.
set -e
CM="$1"; T="${2:-2}"; R="$(cd "$(dirname "$0")/../.." && pwd)"
F32="sin/sinf cos/cosf tan/tanf asin/asinf acos/acosf atan/atanf atan2/atan2f exp/expf log/logf log10/log10f pow/powf"
F64="sin/sin cos/cos tan/tan asin/asin acos/acos atan/atan atan2/atan2 exp/exp log/log pow/pow"
mkdir -p detmath_ref detmath_port
for f in $F32; do gcc -O2 -ffp-contract=off -c "$CM/src/binary32/$f.c" -o detmath_ref/b32_${f#*/}.o; done
for f in $F64; do gcc -O2 -ffp-contract=off -c "$CM/src/binary64/$f.c" -o detmath_ref/b64_${f#*/}.o; done
g++ -O2 -std=c++20 -DDETMATH_REF "$R/tools/detmath/detmath_check.cpp" detmath_ref/*.o -o detmath_ref/check -lm -lpthread
P="$R/Dependencies/core-math"
for f in $F32; do clang++ -std=c++20 -O2 -ffp-contract=off -Wno-everything -DOCN_CM_EMULATE_MSVC -include "$P/port/cm_port.h" -x c++ -c "$P/src/binary32/$f.c" -o detmath_port/b32_${f#*/}.o; done
for f in $F64; do clang++ -std=c++20 -O2 -ffp-contract=off -Wno-everything -DOCN_CM_EMULATE_MSVC -include "$P/port/cm_port.h" -x c++ -c "$P/src/binary64/$f.c" -o detmath_port/b64_${f#*/}.o; done
clang++ -O2 -std=c++20 "$R/tools/detmath/detmath_check.cpp" detmath_port/*.o -o detmath_port/check -lm -lpthread
detmath_ref/check hash "$T" > ref_hash.txt
detmath_port/check hash "$T" > port_hash.txt
diff ref_hash.txt port_hash.txt && echo "port: the same as the original"
diff ref_hash.txt "$R/tools/detmath/reference_hashes.txt" && echo "the same as reference_hashes.txt"
