-- CustomSageEngine (SAGE engine workbench, x64 + Vulkan) - xmake build.
--
--   xmake                 build everything (Release, x64, MSVC found automatically)
--   xmake build z_customsageengine                    build one target (names in xmake/targets.lua)
--   xmake project -k vsxmake                  Visual Studio solution
--   xmake project -k compile_commands         compile_commands.json for VS Code / clangd
--
-- Outputs: build/xmake/GeneralsMD (game, tools, FFmpeg DLLs) and build/xmake/Core.
-- Prerequisites: Visual Studio 2022 (C++ workload)
-- and the prebuilt FFmpeg: python scripts/win64/fetch-ffmpeg.py

set_project("CustomSageEngine")
set_xmakever("2.8.0")

set_allowedplats("windows")
set_allowedarchs("x64")
set_defaultplat("windows")
set_defaultarchs("x64")

local CSE_ROOT = os.scriptdir()
local CSE_OUT = path.join(CSE_ROOT, "build", "xmake")
local CSE_ATLMFC = path.join(CSE_ROOT, "Dependencies", "x64-toolchain", "atlmfc")
local CSE_FFMPEG = path.join(CSE_ROOT, "Dependencies", "x64-deps", "ffmpeg")

-- ---------------------------------------------------------------------------
-- Settings shared by every target: the flags CMake used for Release.
-- ---------------------------------------------------------------------------
set_languages("c++20")
set_runtimes("MD")
add_defines("WIN32", "_WINDOWS", "NDEBUG")
add_cxflags("/O2", "/Ob2", "/Zc:__cplusplus", {force = true})
add_cxxflags("/EHsc", {force = true})
-- CustomSageEngine (T5): CSE_WWMATH_NAN_INIT=1 when configuring: default-constructed WWMath vectors, matrices and quaternions
-- start as NaN (finds code that reads them before writing; see WWMath/wwmath.h). Off by default.
if os.getenv("CSE_WWMATH_NAN_INIT") then
    add_defines("CSE_WWMATH_NAN_INIT")
end
add_ldflags("/DEBUG", "/OPT:REF", "/OPT:ICF", "/INCREMENTAL:NO", {force = true})
add_shflags("/DEBUG", "/OPT:REF", "/OPT:ICF", "/INCREMENTAL:NO", {force = true})

-- Vendored ATL/MFC (the tools use MFC; see Dependencies/x64-toolchain/README.md).
add_sysincludedirs(path.join(CSE_ATLMFC, "include"))
add_linkdirs(path.join(CSE_ATLMFC, "lib", "x64"))

