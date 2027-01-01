# <img src="../icon/artery.svg" alt="" width="36" align="center"> Artery (powered by Blood Browser)

A super simple browser window for Windows and Linux around the [Blood Browser](https://github.com/context-dot-dev/blood-browser) engine. No Chromium.

![Artery playing Big Buck Bunny](playing.webp)

*Big Buck Bunny, © 2008 Blender Foundation, CC BY 3.0*

Start `dist\Artery.exe`, or pass an address: `dist\Artery.exe example.com`. To install it, build `dist\ArterySetup.exe` with `python installer\package.py`: one file, installed in about a second for the current user, and removed again from Windows' list of apps. On Linux it's one file as well, `Artery-x86_64.AppImage`: make it executable and start it. Its settings, cookies and cache are in `~/.config/artery`.

| Key | Does |
|---|---|
| Ctrl+L | Edit the address |
| Ctrl+D | Add the page to the favorites, or remove it |
| Ctrl+T, Ctrl+W, Ctrl+Tab | New tab, close tab, next tab |
| Ctrl+Shift+N | New private window |
| Ctrl+R, F5 | Reload |
| Alt+Left, Alt+Right | Back, forward |
| Ctrl+C, Ctrl+V | Copy from and paste into the page |
| Ctrl+F | Find in the page |
| Ctrl++, Ctrl+-, Ctrl+0 | Larger, smaller, normal size |
| Ctrl+P | Save the page as PDF |

**This is a prototype. Don't sign in to anything with it.** Encryption goes through AWS-LC, Amazon's widely used library, but nobody has checked the rest of the browser for security.

Video and sound play, also on YouTube. Downloads go into your Downloads folder, and pages can ask for files to upload. You stay signed in after a restart: the cookies, and what pages store, are kept encrypted, on Windows for your account, on Linux with a key in the desktop's keyring. "Clear browsing data" in the settings forgets all of it, empties the cache and signs you out everywhere. The settings can also bring back the tabs of last time.

A private window (Ctrl+Shift+N, or right-click a tab) is purple. It starts signed out and leaves no cookies and tabs behind. What you download and add to the favorites stays.

The Artery icon opens your homepage. Right-click it to make the page you are on the homepage; the star in the address bar adds it to the favorites. The ribbon button lists the favorites, to open, rename or remove them. All of it is kept in `settings.json` next to the program.

Adverts are blocked with [EasyList](https://easylist.to/), a standard list. The shield in the toolbar switches that off for the site you are on, or everywhere, and the settings have it too. It doesn't stop the adverts inside YouTube's videos.

What you type in the address bar and isn't an address can be searched for with DuckDuckGo. The first time Artery asks whether it may; until you allow it, such words stay on your computer. The settings switch searching on and off.

The button with lines opens the reading view: only the text and pictures of an article, in a calm layout. Press it again to go back to the page.

**An agent can use this browser.** "Artery for agents" in the start menu, or `Artery --agents`, opens a private window for it, without your sign-ins and tabs, which is always open to agents and writes its address to `agent-address.txt` next to the program while it's open. Your usual window is closed to them unless you switch that on in the settings. The agent can then do anything you can, and read the cookies that keep you signed in, and text on a web page can trick it into misusing that. Switching it on or off applies at once: the open pages load again, and after switching off the old address is worthless. The settings show the address with the password, new each time, for tools that speak Chrome's DevTools language. While agents may use a window, its tab strip is brown and says "Agent access".

Right-click the title bar for the task manager, which shows memory, processor use and load time, and to switch photos, audio and video off or on. The settings have the same, and a field for the homepage. There you can also choose what pages are told this browser is: Artery, Blood Browser, Chrome or Firefox. The settings show the full identifier, which always names the system it runs on, Windows or Linux. Right-click a page, a link or a tab for its own menu.

## How it works

- `app/` is the window, written in Blood with its official `ui`, `http` (WebSocket) and `image` packages.
- `engine/` is Blood Browser with the unmerged Windows port (pull request 303, commit `fc07dc5`). Our own code is in files of its own as far as possible, so newer versions of the engine can be merged later. `git diff --diff-filter=M --shortstat ce9af66 -- engine` counts the original lines we changed.
- The window starts `engine\blood-browser.exe serve --cdp` with a random token, on a local port that the engine picks. Commands and input go over that connection. The pictures of a page are whole, unpacked pixels in memory that the page's process lends to the window, as in Chrome: nothing is lost, and there is no JPEG.
- Scrolling doesn't wait for the page: the window keeps it as tiles, nearest first, which a thread of their own in the engine draws, also while a script keeps the page busy. A small picture of the whole page fills in where a tile isn't ready. Headers and side bars that stay in place are left out of the tiles; the engine lists them with every picture, and the window keeps them still.

## Speed and memory against Chrome

Measured on 2026-12-30 and 31 on one laptop. Blood Browser is the engine, without a window; Artery is this window with Blood Browser inside it. The first four rows time Blood Browser alone, the last three Artery.

| | Blood Browser or Artery | Chrome |
|---|---|---|
| Start to the picture of a small page | 113 ms | 777 ms |
| Small pages, scripts and photos on, 8 at once | 580 a second | 16 a second |
| Big pages, scripts off, photos on, 8 at once | 118 a second | 6.2 a second |
| Big pages, scripts and photos on, 8 at once | 3.3 a second | 3.3 a second |
| GitHub's homepage in the real window | 2.2 s | 1.0 s |
| CNN's homepage in the real window | 7.4 s | 1.9 s |
| 10 popular sites in 10 tabs, at rest | 3,634 MB (3,045 without the FFmpeg files) | 1,719 MB |

So the engine is far ahead on small pages and with scripts off, and level on big pages with scripts when many load at once. In daily use with large sites, Chrome is quicker and takes less memory. Of 900 loads of big pages with scripts 43 failed; in two smaller checks all failures were ours. The ten tabs were measured once each; Reddit asked Chrome to prove it's human and eBay gave Artery an error page.

Measured again on 2027-01-01, after the drawing thread, the cache on disk and the video process came (Chrome in brackets, where it was measured too): start 141 ms (1,289), small pages 545 a second (16), big pages with scripts 2.8 a second (3.4), 10 tabs at rest 2,924 MB. So the ten tabs take a fifth less than before, and big pages with scripts load about 15 % slower.

To repeat it: `test\times.mjs` (engine only), `test\windows.mjs` (real windows), `test\tenpages.ps1` (ten tabs), then `python test\report.py out.pdf`.

A tab that isn't on screen rests: its timers run once a second, its animation stops, and it gives memory back, unless it plays something.

## Video and sound

The window plays them itself with [FFmpeg](https://ffmpeg.org) (`app/media*`), as the engine has no player. The five FFmpeg files in `dist\ffmpeg` are used unchanged and can be exchanged for others of the same version; without them everything else still works. FFmpeg reads what strangers made, so it runs in a process of its own with few rights (`app/media_box*.c`): it can't read your files or start programs, and it reaches this PC and the home network only for pages that are there themselves. When it crashes, the window goes on. The files are the shared LGPL build N-131207-gda8c815cd5 from [BtbN's builds](https://github.com/BtbN/FFmpeg-Builds), under the LGPL version 3 or later (`dist\ffmpeg\LICENSE.txt`). Their source is [FFmpeg's commit da8c815cd5](https://github.com/FFmpeg/FFmpeg/commit/da8c815cd5). `app/ffmpeg` holds the headers of the same version.

Pages that hand a video over in pieces, as YouTube does, use the window's own `MediaSource` (`app/media_stream_script.blood`, `app/media_feed.c`). Copy-protected video (Netflix and the like) doesn't play.

A video is a layer of its own below the page's pictures (`app/films.blood`). The engine leaves a see-through hole in them where a video shows and lists where it is (`app/holes.blood`), so the page's own buttons lie over it as in any browser. A new picture of the video uploads only that.

## What comes from others

- `adverts/list.txt` is EasyList by The EasyList authors, https://easylist.to/, in another form (`adverts/make.py`), under [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/). Some of its rules are left out: those for pop-up windows, and those that need scripts.
- `reader/Readability.js` is version 0.6.0 of [Mozilla's Readability](https://github.com/mozilla/readability), unchanged, under the Apache License 2.0 (`reader/LICENSE.md`).
- The AppImage starts with [type2-runtime](https://github.com/AppImage/type2-runtime), release 20251108, unchanged, under the MIT License.

## Build

`build.cmd` rebuilds the window, `build-engine.cmd` the engine. [BUILD.md](../BUILD.md) says how to do it safely and fast, what it needs, and how long it takes. The portable tools are in `.tools`; Visual Studio 2022's C++ tools and a Windows SDK must be installed.

`.github/workflows/engine.yml` builds and tests the engine on GitHub instead.

Tests: `test.cmd` for the window's logic, `test\e2e.ps1`, `tabs.ps1`, `marks.ps1`, `menus.ps1`, `switches.ps1`, `quick.ps1`, `media.ps1`, `media_process.ps1`, `pieces.ps1`, `quiet.ps1`, `caution.ps1`, `find.ps1`, `files.ps1`, `last_tabs.ps1`, `signed_in.ps1`, `private.ps1`, `one_profile.ps1`, `scroll.ps1`, `busy.ps1`, `tear.ps1`, `edges.ps1`, `nap.ps1`, `identity.ps1`, `extras.ps1`, `search.ps1`, `jitter.ps1`, `player.ps1`, `video.ps1`, `boxes.ps1`, `ask.ps1`, `trouble.ps1` and `telex.ps1` for the real window (their windows have a red D as their icon), `bash test/engine.sh dist/engine/blood-browser.exe` for the engine. On Linux: the same window tests with `ARTERY_LINUX` set to 1 ([BUILD.md](../BUILD.md)), `linux/key_test.sh` and `linux/second_start.sh`.
