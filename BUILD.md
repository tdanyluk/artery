# Building Artery (powered by Blood Browser) safely and fast

| What | Command | Usual time | Memory at its highest (RAM and swap) |
|---|---|---|---|
| The window | `build.cmd` | under 1 minute | small |
| The engine after a small change | `build-engine.cmd` | **3 min 39 s** | 17.4 GB |
| The engine after a big change | `build-engine.cmd` | 15 min 51 s | 23.6 GB |
| The engine from nothing | `build-engine.cmd full` | **16 min 48 s** alone, 25 min 24 s with other work beside it | 23.5 GB |

Measured on 2026-12-30 on this PC (16 GB RAM, 8 cores), with other programs open. **Plug the laptop in:** a big change to the script engine took 49 minutes on battery, with tests running beside it (24.2 GB, 119 pauses of 168 s in all).

## From a fresh download

On Windows `build.bat` does everything, and `run.bat` starts the result. It needs Git and Visual Studio 2022's C++ tools ("Desktop development with C++", free of charge).

1. `get-tools.ps1` fetches the compilers, AWS-LC and FFmpeg into `.tools` and `.work`: about 510 MB, each file checked against its SHA-256. Only once.
2. The engine is built when there is none yet, or when its sources changed since the last good build.
3. `build.cmd` builds the window into `dist`, with everybody's licences in `dist\licenses`.

On a normal Linux PC, such as Ubuntu, `./build.sh` and `./run.sh` do the same, without Windows or WSL. When the engine's sources are those of the release named in `linux/engine-release.txt`, it takes that release's engine out of its AppImage (needs `unsquashfs`), in seconds instead of up to an hour; `ARTERY_BUILD_ENGINE=1` builds it anyway. Measured on 2027-01-02 on a 16-core PC: tools 2 min 17 s once, engine from the release 16 s, window 29 s from nothing and 6 s after a change, window tests 7 s. The program is then `dist/linux/Artery`. What the system itself has to bring is named with the command that installs it. Before the engine it checks that about 16 GB of RAM and swap are free (it took 13), and it keeps the compiler from taking the last 1 GB of RAM. `compiler/helper_linux.c` raises the compiler's type limit, as `helper.c` does on Windows.

FFmpeg's makers delete builds of a single day after a while. Without it the window still works, but plays no video and sound.

## The rule

1. **Always run `build-engine.cmd`.** It has all the fast settings in it and shows the progress.
2. **Collect engine changes** and build them together. Every engine build costs at least the 3.5 minutes that any build takes.
3. **Check first:** `..\.tools\env.cmd 21f blood check pkg/app` in `engine` finds every mistake in 6 minutes, without touching the saved results. One part alone (`pkg/netio`) takes 25 seconds, and `blood test pkg/awstls` tries it.
   Tests of one engine package: `powershell -File test\engine-test.ps1 engine/js` (2.5 minutes for all), or with a word of the test's name as well. Tests of `engine/web` take 10 minutes and **20 GB**, as much as a build, so always start them this way: it brings the memory guard along. Never one beside a build.
4. **Try the risky parts first in a tiny program** with the same compiler (`.tools\env.cmd 21f blood build …`). That takes seconds; a mistake found by an engine build costs 4 to 6 minutes.
   Engine tests always through `test-engine.cmd pkg/paint -k picture`: they compile as much as a build, and it gives them the same limits. The PC had a blue screen on 2027-01-01 while one ran without. Never two such jobs at once, nor window builds or window tests beside them.
5. **Changes to the window (`app/`) need no engine build.** Neither do things the window can ask the engine for (`Runtime.evaluate`, `Network.getCookies`, …).
6. The build is only over when `engine\out\blood-browser.exe` has a new date; the code check ends long before. Then test: see "After a build".

## When to start from nothing

Almost never. The compiler keeps its results in `.work\db2` and redoes only what a change touches. Use `build-engine.cmd full` only when

- the compiler itself was changed,
- the build has used a single core for over five minutes: in the log, `work` then grows no faster than the clock and `build peak` stands still. Seen on 2026-12-31 after an earlier build was stopped halfway and `css` and `engine/js` had changed: 23 minutes and no end in sight, or
- `.work\db2` is damaged, or
- a separate `blood check` was run with the same folder (see "What to avoid").

**The script sees by itself** when something at the very bottom changed that nearly everything is built on (`awstls`, `netio`, `net`, `tls12`, `base`, `css`, `raster`, `paint`, `engine/js`), and starts from nothing: with the saved results one core was still checking after 35 minutes on 2026-12-31. It compares what is in the files with the last good build, so a new date alone doesn't count, and neither do tests.

Before a build from nothing it checks the code in another folder, about 6 minutes more. A mistake then ends it before the long part (`.work\check.log`). Files that Windows' or Linux' last good build was made of aren't checked again.

