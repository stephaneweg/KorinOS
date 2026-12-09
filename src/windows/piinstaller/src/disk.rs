//! Les disques de Windows : la liste des disques amovibles (clé USB, lecteur de cartes SD : jamais un disque interne,
//! jamais celui de Windows), ce qu'ils ont (modèle, taille, partitions et volumes : la double confirmation), et
//! l'ouverture d'un disque entier en écriture, ses volumes verrouillés et démontés le temps de l'écrire.

use crate::dev::BlockDev;
use std::fs::File;
use std::io::{self, Read, Seek, SeekFrom, Write};
use std::os::windows::io::FromRawHandle;
use windows_sys::Win32::Foundation::{CloseHandle, GENERIC_READ, GENERIC_WRITE, HANDLE, INVALID_HANDLE_VALUE};
use windows_sys::Win32::Storage::FileSystem::{CreateFileW, GetVolumeInformationW, FILE_SHARE_READ, FILE_SHARE_WRITE, OPEN_EXISTING};
use windows_sys::Win32::System::IO::DeviceIoControl;

const IOCTL_STORAGE_QUERY_PROPERTY: u32 = 0x002D_1400;
const IOCTL_DISK_GET_LENGTH_INFO: u32 = 0x0007_405C; // (FILE_READ_ACCESS : un handle ouvert en lecture)
const IOCTL_DISK_GET_DRIVE_GEOMETRY_EX: u32 = 0x0007_00A0; // (FILE_ANY_ACCESS)
const IOCTL_DISK_GET_DRIVE_LAYOUT_EX: u32 = 0x0007_0050;
const IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS: u32 = 0x0056_0000;
const FSCTL_LOCK_VOLUME: u32 = 0x0009_0018;
const FSCTL_DISMOUNT_VOLUME: u32 = 0x0009_0020;
const IOCTL_DISK_UPDATE_PROPERTIES: u32 = 0x0007_0140;

const BUS_USB: u32 = 7;
const BUS_SD: u32 = 0x0C;
const BUS_MMC: u32 = 0x0D;

fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain(std::iter::once(0)).collect()
}

struct Handle(HANDLE);
// (un handle de Windows passe d'un thread à l'autre : l'écriture se fait hors de la fenêtre)
unsafe impl Send for Handle {}
impl Drop for Handle {
    fn drop(&mut self) {
        unsafe { CloseHandle(self.0) };
    }
}

