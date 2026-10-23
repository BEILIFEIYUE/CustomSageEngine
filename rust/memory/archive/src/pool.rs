//! Fixed-size block pool.
//!
//! A pool owns a list of "blobs" (one system allocation each) cut into equal
//! blocks. Free blocks form an intrusive singly linked list. When the list is
//! empty the pool adds a blob of `overflow` blocks (fixed step, no upper
//! limit); `overflow == 0` means the pool may not grow.
//!
//! Each pool has its own lock, so threads working on different pools never
//! wait on each other (the old code used one global critical section for all
//! pools plus a second one for the DMA).

use std::alloc::{alloc, dealloc, Layout};
use std::ffi::{CStr, CString};
use std::ptr::{self, NonNull};
use std::sync::atomic::{AtomicI32, Ordering};
use std::sync::Mutex;

/// Alignment of every blob. Block addresses are `blob + k * stride`, so a
/// block is 16-byte aligned whenever `stride` is a multiple of 16 (always true
/// for the DMA size classes) and at least 8-byte aligned otherwise.
pub const BLOB_ALIGN: usize = 16;

struct FreeNode {
    next: *mut FreeNode,
}

struct Blob {
    base: NonNull<u8>,
    blocks: usize,
}

struct Inner {
    free: *mut FreeNode,
    blobs: Vec<Blob>,
}

// SAFETY: `Inner` holds raw pointers into memory owned exclusively by the pool;
// it is only ever accessed while holding the pool's mutex.
unsafe impl Send for Inner {}

pub struct Pool {
    name: CString,
    /// Logical block size reported to callers (rounded up to 4 like the old code).
    block_size: usize,
    /// Bytes reserved in front of each block (used by the DMA for its header).
    header: usize,
    /// Distance between two blocks in a blob.
    stride: usize,
    initial: i32,
    overflow: i32,
    used: AtomicI32,
    total: AtomicI32,
    peak: AtomicI32,
    blob_count: AtomicI32,
    inner: Mutex<Inner>,
}

/// Snapshot of a pool's counters.
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct PoolStats {
    pub block_size: i32,
    pub initial: i32,
    pub overflow: i32,
    pub used: i32,
    pub total: i32,
    pub peak: i32,
    pub blobs: i32,
}

fn round_up(v: usize, to: usize) -> usize {
    v.div_ceil(to) * to
}

/// The old `roundUpMemBound`: multiple of 4, minimum 4.
pub fn round_up_mem_bound(i: i32) -> i32 {
    if i < 4 {
        4
    } else {
        (i + 3) & !3
    }
}

impl Pool {
    /// Creates a pool and its initial blob. Returns `None` if the initial blob
    /// cannot be allocated or the parameters are invalid.
    pub fn new(name: &str, block_size: usize, header: usize, initial: i32, overflow: i32) -> Option<Box<Pool>> {
        if initial <= 0 || overflow < 0 {
            return None;
        }
        let block_size = round_up_mem_bound(block_size.min(i32::MAX as usize) as i32) as usize;
        let stride = round_up((block_size + header).max(std::mem::size_of::<FreeNode>()), 8);
        let pool = Box::new(Pool {
            name: CString::new(name.replace('\0', "")).ok()?,
            block_size,
            header,
            stride,
            initial,
            overflow,
            used: AtomicI32::new(0),
            total: AtomicI32::new(0),
            peak: AtomicI32::new(0),
            blob_count: AtomicI32::new(0),
            inner: Mutex::new(Inner { free: ptr::null_mut(), blobs: Vec::new() }),
        });
        {
            let mut inner = pool.lock();
            pool.add_blob(&mut inner, initial as usize)?;
        }
        Some(pool)
    }

