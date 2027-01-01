# Network process and sandbox: two build plans (batches 5 and 6)

Written on 2027-01-01 from the code of branch `linux-window` at `e4e418c`. Nothing was built or run.
Marks: **[V]** read in the code, with file:line. **[A]** assumed, to be tried before it is built on. **[H]** only heard (from `design.md`).
Engine paths are under `engine/pkg/`. "Changed" means lines in files that upstream has; "new" means files of ours.

## 0. Summary

**Order.** Plan 1 (network process) first, then plan 2 (sandbox). The sandbox can't block the network while a page does its own networking.

| | Steps | Engine builds | Changed lines | New lines (with tests) |
|---|---|---|---|---|
| Plan 1, batch 5 | 0 to 8 | 3 (B1, B2, B3) | about 120 | about 2,400 + 900 of tests |
| Plan 2, batch 6 | 0, 2.1 to 2.5 | 1 (B4), plus B3 shared with plan 1 | about 50 | about 700, 450 of probes, 300 of tests, 60 in the window |

Today `git diff --diff-filter=M --shortstat ce9af66 -- engine` gives 1,335 added and 692 removed. Both plans add about 170. That stays far below the 5,000 allowed.

**What the two plans give.** Cookies, cache, connections, names, certificates, fonts and files live in one process. A page process holds two sockets, memory and threads, and the system refuses it everything else. `HttpOnly` cookies never enter a page process.

**What they don't give (open risks, worst first).**
1. **"Only its own site's cookies" is reached only in part.** A page process holds several sites by design: frames of other sites, windows opened by script, and a navigation to another site stays in the process [H]. The network process can only say "this process has loaded a document of site X", never "this process is site X". A process that is taken over can still ask for a document of any site and read the answer, as the page it pretends to be. Closing that needs a new process for every navigation to another site. That is a batch of its own (section 3.9) and not in these plans. `design.md` 4.8 promises more than batches 5 and 6 can hold.
2. **One loop for all tabs.** `Io` is built for one page: one jar, one cache, one settings record, one line for events [V `netio/io.blood:98-139`]. The plan makes it serve many with about 8 changed lines. If that fails, the changes to upstream grow to hundreds of lines. Step 0 of plan 1 tries it in a package test, without an engine build.
3. **Windows: life after the rights are dropped.** The Blood runtime, the C runtime and Windows itself may open something late (time zone, random numbers, a DLL). With a locked token that fails in odd places. Step 0 of plan 2 is a small C program that shows what still works.
4. **A network crash reloads every tab** in the first version (forms are lost). Joining live pages to a new network process is left out (section 3.9).
5. All sites' `localStorage` and IndexedDB images still go to every page process [V `app/cdp_target.blood:90-92`]. Not part of "network". Named in 3.9 as the next gap.

**Decisions made here.** Separate process, as asked, not a thread in the front process. One `Io` per browser context, shared by its tabs. Bodies go through the socket; shared memory for bodies is left out. Windows: restricted token, not AppContainer. Linux: seccomp and landlock, no namespaces. Downloads go on after their tab closes, as in Chrome.

## 1. What the code says today

