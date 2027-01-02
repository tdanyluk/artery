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

## The plan

- **Rule from the user, 2027-01-01: the window should never slow down or limit the engine.** What the engine does with a window connected must be as fast as without one. Every place where the engine asks whether a window is connected was looked at on 2027-01-01. One is left on purpose: a worker that draws longer than a frame rests afterwards (`rest_worker`), as it works on the page's own thread and the page would stop answering.
- [x] **Urgent:** speedtest.net shows a download about ten times slower than other browsers do. Find out why. Asked on 2027-01-01.
  - Found: 15.75 Mbit/s in the engine, 190 with curl and with plain downloads in the engine. With a window connected the page takes in one piece of data for each drawing step (`pump_one`, `engine/pkg/engine/web/page.blood`: 712 pieces in 684 steps), without one a whole batch. Pages also get a `progress` event for every piece instead of one in 50 ms (`fetch_xhr.blood`).
  - Measured with the new engine: 138 to 143 Mbit/s, before 15.75. Many big downloads at once then passed the engine's 768 MB for a page, and its scripts ended; the window now asks for 1536 MB, the most the engine offers (`PAGE_MEMORY`, `app/engine.blood`).
  - [ ] Left, in the engine: the upload part shows 0.00. While the page prepares what it sends, the engine doesn't answer for 11 s. Find out what it does then. Found on 2027-01-01.
  - Separate: a page's download over 64 MB fails (`max_body`, `engine/pkg/net/protocol.blood`).
- [x] https://video.blender.org/w/4pSeQCu9XXz9wWMh5gTNMf was super laggy (asked and fixed on 2027-01-01, window only). Two faults: a video with `preload="none"` told its page nothing, so the player never connected and stayed black; and pictures stored in another order than they are shown counted as holes (15 pieces instead of 1), which the site's player jumped over. `app/media_script.blood`, `app/media_store.c`, test in `test/pieces.html`.
- [x] **Urgent, before the release:** pages sometimes still don't load fully after a click on something, and need a reload. Scrolling is great now and must stay as it is. Asked on 2027-01-01.
  - Found on 2027-01-01: the engine ends a page's script after 5 s (`settle_ms`, `engine/pkg/engine/web/give_way.blood`, `task_limit`), and after each one that it ended the page's next scripts get half of that: 2.5, 1.25, 0.6 s. What they were building stays half done. YouTube stays the same page from video to video, so only a reload brings the 5 s back. Shown with a small page (`.work/cut.mjs`): after three slow clicks one that needs a second is cut off, after loading it again it isn't.
  - Seen on YouTube while the PC was busy with two windows: side pictures and buttons missing, "Script execution timed out" in 3 of 5 clicks from video to video. With one window alone in none of 3. CNN's hidden menu comes with the same message. Not proven that it is what the user sees.
  - The user chose the small engine change on 2027-01-01, for 0.1.2: a page's task gets 20 s (`task_ms`), and no less after one that ran out. Leaving or loading a page again still ends its scripts at once.
  - Not the cause: what the window shows was the same as what the engine had, on telex.hu, Wikipedia, BBC, GitHub and YouTube, once the page was calm.
- [x] **Before the release**, asked on 2027-01-01: at the first search ask whether searching with DuckDuckGo is allowed; if not, search is off. A switch "Enable search" in the settings. Window only: `app/search.blood`.
- [x] **Before the release**, asked on 2027-01-01: turning agent access off should work well, with the colour of the window; "Artery for agents" always gives agents full access. `app/agents.blood`: the window gets another engine at once, so the old address is worthless.
- [x] **Before the release**, asked on 2027-01-01: the first time a password box gets the keyboard, show a popup that the browser's security has not been audited, so it isn't for banking and the like. `app/caution.blood`.
- [x] What an agent does must not bring the window forward or take the focus from the user (asked and done on 2027-01-01). Its own window comes up behind the others, its tabs in the usual window stay in the background and go on working there, and its clicks open no file window. `app/title_bar.c`, `app/tabs.blood`, `test/quiet.ps1`. Linux: the window still comes up as the desktop likes.
- [x] **Before the release**, asked on 2027-01-01: Firefox as a fourth browser identifier, 162 on the real system, without the hints that Firefox doesn't send. `app/identity.blood`, `test/identity.ps1`. Not hidden: workers still have `navigator.userAgentData`.
- [x] **Batch 1: one owner, safe files.** Window only. Built on 2027-01-01; the file thread of batch 2 came with it.
  - [x] One Artery program for each profile: a second start opens a tab in the first. Private windows stay separate. Chrome has one program too; Chrome would open a second window, which comes later.
  - [x] All files of the profile are written beside the old one and then swapped in.
  - [x] Cookies and what pages store are saved when the window closes.
  - [x] "Open it again" closes the crashed page first; a strip that belongs to another tab is dropped.
  - [x] Tests: `test/one_profile.ps1` (two logins survive), closing 3 s after a login.
  - [ ] Left: start Artery a second time by hand and see whether the window comes to the front. On Linux the second start was tried (`linux/second_start.sh`).
  - Found: Blood writes files beside the old one and swaps them by itself, so a half file was unlikely before too. Kept, with one queue for all.
- [ ] **Batch 2: smooth layers.** Window only.
  - [x] First a try of an hour: can the `ui` package move many pictures at 60 a second, also above the edge? If not, only the rows that changed are put together anew.
  - [x] Every piece of a page is uploaded once and then only moved (`app/layers.blood`); one function turns points into pixels everywhere.
  - [x] A thread for files.
  - [x] The loop waits for what comes first instead of 4 ms each.
  - Built and merged on 2027-01-01: telex.hu slides with 55 to 60 pictures a second (34 to 42 before), at rest 0.1 to 1.5 % of a core (up to 5.5 before).
  - [ ] Left: pauses of about 450 ms when a picture is uploaded after a short rest, in the old program too; look with the screen on. 176 MB of graphics memory instead of 98. YouTube's header is covered by the video for a moment while sliding (batch 3, the hole). Nothing comes back by itself after the graphics device is lost.
  - [x] Tabs sleep when memory is short, like in Chrome: under 1 GB free on the PC, or Artery above 3 GB. Not while they play or hold typed text. `app/nap.blood`, `test/nap.ps1`; 2027-01-01.
  - [ ] A tab that slept has no Back any more, and what it kept for the session only (sessionStorage) is gone. Chrome keeps both.
