//! Pool registry (the old MemoryPoolFactory): the pool size table, the
//! MemoryPools.ini override, named-pool lookup and creation, and the DMA.

use crate::dma::{self, Dma};
use crate::pool::{round_up_mem_bound, Pool};
use crate::table;
use std::path::{Path, PathBuf};
use std::sync::{Mutex, OnceLock};

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SizeRec {
    pub name: String,
    pub initial: i32,
    pub overflow: i32,
}

pub struct Registry {
    sizes: Vec<SizeRec>,
    pools: Mutex<Vec<&'static Pool>>,
    dma: Dma,
}

/// Parses MemoryPools.ini text the same way the old code did:
/// lines starting with ';' are skipped, each line is read as
/// `sscanf("%s %d %d")`, names match case-insensitively (first match wins),
/// and both counts are rounded up to a multiple of 4 (minimum 4).
pub fn apply_ini(sizes: &mut [SizeRec], text: &str) {
    for line in text.lines() {
        if line.starts_with(';') {
            continue;
        }
        let mut it = line.split_whitespace();
        let (Some(name), Some(a), Some(b)) = (it.next(), it.next(), it.next()) else { continue };
        let (Some(initial), Some(overflow)) = (scan_int(a), scan_int(b)) else { continue };
        if let Some(rec) = sizes.iter_mut().find(|r| r.name.eq_ignore_ascii_case(name)) {
            rec.initial = round_up_mem_bound(initial);
            rec.overflow = round_up_mem_bound(overflow);
        }
    }
}

/// `%d` semantics: optional sign followed by at least one digit; trailing junk ignored.
fn scan_int(tok: &str) -> Option<i32> {
    let bytes = tok.as_bytes();
    let mut end = usize::from(matches!(bytes.first(), Some(b'+') | Some(b'-')));
    let digits_start = end;
    while end < bytes.len() && bytes[end].is_ascii_digit() {
        end += 1;
    }
    if end == digits_start {
        return None;
    }
    let v: i64 = tok[..end].parse().ok()?;
    Some(v.clamp(i32::MIN as i64, i32::MAX as i64) as i32)
}

/// `<exe dir>\Data\INI\MemoryPools.ini`, independent of the working directory.
pub fn ini_path() -> Option<PathBuf> {
    let exe = std::env::current_exe().ok()?;
    Some(exe.parent()?.join("Data").join("INI").join("MemoryPools.ini"))
}

impl Registry {
    pub fn new(ini: Option<&Path>) -> Registry {
        let mut sizes: Vec<SizeRec> = table::POOL_SIZES
            .iter()
            .map(|&(n, i, o)| SizeRec { name: n.to_string(), initial: i, overflow: o })
            .collect();
        if let Some(text) = ini.and_then(|p| std::fs::read(p).ok()) {
            apply_ini(&mut sizes, &String::from_utf8_lossy(&text));
        }
        let mut dma_pools = Vec::new();
        for &(name, size, initial, overflow) in table::DMA_POOLS {
            match Pool::new(name, size, dma::HEADER, initial, overflow) {
                Some(p) => dma_pools.push(&*Box::leak(p)),
                None => std::process::abort(), // cannot run without the DMA
            }
        }
        Registry { sizes, pools: Mutex::new(dma_pools.clone()), dma: Dma::new(dma_pools) }
    }

    fn pools(&self) -> std::sync::MutexGuard<'_, Vec<&'static Pool>> {
        self.pools.lock().unwrap_or_else(|e| e.into_inner())
    }

    /// The old `userMemoryAdjustPoolSize`: only consulted when `initial <= 0`;
    /// exact (case-sensitive) name match, first entry wins.
    pub fn lookup_size(&self, name: &str) -> Option<(i32, i32)> {
        self.sizes.iter().find(|r| r.name == name).map(|r| (r.initial, r.overflow))
    }

    pub fn find(&self, name: &str) -> Option<&'static Pool> {
        self.pools().iter().copied().find(|p| p.name() == name)
    }

    /// Returns the existing pool of that name, or creates it. Counts `<= 0`
    /// are taken from the size table (and MemoryPools.ini). Returns `None` when
    /// the name has no table entry or memory runs out.
    pub fn create(&self, name: &str, size: usize, mut initial: i32, mut overflow: i32) -> Option<&'static Pool> {
        let mut pools = self.pools();
        if let Some(p) = pools.iter().copied().find(|p| p.name() == name) {
            return Some(p);
        }
        if initial <= 0 {
            if let Some((i, o)) = self.lookup_size(name) {
                initial = i;
                overflow = o;
            }
        }
        let pool: &'static Pool = Box::leak(Pool::new(name, size, 0, initial, overflow)?);
        pools.push(pool);
        Some(pool)
    }

    /// # Safety
    /// No block of the pool may be used afterwards, and the pool pointer must
    /// not be used again.
    pub unsafe fn destroy(&self, pool: &'static Pool) {
        if self.dma.pools().iter().any(|p| std::ptr::eq(*p, pool)) {
            return; // DMA sub-pools live as long as the process.
        }
        let mut pools = self.pools();
        if let Some(i) = pools.iter().position(|p| std::ptr::eq(*p, pool)) {
            pools.remove(i);
            drop(Box::from_raw(pool as *const Pool as *mut Pool));
        }
    }

    pub fn reset_all(&self) {
        for p in self.pools().iter() {
            p.reset();
        }
    }

    pub fn pool_count(&self) -> usize {
        self.pools().len()
    }

    pub fn pool_at(&self, i: usize) -> Option<&'static Pool> {
        self.pools().get(i).copied()
    }

    pub fn dma(&self) -> &Dma {
        &self.dma
    }
}

