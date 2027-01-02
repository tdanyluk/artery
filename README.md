# <img src="icon/artery.svg" alt="" width="36" align="center"> Artery (Blood Browser UI)

**An independent web browser for people and for AI agents, built on [Blood Browser](https://github.com/context-dot-dev/blood-browser).**

![Artery playing Big Buck Bunny](docs/playing.webp)

*Big Buck Bunny, © 2008 Blender Foundation, CC BY 3.0*

> **This is an AI-developed prototype, and it has not had an independent security audit.** Don't use it for banking, important accounts or private data. You use it at your own risk; it comes with no warranty.

Artery is AI developed and human tested. We mainly test on Windows, but also try Linux.

## Download

The newest version:

- **Windows:** [ArterySetup.exe](../../releases/latest/download/ArterySetup.exe), then run it
- **Linux:** [Artery-x86_64.AppImage](../../releases/latest/download/Artery-x86_64.AppImage), then make it executable and start it (Ubuntu 24.04 or newer, or a system of that age)

[All releases](../../releases)

## What Artery adds to Blood Browser

- **A fast, simple window** written mostly in Blood, with tabs, private mode, ad blocking and a reading view
  - **Agent mode:** an agent can control a private window of its own through the Chrome DevTools Protocol, or your usual window if you allow it
- **Video and sound** with FFmpeg, in a separate process with few rights
- **AWS-LC for encryption:** Amazon's cryptography library replaces Blood Browser's built-in TLS by default; you can switch back in the settings

## Changes to the engine

We keep changes to the original files small: 1,331 lines added and 739 removed. Another 8,515 lines, tests included, are in files of their own.

- Smooth scrolling, even while a page's scripts are running
- Redrawing only what changed, and less memory for large pages
- Ad blocking, a cache on disk and large downloads
- Support for video, AWS-LC and shared memory between the engine and the window

For building, we also added a compiler patch (a little more speed and a higher type limit) and a memory guard for PCs with 16 GB of RAM or less.

## Build

| | Build | Run |
|---|---|---|
| Windows | `build.bat` | `run.bat` |
| Linux | `./build.sh` | `./run.sh` |
| Windows (compiled on Linux) | `./build-windows.sh` | `./run-wine.sh` or `./run-windows-vm.sh` |

**A PC with 16 GB of RAM is enough.** A full engine build uses up to 24 GB of memory, and the rest goes to the swap file. Our memory guard pauses the build when RAM runs low, so that the PC stays usable.

- **Free before you start:** about 26 GB of RAM and swap together, and at least 20 GB of disk space
- **Time:** about 17 minutes for the whole engine on an 8-core laptop, and under a minute for the window alone

More in [BUILD.md](BUILD.md).

For every feature, the shortcuts and the measurements, see the [full README](docs/README-full.md).

## Known limits

- YouTube videos can stop after about 30 seconds, because Artery doesn't pass YouTube's bot check.
- Copy-protected video, such as Netflix, doesn't play.
- Our AWS-LC integration has not been independently audited.
- Large, script-heavy sites load more slowly than in Chrome.

## Next steps

- Move networking into a process of its own.
- Sandbox each page's process, to limit what a compromised page can reach.

## Thanks and license

Many thanks to the Blood Browser developers. We plan to merge their changes every week, but can't guarantee it.

Artery is under the [MIT License](LICENSE), like Blood Browser. Parts from others keep their own licenses: FFmpeg (LGPL), EasyList (CC BY-SA 3.0), Mozilla Readability (Apache 2.0), AWS-LC and [the engine's other parts](engine/THIRD-PARTY.md).