- [ ] **Batch 3: engine build A.**
  - [x] Drawing thread: scrolling stays sharp while scripts run. Built on 2027-01-01 (`engine/pkg/app/draw_thread.blood`, `app/apart.blood`); tests `test/busy.ps1`, `test/drawing.mjs`.
  - [x] Video as a see-through hole in the page, the video under it. `app/holes.blood`, `app/films.blood`, `test/video.ps1`; 2027-01-01. Left: the engine's list doesn't say which of two overlapping videos is above the other.
  - [x] Real cache files on disk (the engine's own cache switched on), at most 512 MB, nothing from private windows. The size is our own choice.
  - [x] `Blood.getProfile`: asked every 2 s, also keeps IndexedDB.
  - [x] Downloads go to disk in pieces; now they fail above 64 MB.
  - [x] Picture memory: 64 blocks for each page process instead of 8.
  - [x] Linux with AWS-LC, 2027-01-01.
  - [x] All tests on Windows and Linux, 2027-01-01.
  - [x] Times and memory again, 2027-01-01: ten tabs 2,924 MB (3,634 before).
  - [ ] Big pages with scripts are about 15 % slower than on 2026-12-30: 2.8 a second (3.3), 98 s of processor (88), CNN 6.7 s (6.0), while Chrome stayed the same. Find the change that did it. Tried on 2027-01-01 with five engines, one page at a time, three rounds (`.work/slower.mjs`): CNN is as fast as before (best 5.6 s with the oldest and the newest), GitHub about 0.1 s slower since the night of 2026-12-31, but the rounds differ by more than that. So it is mostly with eight pages at once; next, compare the processor time of two engines there.
  - [ ] The charts and the film in the README are still the old ones.
- [ ] **Batch 4.**
  - [x] A painter thread in the player makes each video's picture ready; the window only takes it. `app/media_draw.c`; 2027-01-01.
  - [x] FFmpeg in a process of its own with few rights, on Windows an AppContainer: `app/media_box_win.c`, `app/media_link.c`, `test/media_process.ps1`; 2027-01-01. On Linux too, tried on 2027-01-01.
  - [ ] YouTube's small pictures that load a few seconds later showed a classic broken-picture icon. Asked on 2027-01-01: not that icon, but something light and nice where needed, or nothing, as Chrome would. Written that day (`engine/pkg/paint/missing.blood`): the place stays empty while a picture loads, a soft grey place when it failed. Left: tests, engine build, a look at YouTube.
  - [x] Browser identifier "Chrome": the same Chrome version as in the other two, so 151 in the user agent. Asked and done on 2027-01-01, `test/identity.ps1`.
  - [x] YouTube: the comment boxes that open don't work. Asked on 2027-01-01. Looked at that day with the engine of 0.1.1: the replies and the box for a comment open, by real clicks in the window; "Read more" opens too, tried in the engine alone. No cause was found in our code. While YouTube saves the choice in its cookie window (7 s in one look), that window covers the page and takes every click.
  - [x] White parts at the edge of the screen when scrolling up and down by a tiny amount, very fast. Found and fixed on 2027-01-01: `app/ahead.blood`, `test/jitter.ps1` (white in 3 of 3 rounds before, in none after).
  - [x] Reading view: only the text and pictures of an article, in a calm layout. Asked and done on 2027-01-01: `app/reader.blood`, `reader/`, `test/extras.ps1`.
  - [x] Blocks ads with a standard list (EasyList), on by default, with a switch in the settings and one for each site. Asked and done on 2027-01-01: `engine/pkg/net/blocking.blood`, `app/adverts.blood`. Looked at on CNN, Index, the Guardian and speedtest.net: the empty places of ads are gone. The ads inside YouTube's videos aren't blocked, and the list only gets newer with a release.
  - [x] Icons in the toolbar for a private window, and for turning ad blocking off: on this site, and everywhere. Asked and done on 2027-01-01.
  - [ ] "Let an agent control this browser", asked on 2027-01-01, before the release of 0.1.1:
    - A setting, off by default, with a clear warning: an agent can do anything the user can, and read the cookies that keep them signed in. The warning itself also says that text on a web page can trick the agent into misusing that.
    - When it's on, the engine starts with `--shared`. The settings show the address and the password to copy, new ones at each start, and the window has a clear sign.
    - A second shortcut, "Artery for agents", with a settings file of its own and no sign-ins.
    - To test: cookies, closing tabs and private windows with `--shared`; who sizes the page and answers dialogs; whether tabs that the agent opens show up; Playwright's agent server.
    - Three choices, asked on 2027-01-01: nobody; an agent may start a private window of its own and use that; an agent may use everything. "Artery for agents" opens that private window, so it needs no settings file of its own.
  - [x] Right after the engine build of 2027-01-01 13:21, fix `build-engine.ps1`, and `BUILD.md` to match. No extra engine build only to test this.
    - Decide "start from nothing" by what is in the files compared with the last good build, not by their dates. Test files don't count.
    - Keep the last good saved results until a new build succeeds. A failed build must not replace them.
    - Before a full build, run the code check without touching the saved results.
    - When the build stays paused for more than 2 minutes, say what is using the memory.
  - [ ] Linux before the release, asked on 2027-01-01: build 0.1.1, test it quickly in `artery-linux`, and pack it as an AppImage.
  - [ ] After these quick fixes: an installer, marked as a new version, 0.1.1 (at least the last number goes up with every installer). Asked on 2027-01-01.
  - **Stop here after that installer, until the user says to continue.** Asked on 2027-01-01. Nothing below starts before, helpers neither.
- [ ] **Batch 5: one network process.** Owns cookies, connections, the cache and the downloads. Steps in `docs/network-and-sandbox.md` (planned on 2027-01-01), three engine builds.
  - [x] Steps 0 and 1, and the rules for what a page may ask: branch `engine-network`, not merged yet.
  - [ ] Step 2: the network loop behind a socket, with the flag `--network-process`.
  - [ ] **Then move to the newest Blood Browser, before step 3.** Asked on 2027-01-01, in this order:
    - [ ] 1. The comparison test (last entry of this file), so that it shows what the merge breaks. First with the original as of `ce9af66`.
    - [x] 2. Fewer changes to the original's files, 2027-01-01: our own tests moved out of five of them. The AWS-LC choice can't be in one place: Blood lets only the main program or a test switch on a C part (tried: `service_wiring`), so every function and test names `awstls.Native`, 42 files for that alone. `merge/permission.py` takes it out before a merge and puts it back.
    - [ ] 3. Merge in a worktree and on a branch of its own, `merge/permission.py` helps; then all engine and window tests and the comparison.
  - [ ] After that merge about once a week, always to a version that passes its own tests, never in the middle of a big step.
  - [ ] After its own steps: video and sound are fetched through the network process too. The same cookies, cache and rules as the page, and the media process needs no internet access any more. Asked on 2027-01-01.
  - Decided, as in Chrome: a download goes on when its tab is closed. The network view for developers shows no cookie lines.
- [ ] **Batch 6: sandbox** for page processes, one more engine build. Same document.
- [ ] **Batch 7: video on the graphics card.** Decode it there, for less processor time and battery, above all in 4K. Normal decoding stays for when the card or its driver can't. Asked on 2027-01-01, after video goes through the network process (batch 5).
- [ ] After batch 6, or a page that was taken over can still act as another site: a new process for every move to another site; what sites store (localStorage, IndexedDB) goes only to pages of that site.
- [ ] Until batch 6 the README and the installer keep the warning not to sign in to anything important.
- Later, in no order: frames in processes of their own; `<video>` by the engine itself; less layout for each change; updates (a plan for the user first); screen readers and typing Chinese and Japanese; several windows of one program.

## Other open entries

- [ ] **YouTube stops after about 30 seconds** with "Something went wrong. Refresh or try again later.", also in the old versions. Looked into on 2027-01-01: our player is fine. Every answer of the video server says "protection 2" (proof still missing), and after about 30 s of video it only sends 123 bytes without video. The proof is made by YouTube's check for robots, which is not to be worked around. **Needs the user's decision**; not tried: signed in.
- [ ] Engine: a `<video>` with only `width:100%` was 150 px high. Fixed and tested on 2027-01-01 for the next build. Left: one that waits behind its poster still is, until it starts. Also left: the order of overlapping videos (`played_in` in `video_places.blood`: list them as they are painted).
- [ ] **Now, important,** asked on 2026-12-31, side by side with the Linux version. Shared code, built and tested on one system only:
  - [ ] **While scrolling, lines overlap in a strange way.** Must never happen. The same work as the urgent entry at the top.
  - [ ] **YouTube works fully, it is our demo piece:** it gets stuck while loading; scrolling past an edge has to work fully; then everything else a visitor uses. Done on 2027-01-01: its cookie dialog scrolls by itself and the page behind it stays still.
  - [ ] Some pictures don't load when scrolling down (perhaps try again a few times). The engine tries again since 2027-01-01 (`e753dcd`); still to be looked at on real pages.
  - [x] Enter doesn't start a search on chatgpt.com. Works since 2027-01-01, see the entry on `modulepreload` below.
  - [ ] A page's own right-click menu always comes before ours, on every site. A right-click on a YouTube video has to open YouTube's menu (loop, copy the address, ...). Ours is built and tested; still to be looked at on a real YouTube video.
  - [x] A switch for scripts, next to those for photos, audio and video. Done on 2026-12-31. On the branch `linux-window`, not on `main` yet.
  - [x] Copy and Paste in a right-click menu for all input boxes and for text of the page. Not in the title bar any more. Done on 2026-12-31. On the branch `linux-window`, not on `main` yet.
- [ ] **New name: Artery**, asked on 2027-01-01, with the user's own icon, and an installer. In the settings, the docs, PDFs and so on: "Artery (powered by Blood Browser)".
  - [ ] Still the old name: the pictures and the video in the README, the charts in `docs`, and `docs/artery-vs-chrome.pdf` (a new one is ready in `.work/artery.pdf`, to be looked at).
  - [ ] Once the scrolling works: a new installer, everything on `main` and pushed to GitHub, the branch deleted.
- [ ] Security audit of the browser, above all the code that connects the engine to AWS-LC. Asked on 2027-01-01; the review is done. Points 1 to 6 and 8 and the safe download names are fixed in the code of 2027-01-01 and tested by unit tests; 9 is batch 4. Cut-off answers and no check for revoked certificates stay as in Chrome.
  Report of 2027-01-01 (reading only, nothing exploited). AWS-LC connection: sound, no way found to get a false certificate accepted. What was found, as it was before the fixes named above:
    1. MEDIUM: two downloads that finish together: the first misses Windows' internet mark (`downloads.blood:43`, `file_work.blood:30`): one place for the path, make it a list.
    2. LOW/MEDIUM: memory used after it was freed when a player with two feeds closes (`media_feed.c:270`): join all threads, then free.
    3. HIGH/MEDIUM: a page can forge the player script's messages (`media_script.blood:18`, `media.blood:100`), so a foreign address goes out with cookies, or video covers the page: take page and frame from the engine; limit feed sizes.
    4. Suspected: FFmpeg may send cookies to another host after a redirect, or without encryption (`media.blood:113`, `media_source.c:47`): test with two host names.
    5. MEDIUM: any site can reach this PC and the home network (`--allow-private-networks` in `engine.blood:290`): only when the user went there.
    6. LOW: another program can take the engine's port first (`engine.blood:255`): let the engine choose (`--port 0`) and read it.
    7. LOW: cut-off answers without a length count as whole (`netio/conn.blood:640`); download names can hide their ending (`cdp_download.blood:56`); no check for revoked certificates.
    8. Linux: `ca_only` 1 for the system's certificates in `tls_aws.blood`, 0 only for added files; hide AWS-LC's symbols.
    9. Play videos in a process of its own with few rights: done on Windows on 2027-01-01, see batch 4. Linux: written, not run yet.
    10. A page from the internet could name a home address as a video, and the player fetched it. Refused since 2027-01-01 on Windows (`app/at_home.blood`). On Linux too (`app/media_home_linux.c`), tried there. A page at home with an internet name (some network drives) can't play its videos now.
- [x] chatgpt.com: Enter sends the message and the answer comes, tried twice with the engine of 2027-01-01 (two "hello" messages). All 113 files asked for with `modulepreload` can be imported. What cured it isn't known; one of that day's engine changes.
  - [ ] The answer came after 15 to 20 s, while an engine build was running. Look whether it is slow without that too.
- [ ] Say what the small picture of the whole page costs the engine (ms), and whether a third of the size is right.
- [x] **Linux uses the same things as Windows where possible**, asked on 2027-01-01: AWS-LC for encryption, with the same choice in the settings, and FFmpeg for video and sound. Done on 2027-01-01, all window and engine tests pass there.
- [ ] **Sign-in and private mode**, asked on 2026-12-31, after the current work (YouTube and Linux). Built and tested (`ccb6c09`), on the branch `linux-window`, not on `main` yet. Asked again on 2027-01-01: no option, just an icon or link to private mode, which is how it is:
  - [x] 1. Remove the "Stay signed in" switch from the settings. Normal windows always keep cookies, so one stays signed in after a restart, like in other browsers. This also applies if the switch was saved as off.
  - [x] 2. A private mode, opened with an icon or link (toolbar or tab right-click menu) and Ctrl+Shift+N. It opens a separate, clearly marked window that starts without the saved cookies. When it closes, it leaves no cookies, open tabs or other traces on disk.
  - [x] 3. A "Clear cookies" button in the settings, which signs out everywhere. Ask before clearing.
  - [x] 4. On Linux, encrypt the saved cookie file, as on Windows. Tested with a stand-in for the system keyring only.
  - [x] With GNOME's real keyring on Linux (`linux/key_test.sh`, `test/signed_in.ps1`), 2027-01-01.
  - [ ] Linux: who cancels the keyring's dialog gets a new key in a file, and the next close writes over the cookies that the old key locked. Keep them instead.
- [ ] **Again and again: our engine code almost like a plugin**, asked on 2026-12-31. Every now and then, best right before an engine build, do a round that moves our code out of the original engine files into files of our own and leaves only small hooks, so that newer engine versions are easy to merge. Only where that makes sense, not for the number alone. Scripts in `merge/` help with a merge: `permission.py` takes the AWS-LC permission out of about 300 original lines before it and puts it back after. Count before and after with `git diff --diff-filter=M --shortstat ce9af66 -- engine`. 2026-12-31, before the first round: 1,064 added, 443 removed.
- [ ] **Closer to a browser for every day**, without very big engine changes, asked on 2026-12-31. How the parts fit together may change where that makes it more reliable. Engine changes stay moderate, no rewrites: at most 5,000 changed lines in files the original engine version has (pull request 303, `fc07dc5`), better far fewer. New code in files of its own doesn't count and has no limit, so put it there where that makes sense. On 2026-12-31: 1064 added and 443 removed. Count again with `git diff --diff-filter=M --shortstat ce9af66 -- engine`. After the video controls, the scrollbar and copy and paste. The engine already has the commands for the ones marked (E).
  - [x] Downloads (E): to the Downloads folder, with progress, and never opened by themselves
 (a whole download is held in memory while it runs)
  - [x] Questions from pages (E): alert, confirm, prompt, "leave this page?"
  - [x] Choosing a file to upload (E)
  - [x] A page that can't be opened says why, in plain words, with a button to try again; a crashed page too
  - [x] When the engine itself ends, start it again and open the tabs again
  - [x] Tabs come back after a restart
 (a setting, off at first; `app/last_tabs.blood`)
  - [x] Zoom with Ctrl and + - 0, or Ctrl and the wheel. Each tab has its own
  - [x] Find in page with Ctrl+F
  - [x] Print to PDF (E)
 (Ctrl+P, into the Downloads folder)
  - [x] Staying signed in after a restart, only if the user turns it on (cookies are private data on the disk) (`app/signed_in.blood`: off at first, cookies encrypted by Windows for this user, only those with an end date) Replaced since: always on, without a switch.
  - [x] A fast installer, asked on 2026-12-31. After the next engine build, so it packs the newest version.
- [ ] Engine: with eight big pages at once some fail with "network worker could not initialize page": the network part does not answer `BeginPage` within 2 s (`engine/pkg/netio/worker_io.blood`, `next_page`). 4 of 50 pages on 2026-12-31, none in Chrome. Tried on 2026-12-31: with a limit of 10 s it fails after 10 s, so the network thread never answers at all; a longer limit is no cure. Repeat with `.work/perpage.mjs … many` (1 to 3 of 50 pages).
- [ ] CNN's menu (US, World, Politics, ...) stays hidden in some rounds, with and without ad blocking. A script of the page ends there with "Script execution timed out". Seen on 2027-01-01.
- [ ] Engine: CNN takes 5.2 s of one core, Chrome's window 1.6 s. 3.8 of 6.5 s are styles computed again while scripts run, over 2 s of that because of changed attributes ("why attr | beside").
- [ ] Window: it kept 796 MB with ten tabs when FFmpeg was there, 208 MB in an earlier run without it. Suspect: a video on GitHub's homepage.
- [ ] Compare times the way Blood Browser does (`test/times.mjs start|small-on|small-off|big-on|big-off`), with the charger plugged in and no other Artery open: their small pages and our big ones, photos on and off, a line for the engine alone. Then the ten tabs again with the engine-only column, and the results into the README.
- [ ] GitHub's engine build fails: the compiler there refuses 24 definitions that the local build accepts.
- [ ] Linux: the window needs wgpu-native v29 (15 MB), font headers (1.2 MB) and an engine for Linux, all downloaded; the user approved every download needed to make Linux the same as Windows (2027-01-01). WSL Ubuntu first, then a small Debian without a Vulkan driver.
- [ ] Test in WSL (Linux), Ubuntu only. The user allowed WSL for this on 2026-12-30; other systems there stay untouched. The compiler on Windows can write Linux code (`--target x86_64-unknown-linux-gnu --emit ir`), a tiny program needs only the C library then. `app/media_linux.c` is written, not compiled yet.
  - [ ] Test that it is the same on Linux as on Windows, asked on 2026-12-31: the same checks on both, pictures side by side, and a list of what differs. The user allowed the downloads (about 30 MB) that day.
  - Use a current Ubuntu version, asked on 2026-12-31: a second one; the older one stays untouched.
  - Rule, asked on 2026-12-31: as little difference as possible between the Linux and the Windows code. One code for both, Linux-only parts small and in files of their own, only where the system really differs.
- [ ] **Next engine build**, collect first:
  - `hang.mjs`: endless calls (4.7 s) and heavy text work (6.5 s) still hold up leaving a page. The change for it (`LONG_NATIVE`) is built in, but has no effect. On YouTube the old page can hold up the next one for 5 to 9 s, probably for this reason (`.work/again.mjs`, about 1 in 6 with six engines at once).
  - A picture of a large page takes about a second while it loads (telex.hu), as the whole page is laid out again. The window asks for fewer then (`app/pace.blood`), which is only half a cure.
  - Memory: names in functions that never run are kept, about 7 bytes per byte of script; script text is held twice.
- [ ] An address typed one second after opening a tab was lost once, while YouTube played and the PC was on battery.
- [x] See-through pictures over a video are blended with it, YouTube's channel sign too: `app/see_through.c`; 2027-01-01. Exact for black ones; coloured ones are up to about 50 of 255 off, as the graphics card blends light and not values.
- [ ] Try HLS video on a real page. A smaller FFmpeg, its files take 122 MB (needs a download: ask first).
- [ ] Find out why one test window stopped responding to the scroll test on 2026-12-30 (seen once, not reproduced in 153 bursts of scrolling).
- [ ] YouTube in the real window took 1.6 s in one round and 12.5 s in the two others (`test/windows.mjs`, recorded pages, new tab). Find out why.

## Earlier notes, now part of the plan

Kept for their details. The scrolling fix and the pictures through shared memory in them are built and in the saved version.

- [ ] **URGENT: scrolling tears badly (lines shifted against each other, worse than without vsync) and is slow** in the Artery installer of 2027-01-01 01:50. The rule: **scrolling must always be fast and correct, even while a page loads or runs scripts.** Test on telex.hu and on YouTube with a music clip and lots of comments, from the first moment of loading on.
  - Rules, asked on 2027-01-01: for **all** pages, not only telex.hu; rather show a picture that hasn't loaded, or an empty spot, than let scrolling stop; also while loading and while scripts run. Tested on telex.hu and a YouTube music clip with lots of comments.
  - Found with a film of the window: a hidden or see-through header was held in place (torn lines), then the window took the page for one that can't slide and waited for the engine at every turn (slow); parts of the page weren't fetched while the wheel turned.
  - [ ] Engine: only what is really painted stays in place (`paint/still.blood`), a code for every 64 points of the page (`paint/rows.blood`). Window: `rows.blood`, `ahead.blood`, never waits.
  - [ ] A test page of our own with all of it: a header that hides, text that shifts while loading, busy scripts, endless comments.
- [ ] **Together with the scrolling fix, in the same engine build (decided on 2027-01-01, as full images are needed): page pictures through shared memory** instead of JPEG, base64 and JSON over the local connection. Asked on 2026-12-31. Rules of 2027-01-01: full, uncompressed pictures; **no JPEG and no other second way**, neither for the page nor for the strips nor for the small picture: shared memory on Windows **and** Linux, each with its own proper means, no strange workarounds. When there is no memory for it, the window says so; when in doubt, do it like Chrome. The engine stays a process of its own, and commands and events stay on the connection. All engine changes in one build, with the memory limits, checked for mistakes before.
  - [ ] 0. Measure first (about a minute): telex.hu, Wikipedia and a YouTube video, ms per picture for drawing, comparing (hash), JPEG, base64/JSON, sending, decoding, upload. Only for the comparison before and after: it is built whatever the numbers say (2027-01-01).
  - [ ] 1. Engine: `"shared": true` for `Page.startScreencast`; without it nothing changes. One block per tab with 3 slots, so the engine never writes what the window reads. Premultiplied RGBA at the window's real pixel size; another size gets a new block with a new name. The event `screencastFrame` comes without `data`, but with block name, slot, width, height, row length, picture number, changed area, and the scroll and still-parts metadata. The window's acknowledgement names the slot it is done with, only then may it be used again. No free slot: skip the picture, never wait. Find out which process draws and which one talks to the window; the one that draws writes straight into the block.
  - [ ] 2. Security: random names nobody can guess, access for the current user only, read-only for the window. The window checks width, height, row length and slot against the block's real size before it reads, because a page process could be taken over.
  - [ ] 3. Video: a see-through hole where a video shows that the window plays, with the page's controls drawn over it in the normal order. The window puts the video under it: result = page + video * (1 - page alpha). Replaces the mask and the list of boxes. Posters show until the video has a picture. Also in frames.
  - [ ] 4. Window: map the block, copy the picture (or upload it directly), acknowledge at once. Upload only the changed area if the UI library allows it. When it fails, the window shows a clear message.
  - [ ] 5. Strips for scrolling (`Page.captureScreenshot`) the same way, and the small picture of the whole page too.
  - [ ] 6. Windows (`CreateFileMapping`, `MapViewOfFile`) and Linux (a sealed `memfd`, opened through `/proc`), each in one small file.
  - [ ] 7. Tests: right pixels; blending with half see-through controls; another size while pictures come; a closed tab and a crashed page leave no memory behind; a clear message without memory; wrong sizes are refused. Then all window tests, and a table of speed, processor use and memory before and after.
- [ ] **Files are replaced safely**, asked on 2027-01-01, before the next release. Settings, cookies, open tabs and what pages store are written straight over the old file, so a crash or power cut at the wrong moment can destroy them (`main.blood`, `signed_in.blood`, `last_tabs.blood`, `stores.blood`). Write a new file beside it, then swap it in, in one place for all of them. Small, window only.
- [ ] **Two open windows overwrite each other's data**, asked on 2027-01-01. Each has its own copy of the cookies and of what pages store, and the last one to write wins, so a login can disappear. One owner for the data, or one program for all normal windows. Test: sign in to different sites in two windows, close both, both logins are there.
- [ ] **Lay out and draw only what changed**, asked on 2026-12-31. For the engine build after the video controls.
  - Now: every new picture is drawn whole (telex.hu 179 ms, YouTube 265 ms, Wikipedia 43 ms), and while a large page loads the whole page is laid out again (telex.hu 65 ms per picture, about a second per complete layout).
  - First find out what the engine can already reuse: `layout/update.blood` keeps boxes (`Retained`), `css.Styles.local_edit` marks one changed subtree, `paint.Cache` keeps the scene.
  - Layout: count how often a change ends in a complete layout and why, then widen the cases that don't.
  - Drawing: compare the new scene with the last one, draw only the rectangle that differs into the kept picture, and tell the window that rectangle. Fits the shared memory plan, whose slots can keep the last picture.
- [ ] **Better design of the browser: all of this**, asked on 2027-01-01, after the current batch (scrolling and shared memory). Line counts are quick guesses. Only changed lines in original engine files count toward the limit of 5,000; new code goes into files of its own. In this order, rendering and scrolling first (asked on 2027-01-01):
  - [ ] 1. Saved paint list: complete, and safe to hand to another thread. First check whether the scene in `paint.Cache` can be used for it; likely trouble: pictures, fonts, scrolling boxes.
    - Looked up on 2027-01-01 (reading only): all painting goes through `paint.Device` (`paint/display.blood`), which can already record (`Draw`, for PDFs). The scene in `paint.Cache` only borrows from the page, so it can't go to another thread; the recorded list can. To record for the screen it still lacks: blending and fixed strokes, glyph masks (`text.blood`), tiles (`background.blood`), coloured glyphs, patterns (`servers.blood`), `copy_backdrop` (`render.blood`). Pictures go in by number, with a store of their own that both threads read.
  - [ ] 2. **Drawing thread:** draws strips from that list, also while scripts run, so that scrolling never waits for a script. With 1 about 1,000-2,000 changed, 2,000-4,000 new. What a script is still changing, and pages that handle the wheel themselves, can still wait, as in Chrome.
  - [ ] 3. Redraw only what changed: the entry "Lay out and draw only what changed" above. About 300-800 changed, 500-1,200 new.
    - Looked up on 2027-01-01: for the picture on screen this is there (`paint/again.blood` draws only the parts that differ). Left: the walk over the whole page before it, and layout.
  - [ ] 4. Window: put the picture together on the GPU when there is one. Strips stay there as textures and are only moved. Through wgpu, not Vulkan directly, so that Windows and Linux share the code; without a GPU as today. First check whether Blood's UI library can keep and move several textures. Drawing the page itself (text, shapes) stays on the processor for now. It should also end that a small change copies the whole picture, about 7 MB at a normal window size (`moved` in `patch.blood`).
  - [ ] 5. Video as a see-through hole in the page with the video under it, so that nothing is painted twice: step 3 of the shared memory entry at the top. About 100-200 changed, 100-200 new.
  - [ ] 6. Window: messages and saving files on threads of their own, so that a slow disk or a large message never makes it stutter. 300-500 lines.
  - [ ] 7. **One network process for all pages**, like Chrome (asked on 2027-01-01). Now every page process gets the whole cookie list (`share_cookies` in `cdp_storage.blood`) and seems to do its own networking, so a page that is taken over could read the logins of other sites. The network process keeps the cookies and gives a page only what its site may use. The sandbox needs it, and it may cure "network worker could not initialize page". About 1,500-3,000 lines in all; how many of them change original files is not known yet.
  - [ ] 8. Sandbox for page processes, on Windows and Linux: no files, no network, few system rights, like Chrome. Looked at on 2027-01-01: on Windows they only end together with the engine (`win_roots.c`), on Linux there are a few limits (`worker_limits` in `worker.blood`); nothing found that blocks files or the network. After the network process. About 50-150 changed lines, 250-650 new.
  - [ ] 9. Disk cache in the network process, shared by all tabs and kept after a restart (asked on 2027-01-01). Now in memory only, up to 64 MB, apparently for each page process. The engine has a `cache_dir` setting that the window does not use: look at that first. Private windows write nothing to the disk.
  - [ ] 10. Downloads go to the disk piece by piece instead of being held whole in memory and passed on as text. About 50-100 changed, 100-200 new.
  - [ ] 11. Video data (MediaSource, YouTube) through shared memory instead of base64 in JSON. About 50-100 changed, 150-300 new.
  - [x] 12. FFmpeg in a locked-down process of its own (also number 9 of the security audit), Windows, 2027-01-01. Test: `test/media_process.ps1`.
  - [x] The same on Linux (`media_box_linux.c`, `media_guard_linux.c`), 2027-01-01.
  - [ ] 13. The engine provides `<video>` and `<audio>` itself and talks to the window directly, in place of our script in every page, which pages can see, change or break. Best together with the video steps above. Size not guessed yet.
  - [ ] 14. A process of its own for frames from other sites, like Chrome. They appear to share the process and the script engine of the page around them (to be confirmed), so a frame that breaks out could reach that page's data. A large redesign, after the network process and the sandbox.
  - [ ] 15. IndexedDB kept after a restart, like localStorage: locked on the disk, cleared with the cookies, nothing from private windows.
  - [ ] 16. Automatic updates, so that security fixes reach people quickly. First a plan to show the user: where updates come from, how they are signed.
  - [ ] 17. Check screen readers, and typing Chinese and Japanese: nothing found for them in the window's code; see first what Blood's UI library does.
  - Helpers, said on 2027-01-01: Opus 5.6 (high) may be started where needed; Fable for what is extra difficult, mostly planning, **on that day only**.
  - Testing, said on 2027-01-01: early versions get a quick check only (it starts, shows pages, scrolls right, unit tests). All tests, films and time comparisons come once the big refactors are done; the installer and the push to `main` after those.
  - Measure scrolling briefly before and after each step, on telex.hu and on YouTube with lots of comments, also while they load.

## Done

- [x] What pages store (localStorage) was gone after a restart, so telex.hu asked about cookies every time. Every update by the setup file deleted `cookies.dat.pages`, and it was only saved every 15 s. Fixed on 2027-01-01; `test/telex_again.ps1`: refused once, not asked again after two restarts.
- [x] Links can't be clicked while find in page (Ctrl+F) is open. Reported on 2027-01-01. Two causes: the box lay over the whole page, and while the page slides, a click on something that stays in place (a header, a fixed button) was sent to the wrong height. Test: `test/find.ps1`.
- [x] **Black lines over videos while scrolling**, reported on 2027-01-01. The video was rounded to another row of pixels than the page around it (`media_rects` in `app/media.blood`). Test: `test/edges.ps1`, 7 of 83 pictures with a line before, 0 of 74 after. Built on 2027-01-01, in the next installer.
- [x] A link that opened no new tab in some runs of `test/tabs.ps1`, found on 2027-01-01. Not the browser: the PC's own pointer crossed the window while the test held the button, which is a drag. The test clicks in one go now.
- [x] **The overall design of the browser is reviewed**, not only single bugs, asked on 2027-01-01. Three goals: **correct, responsive, secure**. The engine stays close to the original Blood Browser where possible. Then this list is rewritten around the design, and it is built. Done on 2027-01-01: `docs/design.md`.
- [x] A good version saved before the big changes, asked on 2027-01-01: `saved/2027-01-01-before-big-changes`, git tag `artery-2027-01-01-before-big-changes`. The one before it: `saved/2027-01-01-0315`.
- [x] The icon is the home button too, and the window's colours are less red-only: turquoise from the icon beside it. Asked on 2027-01-01. Chosen: design 3, quiet grey with turquoise for the star, the loading line and the switches. Done on 2027-01-01.
- [x] **Urgent:** the page's own buttons over a video (YouTube's player) can't be seen, also when they are see-through. Asked on 2026-12-31. Quick fix first: the engine paints a played video black and white and sends how much shows through (`paint/video.blood`, `cdp_video.blood`). Step 3 of the next item replaces it.
- [x] **Scrollbar for the whole page**, in the window only (`app/scrollbar.blood`), asked on 2026-12-31. No engine build.
  - [x] Look, like Windows 11 and Chrome: laid over the right edge, takes no width. At rest a thin rounded handle, about 6 px wide, 3 px from the edge, no track, no arrows. Mouse within about 14 px of the edge: widens smoothly to about 10 px, with a faint track. Half see-through grey that shows on light and dark pages, stronger under the mouse, stronger again while dragging. Handle at least 32 px long. Fades out about 1 s after the last scroll or mouse move over the page, comes back with either. All sizes follow the screen's scale.
  - [x] Dragging moves the page at once, with the rough picture until the sharp one comes, also when the mouse leaves the bar or the window. A click on the track moves one screen, holding repeats. Nothing on the bar reaches the page, everything beside it does. Hidden when the page fits and while a video is full screen. When the page grows while it loads, the handle doesn't jump during a drag. Each tab has its own state. Drawn again only when something on the bar changes.
  - [x] Unit tests: size and place of the handle, dragging to both ends, very long pages, pages that don't scroll. Window test: drag to the middle and the end, click the track, and the page gets none of it. Pictures on a light and a dark page: at rest, under the mouse, dragging.