1. **The cut exists.** A page talks to its I/O thread only through `net.Handle`: `tx: Sink<Cmd>`, `rx: Channel<Event>`, a waker [V `net/protocol.blood:398-414`]. The thread is started in `network_thread` and runs `net.run_cycle` [V `app/cdp_cycle.blood:144-151`, `:365`]. The channels are made at `cdp_cycle.blood:273-276`.
2. **The engine holds no rights by construction.** The packages `engine`, `layout`, `paint`, `raster`, `fonts`, `css`, `dom`, `html`, `webgl`, `jsjit`, `net` have `caps: []` [V their `package.blood`]. Foreign code is declared only in `app/shared.blood`, `app/win_link.blood`, `app/worker.blood`, `awstls/native.blood`, `jsjit/tier.blood` [V grep for `extern service`]. So what a page process does to the system is what `app` and `netio` do. No GPU, no worker processes: nothing in `engine/` forks or spawns [V].
3. **Everything else is the I/O thread:** sockets, names, TLS and the system's certificates, the cache folder, cookies, `file:` pages, uploads by path (`ReadUpload`), any file by path (`ReadFile`), font lists and font files, small profile files (`fonts.idx`, its lock file) [V `netio/io.blood:461-554`, `:422-439`, `netio/files.blood:3-60`]. On Windows it also starts a child of its own, `__windows_root` [V `netio/windows_roots.blood:23-26`].
4. **The page decides the site itself.** `Request.referrer`, `top` and `above` come from the page [V `net/protocol.blood:95-111`]. Cookies, `SameSite`, partitioned cookies and the cache partition are judged by them [V `netio/exchange.blood:193-217`, `:233-239`, `netio/cache.blood:102-106`]. `document.cookie` is `Cmd.Cookie {url, set, top, above}`, a question the page waits for, up to 2 s [V `engine/web/storage_area.blood:129-141`].
5. **`HttpOnly` reaches the page today in three ways:** the whole jar at start and after every change [V `app/cdp_target.blood:92`, `app/cdp_storage.blood:21-27`, `app/cdp_page.blood:375-377`]; `Set-Cookie` headers of answers that aren't for scripts [V `netio/exchange.blood:420-421` removes them for scripts only]; the sent `Cookie` header in `Head.wire` when the page asks for inspection [V `net/protocol.blood:144`, `net/tap.blood:50`].
6. **Interception and the DevTools network events are made in the page process,** by the tap on the page's side of the handle [V `net/tap.blood:48-116`]. The window uses `Fetch.enable` / `Fetch.failRequest` for the "no pictures" setting, `Network.getCookies` for the player, `Network.clearBrowserCache`, `Emulation.setUserAgentOverride`, `DOM.setFileInputFiles` [V `app/settings.blood:89,106`, `app/media.blood:155`, `app/sites.blood:80`, `app/identity.blood:111`, `app/downloads.blood:69`]. The user agent becomes `Cmd.SetHeaders` [V `app/cdp_net.blood:607-609`].
7. **Flow control exists for files only.** The network stops reading 8 MiB ahead of what `Cmd.Took` confirms [V `netio/file_flow.blood:5-72`]. Other streams are unbounded. Downloads already go in pieces from the page to the front process, which writes them [V `app/download_files.blood:1-15`, `app/cdp_download.blood:87-105`].
8. **Links between processes.** Linux: a socket pair, the page's end is descriptor 0 [V `app/pool.blood:151-185`]. Windows: the page connects to a loopback port of the front process and shows a token from its environment [V `app/win_link.blood:47-88`, `app/chan.blood:11-24`]. The front process gives pages its own environment, less a few names [V `app/cdp_front.blood:996-999`].
9. **Limits today.** Windows: one job that ends the children with the engine [V `app/win_roots.c:52-74`, `app/win_link.blood:86`]. Linux: no core files, death with the parent, `NO_NEW_PRIVS` [V `app/worker.blood:206-215`]. No filter, no token.
10. **Pictures.** Windows: a section named `Local\artery-<32 hex>`, opened by name in the window [V `app/shared_win.c:15-26`, window `app/shared_win.c:10-16`]. Linux: a sealed memfd; the window opens `/proc/<pid>/fd/<n>` and takes **the pid from the name the page sent** [V `app/shared_linux.c:23-31`, window `app/shared_linux.c:31-33`]. The locks of the drawing thread are inside the process and have no names [V `app/shared_win.c:12`, `app/shared_linux.c:15`].
11. **Threads of a page process:** commands, writer, network, drawing, and the JIT, which makes machine code at run time [V `app/cdp_cycle.blood:302`, `:363-366`, `jsjit/tier.blood:6-11`].
12. **Spare processes** are started by the front process [V `app/cdp_pool.blood:130-137`]. A page process is given to the next page up to 64 times on Linux; never on Windows, where the list of descriptors is empty [V `app/cdp_cycle.blood:126`, `:320-334`].
13. The engine program imports only `kernel32`, `advapi32`, `bcrypt`, `crypt32`, `ws2_32` and the C runtime; not `user32` or `gdi32` [V names in `dist/engine/blood-browser.exe`].

## 2. Where `design.md` is wrong or old

