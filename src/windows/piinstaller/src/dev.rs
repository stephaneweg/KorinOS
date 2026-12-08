//! Le support écrit : une image (fichier) ou un disque entier (Windows : \\.\PhysicalDriveN, disk.rs).
//! Toutes les écritures de l'installateur sont des multiples de 4096 octets, alignées sur 4096 : un disque brut de
//! Windows exige des secteurs entiers.

use std::fs::File;
use std::io::{self, Read, Seek, SeekFrom, Write};

pub trait BlockDev: Send {
    /// la taille en octets
    fn size(&self) -> u64;
    fn read_at(&mut self, off: u64, buf: &mut [u8]) -> io::Result<()>;
    fn write_at(&mut self, off: u64, buf: &[u8]) -> io::Result<()>;
    fn flush(&mut self) -> io::Result<()>;
}

/// une image disque : un fichier ordinaire, créé à la taille voulue (creux)
pub struct FileDev {
    f: File,
    size: u64,
}

impl FileDev {
    pub fn create(path: &str, size: u64) -> io::Result<FileDev> {
        let f = std::fs::OpenOptions::new().read(true).write(true).create(true).truncate(true).open(path)?;
        f.set_len(size)?;
        Ok(FileDev { f, size })
    }
    pub fn open(path: &str) -> io::Result<FileDev> {
        let f = std::fs::OpenOptions::new().read(true).write(true).open(path)?;
        let size = f.metadata()?.len();
        Ok(FileDev { f, size })
    }
}

impl BlockDev for FileDev {
    fn size(&self) -> u64 {
        self.size
    }
    fn read_at(&mut self, off: u64, buf: &mut [u8]) -> io::Result<()> {
        self.f.seek(SeekFrom::Start(off))?;
        self.f.read_exact(buf)
    }
    fn write_at(&mut self, off: u64, buf: &[u8]) -> io::Result<()> {
        self.f.seek(SeekFrom::Start(off))?;
        self.f.write_all(buf)
    }
    fn flush(&mut self) -> io::Result<()> {
        self.f.sync_all()
    }
}

/// une partition : les décalages de la bibliothèque ext4 (blocs de 4096) comptés depuis son début, avec un cache
/// d'écriture (les blocs changés, écrits dans l'ordre et regroupés : une carte SD écrit mal 4 Kio par 4 Kio)
pub struct PartCache<'a> {
    pub dev: &'a mut dyn BlockDev,
    pub start: u64,
    pub len: u64,
    dirty: std::collections::BTreeMap<u64, Box<[u8]>>,
    clean: std::collections::HashMap<u64, Box<[u8]>>,
    pub err: Option<io::Error>,
    pub written: u64,
}

pub const BLK: usize = 4096;
const DIRTY_MAX: usize = 32768; // 128 Mio de blocs changés : écrits
const CLEAN_MAX: usize = 16384; // 64 Mio de blocs lus gardés

impl<'a> PartCache<'a> {
    pub fn new(dev: &'a mut dyn BlockDev, start: u64, len: u64) -> PartCache<'a> {
        PartCache { dev, start, len, dirty: Default::default(), clean: Default::default(), err: None, written: 0 }
    }

    pub fn read(&mut self, block: u64, dst: &mut [u8]) -> io::Result<()> {
        if let Some(b) = self.dirty.get(&block) {
            dst.copy_from_slice(b);
            return Ok(());
        }
        if let Some(b) = self.clean.get(&block) {
            dst.copy_from_slice(b);
            return Ok(());
        }
        let off = block * BLK as u64;
        if off + BLK as u64 > self.len {
            return Err(io::Error::new(io::ErrorKind::InvalidInput, "bloc hors de la partition"));
        }
        self.dev.read_at(self.start + off, dst)?;
        if self.clean.len() >= CLEAN_MAX {
            self.clean.clear();
        }
        self.clean.insert(block, dst.to_vec().into_boxed_slice());
        Ok(())
    }

    pub fn write(&mut self, block: u64, src: &[u8]) -> io::Result<()> {
        for (i, chunk) in src.chunks(BLK).enumerate() {
            let b = block + i as u64;
            if (b + 1) * BLK as u64 > self.len {
                return Err(io::Error::new(io::ErrorKind::InvalidInput, "bloc hors de la partition"));
            }
            self.clean.remove(&b);
            let mut v = vec![0u8; BLK];
            v[..chunk.len()].copy_from_slice(chunk);
            self.dirty.insert(b, v.into_boxed_slice());
        }
        if self.dirty.len() >= DIRTY_MAX {
            self.flush()?;
        }
        Ok(())
    }

    /// les blocs changés sur le support, par suites contiguës (4 Mio au plus par écriture)
    pub fn flush(&mut self) -> io::Result<()> {
        let dirty = std::mem::take(&mut self.dirty);
        let mut run: Vec<u8> = Vec::with_capacity(4 << 20);
        let mut run_start = 0u64;
        let mut next = u64::MAX;
        for (b, data) in dirty {
            if b != next || run.len() >= 4 << 20 {
                if !run.is_empty() {
                    self.dev.write_at(self.start + run_start * BLK as u64, &run)?;
                    self.written += run.len() as u64;
                }
                run.clear();
                run_start = b;
            }
            run.extend_from_slice(&data);
            next = b + 1;
            if self.clean.len() < CLEAN_MAX {
                self.clean.insert(b, data);
            }
        }
        if !run.is_empty() {
            self.dev.write_at(self.start + run_start * BLK as u64, &run)?;
            self.written += run.len() as u64;
        }
        Ok(())
    }
}