fn open(path: &str, access: u32) -> Option<Handle> {
    let p = wide(path);
    let h = unsafe { CreateFileW(p.as_ptr(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, std::ptr::null(), OPEN_EXISTING, 0, std::ptr::null_mut()) };
    if h == INVALID_HANDLE_VALUE || h.is_null() {
        None
    } else {
        Some(Handle(h))
    }
}

fn ioctl(h: &Handle, code: u32, input: &[u8], out: &mut [u8]) -> Option<usize> {
    let mut n = 0u32;
    let ok = unsafe {
        DeviceIoControl(
            h.0,
            code,
            if input.is_empty() { std::ptr::null() } else { input.as_ptr() as _ },
            input.len() as u32,
            if out.is_empty() { std::ptr::null_mut() } else { out.as_mut_ptr() as _ },
            out.len() as u32,
            &mut n,
            std::ptr::null_mut(),
        )
    };
    if ok != 0 {
        Some(n as usize)
    } else {
        None
    }
}

fn u32_at(b: &[u8], o: usize) -> u32 {
    u32::from_le_bytes(b[o..o + 4].try_into().unwrap())
}
fn u64_at(b: &[u8], o: usize) -> u64 {
    u64::from_le_bytes(b[o..o + 8].try_into().unwrap())
}

fn cstr_at(b: &[u8], o: usize) -> String {
    if o == 0 || o >= b.len() {
        return String::new();
    }
    let e = b[o..].iter().position(|&c| c == 0).map(|p| o + p).unwrap_or(b.len());
    String::from_utf8_lossy(&b[o..e]).trim().to_string()
}

#[derive(Clone, Debug)]
pub struct Part {
    pub number: u32,
    pub size: u64,
    /// MBR : le type (0x0C FAT32, 0x07 NTFS/exFAT, 0x83 Linux…) ; GPT : 0xEE
    pub kind: u8,
}

#[derive(Clone, Debug)]
pub struct Volume {
    pub letter: char,
    pub label: String,
    pub fs: String,
}

#[derive(Clone, Debug)]
pub struct Disk {
    pub number: u32,
    pub model: String,
    pub size: u64,
    pub bus: &'static str,
    pub parts: Vec<Part>,
    pub volumes: Vec<Volume>,
}

impl Disk {
    /// la carte a-t-elle déjà quelque chose (des partitions) ? alors la double confirmation
    pub fn used(&self) -> bool {
        !self.parts.is_empty() || !self.volumes.is_empty()
    }
    pub fn describe(&self) -> String {
        format!("Disque {} : {} ({:.1} Go, {})", self.number, if self.model.is_empty() { "sans nom" } else { &self.model }, self.size as f64 / 1e9, self.bus)
    }
}

/// les lettres des volumes posés sur le disque n
fn volumes_of(n: u32) -> Vec<Volume> {
    let mut out = Vec::new();
    for c in 'A'..='Z' {
        let Some(h) = open(&format!("\\\\.\\{c}:"), 0) else { continue };
        let mut buf = vec![0u8; 8 + 24 * 8];
        let Some(_) = ioctl(&h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, &[], &mut buf) else { continue };
        let count = u32_at(&buf, 0) as usize;
        if (0..count.min(8)).any(|i| u32_at(&buf, 8 + i * 24) == n) {
            let root = wide(&format!("{c}:\\"));
            let mut label = [0u16; 64];
            let mut fs = [0u16; 32];
            let ok = unsafe {
                GetVolumeInformationW(root.as_ptr(), label.as_mut_ptr(), 64, std::ptr::null_mut(), std::ptr::null_mut(), std::ptr::null_mut(), fs.as_mut_ptr(), 32)
            };
            let s = |v: &[u16]| String::from_utf16_lossy(&v[..v.iter().position(|&x| x == 0).unwrap_or(v.len())]);
            out.push(Volume { letter: c, label: if ok != 0 { s(&label) } else { String::new() }, fs: if ok != 0 { s(&fs) } else { "?".into() } });
        }
    }
    out
}

fn system_disks() -> Vec<u32> {
    let sys = std::env::var("SystemDrive").unwrap_or_else(|_| "C:".into());
    let mut v = Vec::new();
    if let Some(h) = open(&format!("\\\\.\\{}", sys.trim_end_matches('\\')), 0) {
        let mut buf = vec![0u8; 8 + 24 * 8];
        if ioctl(&h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, &[], &mut buf).is_some() {
            for i in 0..(u32_at(&buf, 0) as usize).min(8) {
                v.push(u32_at(&buf, 8 + i * 24));
            }
        }
    }
    v
}

/// la taille du disque : la géométrie (sans droit d'accès), sinon la longueur (handle en lecture)
fn disk_size(n: u32, h: &Handle) -> Option<u64> {
    let mut g = [0u8; 256];
    if let Some(k) = ioctl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, &[], &mut g) {
        if k >= 32 {
            return Some(u64_at(&g, 24));
        }
    }
    let r = open(&format!("\\\\.\\PhysicalDrive{n}"), GENERIC_READ)?;
    let mut len = [0u8; 8];
    ioctl(&r, IOCTL_DISK_GET_LENGTH_INFO, &[], &mut len)?;
    Some(u64::from_le_bytes(len))
}