    fn lock(&self) -> std::sync::MutexGuard<'_, Inner> {
        // panic = abort, so a poisoned lock cannot be observed; recover anyway.
        self.inner.lock().unwrap_or_else(|e| e.into_inner())
    }

    fn blob_layout(&self, blocks: usize) -> Option<Layout> {
        let size = self.stride.checked_mul(blocks)?;
        Layout::from_size_align(size, BLOB_ALIGN).ok()
    }

    /// Allocates a blob of `blocks` blocks and pushes all of them onto the free list.
    fn add_blob(&self, inner: &mut Inner, blocks: usize) -> Option<()> {
        if blocks == 0 {
            return None;
        }
        let layout = self.blob_layout(blocks)?;
        // SAFETY: layout has non-zero size (stride >= 8, blocks >= 1).
        let base = NonNull::new(unsafe { alloc(layout) })?;
        // Link the blocks so that the lowest address is handed out first.
        let mut head = inner.free;
        for i in (0..blocks).rev() {
            // SAFETY: i < blocks, so the offset stays inside the blob; every
            // block start is 8-byte aligned (stride % 8 == 0, base 16-aligned)
            // and at least 8 bytes long, so it can hold a FreeNode.
            unsafe {
                let node = base.as_ptr().add(i * self.stride) as *mut FreeNode;
                (*node).next = head;
                head = node;
            }
        }
        inner.free = head;
        inner.blobs.push(Blob { base, blocks });
        self.total.fetch_add(blocks as i32, Ordering::Relaxed);
        self.blob_count.fetch_add(1, Ordering::Relaxed);
        Some(())
    }

    /// Returns the start of a block (header included) or null when out of memory.
    /// The bytes after the header are zeroed when `zero` is true.
    pub fn alloc_raw(&self, zero: bool) -> *mut u8 {
        let mut inner = self.lock();
        if inner.free.is_null()
            && (self.overflow == 0 || self.add_blob(&mut inner, self.overflow as usize).is_none()) {
                return ptr::null_mut();
            }
        let node = inner.free;
        // SAFETY: `node` is a free block of this pool (taken from the free list
        // under the lock), so reading its link is valid.
        inner.free = unsafe { (*node).next };
        let used = self.used.fetch_add(1, Ordering::Relaxed) + 1;
        if used > self.peak.load(Ordering::Relaxed) {
            self.peak.store(used, Ordering::Relaxed);
        }
        drop(inner);
        let p = node as *mut u8;
        if zero {
            // SAFETY: the block is `stride >= header + block_size` bytes and now
            // owned exclusively by the caller.
            unsafe { ptr::write_bytes(p.add(self.header), 0, self.block_size) };
        }
        p
    }

    /// Returns a block start obtained from `alloc_raw` to the pool.
    ///
    /// # Safety
    /// `p` must come from `alloc_raw` on this pool and not have been freed since.
    pub unsafe fn free_raw(&self, p: *mut u8) {
        let node = p as *mut FreeNode;
        let mut inner = self.lock();
        (*node).next = inner.free;
        inner.free = node;
        self.used.fetch_sub(1, Ordering::Relaxed);
    }

    /// User-facing allocation (header skipped).
    pub fn alloc(&self, zero: bool) -> *mut u8 {
        let p = self.alloc_raw(zero);
        if p.is_null() {
            p
        } else {
            // SAFETY: header < stride, still inside the block.
            unsafe { p.add(self.header) }
        }
    }

    /// # Safety
    /// `p` must come from `alloc` on this pool and not have been freed since.
    pub unsafe fn free(&self, p: *mut u8) {
        if !p.is_null() {
            self.free_raw(p.sub(self.header));
        }
    }

    /// Frees every blob that has no block in use. Returns the number of bytes released.
    pub fn release_empties(&self) -> i32 {
        let mut inner = self.lock();
        if inner.blobs.is_empty() {
            return 0;
        }
        // Count free blocks per blob. Blobs sorted by address for a binary search.
        let mut order: Vec<usize> = (0..inner.blobs.len()).collect();
        order.sort_by_key(|&i| inner.blobs[i].base.as_ptr() as usize);
        let mut free_count = vec![0usize; inner.blobs.len()];
        let find = |inner: &Inner, addr: usize| -> Option<usize> {
            let pos = order.partition_point(|&i| inner.blobs[i].base.as_ptr() as usize <= addr);
            let i = *order.get(pos.checked_sub(1)?)?;
            let b = &inner.blobs[i];
            let start = b.base.as_ptr() as usize;
            (addr < start + b.blocks * self.stride).then_some(i)
        };
        let mut n = inner.free;
        while !n.is_null() {
            if let Some(i) = find(&inner, n as usize) {
                free_count[i] += 1;
            }
            // SAFETY: every node on the free list is a free block of this pool.
            n = unsafe { (*n).next };
        }
        let empty: Vec<bool> = inner.blobs.iter().zip(&free_count).map(|(b, &f)| f == b.blocks).collect();
        if !empty.iter().any(|&e| e) {
            return 0;
        }
        // Rebuild the free list without the blocks of the blobs being released.
        let mut head: *mut FreeNode = ptr::null_mut();
        let mut n = inner.free;
        while !n.is_null() {
            // SAFETY: as above.
            let next = unsafe { (*n).next };
            let keep = find(&inner, n as usize).is_none_or(|i| !empty[i]);
            if keep {
                // SAFETY: `n` is a free block we own under the lock.
                unsafe { (*n).next = head };
                head = n;
            }
            n = next;
        }
        inner.free = head;
        let mut released = 0usize;
        let mut idx = 0;
        let stride = self.stride;
        inner.blobs.retain(|b| {
            let drop_it = empty[idx];
            idx += 1;
            if drop_it {
                let layout = Layout::from_size_align(stride * b.blocks, BLOB_ALIGN).unwrap();
                // SAFETY: allocated in add_blob with this exact layout; no block is in use.
                unsafe { dealloc(b.base.as_ptr(), layout) };
                released += layout.size();
                self.total.fetch_sub(b.blocks as i32, Ordering::Relaxed);
                self.blob_count.fetch_sub(1, Ordering::Relaxed);
            }
            !drop_it
        });
        released.min(i32::MAX as usize) as i32
    }

    /// Frees every blob (all blocks become invalid) and re-creates the initial blob.
    pub fn reset(&self) {
        let mut inner = self.lock();
        self.free_all_blobs(&mut inner);
        self.used.store(0, Ordering::Relaxed);
        self.peak.store(0, Ordering::Relaxed);
        let _ = self.add_blob(&mut inner, self.initial as usize);
    }

    fn free_all_blobs(&self, inner: &mut Inner) {
        for b in inner.blobs.drain(..) {
            let layout = Layout::from_size_align(self.stride * b.blocks, BLOB_ALIGN).unwrap();
            // SAFETY: allocated in add_blob with this exact layout.
            unsafe { dealloc(b.base.as_ptr(), layout) };
        }
        inner.free = ptr::null_mut();
        self.total.store(0, Ordering::Relaxed);
        self.blob_count.store(0, Ordering::Relaxed);
    }

    /// True if `p` (a user pointer) lies on a block boundary inside one of this pool's blobs.
    pub fn owns(&self, p: *const u8) -> bool {
        let inner = self.lock();
        let a = p as usize;
        inner.blobs.iter().any(|b| {
            let start = b.base.as_ptr() as usize + self.header;
            a >= start && a < start + b.blocks * self.stride && (a - start).is_multiple_of(self.stride)
        })
    }

    pub fn name(&self) -> &str {
        self.name.to_str().unwrap_or("")
    }
    pub fn name_cstr(&self) -> &CStr {
        &self.name
    }
    pub fn block_size(&self) -> usize {
        self.block_size
    }
    pub fn stride(&self) -> usize {
        self.stride
    }
    pub fn stats(&self) -> PoolStats {
        PoolStats {
            block_size: self.block_size as i32,
            initial: self.initial,
            overflow: self.overflow,
            used: self.used.load(Ordering::Relaxed),
            total: self.total.load(Ordering::Relaxed),
            peak: self.peak.load(Ordering::Relaxed),
            blobs: self.blob_count.load(Ordering::Relaxed),
        }
    }
}

