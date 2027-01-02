# To do

Rewritten on 2027-01-01 around the design in `docs/design.md` (asked that day). **Three goals: correct, responsive, secure.** The engine stays close to the original Blood Browser where possible; working normally matters more.

Rules for this work, from the user:
- Like Chrome where in doubt. No strange workarounds, no second path beside shared memory.
- Scrolling is always fast and correct, on all pages, also while loading and while scripts run. An empty spot is better than waiting.
- No batch leaves the browser worse than `saved/2027-01-01-before-big-changes`.
- Early versions get a quick check only. All tests, films, times and Linux come after batch 3; then the installer, `main`, GitHub, and the branch is deleted. Nothing is pushed before.
- Window tests run hidden, so that they don't disturb: beside the screen, without a taskbar button and without taking the focus (`ARTERY_ASIDE`, set by `test/win.ps1`). Asked on 2027-01-01, "for now".
- No test takes the focus from the user (asked on 2027-01-01). Window tests run on a desktop of their own, which nobody sees: `test/apart.ps1`. Hidden windows beside the screen still took the focus away for a moment at each start. `test/quiet.ps1` opens a real window, so it only runs with `-Away`, when nobody uses the PC.
- Before every release, the same version is also built and quickly tested on Linux: engine tests (`test/engine.sh`), and in the window start, scrolling, a video, tabs, signed in and private (`.work/linux-tests.sh`). Asked on 2027-01-01. The AppImage also has to start on a clean Debian 13 (`linux/on_debian.sh`), and its window and menu entry are checked with `linux/place.sh`: the first one of 0.1.3 only ran on the system that built it.
- Time limits on tasks. One engine build or engine check at a time. Helpers work on separate files.

Cleaned up on 2027-01-02: what was done is gone from this file (git keeps it). Details of the open entries are in the history of this file, before `fa86ee2`.

## Bugs

- [ ] **Scrolling:** white lines, a low resolution and lines that overlap while scrolling (asked again 2027-01-02). Mostly synchronization: Ladybird draws what is missing before it shows a picture, we show the small stand-in and ask for strips (at most 2, one answer at a time). Plan of 2027-01-02 (Windows session `b91a65de`): the engine knows the scroll position and keeps small tiles around it drawn in shared memory unasked, visible ones first, then in the scroll direction, on several threads; a table in shared memory says which tiles are ready and of which version of the page; the window uploads straight from it, no JSON and no copies. The engine never writes a tile the window is reading. First a test page of our own: a header that hides, text that shifts while loading, busy scripts, endless comments.
- [ ] **YouTube** stops after about 30 s ("Something went wrong") or asks to confirm it's no bot. The video server wants a proof that its robot check makes; not to be worked around. **Needs the user's decision** (not tried: signed in). Also: stuck while loading, scrolling past an edge.
- [ ] Overlapping videos are drawn in the wrong order (`played_in`, `video_places.blood`).
- [ ] Window: pauses of about 450 ms when a picture is uploaded after a rest; 176 MB of graphics memory instead of 98; nothing comes back after the graphics device is lost; 796 MB with ten tabs when a video played.
- [ ] speedtest.net: try the upload on the real site. Its progress now comes while it goes out over HTTP/1 (only at the end over HTTP/2). The engine didn't answer for 11 s while the page prepared the upload.

- [ ] Build the Windows binary on Linux (a cross build) and test it in Wine (asked 2027-01-02).

## Next engine build

- [ ] Waiting in the code since 2027-01-02: `adverts` lent to a frame's heap, a body may hold 1 GiB (was 64 MiB), `--task-ms=0` (the window asks "wait or stop?"), a video behind its poster has the poster's shape, upload progress (`net.Event.Sent`), the engine ends with the window on Linux (`BLOOD_BROWSER_PARENT`). Until the release, `build.sh` builds the engine (about 5 minutes); then `linux/engine-release.txt` names it.
- [ ] Run the engine's `pkg/app` tests in small parts (`test-engine.cmd pkg/app -k word`); not run since 0.1.3.
- [ ] Known slow: leaving a page held up by endless calls or heavy text work (`hang.mjs`, `LONG_NATIVE` has no effect); a picture of a large loading page takes about a second; names in functions that never run cost memory.

## Redesigns

- [ ] **Batch 5: one network process** for cookies, connections, cache and downloads (`docs/network-and-sandbox.md`). Step 2 is on the branch `network-process`: bring it over, tested. Then the comparison test, the move to the newest Blood Browser, merges about once a week, and video and sound through the network process. It should also end "network worker could not initialize page" (1 to 4 of 50 with eight big pages at once).
- [ ] **Comparison test:** the original engine (`ce9af66`) against ours on the same pages, `test/compare.mjs`, a list of intended differences, a few lines in `BUILD.md`.
- [ ] **Batch 6: sandbox** for page processes; after it a process for every move to another site, and frames from other sites in processes of their own. Until then the README and installer warn not to sign in to anything important.
- [ ] **Batch 7:** decode video on the graphics card.
- [ ] Redraw and lay out only what changed (the walk over the whole page and layout are left). That is also where big pages with scripts lost 15 % since 2026-12-30: CNN takes 5.2 s of one core against Chrome's 1.6, computing styles again while its scripts run.
- [ ] Video data through shared memory; `<video>` and `<audio>` by the engine itself.
- [ ] The disk cache in the network process; IndexedDB beyond 8 MB (every page process keeps a copy now).
- [ ] Automatic updates (a plan for the user first); screen readers, typing Chinese and Japanese.
- [ ] Now and then, before an engine build: move our engine code out of the original files (`merge/`, count with `git diff --diff-filter=M --shortstat ce9af66 -- engine`).
