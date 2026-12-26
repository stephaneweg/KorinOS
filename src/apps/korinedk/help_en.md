# Korin EDK

Korin EDK is a client for the **eD2k** (eDonkey) network, in the manner of aMule, eMule and Shareaza: it connects to
an eD2k server, searches it for files and downloads them from other users, several at a time.

## The tabs

- **Servers**: the known servers, with their number of users and files. Choose one then **Connect**; without a
  choice, the first one that answers is used. The log below tells what is happening.
- **Searches**: type some words, choose a **file type** (Audio, Video, Images, Documents, Archives, Programs, Disk
  images, Other), then **Search**. Double-click a result, or **Download**, to add it to the transfers. Results are
  sorted by number of sources.
- **Transfers**: the progress, speed and sources (active / queued / known) of each download. **Pause** and
  **Resume**, **Cancel** (the partial file is deleted), **Open folder**.
- **Player**: **Preview** plays the start of a file while it downloads (blocks are requested in order). Video: WebM,
  MKV and MP4 in VP8, VP9 or AV1; sound: MP3, FLAC, Ogg, WAV… H.264, H.265 and AAC are not played.

## Files

Downloads go to **HOME:/downloads/korinedk** (Downloads, in Files). A file in progress is kept there as `.part`, with
its state in `.part.met`: at the next launch it comes back in the transfers, paused, and resumes where it stopped.
Each 9.28 MB part is checked by its MD4 hash; a damaged part is downloaded again.

## Not there yet

- Behind a router without port 4662 forwarded, the server gives a **Low ID**: only **High ID** sources can be reached.
- No **Kad** yet, and no **sharing** (nothing is sent to others); the user identity changes at each launch.
