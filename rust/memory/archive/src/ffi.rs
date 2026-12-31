#![allow(clippy::missing_safety_doc)] // contracts are documented in include/cse_memory.h
//! C ABI used by the C++ side (see include/cse_memory.h).
//!
//! Pools are handed out as opaque pointers to `Pool`. Every function is safe
//! to call from any thread and before `main`. Nothing here unwinds: the crate
//! is built with panic = abort, and allocation failure is reported as null so
//! the C++ wrapper can throw the engine's ERROR_OUT_OF_MEMORY.

use crate::pool::{Pool, PoolStats};
use crate::registry::global;
use std::ffi::{c_char, c_int, c_void, CStr};
use std::ptr;

/// Opaque pool handle type for C.
pub type GgcPool = Pool;

unsafe fn name_of<'a>(name: *const c_char) -> Option<&'a str> {
    if name.is_null() {
        return None;
    }
    // SAFETY: caller passes a NUL-terminated string (pool names are literals).
    CStr::from_ptr(name).to_str().ok()
}

#[no_mangle]
pub extern "C" fn cse_mem_init() {
    let _ = global();
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_create(name: *const c_char, block_size: c_int, initial: c_int, overflow: c_int) -> *const GgcPool {
    match name_of(name) {
        Some(n) if block_size > 0 => global().create(n, block_size as usize, initial, overflow).map_or(ptr::null(), |p| p),
        _ => ptr::null(),
    }
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_find(name: *const c_char) -> *const GgcPool {
    name_of(name).and_then(|n| global().find(n)).map_or(ptr::null(), |p| p)
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_destroy(pool: *const GgcPool) {
    if !pool.is_null() {
        global().destroy(&*pool);
    }
}

#[no_mangle]
pub extern "C" fn cse_pool_count() -> c_int {
    global().pool_count() as c_int
}

#[no_mangle]
pub extern "C" fn cse_pool_at(index: c_int) -> *const GgcPool {
    if index < 0 {
        return ptr::null();
    }
    global().pool_at(index as usize).map_or(ptr::null(), |p| p)
}

/// # Safety
/// `pool` must be a handle returned by this library.
#[no_mangle]
pub unsafe extern "C" fn cse_pool_alloc(pool: *const GgcPool, zero: c_int) -> *mut c_void {
    (*pool).alloc(zero != 0) as *mut c_void
}

/// # Safety
/// `p` must be null or a live block allocated from `pool`.
#[no_mangle]
pub unsafe extern "C" fn cse_pool_free(pool: *const GgcPool, p: *mut c_void) {
    if !p.is_null() {
        debug_assert!((*pool).owns(p as *const u8), "ggc-memory: block {p:p} is not from pool {}", (*pool).name());
        (*pool).free(p as *mut u8);
    }
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_name(pool: *const GgcPool) -> *const c_char {
    (*pool).name_cstr().as_ptr()
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_stats(pool: *const GgcPool, out: *mut PoolStats) {
    *out = (*pool).stats();
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_block_size(pool: *const GgcPool) -> c_int {
    (*pool).block_size() as c_int
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_used(pool: *const GgcPool) -> c_int {
    (*pool).stats().used
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_owns(pool: *const GgcPool, p: *const c_void) -> c_int {
    (*pool).owns(p as *const u8) as c_int
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_release_empties(pool: *const GgcPool) -> c_int {
    (*pool).release_empties()
}

#[no_mangle]
pub unsafe extern "C" fn cse_pool_reset(pool: *const GgcPool) {
    (*pool).reset();
}

#[no_mangle]
pub extern "C" fn cse_pools_reset_all() {
    global().reset_all();
}

#[no_mangle]
pub extern "C" fn cse_dma_alloc(size: usize, zero: c_int) -> *mut c_void {
    global().dma().alloc(size, zero != 0) as *mut c_void
}

/// # Safety
/// `p` must be null or a live pointer from `cse_dma_alloc`.
#[no_mangle]
pub unsafe extern "C" fn cse_dma_free(p: *mut c_void) {
    global().dma().free(p as *mut u8);
}

#[no_mangle]
pub extern "C" fn cse_dma_actual_size(size: usize) -> usize {
    global().dma().actual_size(size)
}

#[no_mangle]
pub extern "C" fn cse_dma_reset() {
    global().dma().reset();
}

#[no_mangle]
pub extern "C" fn cse_dma_pool_count() -> c_int {
    global().dma().pools().len() as c_int
}

#[no_mangle]
pub extern "C" fn cse_dma_pool_at(index: c_int) -> *const GgcPool {
    global().dma().pools().get(index.max(0) as usize).map_or(ptr::null(), |p| *p)
}

#[no_mangle]
pub extern "C" fn cse_dma_raw_blocks() -> c_int {
    global().dma().raw_blocks()
}
