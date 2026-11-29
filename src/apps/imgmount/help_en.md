# Disk Images

**Disk Images** mounts an image file as a disk: a floppy disk (`.img`, `.ima`, `.vfd`, `.flp`), an old hard disk or a card copied byte for byte (`.img`, `.dsk`, `.bin`, `.raw`, `.hdd`, a fixed `.vhd`), the image of a single partition, or the image of a CD, DVD or Blu-ray (`.iso`, `.udf`), installation ISOs included (Windows, Linux). The app shows the image's partition table and the file system of each partition, then mounts the one you choose under `/media`, where Files and every application see it like a USB stick. Open it from the Korin OS menu, **System** category.

![The Disk Images window](help/main.png)

## Opening an image

- **Open Image…** (Ctrl+O): choose the file. The image appears in the list with what it holds: "floppy disk" or "whole disk" when it has no partition table, otherwise "MBR" or "GPT" and one line per partition (number, type, file system and label, size).
- **From Files**: right-click the image, **Mount Image**. Double-clicking a `.img`, `.ima`, `.vfd`, `.flp`, `.dsk`, `.vhd`, `.hdd` or `.iso` file does the same: the image is opened and its volumes are mounted at once. A GameCube or Wii `.iso` is not a disk to mount: Disk Images hands it to the GameCube emulator.

Korin reads **FAT12** (floppies), **FAT16** (old disks), **FAT32**, **exFAT**, **ext4**, and optical discs: **ISO 9660** with its **Joliet** (long names) and **Rock Ridge** (Linux names and dates) extensions, and **UDF** (DVDs, Blu-rays, Windows installation ISOs, whose content is in UDF only). An NTFS, ext2 or ext3 partition is shown but cannot be mounted.

**A hybrid ISO** (an installation ISO that also boots from a USB stick) has a partition table in front of its ISO file system: the list shows the **Whole image** (the ISO, mounted on `/media/imgN`) and its partitions (often an EFI partition in FAT, on `/media/imgNpK`). Mounting the image mounts the ISO and the EFI partition; the partition that merely covers the ISO is not mounted a second time.

## Mounting and unmounting

1. Choose the image's line (all its volumes) or a partition's line.
2. **Mount** (Ctrl+M), or double-click the line. Tick **Mount read-only** first to forbid any write. An optical disc (ISO 9660, UDF) always is: creating, deleting or renaming there is refused.
3. The **Mounted on** column gives the folder: `/media/img0` for an image without a table (img0: the first image served), `/media/img0p1` for partition 1 of image 0, `/media/img1p2` for partition 2 of image 1, and so on. **Open in Files** opens it there.

The first time an image is mounted, Korin **serves** it as a disk (the `imgblk` service, named `img0`, `img1`…): this is an administrator operation, a card asks for your password. Mounting other partitions of the same image does not ask again.

**Unmount** (Ctrl+D) detaches the chosen volume (or all the image's volumes). If files are still open on it, the app says so and asks whether to unmount anyway. When none of the image's volumes is mounted any more, Korin releases it by itself after a few seconds: the image file can then be copied, moved or deleted. The eject button of a `/media/img…` volume in Files, or Eject in Disks, unmounts the same way.

**Remove from List** unmounts the image's volumes and removes it from the list.

Several images can be mounted at once (ten at most). Korin holds eight mounted volumes in all, the system included.

## On the command line

| Command | Effect |
|---|---|
| `imgmount -l IMAGE` | the image's table and file systems, without mounting it |
| `sudo imgmount [-r] IMAGE [PARTITION]` | serves the image and mounts its volumes (`-r`: read-only; `PARTITION`: `1` or `p1`, that one only; `0`: the ISO of a hybrid image) |
| `imgmount` | the images served and their mounted volumes |
| `imgmount -u /media/img0p1` | unmounts that volume; `imgmount -u img0`: all of image 0's volumes |

## Good to know

- What Korin writes on a floppy or an old disk stays readable by DOS and Windows: a short name such as `README.TXT` is written as is, a long name also gets a short name (`NOUVEA~1.TXT`).
- The root of a floppy (and of any FAT12 or FAT16 disk) holds a fixed number of entries (224 on a 1.44 MB floppy): when it is full, create a folder.
- An image whose file cannot be written (rights, read-only volume) is served read-only.
- On an optical disc, a file larger than 4 GB can be read (ISO 9660 level 3, UDF); Rock Ridge and UDF symbolic links are not shown (Korin has none).
