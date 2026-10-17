# Builds the Rust memory pool library (rust/memory, crate ggc-memory) with cargo and
# exposes it as the interface target `ggc_memory`:
#   - include directory with ggc_memory.h (added to core_config, so every engine
#     translation unit that includes Common/GameMemory.h can see it),
#   - the static library plus the Windows system libraries Rust's std needs.
#
# cargo is looked up on PATH and in %USERPROFILE%\.cargo\bin (the rustup default).
# The crate has no dependencies, so the build runs fully offline (--offline --locked).
# Cargo is invoked on every build; it is incremental, so a no-change run takes well
# under a second.

set(GGC_MEMORY_DIR "${CMAKE_SOURCE_DIR}/rust/memory")

if(RTS_GAMEMEMORY_ENABLE)
    find_program(GGC_CARGO cargo
        HINTS "$ENV{CARGO_HOME}/bin" "$ENV{USERPROFILE}/.cargo/bin" "$ENV{HOME}/.cargo/bin"
        REQUIRED)

    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(GGC_RUST_TARGET "x86_64-pc-windows-msvc")
    else()
        set(GGC_RUST_TARGET "i686-pc-windows-msvc")
    endif()

    set(GGC_MEMORY_TARGET_DIR "${CMAKE_BINARY_DIR}/rust-target")
    set(GGC_MEMORY_LIB "${GGC_MEMORY_TARGET_DIR}/${GGC_RUST_TARGET}/release/ggc_memory.lib")

    add_custom_target(ggc_memory_cargo
        COMMAND "${GGC_CARGO}" build --release --offline --locked
                --manifest-path "${GGC_MEMORY_DIR}/Cargo.toml"
                --target-dir "${GGC_MEMORY_TARGET_DIR}"
                --target "${GGC_RUST_TARGET}"
        BYPRODUCTS "${GGC_MEMORY_LIB}"
        WORKING_DIRECTORY "${GGC_MEMORY_DIR}"
        COMMENT "Building Rust memory pool library (ggc-memory)"
        USES_TERMINAL
        VERBATIM
    )

    add_library(ggc_memory INTERFACE)
    add_dependencies(ggc_memory ggc_memory_cargo)
    target_include_directories(ggc_memory INTERFACE "${GGC_MEMORY_DIR}/include")
    target_link_libraries(ggc_memory INTERFACE
        "${GGC_MEMORY_LIB}"
        kernel32 advapi32 ntdll userenv ws2_32 bcrypt synchronization
    )
endif()

# The header is plain C and harmless when the library is not linked.
target_include_directories(core_config INTERFACE "${GGC_MEMORY_DIR}/include")