static REGISTRY: OnceLock<Registry> = OnceLock::new();

/// The process-wide registry, created on first use (this can happen before
/// `main`, from a static constructor's `operator new`).
pub fn global() -> &'static Registry {
    REGISTRY.get_or_init(|| Registry::new(ini_path().as_deref()))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ini_override_semantics() {
        let mut s = vec![
            SizeRec { name: "Drawable".into(), initial: 4096, overflow: 32 },
            SizeRec { name: "Weapon".into(), initial: 4096, overflow: 32 },
            SizeRec { name: "Weapon".into(), initial: 1, overflow: 1 },
        ];
        apply_ini(&mut s, "; comment\nDRAWABLE 1001 3\n weapon 7x 0\nbogus 1\n;Weapon 9 9\n");
        assert_eq!((s[0].initial, s[0].overflow), (1004, 4));
        assert_eq!((s[1].initial, s[1].overflow), (8, 4));
        assert_eq!((s[2].initial, s[2].overflow), (1, 1));
    }

    #[test]
    fn create_uses_table_and_rejects_unknown() {
        let r = Registry::new(None);
        let p = r.create("Drawable", 200, -1, -1).unwrap();
        let (i, o) = r.lookup_size("Drawable").unwrap();
        assert_eq!((p.stats().initial, p.stats().overflow), (i, o));
        assert!(std::ptr::eq(r.create("Drawable", 200, -1, -1).unwrap(), p));
        assert!(std::ptr::eq(r.find("Drawable").unwrap(), p));
        assert!(r.create("NoSuchPool", 32, -1, -1).is_none());
        assert!(r.find("dmaPool_1024").is_some());
        assert_eq!(r.pool_count(), table::DMA_POOLS.len() + 1);
    }

    #[test]
    fn table_has_expected_shape() {
        assert_eq!(table::POOL_SIZES.len(), 690); // 619 retail pools + RA3AIPlayer (R8) + RA3ModelDraw, RA3LaserDraw, RA3TracerDraw, RA3FXListNugget,
                                                  // RA3ScatterUpdate, RA3FireWeaponUpdate, RA3AttributeModifierPool,
                                                  // RA3LevelUpUpgrade, RA3AttributeModifierUpgrade, RA3StatusBitsUpgrade,
                                                  // RA3StancesBehavior, RA3WeaponSetUpgrade, RA3EngineerContain,
                                                  // RA3WeaponStatuses, RA3ToggleAbilityUpdate,
                                                  // RA3SpecialAbilityUpdate, RA3MovementAbilityUpdate,
                                                  // RA3AttachUpdate, RA3EjectPassengersUpdate, RA3TimeBeltUpdate,
                                                  // RA3LiftObjectUpdate, RA3GrapplingHookUpdate,
                                                  // RA3DisguiseUpdate, RA3InvisibilityBroadcastUpdate,
                                                  // RA3SweepDamageUpdate, RA3ShieldSphereUpdate,
                                                  // RA3FireWeaponCollide, RA3MagneticEffectUpdate,
                                                  // RA3PrematureDischargeUpdate, RA3KillListener,
                                                  // RA3LoseHealthUpdate, RA3SecondaryDamageTracker,
                                                  // RA3SpiderHoleUpdate, RA3AudioLoopClientUpdate,
                                                  // RA3SoundSelectorClientUpdate, RA3BezierProjectileUpdate,
                                                  // RA3Buildability, RA3ConstructionQueue, RA3StructureUnpackUpdate,
                                                  // RA3StructureSellUpdate, RA3RepairUpdate, RA3WallPiece,
                                                  // RA3BuildingDestruction, RA3TechUpgrade, RA3TechUpgradeReceiver,
                                                  // RA3DieOnProducerDeath, RA3SlavedUpdate, RA3SlaveWatcher,
                                                  // RA3PassiveAreaEffect, RA3LandHereState, RA3FlungUpdate,
                                                  // RA3BombardAreaUpdate, RA3SuckUpObjectsUpdate,
                                                  // RA3SqueezeFlingUpdate, RA3DestroyObjectsUpdate,
                                                  // RA3FlingObjectNugget, RA3ParabolicCurveUpdate,
                                                  // RA3ParabolicCurveNugget, RA3StrafeAreaUpdate,
                                                  // RA3StrafeAreaSquadNugget, RA3ChronoSpecialPower,
                                                  // RA3ChronoUpdate, RA3AttributeModifierAuraUpdate,
                                                  // RA3GatherEjectUpdate, RA3EncloseUpdate,
                                                  // RA3MonitorSpecialPowerTimerUpdate, RA3EvaAnnounceClientUpdate,
                                                  // RA3RadarBehavior, RA3CaptureAndGiveUpgrade,
                                                  // RA3LineSegmentDamageUpdate
        assert_eq!(table::DMA_POOLS.len(), 7);
    }
}