- **4.8.1 "the same loop runs in a process of its own".** True for one page. For all tabs the loop needs to know which page a request is from; `Io` has no such thing (risk 2). The design doesn't say so.
- **4.8.1 "gives a page only what its site may see", and rule S1.** Not reachable without a process per site (risk 1).
- **4.8.1 sizes.** "150 to 300 changed lines in `cdp_cycle.blood` and `netio/worker_io.blood`": `worker_io.blood` is the render service's hand-over between jobs and isn't touched. The cut itself is about 15 lines in `cdp_cycle.blood`. Whole plan: about 120 changed, 2,400 new (design: 250 to 400 and 1,500).
- **4.8.2 "Fonts and certificates are read before locking down".** Certificates aren't needed in a page at all after batch 5. Fonts can't be read before: they are asked for by family while the page runs [V `engine/web/loader_fonts.blood:104-108,197`]. They are always asked from the network process.
- **4.8.2 "low integrity".** Low integrity alone stops writing, not reading files and not the network. The restricted token does the work. "Empty namespaces after start": namespaces need rights that Ubuntu takes from plain programs [A]; not used here.
- **4.8.2 "Shared blocks are then given by handle, not by name".** On Linux they already are a number, and the pid beside it is the page's word (fact 10): a bug today, fixed in step 2.1.
- **2.4, 4.3, 4.9 are history.** The cache folder is set now [V `app/cdp_cycle.blood:271`, `app/client_files.blood:18-20`]; downloads go in pieces (fact 7).
- **Line numbers that moved:** `cdp_cycle.blood:265` is `:273-276`; `:350 network_thread` is `:144`; `:318` is `:329-334`; `:292` is `:297-302`; `netio/io.blood:272` is `:276`; `protocol.blood:379 cache_dir` is `:383`, `:351 max_body` is `:355`; `cdp_target.blood:89` is `:92`; `cdp_storage.blood:20` is `:21`; `cdp_front.blood:411 move_in` is `:414`.
- **Checked and right:** `control_profile.blood:15` (the engine's own profile is off with a token); 4.1 "never used again on Windows"; 4.8 "on Linux a few process limits, no filter".

---

# PLAN 1 (batch 5): one network process per engine

## 3.1 The riskiest assumption, and a cheap way to try it

**Assumption:** one `Io` can serve all pages of a browser context, when every request id carries the page's number in its upper bits and all events leave through the one existing sink.
Why it may hold: `Io` keys jobs by the raw id and never looks into it [V `netio/io.blood:112`; no use of `LOCAL_ID` in `netio/`]. All 44 events leave through `Io.emit` [V `netio/io.blood:385-388`]. Every event but `CookieBatch` carries an id, `Preflight` in `probe` [V `netio/exchange.blood:144-145`].
Why it may fail: something in `Io` counts on one page (`quit`, limits per host, the preflight memory, timeouts), or a command without an id changes all pages.
**Step 0, half a day, no engine build:** a package test `netio/shared_io_tests.blood` beside `io_tests.blood`. One `run_cycle`; two senders whose ids differ in bits 40 to 62; a local listener. It asserts: each sender's events carry its bits; the second request reuses the first one's connection (`TransferClock.reused`); a cookie set by the first is sent for the second; cancelling one leaves the other; 200 requests at once from both finish. `blood check pkg/netio` takes 25 s.
If it fails: stop and count the places. Above about 60 changed lines in `netio`, fall back to one loop per page inside the network process with a locked jar and no shared connections, and say so to the user before building.

## 3.2 The exact cut

**Which loop.** `net.run_cycle` and everything below it (`netio/*`) moves. `net.Handle`, the tap, interception and the DevTools events stay in the page process, unchanged. In the page, `network_thread` runs a new `net_link_cycle` with the same arguments in place of `run_cycle`: it pumps `Channel<Cmd>` to a socket and the socket to `Sink<Event>`, rings the page's bell, and makes `net.Boot` from the first frame it receives (date, seed, offline, and its own waker). One thread, as now.

**Frames on the link.** `[u32 length][u8 kind][payload]`, kinds: hello, command, event. Binary, written by hand in our files. Not JSON: bodies are bytes, and the reader is the process we protect, so every length and tag is checked. Each `match` names every variant without `_`, so a variant added upstream stops the build in our file.

**Every type that needs a wire form** [V `net/protocol.blood`]: `Cmd` (32 variants, `:193-245`), `Event` (17, `:255-280`), `Request` (`:63-120`) with `Chain`, `Header`, `Dest`, `Mode`, `Credentials`, `Redirect`, `CacheMode`, `Priority`, `SiteRel`, the three `CspRedirectPolicy`; `Head` (`:166-191`) with `TransferClock`, `WireHeaders`, `PeerInfo` and the `hop` request; `ErrorKind`, `UploadFile`, `FontFile`, `FileSample`, `Cookie`, `ReqId`; and the hello (`Boot` without its waker, `:417-423`). `Config` is **not** sent by a page: the front process gives it to the network process.

**Who reads what.** In the network process one reader thread per page decodes, refuses ids with bits 40 to 62 set or equal to `WIRE`, adds the page's number there, and sends the command to the context's `Io`. On the `Io` thread a function of ours, `admit`, judges it (table below) before `Io.command` sees it. One router thread per context takes all events, finds the page by the id's bits and hands the event to that page's writer thread, which strips the bits and encodes. `LOCAL_ID` (bit 63) stays as it is.

| Command from a page | Rule in `admit` |
|---|---|
| `Start` | `top` must be a site this page has loaded as a top document; `referrer` and `above` must be of sites it has loaded as top document or frame; else the request fails as `Blocked` and is counted. `cookies` (a client's own Cookie line) is dropped. `file:` only with a grant (below). |
| `Cookie` (`document.cookie`) | `url` as `referrer` above, `top` as above. `HttpOnly` is left out by the jar already [V `netio/jar.blood:222,243`]. |
| `WsOpen` | `origin` as `referrer`. `WsSend`, `WsClose`, `Upload`, `Cancel`, `Took`, `PreflightAnswer`: only for ids of this page, which the bits give. |
| `ReadUpload` | only a path the front process granted to this page. |
| `ReadFile` | only a file of the network process's own font list. `CheckFonts`: only paths inside the font folders. `ListFonts`, `FinishFonts`: as now. |
| `LoadCache`, `SaveCache` | only the name `fonts.idx`, at most 8 MiB. |
| `SetHeaders` | kept per page, used for this page's requests only. |
| `PutCookies`, `LoadCookies`, `ClearCookies`, `AllCookies`, `CookieChanges`, `WatchCookies`, `ClearHttp`, `TrimHttp`, `ProxyLogin`, `IgnoreCertificateErrors`, `ParkPage`, `BeginPage`, `RestoreHttp`, `SnapshotHttp` | refused from a page. The front process sends the ones it needs itself. |
| `Quit`, or the link closes | all jobs and sockets of this page end; the `Io` goes on. |

**Who decides the site: the network process, from what it delivered.** When it sends a page the head of a `Document` answer, the final address's site joins that page's "top" set; for `Frame`, its "frame" set. Nothing the page says adds to them. `about:`, `data:` and `blob:` documents take the site of their `referrer`, which is checked the same way.
**Grants: the front process, from what the window did.** It reads two commands of the window before passing them on: `Page.navigate` to a `file:` address, and `DOM.setFileInputFiles`. For each it tells the network process "this page may read these paths". A page can't grant itself anything. Today page commands pass the front process unread [V `app/cdp_target.blood:345-366`]; the look at the method name is already there (`command_header`).
**What crosses back.** The writer removes `set-cookie` from `Head.headers`, `wire.received` and `hop`, and `cookie` and `authorization` from `wire.sent`, `hop`, `Preflight` and `Failed.sent`. So the DevTools network view shows no cookie lines. `Head.cookies` (a flag) stays.
**A breach** (a refused command) is counted per page and written to the log. From step 8 on, the front process ends a page process after its first breach, as Chrome does. Not before: a wrong rule would close honest pages.

## 3.3 Processes, threads and connections

- **Start.** The front process starts `blood-browser __net` once, with the spawn it has (`spawn_page`), before the first page. Their socket is the control line: frames of JSON as on a page's line (cookies are JSON already) and raw pieces of files.
- **Inside:** a control reader; per browser context one `Io` thread and one router; per page a reader and a writer thread. A private context has its own `Io`: own jar, no cache folder [V `app/client_files.blood:18-20` already decides the folder].
- **A page's link, Linux:** the front process makes a socket pair. The page's end is inherited as descriptor 3 (one more `actions_dup` in `spawn_page`). The other end goes to the network process with `SCM_RIGHTS` over the control line (`app/link_linux.c`, about 50 lines).
- **A page's link, Windows:** the network process listens on loopback. The front process makes a token per page, tells it to the network process and puts `port:token` into the page's environment, as it does for its own link. The page connects at its start. This keeps the engine's poller, which knows sockets only; named pipes would need a second poller.
- **Spare processes** connect at once and belong to no context. At `open` the front process tells the network process the page's context and settings (`assign`).
- **The front process keeps a copy of the jar** for its own answers (`Network.getCookies`, `Blood.getProfile`). It is fed by the jar's own journal, which exists for this [V `netio/jar.blood:100-105`, `:276-280`]: the network process asks for `CookieChanges` after every answer that set cookies and sends the list on. The front process merges it where it merges a page's `cookie_changes` today [V `app/cdp_target.blood:218-225`]. Writes from the window (`setProfile`, `setCookies`, clear) go front → network as `LoadCookies`, `PutCookies`, `ClearCookies`. One writer of the truth, one copy for reading.

## 3.4 The topics, one by one

- **Large bodies.** They go through the socket: two copies, about 30 ms for the largest body allowed (64 MiB [V `protocol.blood:355`]), nothing for usual files. Shared memory for bodies is **left out**: the engine wants a `Vec<u8>`, so one copy stays anyway. Measure page loads before and after; look again only if the link shows above 5% in a profile.
- **Streaming.** `Event.Data` as now; documents are streams already [V `engine/web/loader.blood:240`]. Server-sent events and `fetch` streams are the same events [A: `EventSource` asks with `stream`].
- **Flow control, three places.** (a) Network side: every streamed job uses the `Took` rule that files have; the page's writer thread sends `Took` when the bytes have left for the socket. So at most 8 MiB per job wait in the network process, and a page that doesn't read stops its own servers only. (b) Page side: the link thread stops reading the socket while more than 256 events are unread (`rx.len()`), and looks again every 2 ms. (c) The `Io` thread never writes to a page's socket; only that page's writer blocks.
- **WebSocket.** The six messages pass as they are. The handshake's `origin` is checked.
- **Uploads.** Whole bodies and `Upload` chunks pass as they are. A file is read by the network process (`ReadUpload`, with a grant), sent to the page and sent back in the body: as today, in memory. Not made better here.
- **Interception and DevTools events.** Stay in the page (fact 6). A page that is taken over can skip the "no pictures" setting. That is a wish of the user, not a wall; accepted.
- **`document.cookie`.** One question and answer on the link, some tens of microseconds [A], while the page waits as it does now. No copy of cookies in the page.
- **Third-party cookies and the cache partition.** Upstream's rules, unchanged, fed with a checked `top` (3.2).
- **Service workers and Cache API.** They run inside the page process and fetch through the same handle (`engine/web/fetch_intercept.blood:192,230`, `worker_runtime.blood:378` [V]); the Cache API keeps its data in the page [H]. Nothing to do.
- **Downloads.** The front process stays the writer (`download_files.blood`, ours). For a file from the network, the page only says `download` with the request's id; the front process tells the network process; that page's writer then sends the pieces to the front process over the control line and takes `took` from there. The page gets an empty `Done`. Files a page makes itself (`blob:`, `data:`) keep today's way from the page. New: a download goes on when its tab closes or moves on.
- **Private windows.** A private window is a program of its own with its own engine [H `design.md` 4.1], so it gets its own network process, without a cache folder. One thing is written even then: `fonts.idx` and its lock in the engine's profile folder [V `netio/io.blood:424-425`]. It holds font names, nothing of pages. Kept.
- **The network process dies.** The front process sees the control line close. It starts a new one, gives it the jar from its copy, and marks every page as crashed with the reason "network". The window opens each tab again by itself, once; after 3 deaths in a minute it waits for a click, as for the engine [H `app/trouble.blood:79`]. Downloads under way fail and are deleted.
- **Several tabs sharing connections.** Follows from one `Io` per context: one pool, one name cache, one set of TLS sessions, one HTTP/2 connection per host, 6 connections per host for the whole profile, as in Chrome.
- **Start-up.** One more process, started beside the first page. Certificates are loaded once, not per tab. Measure with `test/start.ps1` and `test/times.mjs`; a new tab must not be slower than today.
- **Memory.** One memory cache of 64 MiB for all tabs in place of one per tab [V `protocol.blood:381`]; no jar, certificates and name cache per tab. Measure with `test/memory.ps1` (10 tabs: 3.0 GB today).

## 3.5 Steps

Each step leaves a browser that works. Until step 8 the window chooses with the flag `--network-process`; without it the engine behaves as today. That is not a second path to keep: the thread inside the page stays in upstream for its other programs (`with_io`, `netio/io.blood:172`), and step 8 makes the flag the only way the window starts the engine.

| Step | What | Files (new unless marked) | Lines | Tests |
|---|---|---|---|---|
| 0 | Trial of 3.1 | `netio/shared_io_tests.blood` | 150 | itself |
| 1 | Wire form | `net/ipc_parts.blood`, `ipc_cmd.blood`, `ipc_event.blood`, `ipc_tests.blood` | 650 + 250 | every variant there and back; cut, oversized and wrong-tag frames are refused |
| 2 | The loop behind a socket, **one `Io` per page, all else as before** (cookies still shared by the front process) | `app/net_main.blood` (200), `net_client.blood` (200), `net_link.blood` (180), `net_front.blood` (200), `link_linux.c` (50). Changed: `main.blood` 2, `cdp_cycle.blood` 15, `cdp_front.blood` 25, `pool.blood` 5, `win_link.blood` 4, `cdp_cli.blood` 3, `package.blood` 2 | 830 new, 56 changed | `bash test/engine.sh` with and without the flag; `test/cache.mjs`, `download_big.mjs`, `tls.mjs`, `names.mjs`; window: `e2e.ps1`, `signed_in.ps1`, `telex.ps1` |
| 3 | One `Io` per context; the jar, cache and connections are shared; the front process stops sending cookies to pages | `netio/clients.blood` (250). Changed: `protocol.blood` 1 (`Cmd.Ours`), `io.blood` 4, `exchange.blood` 2, `cdp_target.blood` 4, `cdp_storage.blood` 6, `cdp_page.blood` 6, `cdp_nav.blood` 3, `cdp_net.blood` 2 | 250 new, 28 changed | step 0's test; new `test/net_shared.mjs`: login in tab A counts in tab B at once, second tab to a host opens no new connection, `Network.getCookies` and `Blood.getProfile` still answer; `one_profile.ps1`, `private.ps1`, `media.ps1` |
| 4 | The rules of 3.2: sites, grants, stripped headers | `netio/admit.blood` (300), `admit_tests.blood` (300). Changed: `cdp_target.blood` 12 | 600 new, 12 changed | package tests feed hostile commands to `admit`: foreign `top`, foreign `url`, ungranted paths, every refused command. New `test/sites.mjs` on `test/server.py`: frames of another site, `SameSite`, partitioned cookies, a popup, a `file:` page, an upload. YouTube and a Google login by hand |
| 5 | Flow control | Changed (ours): `netio/file_flow.blood` 20, `net_client.blood`, `net_link.blood` 60 | 80 | new `test/stream.mjs`: a 500 MB stream to a page that runs a 5 s script; memory of both processes stays flat; `download_big.mjs` |
| 6 | Downloads from the network process | Changed: `cdp_download.blood` 25; ours: `download_files.blood` 40, `net_client.blood` 80 | 120 new, 25 changed | `files.ps1`, `pieces.ps1`, `download_big.mjs`; new: close the tab in the middle, the file is whole; cancel; two at once |
| 7 | Death of the network process | `net_front.blood` 60; `Blood.processes` also gives the network's pid (`cdp_target.blood` 2); window `app/trouble.blood` 30 | 90 new, 2 changed | `trouble.ps1` plus: kill the network process while pages load; tabs come back, logins are there, nothing is left in the process list |
| 8 | The only way for the window; a breach ends the page; times and memory | window start line; README; `TODO.md` | 20 | all tests, films, `start.ps1`, `times.mjs`, `memory.ps1`, `family-memory.ps1` against the tag before batch 5 |

**Builds.** Steps 0 and 1 need package checks only (`pkg/net` and `pkg/netio`: under a minute). **B1** = steps 1 + 2. **B2** = steps 3 + 4 + 5 (step 3 only after step 2 ran in the window for a day). **B3** = steps 6 + 7, and it carries steps 2.1 and 2.2 of plan 2. Step 8 is window work. Before each build: `blood check pkg/app` (6 to 12 minutes).

## 3.6 What can go wrong, and how it shows

| What | How it is noticed |
|---|---|
| A rule of `admit` refuses an honest page (`about:blank` frames, `srcdoc`, `blob:` workers, redirects between sites) | breach count in the log is not 0 on `test/sites.mjs`, telex.hu, YouTube, a login with a popup. Until step 8 a breach only fails the request |
| An event reaches the wrong page | step 0's test; `test/net_shared.mjs` loads ten different pages at once and compares bodies |
| The page waits for an answer that is stuck behind a large body | `test/stream.mjs` times `document.cookie` during the stream: under 50 ms |
| A dead or slow page holds up the others | kill a page process in the middle of a stream: other tabs load on; part of `net_shared.mjs` |
| Cookies of the last moment are lost at close | `signed_in.ps1` (login 3 s before closing) |
| Windows: the second loopback link is slow or refused by a firewall tool | `start.ps1` time; the first frame has a 7 s limit like the front link [V `win_link.blood:109`] |
| Upstream adds a command or a field | the build stops in `ipc_*.blood` (no `_` arms); fields: a test compares the count of fields sent with a constant per type |
| Automation (Playwright and the like) loses per-page settings with the flag (`ProxyLogin`, certificate errors per page, client cookies) | known and accepted: the window uses none; upstream's own tests run without the flag |

## 3.7 Two people at once

- **A (`pkg/net`, `pkg/netio` only):** steps 0, 1, then `clients.blood` and `admit.blood` with their package tests.
- **B (`pkg/app` only):** `net_main`, `net_client`, `net_link`, `net_front`, `link_linux.c`, the changed lines of step 2; later steps 6 and 7.
- **C (window and tests):** `test/net_shared.mjs`, `sites.mjs`, `stream.mjs`, pages in `test/server.py`, `trouble.blood`.
- First, together, in an hour: the signatures of `net.ipc` (encode and decode of a frame) and the list of `Cmd.Ours` (attach, assign, detach, grant, file-to, headers). A and B then touch no common file until B2.

## 3.8 What a page process must no longer be able to do (the hand-over to batch 6)

After step 8 a page process needs none of these, so batch 6 takes them away: make a socket or look up a name; open, list or make any file (cache, fonts, certificates, profile, uploads, `file:`, `/proc`); start a process (`__windows_root` is now the network process's); read the user's environment; open another process; make or open anything with a name (sections, pipes, mutexes). It keeps: its two sockets, memory (also memory it may run, for the JIT), threads, clocks, and blocks of shared memory without a name.

## 3.9 Left out, and why

- **A new process for every navigation to another site.** The only full cure for risk 1. It needs the front process to move a tab (its id, sessions, bindings, history) to a fresh process, and windows opened by script to lose their opener across sites or get stand-ins. Larger than plans 1 and 2 together. To be planned as its own batch, before frames in processes of their own.
- **`localStorage` and IndexedDB by site.** Same problem as cookies, in the front process. Small once the site sets of 3.2 exist (the front process asks the network process which sites a page has). About 80 changed lines; next after batch 6.
- **Joining live pages to a new network process.** Needs a handle passed into a sandboxed page on both systems. A crash should be rare; reloading is what happens today when the engine dies.
- **Shared memory for bodies and for font files.** Saves one copy and some memory per tab. Measure first.
- **A sandbox for the network process itself.** It must open sockets and files, so only little could be taken. Later.
- **Building `fonts.idx` in a process that runs no page.** Today any page process may write the index that all others read. Bounded in size by 3.2; a wrong index can only reach other sandboxed pages. Noted as a known hole.

---

# PLAN 2 (batch 6): the sandbox for page processes

## 4.1 The riskiest assumption, and a cheap way to try it

**Assumption (Windows):** a page process can start under a restricted token, connect its two links, then drop to the locked token, and after that sockets it holds, memory, threads and the JIT still work while every new file, socket, process and named object is refused.
**Step 0, a day, no engine build:** `test/probe/sandbox_win.c`, about 250 lines, built with the C compiler in seconds. It starts itself as a child in the way of 4.3, the child connects a loopback socket and makes a section without a name, drops its rights, then tries each of: send and receive on the held socket, `VirtualAlloc` with execute, `CreateThread`, a new section without a name (these four must work); `socket`, `connect`, open a file in the user's folder, make a file in the temp folder, `OpenFileMapping("Local\\x")`, `CreateProcess`, `OpenProcess` of the parent, open `HKCU`, `BCryptGenRandom`, `GetTimeZoneInformation`, `LoadLibrary("dbghelp")`. It prints a table. Also: the same child with "no win32k calls" set at start, to see whether the engine's DLLs (fact 13; `crypt32` may pull more [A]) load under it.
The table decides the token level, whether the time zone and random numbers must be fetched before the drop, and whether win32k can be switched off.
**Linux, same day:** `test/probe/sandbox_linux.c`: landlock version (`landlock_create_ruleset` with the version flag), a seccomp filter that allows a short list, then the same tries; and whether the window can still open `/proc/<pid>/fd/<n>` of the child.

## 4.2 What a page process still opens, reads or starts, and what replaces it

| Thing | Today | After batch 5 | Batch 6 |
|---|---|---|---|
| Sockets, names, proxies | I/O thread in the page (fact 3) | network process | refused |
| Certificates; the `__windows_root` child | same | network process | refused |
| Fonts: lists, files, `fonts.idx`, its lock | by path through the I/O thread | asked from the network process, only listed font files | refused |
| Cache folder, `file:` pages, uploads | same | network process, with grants | refused |
| `/proc/net/dev`; listing `/proc/self/fd` [V `io.blood:737`, `cdp_cycle.blood:320-327`] | read | first gone; second stays | fails; a page process is then never "at baseline", which step 2.2 wants anyway |
| Environment | the user's whole environment (fact 8); read for paths [V `netio/files.blood:20-43`], `BLOOD_JS_JIT` [V `cdp_cycle.blood:291`], the link token | paths no longer read | pages get an empty environment plus the two link values, `BLOOD_JS_JIT`, `TZ` (step 2.5) |
| Temp files | none found in page code [V: no `Fs` use in `app/cdp_*.blood` but `cdp_cycle.blood:322`] | | refused |
| GPU | none (fact 2) | | nothing to do |
| Workers as processes | none (fact 2) | | new processes refused |
| Pictures: named section (Windows), memfd (Linux) | fact 10 | | section without a name; the window fetches it by number from the process the **front process** names (step 2.1) |
| Random numbers for the section's name [V `shared_win.c:20`] | `BCryptGenRandom` | | gone with the name; the page's seed comes from the network process [V `protocol.blood:408-409`] |
| Locks of the drawing thread | inside the process, no names (fact 10) | | nothing to do |
| Threads, memory to run (JIT) | fact 11 | | allowed; so "no code made at run time" can't be set |
| Spare processes, and a process given to the next page | fact 12 | | a process that ran a page is never given another (step 2.2); spares are started fresh |
| Memory numbers (`std.perf.rss_bytes`, `cdp_cycle.blood:331-332`) | read from the system | | may fail after the drop [A]; the front process measures pages from outside already [V `win_link.blood:29-38`] |
| stdin, stdout, stderr | null [V `win_link.blood:70-76`, `pool.blood:170-173`] | | as now |

## 4.3 Windows: which mechanisms, and why

1. **Restricted token** made from the engine's own (`CreateRestrictedToken`): all groups deny-only but the logon id, all privileges removed, restricting SIDs so that no object's list matches. This is what stops files, registry, named objects, other processes and new sockets [A: sockets, shown by step 0]. The child starts suspended with this token; its first thread gets a less narrow token to impersonate, so that Windows can load the program. The child drops it with `RevertToSelf` (4.5). This is Chrome's way for its page processes.
2. **Integrity: low at start, untrusted at the drop.** Stops writing to anything of the user, also through handles the token check would miss.
3. **A job of its own per page:** one process only, end with the job, all `JOB_OBJECT_UILIMIT_*` (no clipboard, no desktop, no handles of other windows). Inside the engine's existing job (nested jobs, Windows 8 and later).
4. **Policies set at start:** no child processes; no extension DLLs; only signed-by-path image loads from system folders (no remote images); strict handle checks; and "no win32k calls" if step 0 allows it. **Not** "no code made at run time": the JIT needs it.
5. **Not AppContainer.** It would need the links as inherited handles (loopback is closed to it) and a rule on the program's folder for every place the program is run from (`dist`, `.work`, the installed folder). The token gives the same walls for our case and keeps the link as it is. It can be added later as a second layer.
6. **Not a desktop of its own.** Points 3 and 4 cover what it is for.

New C: `app/sandbox_win.c`, about 350 lines: `blood_sandbox_spawn` (tokens, job, policies, `CreateProcessAsUserW`, returns pid and keeps the process handle) and `blood_sandbox_lower`. `std.sys.spawn_io` can't take a token, so `win_link_begin` calls ours for page processes (about 12 changed lines in `win_link.blood`).

## 4.4 Linux: which mechanisms, and what if namespaces are forbidden

1. **`NO_NEW_PRIVS`** (there already).
2. **Landlock**, where the kernel has it (5.13 and later; asked at run time): a rule set that handles every file right and, from version 4, TCP connect and bind, with no rule that allows anything. No files, no TCP, also through calls the filter might let pass.
3. **seccomp filter for all threads (`TSYNC`)** with a list of what is allowed: read, write, send and receive on open descriptors; `futex`; memory calls including `mprotect` with execute; `clone` for threads only; `epoll`, `eventfd2`, `pipe2` for the pollers; `memfd_create`, `ftruncate`, `fcntl` for pictures; clocks, `getrandom`, signals, exit. Everything else fails with `EPERM` (`open`, `socket`, `connect`, `execve`, `ptrace`, `kill` of others, `io_uring`); `execve`, `ptrace` and `process_vm_*` end the process.
4. **Namespaces are not used, so nothing is needed where they are forbidden.** Ubuntu refuses user namespaces to plain programs [A]; they need flags at spawn that `posix_spawn` doesn't have; and a process that can neither open a file nor make a socket gains nothing from an empty network or mount namespace. The window opens `/proc/<pid>/fd/<n>` from outside, which the page's filter doesn't touch [A, step 0].

New C: `app/sandbox_linux.c`, about 230 lines (the filter as a table of call numbers for x86-64 and arm64).

## 4.5 The order in which rights are dropped

1. **At spawn (front process):** job, policies, low integrity, restricted token with the first thread's wider token (Windows); empty environment plus the link values; descriptors 0 and 3 only (Linux).
2. **In the page, first thing:** connect the front link and the network link (Windows; on Linux both are there), open the poller.
3. **Then drop, before any other thread starts** (where `worker_limits(0)` is, `app/cdp_cycle.blood:337`): Linux: landlock, then seccomp. Windows: whatever step 0 showed must be fetched first (time zone, a first random number), then `RevertToSelf`, then integrity to untrusted. Threads made later never had the wider token.
4. **The page says "lowered" as its first frame.** With the sandbox on, the front process gives no `open` (address, storage) to a process that hasn't said so. So no byte of a page is ever read with rights.
5. Nothing is ever given back. A page that needs more asks the network process or the front process, which check.

## 4.6 Steps

| Step | What | Files | Lines | Tests |
|---|---|---|---|---|
| 0 | The two probes (4.1) | `test/probe/sandbox_win.c`, `sandbox_linux.c` | 450 | their tables, kept in `.work/` and summed up in this file |
| 2.1 | Pictures without names. Windows: section without a name; its "name" is `pid-handle-count` as on Linux. The window takes the process from `Blood.processes`, not from the name, and fetches the block with `DuplicateHandle` (Windows) or `/proc/<pid>/fd` (Linux) | engine (ours): `shared_win.c` 30; window: `app/shared_win.c` 40, `shared_linux.c` 10, `shared.blood` 10 | 90 | `shared_tests.blood`, `test/pictures.mjs`, `drawing.mjs`, `hole.mjs`, `tenpages.ps1`; new window test: a name with another process's pid is refused |
| 2.2 | A process that ran a page gets no other; one fresh spare is started after each one taken | changed: `cdp_pool.blood` 6, `cdp_front.blood` 4 | 10 | `tabs.ps1`, `quick.ps1`; time to open a tab in `times.mjs` not worse |
| 2.3 | Linux drop, and the probe command | `app/sandbox_linux.c` 230, `app/sandbox.blood` 60 (the service, `Blood.sandboxProbe`); changed: `cdp_cycle.blood` 3, `package.blood` 2, `cdp_target.blood` 2 | 290 new, 7 changed | below |
| 2.4 | Windows spawn and drop | `app/sandbox_win.c` 350; changed: `win_link.blood` 12, `win_roots.c` (ours in part) 10 | 350 new, 22 changed | below |
| 2.5 | Empty environment for pages; "lowered" before `open`; the front process refuses a page without it | changed: `cdp_front.blood` 8, `cdp_pool.blood` 3 | 11 | below; `identity.ps1` (time zone and language still right) |

`BLOOD_SANDBOX` chooses at run time: `off`, `log` (Linux: the filter reports and allows; Windows: spawn with job and policies but no token drop), `on`. So **one build, B4, carries 2.3, 2.4 and 2.5**; the window switches from `log` to `on` without a build. 2.1 and 2.2 ride on B3 of plan 1. `off` and `log` are removed with the next engine build after a week of `on`.

**How it is tested that the rights are gone.**
- From inside: `Blood.sandboxProbe` makes the page process try what 4.1 lists and answers with what worked. `test/sandbox.mjs` asserts: the four allowed things work, every other is refused. It runs in `test/engine.sh` on both systems.
- From outside: `test/sandbox.ps1` reads each page process's token (integrity, restricted, job) with a small helper; on Linux `/proc/<pid>/status` must show `Seccomp: 2` and `NoNewPrivs: 1`.
- That pages still work: all window tests, telex.hu, YouTube with a video, a login, a download, an upload, printing to PDF, a page with `Intl` and dates, ten tabs, the films.
- In `log` mode for a day first: the Linux audit log and the Windows event of a refused call must stay empty on those pages.

## 4.7 What can go wrong, and how it shows

| What | How it is noticed |
|---|---|
| Something is opened late: time zone, locale, a DLL, the crash writer | `log` mode shows it on Linux; on Windows the page dies or shows UTC: `identity.ps1`, the date page, step 0's table |
| The JIT can't make code | `BLOOD_JS_JIT` tests in `test/engine-test.ps1 jsjit`; page speed in `times.mjs` falls by a large factor |
| The window can't fetch pictures any more | every picture test fails at once |
| `StrictHandleCheck` ends pages on a harmless double close | crashes in `tenpages.ps1`; then drop that one policy |
| Spares cost start-up time or memory | `start.ps1`, `memory.ps1` |
| An antivirus or firewall tool dislikes the restricted child | by hand on the user's PC before the installer is built |
| Linux kernels without landlock | seccomp alone holds; the probe test then expects the same answers |

## 4.8 Two people at once

- **A:** Windows: probe, `sandbox_win.c`, `win_link.blood`, `test/sandbox.ps1`.
- **B:** Linux: probe, `sandbox_linux.c`, the Linux half of `test/sandbox.ps1`.
- **C:** step 2.1 (pictures) and 2.2, `sandbox.blood` with `Blood.sandboxProbe`, `test/sandbox.mjs`. C's engine files are `shared_win.c`, `cdp_pool.blood`, `cdp_target.blood`, `sandbox.blood`; A and B touch none of them. `cdp_cycle.blood` gets its three lines from C.

## 4.9 Left out, and why

- **AppContainer, namespaces, a desktop of its own:** 4.3 and 4.4.
- **"No code made at run time" and a JIT in a process of its own:** the largest hardening Chrome has that we skip. It means rebuilding the JIT's memory handling. Later.
- **A sandbox for the front process and the window:** they are the user's agents.
- **FFmpeg:** batch 4 puts it into its own process; it should get the same two C files. Not planned here.

## 5. After both

The README's warning can change from "don't sign in to anything important" to what is true then: a page that breaks out of the script engine can't touch files, other programs or the network by itself, and never sees `HttpOnly` cookies; it can still act as any site it is able to load, until pages of different sites get processes of their own (3.9).
