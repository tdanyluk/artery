# Artery: design review for a correct, responsive and secure browser

Written on 2027-01-01 from reading the code of the working tree on `linux-window` and a few short runs of `dist\Artery.exe` (03:15 build). Nothing but this file and `.work/design-work/` was written.

Marks: **[V]** I read the code or ran it myself. **[H]** a helper read the code for me; I did not re-read every line. **[A]** assumed, to be checked before building on it.
Engine paths are under `engine/pkg/`. "Changed lines" means lines in files the original engine has; today `git diff --diff-filter=M --shortstat ce9af66 -- engine` gives 1,094 added and 564 removed, of the 5,000 allowed.

## 1. The three goals, as rules that can be checked

**Correct**
- C1. A tab only ever shows pictures of its own page, and a message from the engine only ever changes the tab it is about.
- C2. Each piece of kept data (cookies, page storage, settings, open tabs, cache) has exactly one process that writes it. Two windows can't overwrite each other.
- C3. A file is either the old version or the new one, never half of one, also after a crash or power cut.
- C4. What the user did is on disk within 2 s, and at the latest when the window closes (a login made 3 s before closing survives).
- C5. A private window writes nothing about pages to disk.
- C6. What is on screen is one consistent picture: no rows of two different states of a page next to each other, nothing one pixel off (video, bars that stay in place).
- C7. When a page process, the engine or the window dies, the rest goes on, nothing kept is lost, and no memory or process stays behind.

**Responsive**
- R1. Wheel, scrollbar and keys move the picture on the next screen refresh, whatever the page does (loading, a script of 5 s). What isn't drawn yet shows the small picture or the page's colour; it never waits.
- R2. A part of the page that is already laid out becomes sharp within 100 ms of coming into view, also while a script runs.
- R3. The window's own loop never waits for the disk, for the engine, or for a large message: no step of it takes more than 8 ms.
- R4. Switching tabs shows the tab's last picture at once. A busy tab can't slow another tab.
- R5. Sliding the page costs no copying of whole pictures (today 7.4 MB per step at 1800x1032).

**Secure**
- S1. A page process that is taken over reaches only its own site's cookies and storage, no files, no connections of its own choosing, and can't steer the front process or the window beyond its own tab.
- S2. What a page, a video file or a download sends is hostile input: checked for size and sense before it is used, and parsed in a process with few rights where that is possible.
- S3. Secrets on disk are encrypted for this user. The engine's control port answers only the window that started it.
- S4. Only the user's own action opens files, this PC and the home network to a page.
- S5. Close to upstream: an engine change goes into our own files with a small hook, unless one of the three goals needs more.

## 2. What was proven

1. **"Pages writing over each other" = two windows overwriting each other's data. Reproduced [V]** with `.work/design-work/twowin.ps1`: window A open, window B signs in to one site (cookie `user`), A then signs in to another (cookie `second`), both closed; a new window knows only `second`. B's login is gone.
   Cause [V]: every window is a program of its own with an engine of its own (`app/main.blood:275` `launch`, `app/private.blood` for the other kind). Each reads `cookies.dat` once at its start (`app/signed_in.blood` `start_jar`), asks its own engine for the whole cookie list every 10 s (`ask_jar`) and writes the whole file when the list differs from what it wrote last (`tend_jar`). The same for page storage every 15 s (`app/stores.blood` `tend_stores`), for `tabs.json` every 2 s (`app/last_tabs.blood` `tend_last_tabs`). Last writer wins. Inside the engine each client gets a browser context of its own on purpose (`app/cdp_cli.blood:70` `private_clients = serve`, `app/cdp_front.blood:411` `move_in`), so pointing two windows at one engine would not share cookies either.
