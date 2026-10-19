-- GeneralsGameCode (Command & Conquer Generals Zero Hour, x64 + Vulkan) - xmake build.
--
--   xmake                 build everything (Release, x64, MSVC found automatically)
--   xmake build z_generals                    build one target (names in xmake/targets.lua)
--   xmake project -k vsxmake                  Visual Studio solution
--   xmake project -k compile_commands         compile_commands.json for VS Code / clangd
--
-- Outputs: build/xmake/GeneralsMD (game, tools, FFmpeg DLLs) and build/xmake/Core.
-- Prerequisites: Visual Studio 2022 (C++ workload), Rust (rustup, x86_64-pc-windows-msvc),
-- and the prebuilt FFmpeg: python scripts/win64/fetch-ffmpeg.py

set_project("GeneralsGameCode")
set_xmakever("2.8.0")

set_allowedplats("windows")
set_allowedarchs("x64")
set_defaultplat("windows")
set_defaultarchs("x64")

local GGC_ROOT = os.scriptdir()
local GGC_OUT = path.join(GGC_ROOT, "build", "xmake")
local GGC_ATLMFC = path.join(GGC_ROOT, "Dependencies", "x64-toolchain", "atlmfc")
local GGC_FFMPEG = path.join(GGC_ROOT, "Dependencies", "x64-deps", "ffmpeg")

-- ---------------------------------------------------------------------------
-- Settings shared by every target: the flags CMake used for Release.
-- ---------------------------------------------------------------------------
set_languages("c++20")
set_runtimes("MD")
add_defines("WIN32", "_WINDOWS", "NDEBUG")
add_cxflags("/O2", "/Ob2", "/Zc:__cplusplus", {force = true})
add_cxxflags("/EHsc", {force = true})
add_ldflags("/DEBUG", "/OPT:REF", "/OPT:ICF", "/INCREMENTAL:NO", {force = true})
add_shflags("/DEBUG", "/OPT:REF", "/OPT:ICF", "/INCREMENTAL:NO", {force = true})

-- Vendored ATL/MFC (the tools use MFC; see Dependencies/x64-toolchain/README.md).
add_sysincludedirs(path.join(GGC_ATLMFC, "include"))
add_linkdirs(path.join(GGC_ATLMFC, "lib", "x64"))

-- ---------------------------------------------------------------------------
-- resources/gitinfo.cpp: version information from git, regenerated on load.
-- ---------------------------------------------------------------------------
rule("ggc.gitinfo")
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
-- Rust memory pool library (rust/memory) built with cargo.
-- ---------------------------------------------------------------------------
target("ggc_memory")
    set_kind("phony")
    local rust_dir = path.join(GGC_OUT, "rust-target", "x86_64-pc-windows-msvc", "release")
    add_linkdirs(rust_dir, {public = true})
    add_links("ggc_memory", {public = true})
    add_syslinks("kernel32", "advapi32", "ntdll", "userenv", "ws2_32", "bcrypt", "synchronization", {public = true})
    on_build(function (target)
        local root = os.projectdir()
        local cargo = "cargo"
        local home = os.getenv("CARGO_HOME") or path.join(os.getenv("USERPROFILE") or "", ".cargo")
        if os.isfile(path.join(home, "bin", "cargo.exe")) then
            cargo = path.join(home, "bin", "cargo.exe")
        end
        os.vrunv(cargo, {"build", "--release", "--offline", "--locked",
            "--manifest-path", path.join(root, "rust", "memory", "Cargo.toml"),
            "--target-dir", path.join(root, "build", "xmake", "rust-target"),
            "--target", "x86_64-pc-windows-msvc"})
    end)
target_end()

-- ---------------------------------------------------------------------------
-- Prebuilt FFmpeg (cutscenes). Fetched by scripts/win64/fetch-ffmpeg.py.
-- ---------------------------------------------------------------------------
target("ffmpeg")
    set_kind("phony")
    add_includedirs(path.join(GGC_FFMPEG, "include"), {public = true})
    add_linkdirs(path.join(GGC_FFMPEG, "lib"), {public = true})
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