Only a good build replaces the saved results. They lie twice: `.work\db2`, where the compiler works, and `.work\db2-good`, a copy from the last good build with a sum of each source file (`built-from.txt`). After a build that failed or was cut off, the copy is put back. Linux has the same with `db-linux`. All this is in `build-results.ps1`; `powershell -File test\build_results.ps1` tries it in half a minute without an engine build.

## Before a build

- **Free memory:** RAM and free swap together should be about 20 GB for a small change and 26 GB for a big one. Windows enlarges its swap file by itself, which needs disk space.
- **Free disk space:** 20 GB or more. The saved results take 2.7 GB, twice, and the same again for Linux.
- Closing large programs helps more than anything else: the less RAM is free, the more often the build is paused.
- Only one engine build at a time.

## What keeps the PC safe

`build-engine.ps1` watches the build all the time.

- It looks at the free RAM 25 times a second, because a build can take a gigabyte in less than a second.
- When the guard itself ends, for whatever reason, it first wakes the compilers it had paused. On 2026-12-31 one stayed frozen for 10 minutes without that.
- It aims to leave 2 GB of RAM free, whatever the PC's size, and lets the build use swap for the rest.
- It **pauses** the build when less than 1.7 GB of RAM is free and goes on at 2.6 GB (more room since the blue screen of 2027-01-01). Once the build is down to about 1 GB of RAM, pausing gives little back, so then it pauses only below 0.8 GB and goes on at 1.05 GB. With 1.2 GB one build stood still on 2027-01-01 while other programs kept the RAM.
- It also pauses for too little swap, too little disk space, or a graphics driver in trouble.
- **It never ends a build.** When a pause lasts for more than 2 minutes, it asks, and says what uses the memory. Press G in the progress window to go on now, or make the file `.work\build-continue`.

`progress.cmd` shows the step, the usual time of each step, memory, and pauses. It compares with the earlier build that is most like this one (`.work\build-logs`).

## Why it is fast now

| Step | Before | Now |
|---|---|---|
| Saved results in a folder of their own (`-Db`) | the code check ran for over 33 minutes on one core and wasn't finished | 12 min 18 s from nothing, 5 min 47 s after a big change, 12 s after a small one |
| A memory allocator with 64 separate heaps (`PERF_HEAP=nt`, `compiler\helper.c`) | 1 to 1.8 cores busy | about 4 cores busy during the check |
| Type limit raised from 4,096 to 65,535 (`compiler\helper.c`) | the compiler refused correct code | builds |
| As many workers as the compiler wants | with 2 workers slower at the start | 16 workers |

The second row compares different builds, so it isn't proof of how much the allocator alone gives. On a small program it was only 4% faster.

## What to avoid

- **`blood check` with the same results folder.** The next build then does the largest part of the check on one core.
- **`--dev`:** builds in 14 minutes with 16.6 GB, but pages draw 10 times slower (2 instead of 21 pictures a second).
- **`--release`:** not needed. We use the plain optimised build.
- **Raising `REPLAY_RING_LIMIT`** (blood issue 3164): the largest group of functions that call each other has 1,463 members, and the limit is 4,096.
- **Changing `blood.exe` itself:** it then refuses its own standard library. `compiler\helper.c` changes it only in memory.
- **GitHub:** 31 minutes for a full build, and nothing is kept between builds. Good as a check on a clean PC.

## After a build

The new engine is `engine\out\blood-browser.exe`. Test it before it replaces `dist\engine\blood-browser.exe`. `bash test/engine.sh` runs all but the last of these side by side, in half a minute:

| Test | What it checks |
|---|---|
| `node test\serve.mjs engine\out\blood-browser.exe` | every command the window uses |
| `node test\rest.mjs engine\out\blood-browser.exe` | a tab that isn't shown rests, and wakes up again |
| `node test\leave.mjs engine\out\blood-browser.exe` | the next page arrives whole, whatever the one before does |
| `node test\names.mjs engine\out\blood-browser.exe` | a name that takes seconds to look up holds up nobody else |
| `node test\hang.mjs engine\out\blood-browser.exe` | scripts can't make the engine hang |
| `node test\tls.mjs engine\out\blood-browser.exe` | encryption, with AWS-LC and with the built-in code |
| `node test\wheel.mjs engine\out\blood-browser.exe` | scrolling: what stays within its box and what goes on to the page |
| `node test\idle.mjs engine\out\blood-browser.exe` | work that a page puts off is done although its timers never pause |
| `node test\typed.mjs engine\out\blood-browser.exe` | styles see what is typed; lost pictures are asked for again |
| `test\e2e.ps1`, `tabs.ps1`, `marks.ps1`, `menus.ps1`, `switches.ps1`, `identity.ps1`, `scroll.ps1`, `quick.ps1`, `media.ps1`, `media_process.ps1`, `pieces.ps1`, `quiet.ps1`, `caution.ps1`, `agents_off.ps1`, `signed_in.ps1`, `private.ps1`, `tear.ps1` (films hard pages while they scroll, and finds torn pictures), `telex.ps1` | the real window, on a desktop nobody sees with `test\apart.ps1 test\tabs.ps1`, so that they don't disturb; set `ARTERY_ENGINE` to the new engine first |
| `test\one_profile.ps1` | one window per profile: a second start becomes a tab, logins survive closing and restarting, a killed window leaves the lock free |
| `test\edges.ps1` | no black lines around videos while the page scrolls |
| `test\video.ps1` | videos below the page: bars over them, posters, forged marks, frames of other sites, blending |