impl Drop for Pool {
    fn drop(&mut self) {
        let mut inner = self.lock();
        self.free_all_blobs(&mut inner);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn grows_by_overflow_step() {
        let p = Pool::new("t", 24, 0, 4, 2).unwrap();
        let blocks: Vec<_> = (0..7).map(|_| p.alloc(true)).collect();
        assert!(blocks.iter().all(|b| !b.is_null()));
        let s = p.stats();
        assert_eq!((s.used, s.total, s.blobs, s.peak), (7, 8, 3, 7));
        for b in &blocks {
            assert_eq!(*b as usize % 8, 0);
            unsafe { p.free(*b) };
        }
        assert_eq!(p.stats().used, 0);
        assert_eq!(p.stats().peak, 7);
    }

    #[test]
    fn zero_overflow_does_not_grow() {
        let p = Pool::new("t", 16, 0, 4, 0).unwrap();
        for _ in 0..4 {
            assert!(!p.alloc(false).is_null());
        }
        assert!(p.alloc(false).is_null());
    }

    #[test]
    fn zeroes_on_request() {
        let p = Pool::new("t", 64, 0, 4, 4).unwrap();
        let a = p.alloc(false);
        unsafe { ptr::write_bytes(a, 0xAB, 64) };
        unsafe { p.free(a) };
        let b = p.alloc(true);
        assert_eq!(a, b);
        assert!(unsafe { std::slice::from_raw_parts(b, 64) }.iter().all(|&x| x == 0));
        unsafe { p.free(b) };
    }

    #[test]
    fn release_empties_and_reset() {
        let p = Pool::new("t", 32, 0, 4, 4).unwrap();
        let v: Vec<_> = (0..12).map(|_| p.alloc(false)).collect();
        assert_eq!(p.stats().blobs, 3);
        for b in &v[4..] {
            unsafe { p.free(*b) };
        }
        let released = p.release_empties();
        assert_eq!(released as usize, 2 * 4 * p.stride());
        let s = p.stats();
        assert_eq!((s.blobs, s.total, s.used), (1, 4, 4));
        for b in &v[..4] {
            unsafe { p.free(*b) };
        }
        p.reset();
        let s = p.stats();
        assert_eq!((s.blobs, s.total, s.used, s.peak), (1, 4, 0, 0));
    }

    #[test]
    fn owns_and_rounding() {
        let p = Pool::new("t", 5, 0, 4, 4).unwrap();
        assert_eq!(p.block_size(), 8);
        let a = p.alloc(false);
        assert!(p.owns(a));
        assert!(!p.owns(unsafe { a.add(1) }));
        unsafe { p.free(a) };
    }

    #[test]
    fn concurrent_alloc_free() {
        use std::sync::Arc;
        let p: Arc<Pool> = Arc::from(Pool::new("t", 48, 0, 64, 64).unwrap());
        let threads: Vec<_> = (0..8)
            .map(|t| {
                let p = p.clone();
                std::thread::spawn(move || {
                    let mut held = Vec::new();
                    for i in 0..20_000usize {
                        let b = p.alloc(false);
                        assert!(!b.is_null());
                        unsafe { *(b as *mut usize) = t * 1_000_000 + i };
                        held.push((b, t * 1_000_000 + i));
                        if held.len() > 32 {
                            let (b, v) = held.swap_remove(i % held.len());
                            assert_eq!(unsafe { *(b as *mut usize) }, v);
                            unsafe { p.free(b) };
                        }
                    }
                    for (b, _) in held {
                        unsafe { p.free(b) };
                    }
                })
            })
            .collect();
        for t in threads {
            t.join().unwrap();
        }
        assert_eq!(p.stats().used, 0);
    }
}
