//! Dynamic memory allocator (DMA): general-purpose allocation by size.
//!
//! Requests up to the largest sub-pool size go to the smallest sub-pool that
//! fits (16, 32, ... 1024 bytes); larger requests go straight to the system
//! allocator. Every block carries a 16-byte header in front of the user
//! pointer so `free` can find where the block came from without a size.
//! User pointers are always 16-byte aligned, like MSVC's `operator new`.

use crate::pool::Pool;
use std::alloc::{alloc, dealloc, Layout};
use std::ptr;
use std::sync::atomic::{AtomicI32, Ordering};

pub const HEADER: usize = 16;
const MAGIC: u32 = 0x4747_4344; // "GGCD"
const RAW_CLASS: u32 = u32::MAX;

#[repr(C)]
struct Header {
    magic: u32,
    class: u32,
    raw_size: usize,
}

pub struct Dma {
    pools: Vec<&'static Pool>,
    raw_blocks: AtomicI32,
}

impl Dma {
    pub fn new(pools: Vec<&'static Pool>) -> Dma {
        Dma { pools, raw_blocks: AtomicI32::new(0) }
    }

    fn class_for(&self, n: usize) -> Option<usize> {
        self.pools.iter().position(|p| p.block_size() >= n)
    }

    pub fn alloc(&self, n: usize, zero: bool) -> *mut u8 {
        match self.class_for(n) {
            Some(c) => {
                let base = self.pools[c].alloc_raw(zero);
                if base.is_null() {
                    return base;
                }
                // SAFETY: the block is at least HEADER + block_size bytes and
                // 16-byte aligned (DMA strides are multiples of 16).
                unsafe {
                    ptr::write(base as *mut Header, Header { magic: MAGIC, class: c as u32, raw_size: 0 });
                    base.add(HEADER)
                }
            }
            None => {
                let Some(total) = n.checked_add(HEADER) else { return ptr::null_mut() };
                let Ok(layout) = Layout::from_size_align(total, 16) else { return ptr::null_mut() };
                // SAFETY: total > 0.
                let base = unsafe {
                    if zero {
                        std::alloc::alloc_zeroed(layout)
                    } else {
                        alloc(layout)
                    }
                };
                if base.is_null() {
                    return base;
                }
                self.raw_blocks.fetch_add(1, Ordering::Relaxed);
                // SAFETY: fresh allocation of HEADER + n bytes, 16-aligned.
                unsafe {
                    ptr::write(base as *mut Header, Header { magic: MAGIC, class: RAW_CLASS, raw_size: total });
                    base.add(HEADER)
                }
            }
        }
    }

    /// # Safety
    /// `p` must be null or a pointer returned by `alloc` on this DMA that has
    /// not been freed yet.
    pub unsafe fn free(&self, p: *mut u8) {
        if p.is_null() {
            return;
        }
        let base = p.sub(HEADER);
        let h = &*(base as *const Header);
        if h.magic != MAGIC {
            // Double free (the free-list link overwrote the magic) or a pointer
            // that never came from the DMA. Leaking is the safe choice.
            debug_assert!(false, "ggc-memory: invalid or double free of {p:p}");
            return;
        }
        if h.class == RAW_CLASS {
            let layout = Layout::from_size_align_unchecked(h.raw_size, 16);
            (*(base as *mut Header)).magic = 0;
            self.raw_blocks.fetch_sub(1, Ordering::Relaxed);
            dealloc(base, layout);
        } else if let Some(pool) = self.pools.get(h.class as usize) {
            pool.free_raw(base);
        } else {
            debug_assert!(false, "ggc-memory: corrupt DMA header at {p:p}");
        }
    }

    /// Size the caller actually gets for a request of `n` bytes.
    pub fn actual_size(&self, n: usize) -> usize {
        self.class_for(n).map_or(n, |c| self.pools[c].block_size())
    }

    pub fn reset(&self) {
        for p in &self.pools {
            p.reset();
        }
    }

    pub fn pools(&self) -> &[&'static Pool] {
        &self.pools
    }

    pub fn raw_blocks(&self) -> i32 {
        self.raw_blocks.load(Ordering::Relaxed)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn make() -> Dma {
        let pools = [16usize, 32, 64, 128, 256, 512, 1024]
            .iter()
            .map(|&s| &*Box::leak(Pool::new(&format!("dmaPool_{s}"), s, HEADER, 8, 8).unwrap()))
            .collect();
        Dma::new(pools)
    }

    #[test]
    fn routes_by_size_and_aligns() {
        let d = make();
        for n in [0usize, 1, 16, 17, 100, 1024, 1025, 70000] {
            let p = d.alloc(n, true);
            assert!(!p.is_null());
            assert_eq!(p as usize % 16, 0, "size {n}");
            assert!(unsafe { std::slice::from_raw_parts(p, n) }.iter().all(|&b| b == 0));
            unsafe { d.free(p) };
        }
        assert_eq!(d.actual_size(17), 32);
        assert_eq!(d.actual_size(5000), 5000);
        assert_eq!(d.raw_blocks(), 0);
        assert!(d.pools().iter().all(|p| p.stats().used == 0));
    }

    #[test]
    fn double_free_is_ignored_in_release() {
        let d = make();
        let p = d.alloc(40, false);
        unsafe { d.free(p) };
        if !cfg!(debug_assertions) {
            unsafe { d.free(p) };
            assert_eq!(d.pools()[2].stats().used, 0);
        }
    }
}
