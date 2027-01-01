"""Makes dist/ArterySetup.exe from what is in dist: python installer/package.py [--test]
With --test: .work/ArterySetup-test.exe, another app for Windows, so trying it leaves an installed Artery alone."""
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
DIST, WORK = ROOT / "dist", ROOT / ".work/setup"
sys.path.insert(0, str(HERE))
from payload import add_payload, make_payload  # noqa: E402

LIBRARIES = "cabinet bcrypt rstrtmgr d2d1 dwrite dwmapi shell32 ole32 advapi32 user32 gdi32 userenv".split()


def version():
    return re.search(r'version: "([\d.]+)"', (ROOT / "app/package.blood").read_text("utf-8")).group(1)


def studio():
    """The Visual Studio that also builds the engine."""
    return re.search(r'call "(.+vcvars64\.bat)"', (ROOT / ".tools/env.cmd").read_text()).group(1)


def compile_setup(name, test):
    """The program without the app in it. That is also the uninstaller."""
    folder = WORK / name
    folder.mkdir(parents=True, exist_ok=True)
    texts = {"VERSION": version(), "VERSION_NUMBERS": version().replace(".", ","), "ICON": (ROOT / "app/icon.ico").as_posix()}
    rc = (HERE / "setup.rc.in").read_text("utf-8")
    (folder / "setup.rc").write_text(re.sub(r"@(\w+)@", lambda m: texts[m[1]], rc), "utf-8")
    flags = ["/nologo", "/std:c++20", "/O2", "/MT", "/EHsc", "/utf-8", "/W4", "/permissive-", "/MP", "/DUNICODE", "/D_UNICODE", "/DNOMINMAX",
             "/DWIN32_LEAN_AND_MEAN", "/D_WIN32_WINNT=0x0A00", f'/DSETUP_VERSION=L\\"{version()}\\"', *(["/DSETUP_TEST"] if test else [])]
    # Only Windows' own DLLs, never one that lies next to the setup file in the downloads
    link = ["/link", "/SUBSYSTEM:WINDOWS", "/DEPENDENTLOADFLAG:0x800", "/MANIFEST:EMBED", f'/MANIFESTINPUT:"{HERE / "setup.manifest"}"',
            "/MANIFESTUAC:NO", *(f"{x}.lib" for x in LIBRARIES)]
    script = folder / "make.cmd"
    script.write_text(f"""@echo off
set VSCMD_SKIP_SENDTELEMETRY=1
call "{studio()}" >nul
cd /d "{folder}"
rc /nologo setup.rc || exit /b 1
cl {" ".join(flags)} "{HERE}\\src\\*.cpp" setup.res /Fe:setup.exe {" ".join(link)}
""", "utf-8")
    subprocess.run(["cmd", "/c", str(script)], check=True, timeout=180)
    return folder / "setup.exe"


def shipped():
    """Never the user's own settings."""
    missing = [p for p in ("Artery.exe", "engine/blood-browser.exe") if not (DIST / p).is_file()]
    if missing:
        sys.exit(f"dist has no {' and no '.join(missing)}")
    files = [DIST / "Artery.exe", *(DIST / "engine").glob("*"), *(DIST / "reader").glob("*"), *(DIST / "licenses").glob("*"), *(DIST / "ffmpeg").glob("*")]
    return {p.relative_to(DIST).as_posix(): p for p in files if p.is_file() and p.suffix.lower() in (".exe", ".dll", ".js", ".txt", ".md", "", ".argon2", ".aws-lc")
            and ".old" not in p.name}


def main():
    test = "--test" in sys.argv
    output = ROOT / ".work/ArterySetup-test.exe" if test else DIST / "ArterySetup.exe"
    program = compile_setup("test" if test else "real", test)
    files = shipped() | {"uninstall.exe": program}
    payload = make_payload(files, changing={"Artery.exe", "engine/blood-browser.exe", "uninstall.exe"}, cache=WORK / "packed")
    shutil.copyfile(program, output)
    add_payload(output, payload)
    print(f"{output}: {output.stat().st_size / 1e6:.0f} MB, {len(files)} files")


if __name__ == "__main__":
    main()