-- ---------------------------------------------------------------------------
-- resources/gitinfo.cpp: version information from git, regenerated on load.
-- ---------------------------------------------------------------------------
rule("cse.gitinfo")
    on_load(function (target)
        local root = os.projectdir()
        local function git(...)
            local args = {"-C", root, ...}
            local out = try { function () return os.iorunv("git", args) end }
            return out and out:trim() or nil
        end
        local sha = git("rev-parse", "HEAD")
        local have = sha ~= nil
        local status = git("status", "--porcelain") or ""
        local values = {
            GIT_HEAD_SHA1 = sha or "",
            GIT_HEAD_SHORT_SHA1 = git("rev-parse", "--short=9", "HEAD") or "",
            GIT_COMMIT_DATE_ISO8601 = git("log", "-1", "--format=%cd", "--date=iso") or "",
            GIT_AUTHOR_NAME = git("log", "-1", "--format=%an") or "",
            GIT_TAG = git("describe", "--tags", "--exact-match") or "",
            GIT_COMMIT_TSTAMP = git("log", "-1", "--format=%ct") or "0",
            GIT_IS_DIRTY = (#status > 0) and "true" or "false",
            GIT_RETRIEVED_STATE = have and "true" or "false",
            GIT_REV_LIST_COUNT = git("rev-list", "--count", "HEAD") or "0",
        }
        local text = io.readfile(path.join(root, "resources", "gitinfo", "gitinfo.cpp.in"))
        text = text:gsub("@([%w_]+)@", function (k) return values[k] or "" end)
        local out = path.join(root, "build", "xmake", "gen", "gitinfo.cpp")
        if not os.isfile(out) or io.readfile(out) ~= text then
            io.writefile(out, text)
        end
        target:add("files", out)
    end)
rule_end()

-- ---------------------------------------------------------------------------
-- Memory pools. C++ implementation of the cse_* interface. The old Rust
-- sources are kept in rust/memory/archive and are not built.
-- ---------------------------------------------------------------------------
target("cse_memory")
    set_kind("static")
    set_basename("cse_memory")
    set_targetdir(path.join(CSE_OUT, "Core"))
    add_files(path.join(CSE_ROOT, "Core/GameEngine/Source/Common/System/GgcMemory.cpp"))
    add_includedirs(path.join(CSE_ROOT, "Core/GameEngine/Include"))
    add_includedirs(path.join(CSE_ROOT, "rust/memory/include"), {public = true})
target_end()

target("cse_memory_test")
    set_kind("binary")
    set_basename("cse_memory_test")
    set_targetdir(path.join(CSE_OUT, "Core"))
    add_files(path.join(CSE_ROOT, "Core/GameEngine/Source/Common/System/GgcMemoryTest.cpp"))
    add_includedirs(path.join(CSE_ROOT, "rust/memory/include"))
    add_deps("cse_memory")
target_end()

-- CORE-MATH (MIT): correctly rounded math functions for the game logic (WWMath/DetMath.h), every file compiled as
-- C++ by MSVC with Dependencies/core-math/port/cm_port.h in front (Dependencies/core-math/README.CustomSageEngine.md);
-- DetMath.cpp (the mode) is here too, so whatever uses DetMath links this one library.
target("core_coremath")
    set_kind("static")
    set_basename("coremath")
    set_targetdir(path.join(CSE_OUT, "Core"))
    -- TheSuperHackers @build Let xmake quote the include directory; /FI's filename
    -- then stays one argument even when the checkout's absolute path has spaces.
    add_includedirs(path.join(CSE_ROOT, "Dependencies/core-math/port"))
    local cm_flags = {"/TP", "/W0", "/FIcm_port.h"}
    for _, f in ipairs({"sin/sinf", "cos/cosf", "tan/tanf", "asin/asinf", "acos/acosf", "atan/atanf", "atan2/atan2f", "exp/expf", "log/logf", "log10/log10f", "pow/powf"}) do
        add_files(path.join(CSE_ROOT, "Dependencies/core-math/src/binary32", f .. ".c"), {sourcekind = "cxx", force = {cxflags = cm_flags}})
    end
    for _, f in ipairs({"sin/sin", "cos/cos", "tan/tan", "asin/asin", "acos/acos", "atan/atan", "atan2/atan2", "exp/exp", "log/log", "pow/pow"}) do
        add_files(path.join(CSE_ROOT, "Dependencies/core-math/src/binary64", f .. ".c"), {sourcekind = "cxx", force = {cxflags = cm_flags}})
    end
    add_files(path.join(CSE_ROOT, "Core/Libraries/Source/WWVegas/WWMath/DetMath.cpp"))
    add_includedirs(path.join(CSE_ROOT, "Core/Libraries/Source/WWVegas"), {public = true})
target_end()

-- CORE-MATH check: detmath_check hash|vslibm [threads] [function] (tools/detmath/detmath_check.cpp)
target("detmath_check")
    set_kind("binary")
    set_basename("detmath_check")
    set_targetdir(path.join(CSE_OUT, "Core"))
    add_files(path.join(CSE_ROOT, "tools/detmath/detmath_check.cpp"))
    add_deps("core_coremath")
target_end()

-- WWMath unit tests (header-only parts) and the FMA3 measurement: wwmath_test [--fma3 [step]]
target("wwmath_test")
    set_kind("binary")
    set_basename("wwmath_test")
    set_targetdir(path.join(CSE_OUT, "Core"))
    add_files(path.join(CSE_ROOT, "Core/Libraries/Source/WWVegas/WWMath/WWMathTest.cpp"))
    add_includedirs(path.join(CSE_ROOT, "Core/Libraries/Source/WWVegas"))
    add_includedirs(path.join(CSE_ROOT, "Core/Libraries/Source/WWVegas/WWLib"))
    add_includedirs(path.join(CSE_ROOT, "Core/Libraries/Source/WWVegas/WWMath"))
    add_includedirs(path.join(CSE_ROOT, "Dependencies/Utility"))
    add_includedirs(path.join(CSE_ROOT, "Core/Libraries/Source/Lib/Include"))
    add_includedirs(path.join(CSE_ROOT, "Dependencies/Precompiled"))
    add_defines("RTS_RELEASE")
    add_deps("core_coremath")
target_end()

-- CustomSageEngine (P2): the unit test of Red Alert 3's ballistic arithmetic (GameLogic/RA3Ballistic.h, header-only)
target("ra3ballistic_test")
    set_kind("binary")
    set_basename("ra3ballistic_test")
    set_targetdir(path.join(CSE_OUT, "GeneralsMD"))
    add_files(path.join(CSE_ROOT, "GeneralsMD/Code/GameEngine/Source/GameLogic/Object/RA3BallisticTest.cpp"))
    add_includedirs(path.join(CSE_ROOT, "GeneralsMD/Code/GameEngine/Include"))
    add_defines("RTS_RELEASE")
target_end()

-- CustomSageEngine (rules 4, M1): the unit test of Red Alert 3's path curve and sampling (GameLogic/RA3MoverPath.h, header-only):
-- IDA round 15's hammer sample (30 steps) and the curve build against the Python prototype. ra3mover_test [tsv]
target("ra3mover_test")
    set_kind("binary")
    set_basename("ra3mover_test")
    set_targetdir(path.join(CSE_OUT, "GeneralsMD"))
    add_files(path.join(CSE_ROOT, "GeneralsMD/Code/GameEngine/Source/GameLogic/Object/RA3MoverTest.cpp"))
    add_includedirs(path.join(CSE_ROOT, "GeneralsMD/Code/GameEngine/Include"))
    add_defines("RTS_RELEASE")
    add_deps("core_coremath")
target_end()

-- CustomSageEngine (rules 4, M3): the unit test of Red Alert 3's disturbance queue (GameLogic/RA3Push.h, header-only) against
-- IDA round 17's samples S1, S2, S3a, S3b (tools/ra3/ref/r17_push). ra3push_test [directory]
target("ra3push_test")
    set_kind("binary")
    set_basename("ra3push_test")
    set_targetdir(path.join(CSE_OUT, "GeneralsMD"))
    add_files(path.join(CSE_ROOT, "GeneralsMD/Code/GameEngine/Source/GameLogic/Object/RA3PushTest.cpp"))
    add_includedirs(path.join(CSE_ROOT, "GeneralsMD/Code/GameEngine/Include"))
    add_defines("RTS_RELEASE")
target_end()

-- ---------------------------------------------------------------------------
-- Prebuilt FFmpeg (cutscenes). Fetched by scripts/win64/fetch-ffmpeg.py.
-- ---------------------------------------------------------------------------
target("ffmpeg")
    set_kind("phony")
    add_includedirs(path.join(CSE_FFMPEG, "include"), {public = true})
    add_linkdirs(path.join(CSE_FFMPEG, "lib"), {public = true})
    add_links("avformat", "avcodec", "avutil", "swscale", "swresample", {public = true})
    on_load(function (target)
        local dir = path.join(os.projectdir(), "Dependencies", "x64-deps", "ffmpeg")
        if not os.isfile(path.join(dir, "lib", "avcodec.lib")) then
            raise("FFmpeg not found in %s - run: python scripts/win64/fetch-ffmpeg.py", dir)
        end
    end)
    on_build(function (target)
        local root = os.projectdir()
        local dst = path.join(root, "build", "xmake", "GeneralsMD")
        os.mkdir(dst)
        os.cp(path.join(root, "Dependencies", "x64-deps", "ffmpeg", "bin", "*.dll"), dst)
    end)
target_end()

-- ---------------------------------------------------------------------------
-- Upscaler runtimes (FSR: FidelityFX API DLL; DLSS / Reflex: Streamline). Optional,
-- fetched by scripts/win64/fetch-upscalers.py; loaded at run time when present.
-- ---------------------------------------------------------------------------
target("upscalers")
    set_kind("phony")
    on_build(function (target)
        local root = os.projectdir()
        local src = path.join(root, "Dependencies", "x64-deps", "upscalers", "bin")
        if os.isdir(src) then
            local dst = path.join(root, "build", "xmake", "GeneralsMD")
            os.mkdir(dst)
            os.cp(path.join(src, "*.dll"), dst)
        end
    end)
target_end()

includes("xmake/targets.lua")
includes("xmake/gltf.lua")