/// un disque : Err(pourquoi) s'il n'est pas proposé (absent, pas amovible, porte Windows, vide)
fn probe(n: u32, sys: &[u32]) -> Result<Disk, String> {
    if sys.contains(&n) {
        return Err("porte Windows".into());
    }
    let h = open(&format!("\\\\.\\PhysicalDrive{n}"), 0).ok_or("absent")?;
    let q = [0u8; 12]; // STORAGE_PROPERTY_QUERY : StorageDeviceProperty, PropertyStandardQuery
    let mut d = vec![0u8; 1024];
    ioctl(&h, IOCTL_STORAGE_QUERY_PROPERTY, &q, &mut d).ok_or("ne répond pas à la question de son type")?;
    let removable = d[10] != 0;
    let bus = u32_at(&d, 28);
    let vendor = cstr_at(&d, u32_at(&d, 12) as usize);
    let product = cstr_at(&d, u32_at(&d, 16) as usize);
    let model = format!("{vendor} {product}").trim().to_string();
    let bus_name = match bus {
        BUS_USB => "USB",
        BUS_SD => "carte SD",
        BUS_MMC => "carte MMC",
        _ if removable => "amovible",
        _ => return Err(format!("{model} : disque fixe (bus {bus}), pas proposé")),
    };
    let size = disk_size(n, &h).ok_or(format!("{model} : taille illisible (lecteur vide ?)"))?;
    if size == 0 {
        return Err(format!("{model} : lecteur vide (pas de carte ?)")); // un lecteur de cartes vide
    }
    let mut parts = Vec::new();
    let mut lay = vec![0u8; 48 + 144 * 128];
    if ioctl(&h, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, &[], &mut lay).is_some() {
        let style = u32_at(&lay, 0);
        let count = (u32_at(&lay, 4) as usize).min(128);
        for i in 0..count {
            let e = 48 + i * 144;
            let plen = u64_at(&lay, e + 16);
            if plen == 0 {
                continue;
            }
            let kind = if style == 0 { lay[e + 32] } else { 0xEE };
            if style == 0 && kind == 0 {
                continue;
            }
            parts.push(Part { number: u32_at(&lay, e + 24), size: plen, kind });
        }
    }
    Ok(Disk { number: n, model, size, bus: bus_name, parts, volumes: volumes_of(n) })
}

/// les disques amovibles branchés
pub fn list() -> Vec<Disk> {
    let sys = system_disks();
    (0..32).filter_map(|n| probe(n, &sys).ok()).collect()
}

/// les disques que Windows voit et qui ne sont pas proposés, avec la raison (pour comprendre une carte absente)
pub fn refused() -> Vec<(u32, String)> {
    let sys = system_disks();
    (0..32).filter_map(|n| match probe(n, &sys) {
        Err(e) if e != "absent" => Some((n, e)),
        _ => None,
    }).collect()
}

/// Windows lance-t-il ce programme en administrateur ? (écrire un disque entier le demande)
pub fn is_admin() -> bool {
    open("\\\\.\\PhysicalDrive0", GENERIC_READ).is_some()
}

/// relancer ce programme en administrateur (la fenêtre de Windows le demande)
pub fn relaunch_admin() -> bool {
    use windows_sys::Win32::UI::Shell::ShellExecuteW;
    let exe = std::env::current_exe().unwrap_or_default();
    let verb = wide("runas");
    let file = wide(&exe.to_string_lossy());
    let r = unsafe { ShellExecuteW(std::ptr::null_mut(), verb.as_ptr(), file.as_ptr(), std::ptr::null(), std::ptr::null(), 1) };
    r as isize > 32
}

/// un disque ouvert en écriture : ses volumes verrouillés et démontés jusqu'à la fin
pub struct RawDisk {
    f: File,
    size: u64,
    _locks: Vec<Handle>,
}

pub fn open_removable(n: u32) -> Result<RawDisk, String> {
    let d = probe(n, &system_disks()).map_err(|e| format!("le disque {n} est refusé : {e}"))?;
    let mut locks = Vec::new();
    for v in &d.volumes {
        let h = open(&format!("\\\\.\\{}:", v.letter), GENERIC_READ | GENERIC_WRITE).ok_or(format!("{}: ne s'ouvre pas (en usage ?)", v.letter))?;
        if ioctl(&h, FSCTL_LOCK_VOLUME, &[], &mut []).is_none() {
            return Err(format!("{}: est en usage (un fichier ouvert, l'Explorateur ?) : fermez-le et recommencez", v.letter));
        }
        ioctl(&h, FSCTL_DISMOUNT_VOLUME, &[], &mut []);
        locks.push(h);
    }
    let h = open(&format!("\\\\.\\PhysicalDrive{n}"), GENERIC_READ | GENERIC_WRITE).ok_or("le disque ne s'ouvre pas en écriture (administrateur ?)")?;
    let raw = h.0;
    std::mem::forget(h);
    let f = unsafe { File::from_raw_handle(raw as _) };
    Ok(RawDisk { f, size: d.size, _locks: locks })
}

impl BlockDev for RawDisk {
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
        self.f.flush()?;
        self.f.sync_all()?;
        // Windows relit la nouvelle table : la partition de démarrage apparaît dans l'Explorateur
        let h = Handle(std::os::windows::io::AsRawHandle::as_raw_handle(&self.f) as HANDLE);
        ioctl(&h, IOCTL_DISK_UPDATE_PROPERTIES, &[], &mut []);
        std::mem::forget(h);
        Ok(())
    }
}
