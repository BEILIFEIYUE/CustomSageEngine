//! ggc-memory: the memory pool subsystem of GeneralsGameCode (Zero Hour x64),
//! rewritten in Rust. It replaces the old GameMemory.cpp / GameMemoryInit.cpp.
//!
//! * [`pool`]     fixed-size block pools with fixed-step growth
//! * [`dma`]      size-class allocator behind the global `operator new`
//! * [`registry`] pool size table, MemoryPools.ini override, named lookup
//! * [`ffi`]      C ABI for the engine (include/cse_memory.h)
//!
//! Rust callers can use [`registry::global`] and the [`pool::Pool`] / [`dma::Dma`]
//! types directly.

pub mod dma;
pub mod ffi;
pub mod pool;
pub mod registry;
mod table;

pub use pool::{Pool, PoolStats};
pub use registry::{global, Registry};
