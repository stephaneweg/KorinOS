# Korin EDK

A client for the **eD2k** (servers) and **Kad** (no server) networks, in the manner of eMule and aMule. It exchanges with
them: same links, same servers, same queues.

**What you download is offered to others at once.** Only exchange what you have the right to share.

## Connecting

At the first launch, the app offers to download a list of servers and Kad contacts. Then the **Connect** button, at the
top left, connects or disconnects everything.

### Adding servers

**Networks** page:

- **the web address** of a `server.met` in the field, then **Update**;
- **a** `server.met` **file**: **Open a .met file…**, or drop it on the window, or double-click it in Files;
- **by hand**: address, port, **Add**;
- **a link** `ed2k://|server|…|` or `ed2k://|serverlist|…|` (Ctrl+L).

Servers are added to those of the list. Right button: priority, *static* (never removed), remove. Double-click: connect to
it. Only add lists you trust: a fake server gives fake results.

The **Kad** tab shows the contacts; a `nodes.dat` is imported the same way.

### High ID, Low ID

With a **Low ID**, others cannot reach you: fewer sources, longer waits. Ports **TCP 4662** and **UDP 4672** must be open
on the router. Korin EDK asks for it by itself (UPnP, NAT-PMP); if the router refuses, open them in its settings.

## Searching

**Server** (the one you are on), **Global** (all those of the list) or **Kad**. Size, extension and number of sources can be
limited. Each search has its tab. Blue: already downloading; green: already yours; red: cancelled before, or rated "Fake".

## Downloading

The bar of a file: **grey** received, **blue** available (darker: more sources), **red** not found for now, **orange** in
progress; the green line at the top: how far it is.

- "2/5+1 (1)": 2 useful sources out of 5, 1 more busy with another of your files, 1 sending.
- A source has a queue: waiting for hours is normal. Sharing shortens it (credits).
- Right button: pause, stop, priority, category, preview, comments, ed2k link.
- Each 9.28 MB part is verified; a damaged part is taken again, only where needed.
- Downloads resume at the next launch.

On a FAT32 card or stick, a file cannot exceed 4 GiB.

## Sharing

The folder of received files (`HOME:/downloads/korinedk`) is always shared; others are added with **Shared folders…**, with
everything in them. Right button on a file: upload priority, rating, comment.

## Messages

Right button on a source: add it to your friends, write to it, view its files (if it allows it). A friend can have a
**reserved upload slot** (one at a time).

## Shortcuts

| Key | Effect |
|---|---|
| Ctrl+L | add an ed2k link |
| Ctrl+O | import a list |
| F5 | read the shared folders again |
| Ctrl+1 to Ctrl+7 | the pages |
| Ctrl+, | preferences |

## What is not there

AICH repair, secure client identification (SecIdent), encrypted connections to servers, and exchanges between two clients
that are both firewalled (through a Kad buddy).
