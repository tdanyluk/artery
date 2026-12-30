# Artery

A super simple Windows browser window around the [Blood Browser](https://github.com/context-dot-dev/blood-browser) engine. No Chromium.

Start `dist\Artery.exe`, or pass an address: `dist\Artery.exe example.com`.

| Key | Does |
|---|---|
| Ctrl+L | Edit the address |
| Ctrl+R, F5 | Reload |
| Alt+Left, Alt+Right | Back, forward |
| Ctrl+C, Ctrl+V | Copy from and paste into the page |

**Don't sign in to anything with it.** The engine's encryption code has not been audited. Audio, video, tabs, downloads and bookmarks don't exist.

## How it works

- `app/` is the window, written in Blood with its official `ui`, `http` (WebSocket) and `image` packages.
- `engine/` is Blood Browser with the unmerged Windows port (pull request 303, commit `fc07dc5`). One change: `packaging/windows/build-x64.sh` no longer compiles `roots.c`, which the port replaced.
- The window starts `engine\blood-browser.exe serve --cdp` on a free local port with a random token, shows the pictures it streams, and sends mouse and keyboard input back.

## Build

`build.cmd` rebuilds the window. `build.cmd engine` rebuilds the engine too, which uses the project's `--dev` mode inside an 18 GB memory limit, and stops itself if the PC runs short. A full build needs about 17 GB. The portable tools are in `.tools`; Visual Studio 2022's C++ tools and a Windows SDK must be installed.

`.github/workflows/engine.yml` builds and tests the engine on GitHub instead.

Tests: `test.cmd` for the window's logic, `test\e2e.ps1` for the real window, `node test\serve.mjs dist\engine\blood-browser.exe` for the engine.