Keep the old engine as a copy until the new one has been used for a while.

## Linux

The Ubuntu is a WSL system of its own named `artery-linux`; an older one named `Ubuntu` is not for this. Windows compiles, Ubuntu only joins the parts. So the results of the Windows builds stay useful, and Ubuntu needs little memory. The code is the same for both. What differs is in files of its own: `app\*_linux.c` beside `app\*_win.c`, and the folder `linux`.

| Step | Where | Time |
|---|---|---|
| 1. `linux/setup.sh` as root, then `linux/headers.sh` and `linux/keyring.sh` | Ubuntu 26.04 in WSL, once | minutes |
| 2. `linux\window.cmd` or `powershell .\build-engine.ps1 -Linux` | Windows | 40 s, or about 16 minutes |
| 3. `python linux\objects.py window` or `engine` | Windows | 30 s |
| 4. `bash linux/link.sh window` or `engine` | Ubuntu | seconds |
| 5. `bash linux/runtime.sh` once, then `bash linux/appimage.sh`: `dist/Artery-x86_64.AppImage` | Ubuntu | seconds |

The programs are then in `~/artery` in Ubuntu. The window tests run against them when `ARTERY_LINUX` is set to 1: `linux\win.ps1` swaps only the functions that press keys and take pictures.

## Windows from Linux

`./build-windows.sh` makes on a Linux PC what `build.cmd` and `build-engine.cmd` make on Windows, into `dist/windows`: `Artery.exe`, `engine/blood-browser.exe`, FFmpeg's DLLs, the reader and everybody's licences. `./build-windows.sh window` or `engine` makes one part only. Blood writes LLVM's language for `x86_64-pc-windows-msvc` (`--emit ir`), `linux/objects.py` compiles it with Clang on all cores and keeps what didn't change, and LLD joins it (`linux/win/link.sh`). The saved results are in `.work/win/db-window` and `db-engine`.

| Step | Time |
|---|---|
| The window | 36 s from nothing |
| The engine | 12 minutes from nothing on 2027-01-02 (about 24 GB with swap), under the same memory guard as on Linux |

The headers and libraries of Windows come from one of two places (`linux/win/sdk.sh`):

- **Microsoft's SDK and C runtime**, the same as Visual Studio's. Once: `cargo install xwin --locked`, then `linux/win/xwin.sh`. xwin shows Microsoft's licence and asks whether you accept it, so only you can run this step. Then the program is what `build.cmd` makes; it needs `vcruntime140.dll`, as that one does.
- **MinGW's** from llvm-mingw, the same download `get-tools.ps1` takes (`linux/win/tools.sh`). No licence to accept, so this is what it takes without the step above, or with `ARTERY_MINGW=1`. The same program over MinGW's start-up code and the UCRT; `linux/win/shims.c` gives it what only Microsoft's static runtime has (the stack guard, a few C++ pieces for AWS-LC), and AWS-LC's C++ exception handlers come from `vcruntime140.dll` and `vcruntime140_1.dll`. Good for trying things, but use Microsoft's for a release.

`test/wine.sh` starts `dist/windows/Artery.exe` in Wine on a screen nobody sees (Xvfb), in a Wine folder of its own (`.work/win/wine`), opens a page of its own, takes a picture (`test/shots/wine.png`) and ends everything it started, the engine too (`wineserver -k`). Wine draws with Mesa only, so the NVIDIA card stays asleep. Wine's own D3D12 (vkd3d in Debian 13's Wine 10) can't read the window's DXIL shaders, so the window then says `could not open a window`. With vkd3d-proton's DLLs it can: `ARTERY_VKD3D=path/to/vkd3d-proton-2.x bash test/wine.sh`.

To use it by hand: `./run-wine.sh [address]` starts it in Wine on your screen, with the same Wine folder and the same `ARTERY_VKD3D` (`linux/win/wine-env.sh`). `./run-windows-vm.sh` puts `dist/windows` into the Windows 11 test VM as `S:\artery` and starts the VM from its clean state, so that you try it on real Windows; `--headless` gives VNC on 127.0.0.1 instead of a window. The VM is a small Windows 11 Enterprise LTSC (evaluation), made without hand work by `new-vm.sh` in its folder (`~/vm/win11`, or `ARTERY_VM`), once and again when its 90 days are over.
