//! ext4 sur une partition : mkext4, puis les fichiers par ext4w (src/lib/ext4, csrc/k4.c). La bibliothèque C garde
//! son état dans des variables globales : un seul volume à la fois (VERROU).

use crate::dev::{PartCache, BLK};
use std::ffi::CString;
use std::io;
use std::sync::Mutex;

static VERROU: Mutex<()> = Mutex::new(());

extern "C" {
    fn k4_format(ctx: *mut std::ffi::c_void, bytes: u64, label: *const i8, uuid: *const u8, seed: *const u32, now: u32) -> i64;
    fn k4_open(ctx: *mut std::ffi::c_void, now: u32) -> i64;
    fn k4_mkdir(path: *const i8) -> i64;
    fn k4_file(path: *const i8, data: *const u8, n: u64) -> i64;
    fn k4_read(path: *const i8, data: *mut u8, cap: u64, size: *mut u64) -> i64;
    fn k4_sync() -> i64;
}

#[no_mangle]
extern "C" fn k4_cb_read(ctx: *mut std::ffi::c_void, block: u64, dst: *mut u8) -> i64 {
    let c = unsafe { &mut *(ctx as *mut PartCache) };
    let d = unsafe { std::slice::from_raw_parts_mut(dst, BLK) };
    match c.read(block, d) {
        Ok(()) => 0,
        Err(e) => {
            c.err = Some(e);
            -5
        }
    }
}

#[no_mangle]
extern "C" fn k4_cb_write(ctx: *mut std::ffi::c_void, block: u64, count: u64, src: *const u8) -> i64 {
    let c = unsafe { &mut *(ctx as *mut PartCache) };
    let s = unsafe { std::slice::from_raw_parts(src, (count as usize) * BLK) };
    match c.write(block, s) {
        Ok(()) => 0,
        Err(e) => {
            c.err = Some(e);
            -5
        }
    }
}

fn errno(op: &str, path: &str, r: i64) -> io::Error {
    let what = match r {
        -2 => "absent",
        -5 => "erreur d'entrée-sortie",
        -17 => "existe déjà",
        -20 => "pas un dossier",
        -21 => "est un dossier",
        -22 => "argument invalide",
        -28 => "plus de place",
        -30 => "volume en lecture seule",
        -36 => "nom trop long",
        -38 => "non pris en charge",
        _ => "erreur",
    };
    io::Error::new(io::ErrorKind::Other, format!("ext4 : {op} {path} : {what} ({r})"))
}

fn now() -> u32 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as u32).unwrap_or(0)
}

/// un volume ext4 ouvert en écriture, sur une partition
pub struct Ext4<'b> {
    cache: Box<PartCache<'b>>,
    _g: std::sync::MutexGuard<'static, ()>,
}

impl<'b> Ext4<'b> {
    /// formate la partition, puis l'ouvre
    pub fn format(cache: PartCache<'b>, label: &str) -> io::Result<Ext4<'b>> {
        let g = VERROU.lock().unwrap_or_else(|e| e.into_inner());
        let mut cache = Box::new(cache);
        let mut uuid = [0u8; 16];
        let mut seed = [0u8; 16];
        getrandom::getrandom(&mut uuid).map_err(|e| io::Error::new(io::ErrorKind::Other, e.to_string()))?;
        getrandom::getrandom(&mut seed).map_err(|e| io::Error::new(io::ErrorKind::Other, e.to_string()))?;
        uuid[6] = (uuid[6] & 0x0F) | 0x40;
        uuid[8] = (uuid[8] & 0x3F) | 0x80;
        let s: [u32; 4] = std::array::from_fn(|i| u32::from_le_bytes(seed[i * 4..i * 4 + 4].try_into().unwrap()));
        let l = CString::new(label).unwrap();
        let bytes = cache.len;
        let ctx = &mut *cache as *mut PartCache as *mut std::ffi::c_void;
        let r = unsafe { k4_format(ctx, bytes, l.as_ptr(), uuid.as_ptr(), s.as_ptr(), now()) };
        if r != 0 {
            return Err(cache.err.take().unwrap_or_else(|| errno("formatage", label, r)));
        }
        let r = unsafe { k4_open(ctx, now()) };
        if r != 0 {
            return Err(cache.err.take().unwrap_or_else(|| errno("ouverture", label, r)));
        }
        Ok(Ext4 { cache, _g: g })
    }

    fn check(&mut self, op: &str, path: &str, r: i64) -> io::Result<()> {
        if r == 0 {
            return Ok(());
        }
        Err(self.cache.err.take().unwrap_or_else(|| errno(op, path, r)))
    }

    /// un dossier et ses parents (« a/b/c », sans « / » au début)
    pub fn mkdirs(&mut self, path: &str) -> io::Result<()> {
        let mut cur = String::new();
        for part in path.split('/').filter(|p| !p.is_empty()) {
            cur.push('/');
            cur.push_str(part);
            let c = CString::new(cur.as_str()).unwrap();
            let r = unsafe { k4_mkdir(c.as_ptr()) };
            self.check("dossier", &cur.clone(), r)?;
        }
        Ok(())
    }

    /// un fichier (ses dossiers créés au besoin)
    pub fn file(&mut self, path: &str, data: &[u8]) -> io::Result<()> {
        if let Some(i) = path.rfind('/') {
            self.mkdirs(&path[..i])?;
        }
        let p = format!("/{}", path.trim_start_matches('/'));
        let c = CString::new(p.as_str()).unwrap();
        let r = unsafe { k4_file(c.as_ptr(), data.as_ptr(), data.len() as u64) };
        self.check("fichier", &p, r)
    }

    /// le contenu d'un fichier du volume (vérification)
    pub fn read(&mut self, path: &str) -> io::Result<Vec<u8>> {
        let p = format!("/{}", path.trim_start_matches('/'));
        let c = CString::new(p.as_str()).unwrap();
        let mut size = 0u64;
        let r = unsafe { k4_read(c.as_ptr(), std::ptr::null_mut(), 0, &mut size) };
        self.check("lecture", &p, r)?;
        let mut v = vec![0u8; size as usize];
        let r = unsafe { k4_read(c.as_ptr(), v.as_mut_ptr(), size, &mut size) };
        self.check("lecture", &p, r)?;
        Ok(v)
    }

    /// le superbloc propre, tout écrit sur le support
    pub fn finish(mut self) -> io::Result<u64> {
        let r = unsafe { k4_sync() };
        self.check("fin", "", r)?;
        self.cache.flush()?;
        Ok(self.cache.written)
    }
}