- [x] A right-click on the icon opens a small menu with "Use current page as homepage" instead of doing it at once. The empty page gets a nicer look, and the homepage is shown by its name or short site name, never as a raw link. Asked on 2026-12-31. Window build only.
- [x] **Scrollbars inside pages** (menus, chats, code blocks), with the next engine build, asked on 2026-12-31: the same look, painted by the engine, draggable. Respect `scrollbar-width` (auto, thin, none), `scrollbar-color` and `::-webkit-scrollbar { display: none }`. Sideways bars too, also for a page wider than the window.
- [x] **Before a release:** the task manager shows only the script data of a tab, so the tabs don't add up to the total. The engine has to name the process of each tab (`Blood.processes`; the window handles it already), then a tab shows its full memory. Asked on 2026-12-31. Done on 2026-12-31: each tab has its own process there, and the numbers are those of Windows.
- [x] **Before a release:** debug scrolling, asked on 2026-12-31: long real pages up and down, slow and fast. Known: a side bar on Wikipedia shows twice for a moment when scrolling up quickly, and one test window stopped answering the scroll test on 2026-12-30. Done on 2026-12-31: the strips no longer hold what stays in place. Filmed on Wikipedia for 10 s and measured in six ways of scrolling (`test/scroll.ps1`): the side bar is never there twice, nothing torn, no jumps back. The window that stopped answering is still an item of its own below.
- [x] Going from one heavy site to the next left the page white: pieces of the next page that came while the old one said goodbye (`pagehide`) were thrown away. Fixed in `cdp_nav.blood` and `win_popup.blood`; tests `test/leave.mjs` and `test/next_site.ps1`. Installed on 2026-12-31.
- [x] Task manager (from the title bar's right-click menu and the settings): memory, processor use and load time of every tab. The same menu switches photos, audio and video. Test: `test/menus.ps1`.
- [x] Settings and favorites laid out anew: labels on the left, checkboxes; the star inside the address bar, a favorites button with a list to open, rename and remove. Tests: `test/marks.ps1`, `switches.ps1`.
- [x] A right-click menu on pages and tabs, without Inspect. Test: `test/menus.ps1`.
- [x] A PDF with all results of the comparison and charts, when the measuring is finished (asked on 2026-12-31).
- [x] `test/telex.ps1` still ends with the cookie window open, though refusing works by hand after a few seconds. Done on 2026-12-31: a click before the partner list has loaded does nothing, so the test clicks again.
- [x] Settings: switches for photos, audio and video. Test: `test/switches.ps1`.
- [x] Scrolling up quickly on Wikipedia shows its side bar twice for a moment (a bar that stays in place is drawn into a strip). Done on 2026-12-31, see above.
- [x] `test/telex.ps1` waits 25 s for the cookie window, too short on battery. Six quick clicks on telex.hu aren't measured with the newest window. Done on 2026-12-31: a click in the moment when the next page has nothing on it is lost, as in Chrome; the test now asks that the next click works.
- [x] YouTube plays (`MediaSource` in the window), 2026-12-30. Test: `test/pieces.ps1`.
- [x] Memory with 10 tabs: 4,985 MB at first, now 2,563 MB, Chrome 2,175 MB. With the six sites that are the same for both 2,007 against 1,542 MB. Hidden tabs rest (`test/rest.mjs`).
- [x] AWS-LC, TLS 1.2 and 1.3, on by default, with the built-in code as the other choice in the settings.
- [x] Tab names stay on one line. Quick clicks never show an empty page (waits 0.5 s before it believes a page is empty).
- [x] Engine with the JavaScript fix built (20:25, from an empty folder), tested: `serve.mjs` 0 failed; `hang.mjs` 20 failures before, now 2 (endless calls, heavy text work).
- [x] The guard only pauses and asks, tried with a stand-in program; no fixed cap; lets a build that is down to 1 GB run until 700 MB. `progress.cmd` shows steps, usual times, memory, pauses.
- [x] Build strategies measured, see `BUILD.md`. The biggest group of functions that call each other has 1,463 members, below the limit of 4,096, so `REPLAY_RING_LIMIT` stays as it is.
- [x] Bookmarks (star, bar, Ctrl+D) and the settings panel: built, tested and installed on 2026-12-30.
- [x] Bring the window's code within the guidelines in CLAUDE.md (functions up to 30 lines, files up to 400). Done on 2026-12-31.
- [x] Three buttons for the browser identifier: Artery (the default), Blood Browser and Chrome, with the full text in small letters below. Always the system it really runs on. Asked on 2027-01-01. Done on 2027-01-01 (`.work/identity.patch`), tested on Windows; on Linux with its next build.
- [x] Later: a setting for the browser identifier (user agent) that pages see. Default: the engine's own, as now. The other choice: the one the Chrome installed on this PC sends. Asked on 2026-12-31. Done on 2026-12-31.
- [x] The homepage setting: a field to type the address in, with "Use this page" beside it. Asked on 2026-12-31. Done on 2026-12-31.
- [ ] **Comparison test: the original Blood Browser engine against ours, on the same pages.** Asked on 2027-01-01, first for the end, then for before the move to the newest Blood Browser (batch 5). A tool for us only, not a mode in Artery. To see whether a bug is ours or the original's, and to make later engine updates easier. The engine and the window aren't changed for it.
  - [ ] 1. The original engine, built once from the engine folder as of commit `ce9af66` (Blood Browser with the Windows port, pull request 303, `fc07dc5`). First check that it has no changes of ours that affect behaviour; if it does, name them in the results. In a git worktree of its own, with the engine job lock and the memory guard, alone. The exe goes to `.work/engine-original/`, never committed.
  - [ ] 2. `test/compare.mjs`: both engines without the window, only standard DevTools commands that both know, none of ours (`Blood.*`, shared pictures, strips), PNG pictures for both. Our own test pages and a few recorded ones from `.work/pages.json`, so that the internet makes no difference; same window size and settings.
    - For each page: loaded or failed, the title, the visible text, console errors, the share of pixels that differ.
    - Each engine runs twice: what differs between two runs of the same engine is noise and doesn't count.
    - One line for each page: same, different, only ours fails, only the original fails. For pages that differ, both pictures and one of the differences in `.work/compare/`.
    - About a minute for everything, pages side by side without overloading the PC, a time limit on every page; it ends only the programs it started.
  - [ ] 3. Results: differences made on purpose go into a short list in the test, each with its reason, so that new ones stand out. "Only ours fails" goes into this TODO as a bug of ours, "both fail" is noted as one of the original. Nothing is published or reported to Blood Browser without asking the user.
  - [ ] 4. Finish: as in CLAUDE.md (short functions, files under 400 lines). A few lines in `BUILD.md`: how to run it, and how to renew the original engine for a newer version. Show the user the table and a few pictures of pages that differ.
- [ ] For later, asked on 2027-01-01: zooming seems to work the wrong way round. Look at Ctrl with the mouse wheel (`App.page_input`, `app/input.blood`: `dy > 0.0` makes the page larger) and at Ctrl with + and -. Like Chrome: wheel away from the user or + is larger, towards the user or - is smaller.
- [ ] For later, asked on 2027-01-01: two rare faults at the start of https://video.blender.org/w/pAQiVCgv2CsLg79KKXUoMw, each seen once in five runs on a busy PC. The user has not seen the white blocks.
  - White square blocks for a moment in the very dark first pictures (`.work/white-blocks.png`). FFmpeg shows the same pictures right, also when it scales them to that size bilinearly, as `app/media_draw.c` does. So look at what Artery does with them. First film the start several times and count.
  - The video had not started 12 seconds after the click that closed the side menu. In the other runs it started within about two seconds.
- [ ] **For later: fix arbitrary limits**, asked on 2027-01-01. The rule: the window never limits the engine, and like Chrome where in doubt. The first three need an engine build, so they go into one.
  - [ ] A page's request over 64 MB fails (`max_body`, `engine/pkg/net/protocol.blood`, from Blood Browser). Breaks real pages, so first. Also noted at speedtest.net above.
  - [ ] A script that runs 20 s without a break is ended (`task_ms`, `engine/pkg/engine/web/host.blood`, ours; a guess, not measured). Rather ask "This page is busy: wait or stop?", like Chrome. Leaving or loading again still ends it at once.
  - [ ] IndexedDB: 8 MB (from Blood Browser; `docs/design.md` kept it as a known gap). Too little for web apps that work offline.
  - [ ] What sites keep is saved up to 64 MB for each kind, all sites together (`PART_MOST`, `app/sites.blood`, ours). Beyond that the newest isn't saved, and nobody is told.
  - [ ] Memory for one page: 1.5 GB, the most the engine allows (`PAGE_MEMORY`, `app/engine.blood`; `MAX_PAGE_LIMIT`, `engine/pkg/engine/js/call.blood`). See whether heavy web apps need more.
  - Looked at and fine: tabs at rest, 512 MB of cache on disk, 3 tries for a lost picture, 3 restarts of the engine in a minute.
- [ ] With the next engine build: `adverts` of `Host` isn't lent to the heap of a frame (`host_lend.blood`), so a picture blocked by a script there may leave a placeholder. The test "lending the page's state to a heap" fails because of it. Found on 2027-01-01.
- [ ] On Linux, where the letters are wider, two lines of the settings are still cut off with "...": the one about encryption, and the first warning about agents. On Windows they fit since 0.1.4. Found on 2027-01-01.
- [x] Asked on 2027-01-01, for 0.1.4: the window opens at about two thirds of the screen and well placed, not larger. Windows and Linux.
- [x] Asked on 2027-01-01, for 0.1.4: the AppImage can put Artery into the menu of the desktop (and take it out again).
- [ ] The engine's `pkg/app` tests have not been run with the engine of 0.1.3 and 0.1.4. Left out for 0.1.4, as the user chose on 2027-01-01: in one go they grew to 33 GB and had to be stopped without a result. Run them in smaller parts (`test-engine.cmd pkg/app -k word`) when the PC has memory free, before the next engine goes out. Also once more, with more memory free: the two tests of `pkg/engine/web` that ran out of their 30 s, "small pages that paint the same place again and again" and "ten thousand finished animations".
- [ ] Asked on 2027-01-02: separate mouse cursors, like Chrome: a hand over links, a text beam over text and text boxes, and so on for the other values of CSS `cursor`. The engine's styles know `cursor`; no code in `app/` that sets one was found. Windows and Linux.
- [ ] Asked on 2027-01-02: bring the network work over from the old folder, cleaned up and adapted to this repo, tested, then push it to GitHub.
- [ ] Asked on 2027-01-02: fix the white lines and the low resolution that show while scrolling. Earlier work on it: `app/ahead.blood` and `test/jitter.ps1` (white parts at the edge), the drawing thread, and the rough picture until the sharp one comes.
- [ ] Asked on 2027-01-02: fix the YouTube checks. Not yet clear which: probably "Something went wrong" after about 30 seconds, where YouTube wants a proof (see "YouTube stops after about 30 seconds" above), or its "confirm you're not a bot". Find out why Artery sets it off; no way around the check.