2. **Writes are in place [V]**: `std.sys.Fs.write(path, …)` in `main.blood:65`, `signed_in.blood` `tend_jar`, `stores.blood` `tend_stores`, `last_tabs.blood` `tend_last_tabs`. A crash in the middle leaves a cookie file that no longer decrypts, which reads as "no cookies" and is then written back as such.
3. **Nothing is saved when the window closes [V]**: `main.blood:258` `wind_down` writes the tabs only. Cookies of the last 10 s and page storage of the last 15 s are lost on every close.
4. **The HTTP cache is memory only, per page process [V]**: `net/protocol.blood:379` `cache_dir` is set nowhere in `app/`; each page process runs its own network thread with its own `Cache` (`app/cdp_cycle.blood:350` `network_thread`, `netio/io.blood:272`), 64 MB each. A new tab downloads everything again.
5. **The engine's own profile (lock and `blood-storage.json`) is off for us [V]**: `app/control_profile.blood:15` skips it when a token is set. So nothing in the engine guards the profile today.
6. **Tabs inside one window do not mix [V]**: the window routes by the engine's random `sessionId` (`app/engine.blood:17-25`); pictures lie in blocks with random 128-bit names made by the page's own process (`app/shared_win.c` `blood_shared_make`); a hidden tab's frames are given back unread (`engine.blood` `frame_came`); strips cut on the helper thread are dropped unless `turn` matches, and `turn` comes from one counter for the whole window (`app/scroll.blood` `new_page`, `app/strips.blood:38`). `.work/twotabs.ps1` showed the same. One weak spot: the C table of blocks holds 8 for a whole process (`shared_win.c` `BLOCKS`), while every window living in that process has a shelf that also allows 8 (`app/shared.blood` `MOST_BLOCKS`), so an opener and the window it opened can leave each other without picture memory.
7. **The new-tab test failure was the test** (the PC's pointer crossing the window), found by the coordinator; dropped as evidence.
8. **While a script runs, the engine answers nothing but "leave this page" [H]**: commands are only queued (`engine/web/give_way.blood:43` `hear`, `:119-147`); a task may run 5 s (`host.blood:82`). Scripts, layout, painting, frames and strips share one thread (`app/cdp_page.blood:2`). So during a script the window has only the strips it already holds.

## 3. The structure today, in one picture

```
Artery.exe (one per window!)            engine front process (one per window)
  UI thread: input, socket, JSON,   ws    owns per client: cookies, localStorage, IndexedDB images
  files, compose, upload, video  <----->  routes commands/events by session
  + strip-cutting thread                     |  socket pair per page
  + FFmpeg threads per player             page process (one per tab; a window.open child shares it)
                                            page thread: scripts, layout, paint, frames, strips, commands
  shared memory (read only)  <------------  network thread: own connections, own cache, ALL cookies
```

What is sound and stays: a process per tab; the window as the compositor that slides tiles ("strips") and keeps bars in place, which is Chrome's split between compositor and page; whole pictures through shared memory with checked sizes; commands as DevTools messages; cookies encrypted by the window; AWS-LC; FFmpeg behind a narrow C layer; one code for both systems with small `*_win.c` / `*_linux.c` files.

What is wrong in the structure, worst first:
- A. **No single owner of the profile** (C2, C3, C4): section 4.1, 4.2.
- B. **Tiles can only be made by the thread that runs scripts** (R1, R2): section 4.5.
- C. **The window puts the picture together on the processor and uploads all of it for every step** (R3, R5): section 4.4.
- D. **The window's one thread also does files, big messages and colour conversion** (R3): section 4.6.
- E. **Every page process has the network, the files and every site's cookies** (S1): section 4.8.
- F. **No disk cache, downloads held in memory with a 64 MB limit** (correct for a daily user): 4.3, 4.9.
- G. **Video is laid over the page from two separately rounded descriptions** (C6): section 4.7.

## 4. Review by area

### 4.1 Processes, windows, tabs

**Today.** See 2.1 and the picture. A tab from a plain `target=_blank` link gets a process of its own; one from `window.open` or `rel=opener` lives in its opener's process and thread, also across sites (`engine/web/win_popup.blood:248-280`, `app/cdp_page.blood:588` `new_windows`) [H]. A navigation to another site stays in the same process [H]. On Windows a page process is never used again for another tab, because `at_baseline` needs a list of open descriptors that is empty there (`cdp_cycle.blood:318`) [H]; two spare processes are kept ready (`cdp_pool.blood`).
**Chrome.** One browser process per profile (ProcessSingleton): a second start hands its address to the first and ends. Windows and tabs are only views. Private mode shares the process but has its own memory-only profile.
**Design.**
1. **One Artery program per profile.** At start the window takes a lock on `artery.lock` beside `settings.json` (an open, locked file, as the engine does in `control_profile.blood:20`; no marker to clean up after a crash). The lock file holds a loopback port and a random token. If the lock is taken, the new program connects to that port, sends token, its address (or nothing), and ends; the running window opens the address in a new tab and comes to the front. If nobody answers within 2 s it says "Artery is already running but doesn't answer" and ends. It never becomes a second writer.
2. **Several windows of one program: not now.** Tabs cover it; a second OS window in one process needs the `ui` package to run two windows on one thread, which is unchecked. Ctrl+N is not offered.
3. **A private window stays a program of its own** with its own engine and no files. It shares only `settings.json` (favourites), which it changes by read-change-replace (`main.blood:59` already re-reads before writing).
4. **Popups in the opener's process stay** (upstream; `window.opener` needs it). Fix only the picture memory: 64 blocks per process in the C table, 8 per window as now.
5. **Routing stays** as it is. Add one guard: a strip's answer carries the session it was asked for, and `take_strips` drops it unless it is the front tab's (today only `turn` says so).
**Where.** Window: new `app/single.blood` (lock, listen, hand over; about 120 lines, Blood's own `std.os.lock_file` and loopback sockets, no C) [A: both are in the window's std as in the engine's], hooks in `main.blood` `run`. Engine: `shared_win.c`, `shared_linux.c` (ours).
**Size.** 0 changed lines, about 150 new in the window.
**Quick check.** Start twice: one window, two tabs. **Final test.** `twowin.ps1` turned into `test/one_profile.ps1`: both logins there; kill the window, start again: the lock is free.

### 4.2 The profile on disk

**Today.** Files beside the program (or beside `ARTERY_SETTINGS`): `settings.json` plain; `cookies.dat` and `cookies.dat.pages` encrypted (DPAPI on Windows, AES-GCM with a keyring key on Linux, `app/jar_lock.blood`); `tabs.json` plain. The window is the keeper: it polls the engine (whole lists, parsed on the UI thread) and rewrites whole files. Only cookies with an end date are kept (`signed_in.blood` `lasting`), like Chrome. localStorage is merged per key in the front process and told to all tabs [H]. IndexedDB lives in the front process as whole images, at most 4 MiB each and 8 MiB in all, and is not kept [H]. sessionStorage, the Cache API and service workers live in the page process and die with it [H].
**Sound?** The split (engine holds the live data, window keeps it encrypted) is sound and needs no engine change. Wrong: several writers (4.1), in-place writes, nothing at close, polling whole lists.
**Chrome.** The network process owns cookies in a database, written in batches after at most 30 s and at exit; storage has its own service; all writes are journalled.
**Design.**
1. One function `keep_file(path, bytes)` for all five files: write `path.new`, flush, rename over the old one (`std.sys.Fs.write_atomic`, which the engine's cache already uses). A leftover `.new` is deleted at start.
2. **At close**: ask once more for cookies and storage, wait up to 1 s for the answers, write, then end the engine.
3. **Ask cheaply and often**: a new command of ours, `Blood.getProfile {since}`, answers `{mark}` alone when nothing changed, otherwise cookies (those with an end date), localStorage and IndexedDB images with the new mark. The window asks every 2 s. It replaces `Storage.getCookies` every 10 s and `Blood.getStorage` every 15 s. The front process already knows when something changed (`cdp_front.blood` `unsaved`, `storage_mark`).
4. IndexedDB images go into a third encrypted file and are given back at start with `Blood.setProfile`. The engine's limit of 8 MiB stays (upstream); a web app that needs more starts empty, which is a known gap.
5. Writing happens on the window's file thread (4.6), so the UI never waits for the disk.
6. Private windows: as today, none of this runs.
7. "Clear cookies" becomes "Clear browsing data": cookies, storage, IndexedDB file, cache folder.
**Where.** Window: new `app/keep.blood` (about 60 lines), `signed_in.blood`, `stores.blood`, `last_tabs.blood`, `main.blood`. Engine: new `app/blood_profile.blood` (about 80 lines) with a 2-line hook where `Blood.getStorage` is matched in `cdp_storage.blood`.
**Size.** About 4 changed lines, 80 new in the engine; 150 in the window.
**Quick check.** Sign in at `/in`, close after 3 s, start: still signed in. **Final test.** `test/signed_in.ps1` plus: kill the window in a loop while it writes (100 times), the cookie file always decrypts; IndexedDB page keeps its data over a restart.

### 4.3 HTTP cache: real files

**Today.** See 2.4. The engine has a disk cache that nobody turns on (`netio/cache.blood`): one file per address (`blake3(url).response`, a JSON line of metadata, then the body), written with `write_atomic`, read whole, validated with ETag / Last-Modified (`cache_try`), the partition (top site, frame site, with or without cookies) stored in the file and compared on reading (`:192`, `:410`). It keeps only answers to requests without cookies or authorization and without `private` / `Set-Cookie` (`disk_ok`, `:571`). It has no size limit on disk and no eviction [V].
**Chrome.** One cache in the network process, keyed by top site, frame site and address, with an index, LRU eviction and a size limit; memory only in incognito.
**Design (step 1, now).** Turn the engine's own cache on and add only what it lacks.
- Folder: `%LOCALAPPDATA%\Artery\Cache` on Windows, `$XDG_CACHE_HOME/artery` on Linux; beside the settings file as `<name>.cache` when `ARTERY_SETTINGS` is set (tests). The window passes it as `BLOOD_BROWSER_CACHE_DIR`; a private window passes none.
- Engine: one field `cache_dir` in `CdpPageConfig` (`cdp_front.blood:141`), filled from the environment in a file of ours (as `client_files.blood` does), copied to `settings.cache_dir` after `net_config` in `cdp_cycle.blood:261`. File names stay upstream's (by address); two partitions of one address replace each other, which costs a download and never serves the wrong one.
- Several page processes write the same folder: safe, because every file appears whole by rename and is checked on reading (address, partition, sizes).
- Size limit and eviction: the window's file thread sweeps the folder at start and every 10 minutes: above 512 MB it deletes the oldest files (by write time) down to 400 MB, and anything that isn't a `.response` file. Simple, and a deleted file is only a miss.
- Clearing: delete the folder and send `Network.clearBrowserCache`.
**Limits, said plainly.** Requests that carry cookies are not cached on disk (upstream's rule against logins crossing runs), so it helps most for scripts, styles, fonts and pictures from other hosts. A page process can write anything into the folder; that is no new hole today (it can write anywhere) and it ends in step 2.
**Step 2 (with the network process, 4.8).** The network process is the only one that opens the folder and also holds one memory cache for all tabs.
**Size.** About 6 changed lines, 15 new in the engine; 70 in the window.
**Quick check.** Open a page, close the window, open it again: `.response` files exist and the engine's network log shows answers "from cache" (`Network.responseReceived` `fromDiskCache`) [A: the flag's name]. **Final test.** Private window leaves the folder untouched; 600 MB of files shrink to 400; a file cut in half is ignored; second visit of telex.hu and Wikipedia timed against the first.

### 4.4 From the page's picture to the screen

**Today [H, parts V].** The page thread paints the viewport when something changed, at most 30 times a second, and sends only changed areas (`cdp_screencast.blood` `cast_tick`, `cdp_parts.blood`); strips and the small picture are painted on request (`app/shared.blood` `shared_shot`). The window copies each out of shared memory (`app/shared.blood` `Shot.read`, first filling the buffer with zeros), patches its own copy (`app/patch.blood`, clones 7.4 MB), and for every step of a slide copies all pieces into one canvas (`app/compose.blood:101`) and uploads it as a new texture (`main.blood:40` `replace_image`; the `ui` package makes a new texture per call and on Windows a second copy). The `ui` package draws with Direct3D 12 on Windows and wgpu/Vulkan on Linux, presents with vsync (`Present(1)`, Fifo), can hold 1,024 pictures and draws each as a node that "moves, clips and fades like any other"; it can't update part of a picture or show a part of one.
**Sound?** The transport is sound. The screen is not torn by the GPU: what was filmed as tearing were rows of two states of the page, now cut by the row codes (`app/rows.blood`). Wrong: composing on the processor (R5) and on the UI thread (R3).
**Chrome.** Tiles are textures; the compositor only moves them.
**Design: layers.** Every piece is uploaded once, when it arrives, and is then a node of its own inside one clipping box the size of the page area. A slide changes offsets only.
- Order, bottom to top: page colour; the small picture, stretched; videos (4.7); strips; the newest frame; the parts that stay in place, cut out of the newest frame as small pictures of their own; the window's scrollbar.
- One rule for places: `px(y) = round(y * scale)`; a layer lies at `px(its y) - px(shown)`; pictures are never scaled except the small one and videos. Every place in the window that turns points into pixels uses this one function (today `compose.blood:147`, `media.blood:291`, `veil.blood:25` and `compose.blood:82` each do it their own way; that was the black line over videos).
- A frame that changes a small area still uploads the whole frame (7.4 MB, a few ms, at most 30 times a second and not while sliding), through `upload_external`, which skips the second copy. Asking upstream `ui` for "update a rectangle" is the later improvement; nothing waits for it.
- At most one upload per turn of the loop; more wait a turn. `Shot.read` loses its zero fill.
- One path: when layers work, `compose` and the canvas go. Until the engine build with the video hole (4.7), a page that shows a playing video keeps today's path; after it, there is one path only.
**First, a spike of an hour [A]:** 20 pictures of 1800x1032 as nodes with negative offsets in a `clip_children` box, moved every frame: right places, 60 pictures a second, memory. If the `ui` package can't, layers fall back to composing only the rows that changed, and we ask upstream.
**Where.** Window only: new `app/layers.blood` (about 250 lines), `main.blood` `show_page` and `draw`, `scroll.blood` `keep`; `compose.blood` shrinks.
**Size.** 0 engine lines; about 350 in the window, 150 removed.
**Quick check.** `/hard`, telex.hu: scroll; no compose in a profile of the loop. **Final test.** The films (`.work/tear.ps1`): 0 torn, pictures per second while sliding equal to the screen's rate; `test/scroll.ps1`, `scrollbar.ps1`, `edges.ps1`.

### 4.5 Scrolling while the page is busy: the drawing thread

**Today.** The window never waits (R1 holds once 4.4 is in). But new sharp strips need the page thread: during a script there are none (2.8), and each one holds up the page's own work. Strips come about 6 screens around the view (`app/ahead.blood` `TILE_BYTES`), so a fast scroll during a busy load runs into the small picture. The wheel is also sent to the engine, where the page's wheel handlers run before it scrolls (`engine/web/input_mouse.blood:240`) [H]; that only delays what the page itself does on scroll, as in Chrome.
**Chrome.** The page thread records a list of drawing commands; raster threads draw tiles from it; scripts can't stop them. What a script is changing still waits.
**The user decided** (talk, 01:52): the drawing thread is in the plan, because "it will not be good enough if scripts hold it up".
**Judging `.work/plan-drawing-thread.md`: kept, with five changes.** Kept: record at the level of `raster.Canvas` calls and play them back into a real canvas on a second thread; move the recording ("tape") through a channel, no shared state; pictures by number with their encoded bytes sent once; glyph masks in a table by content; the drawing thread owns the shared blocks; it ends with the page as the JIT thread does (`cdp_cycle.blood:292`); the reply carries tape number, row codes and page length.
1. **The hooks are not all there [H].** The noting canvas (`raster/notes.blood`) keeps hashes and boxes, not arguments, and does not see `save`, `restore`, `concat`, `set_transform`, `clip_rect` or `edit_pixels` (LCD text, `paint/lcd.blood:41`). The tape needs its own recorder beside `notes` at the same dozen places plus these six: about 40 to 60 changed lines in `raster/canvas.blood`, `stroke.blood`, `filter.blood`, `backdrop.blood`, all of the form `if c.tape.on { … }`.
2. **Pictures are hooked one level up**, in `paint/picture.blood` where the number is known (about 10 changed lines); what reaches the canvas as a ready bitmap (tiles, canvas elements, video stills) goes by value with a content hash.
3. **Smaller area first**: 3 screens before and 6 after the view, not 10 and 20. The drawing thread makes tiles fast, so the tape need not be long; memory and recording time stay small. Grow it only if a measurement says so.
4. **Only strips and the small picture come from the tape.** Frames of the viewport stay on the page thread: they need the newest layout anyway.
5. **The window builds layers first (4.4)**, with no engine build; the tape then only changes who answers a strip request.
**Design in short.** After a frame, when the page changed and the last recording is at least 4 times its own duration ago, the page thread records the area around the view into a new tape (no pixels are drawn; bars that stay in place left out) and sends it. The drawing thread keeps the newest tape. Shared `Page.captureScreenshot` and `Page.releasePicture` are passed to it by the thread that reads commands (`cdp_cycle.blood` `read_commands`), so they are answered while a script runs; it draws the clip from the tape into a block and answers through the writer's queue. Outside the tape's area, or when a picture's bytes are missing or over the limit (64 MB decoded per page), it answers `incomplete` and the window keeps the small picture there. The window drops strips of an older tape where the row codes differ (`app/rows.blood`, built).
**Where.** Engine, new: `raster/tape.blood`, `raster/replay.blood`, `paint/tape_record.blood`, `app/draw_thread.blood` (about 2,000 lines). Changed: the hooks above, `cdp_cycle.blood` (start, route, end; about 20), `app/shared.blood` (ours).
**Size.** 70 to 100 changed lines, about 2,000 new; window about 150.
**Upstream.** The hooks are one-liners in stable drawing primitives; a merge conflict there is mechanical. Everything else is ours.
**Early checks, before the bulk is written.** A `Channel<Tape>` compiles and a forked thread can own a `Canvas`; recording telex.hu's 9 screens takes under 30 ms; a replayed strip equals the directly painted one pixel for pixel on `/hard`, Wikipedia and telex.hu (this is also the lasting test).
**Quick check.** A test page with a 3 s script loop: scroll 5 screens during it, everything sharp. **Final test.** `test/busy.ps1` (new): sharp within 100 ms during the script (R2); films on telex.hu and YouTube with comments from the first moment of loading; memory per tab before and after.

### 4.6 The window's loop and threads

**Today [H, parts V].** One thread does everything in `main.blood:285-303`: waits up to 4 ms for input, then reads the socket for a fixed 4 ms even when nothing comes (`exchange`, `:104`), parses every message as JSON (up to 64 MB, `:98`), reads and writes files, copies pictures, converts every video frame to RGBA at display size with FFmpeg (`app/media_draw.c:57`, about 7 ms by its own comment), then presents. Only strip cutting has a thread.
**Design.** Three small moves, no new structure:
1. **A file thread** with a queue of jobs (`keep_file`, the cache sweep, the download mark, PDF writing). The UI thread only queues. One thread, so writes to one file stay in order.
2. **Video frames are converted by the player's decoder thread**, at the video's own size; the UI thread only uploads the ready picture as a layer and the GPU scales it.
3. **The loop waits for what comes first**, input or socket, instead of 4 ms each in turn: while something moves (slide, video, loading) the socket read returns as soon as it is empty.
Large media messages leave with 4.7 step 3. Strips are cut on the strip thread as now.
**Where.** Window only: new `app/file_thread.blood` (about 100 lines), `media_draw.c`, `media_read.c`, `main.blood`.
**Quick check.** Log the longest turn of the loop during telex.hu loading with a video playing: under 8 ms. **Final test.** The same as a test with a slow disk stand-in (the file thread sleeps 500 ms per job): scrolling unchanged.

### 4.7 Video and sound

**Today [H].** A script of ours in every page stands in for `<video>` and tells the window what to play and where (`app/media_script.blood`); the window plays with FFmpeg and draws the frame into the canvas. The engine paints the video's box black, paints that area a second time white to find what lies over it, and sends that as a second picture (`app/cdp_video.blood:19`, `paint/video.blood`). The place comes from the page's script, the black box from the engine, each rounded by itself (C6). MediaSource data travels as base64 in JSON. FFmpeg decoded untrusted data inside the window (S2); since 2027-01-01 it runs in a process of its own with few rights (`app/media_box.h`, `media_link.c`, `media_desk.c`).
**Chrome.** The video is a layer of its own under the page's layers; decoding is in a process with few rights.
**Design.**
1. **The hole.** Where a played video shows, the engine clears the pixels to fully see-through instead of black (`paint/picture.blood:117`, a different fill mode) and paints what lies over it as usual. No second painting, no `open` picture, no mask; strips get the hole too. The event lists each video's box and element number (today one box for all, `video_places.blood`).
2. **The window puts each video as a layer under the strips and frames**, one pixel larger on every side than the listed box. The hole alone decides what is seen, so a video can never be one pixel off, and a page can't make a video cover anything the engine didn't paint as a hole (the forged-place problem of the audit ends by construction). Pictures arrive premultiplied; the `ui` package wants straight alpha, so the window converts the pixels inside the listed boxes only. Until a video has its first picture the engine paints the poster, as now.
3. **Later, in this order:** MediaSource data through a shared block (same mechanism as pictures); FFmpeg in a process of its own with few rights, which hands decoded pictures back through shared memory; the engine offers `<video>` itself so that no script of ours runs among the page's. None of these changes the hole.
**Where.** Engine: `paint/picture.blood` (about 10 changed), `cdp_video.blood` and `paint/video.blood` (ours, shrink), `video_places.blood`. Window: `media.blood`, `veil.blood` goes, `layers.blood`.
**Size.** About 15 changed, 40 new in the engine; 100 in the window, 150 removed.
**Quick check.** `test/player.ps1` page: controls over the video blend; scroll: no line. **Final test.** `test/edges.ps1` (0 lines in 200 pictures at three zoom levels), half see-through controls compared pixel by pixel with the engine's own blend, YouTube by eye.

### 4.8 Network, cookies per site, sandbox

**Today.** Every page process gets the whole cookie list of all sites at its start and after every change (`cdp_target.blood:89`, `cdp_storage.blood:20` `share_cookies`) [V], all sites' localStorage too, and does its own networking and file reading with the user's full rights. On Windows the only limit is that children die with the engine (`app/win_roots.c`); on Linux a few process limits, no system call filter [H]. So S1 fails completely: one broken page process is the whole user account.
**Chrome.** One network process holds cookies, cache and connections; page processes are sandboxed and ask it; it gives a page only what its site may see.
**Design.** In this order, because each needs the one before:
1. **One network process per engine.** The network code already talks to the page through two channels of plain messages (`net.Cmd` in, `net.Event` out, `cdp_cycle.blood:265`); the process boundary goes exactly there: the same loop (`net.run_cycle`) runs in a process of its own, and each page's channel becomes a socket pair handed over by the front process. It owns the cookie jar (the front process stops sending lists; the page asks for `document.cookie` of its own document and gets only that), the disk and memory cache, connections (shared by tabs, so a second tab to the same host is fast), and it writes downloads. Reason: S1, and C2 for the cache. Upstream distance: the largest of this design. `net.Cmd`/`net.Event` need a wire form (new file), `cdp_cycle.blood` and `netio/worker_io.blood` change where the loop is started (about 150 to 300 changed lines), cookie sharing in `cdp_storage.blood` / `web/storage_cookies.blood` changes (about 100). About 1,500 new lines. To be planned in detail when its turn comes, with the first step "the same loop behind a socket, everything else as before".
2. **Sandbox for page processes.** Windows: restricted token, low integrity, job limits (no child processes, no desktop handles); Linux: seccomp filter and empty namespaces after start. Fonts and certificates are read before locking down or asked from the network process. Shared blocks are then given by handle, not by name. About 50 to 150 changed lines, 250 to 650 new (`app/sandbox_win.c`, `sandbox_linux.c`).
3. **A process per site for frames and for `window.open` across sites.** Large; only after 1 and 2; not planned here.
**Until then** Artery's README keeps its warning. What is already in the working tree from the audit (read in the code, not tested by me): the player's messages are tied to the engine's own page and frame (`app/media.blood:90` `asker`), FFmpeg gets only fitting cookies and stays on https (`media_source.c:40-88`), pages from the internet can't reach this PC and the home network by themselves (`netio/home.blood`), the engine picks its port (`engine.blood` `start_engine` `--port 0`), the token is 128 random bits per start.

### 4.9 Downloads

**Today [H].** The page process holds the whole file in memory, sends it as one base64 message, the front process decodes and writes it (`app/cdp_download.blood:74-199`). Bodies end at 64 MiB (`net/protocol.blood:351` `max_body`), so a larger download fails. A daily user hits this in the first week.
**Design.** The front process opens `name.part` in the download folder when the download begins; the page process sends pieces of at most 1 MiB as they arrive; the front process appends, and renames at the end; a failed or cancelled one deletes the part. No limit but the disk. With the network process (4.8) the pieces come from there instead. About 50 to 100 changed lines in `cdp_download.blood` and `netio/exchange.blood`, 150 new.
**Quick check.** A 300 MB file from `test/server.py`: memory of the page process stays flat, the file is whole. **Final test.** `test/files.ps1` plus cancel, two at once, disk full.

### 4.10 Crashes and failures

**Today [H].** A page process that dies is noticed by its socket; the tab shows "This page crashed" with a button (`app/trouble.blood:38`), which opens a new page but never closes the dead target. When the engine ends, the window starts a new one, gives it cookies and storage again and reopens the tabs; after 3 ends in a minute it waits for a click (`trouble.blood:79`). Shared blocks are freed by the system when both sides are gone.
**Design.** Keep. Add: "Open it again" closes the old target first; the new engine also gets IndexedDB back (4.2); when the window itself dies, the lock is free at once (4.1) and the engine ends with it [A: to be checked on both systems with a kill test]. **Final test.** `test/trouble.ps1` plus: kill a page process, the engine, the window, each while a page loads; nothing is left in the process list and in `Local\artery-*`.

### 4.11 Memory

**Today.** Each tab keeps its process, page and 64 MB of cache room; a hidden tab slows timers and trims its heap but frees nothing else (`engine/web/page_rest.blood`) [H]; the window keeps 5 last pictures and 48 MB of strips for the front tab. Ten tabs took 3.0 GB against Chrome's 1.7.
**Design.** (a) Layers: strips are textures, still 48 MB, for the front tab only, as now. (b) **Tabs are put to sleep** like Chrome's discarded tabs: when free memory of the PC is under 1 GB, or the engine's processes together are over 3 GB, the hidden tab unused for longest that plays nothing and has no unsent form is closed in the engine and kept as address, title and scroll position; it loads again when shown (the sleeping tabs of `app/last_tabs.blood` already work this way). Window only, about 80 lines. (c) The tape has a byte limit per page (4.5). (d) The memory cache per tab disappears with the network process.

### 4.12 Windows and Linux

Sound as it is: one code, system parts in small files (`shared`, `files`, `media`, `processes`, `key`; 24 to 177 lines each). Every new piece follows it: `single.blood` uses only std; the sandbox gets one file per system. Linux still needs AWS-LC and an engine build; they ride along with the first engine build below.

## 5. The design decisions of the talk (`.work/design-input/talk.md`), checked

| Claim or decision in the talk | Code says | Verdict |
|---|---|---|
| Scripts and drawing share one thread; it is the root of scrolling trouble | True (`cdp_page.blood:2`, `give_way.blood`) | Keep: 4.5 |
| Drawing thread from a saved paint list; `paint.Cache` may lower the cost | The cached scene only indexes the page's own trees and can't leave its thread; recording canvas calls can | Keep, as changed in 4.5 |
| Redraw only what changed comes before the thread | For the screen it exists (`paint/again.blood`); what is left is the walk over all boxes per picture and whole layouts while loading, deep in upstream's layout | Change: after the thread, and only from measurements; prefer upstream's own progress |
| Put the picture together on the GPU through wgpu | The `ui` package already draws with D3D12 / wgpu and can hold and move pictures; no wgpu code of ours is needed | Change: do it first, in the window, with `ui` nodes (4.4) |
| Video as a see-through hole | Right, and it also ends the rounding bug and forged places | Keep: 4.7 |
| The window does everything in one loop | True | Keep, as three small moves (4.6) |
| No real sandbox; every page gets all cookies; one network process | True | Keep; order network, sandbox (4.8) |
| Nothing is cached on disk; disk cache in the network process | True; but the engine has disk cache code that is only switched off | Change: switch it on now (4.3), move it later |
| Downloads held whole in memory | True, and they end at 64 MiB | Keep, move up (4.9) |
| Files overwritten in place; two windows overwrite each other | True, reproduced | Keep, first batch (4.1, 4.2) |
| "One owner for the data, or one program for all normal windows" | One engine for several windows would still give each its own cookies (`cdp_cli.blood:70`) | Decide: one program per profile |
| IndexedDB not kept | True; whole images up to 8 MiB in the front process | Keep, small (4.2) |
| The network process may cure "network worker could not initialize page" | That message is only in the render service (`app/render.blood:170`), not on a tab's path | Drop the claim; it is a test-tool problem |
| Frames in processes of their own; engine-native video; updates; screen readers | Not checked further | Keep as later items, unchanged |
| Vulkan directly | Not needed | Drop |

## 6. Order of building

Every batch leaves a browser that works at least as well as tag `artery-2027-01-01-before-big-changes`. Early batches get quick checks only; the full tests, films and timings come after batch 3. Parts marked ∥ touch separate files and can be built by helpers in worktrees at the same time.

**Batch 1: one owner, safe files. Window only, no engine build.**
- ∥ a. `app/single.blood`: lock, hand-over, "already running" (4.1).
- ∥ b. `app/keep.blood` and its use in the four writers; save at close with today's commands (4.2 points 1, 2).
- ∥ c. "Open it again" closes the dead page; the session guard for strips (4.1, 4.10).
- Then: `test/one_profile.ps1`, window unit tests, a window build for the user.

**Batch 2: layers. Window only, no engine build.** (rendering and scrolling first)
- The spike (4.4), then `app/layers.blood`; ∥ the file thread and the loop's waiting (4.6 points 1, 3); ∥ tabs put to sleep (4.11b).
- Quick check with films on `/hard`, telex.hu, YouTube; a window build for the user.

**Batch 3: engine build A.** Collected so that one build carries them; all behind flags or new commands, so each can be left out if it isn't ready:
- ∥ a. The tape, the drawing thread and its routing (4.5): the long one; start it when batch 1 starts. Off unless the window asks with `"fromList": true`.
- ∥ b. The video hole (4.7 points 1, 2) and 64 blocks per process.
- ∥ c. `BLOOD_BROWSER_CACHE_DIR` (4.3) and the window's sweep.
- ∥ d. `Blood.getProfile` / `setProfile` with IndexedDB (4.2 points 3, 4).
- ∥ e. Downloads in pieces (4.9).
- ∥ f. What waits for a build already: the audit's engine parts, AWS-LC for Linux, the chatgpt.com import if its cause is found.
- Before the build: `check.sh` on every package touched, and the early checks of 4.5. After it: engine tests, then the window parts of a to e, then **all tests, films and timings**, then installer, `main`, GitHub.
- If a. is not ready, build A goes without it and a. comes with build B.

**Batch 4: window only.** Video conversion off the UI thread (4.6 point 2); MediaSource data through a shared block needs a few engine lines and waits for build B; FFmpeg in its own process.

**Batch 5: engine build B.** The network process (4.8 step 1) with cookies per site, the cache moved into it, downloads from it. Planned in detail then.

**Batch 6: engine build C.** The sandbox (4.8 step 2), handles instead of names for shared blocks.

**Later, unordered:** a process per site for frames; the engine's own `<video>`; less layout and painting per change (from measurements, with upstream); updates with signatures (a plan for the user first); screen readers and typing Chinese and Japanese; several windows of one program.

**Engine lines, in all:** batch 3 about 110 to 150 changed and 2,300 new; batch 5 about 250 to 400 changed and 1,500 new; batch 6 about 50 to 150 changed and 250 to 650 new. With today's 1,658 that stays near 2,400 of the 5,000.

## 7. Decisions made here, and why

1. **One Artery program per profile, a second start hands over.** The only way that gives one writer without a database or a lock dance, and what Chrome does. Cost: no second normal window for now.
2. **The window stays the keeper of cookies and storage.** It already encrypts them on both systems; the engine's own profile file is plain text and switched off with a token. No engine change needed.
3. **The engine's own disk cache is switched on now, not rewritten.** Six changed lines against a cache of our own; its weak points (no limit, every page process writes) are covered by the window's sweep now and by the network process later.
4. **Layers in the window before the drawing thread.** No engine build, felt at once, and the thread's strips need them anyway.
5. **The drawing thread is built, at canvas level, with a small area.** The user's rule needs it; the canvas is the narrowest place in upstream to hook into.
6. **The video hole with a video layer one pixel larger.** Makes "one pixel off" impossible instead of fixing the arithmetic again.
7. **Network process before sandbox, both after rendering.** The user's order; a sandbox without it can't block the network.
8. **"Redraw only what changed" is not a batch of its own.** The screen part exists; the rest is upstream's layout, where our changes would be the hardest to merge.
9. **Not done: our own GPU code, Vulkan, a cache format of our own, several windows per program, a database for cookies.** None is needed for the three goals now.

## 8. Open questions that need the user

1. **One program per profile means: starting Artery again opens a tab in the window that is open, not a second window** (private windows stay separate). Is that all right for now? Everything else in batch 1 depends on it.
2. **Cache size: 512 MB** in `%LOCALAPPDATA%\Artery\Cache`. Say so if it should be another size or place.
3. Until batch 6 a broken page can still reach everything the user can. Should the installer and README keep saying "don't sign in to anything important" until then? (Proposed: yes.)
