# OpenToonz CLI scripting fork — notes

Branch `cli-scripting`. Goal: drive OpenToonz completely from scripts, headless
(`QT_QPA_PLATFORM=offscreen`, no X display), for AI agents.

## Build (Fedora 45)

```sh
# 1. dependencies (doc/how_to_build_linux.md, Fedora section) + libtiff-devel
sudo dnf install gcc gcc-c++ automake libtool make git cmake ninja-build boost boost-devel \
  SuperLU SuperLU-devel lz4-devel xz-devel libusb1-devel lzo-devel libjpeg-turbo-devel \
  turbojpeg-devel glew glew-devel freeglut freeglut-devel freetype-devel libpng-devel \
  blas blas-devel json-c-devel opencv-devel libmypaint-devel qt5-qtbase-devel qt5-qtsvg \
  qt5-qtsvg-devel qt5-qtscript qt5-qtscript-devel qt5-qttools qt5-qttools-devel \
  qt5-qttools-static qt5-qtmultimedia qt5-qtmultimedia-devel qt5-qtserialport-devel \
  qt5-qtwayland pkgconf-pkg-config libtiff-devel

# 2. bundled (patched) libtiff
cd thirdparty/tiff-4.0.3 && ./configure --with-pic --disable-jbig && make -j$(nproc) && cd ../..

# 3. OpenToonz
mkdir -p toonz/build && cd toonz/build
cmake ../sources -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -j$(nproc)            # full build, ~15 min on 16 cores
ninja toonzscript           # only the CLI runner (+ the libraries it needs)
```

Binaries land in `toonz/build/bin/` (`OpenToonz`, `tcomposer`, `toonzscript`, ...)
and run from the build tree (RPATH), the system OpenToonz RPM is untouched.

## Runtime stuff folder

OpenToonz needs a "stuff" folder (profiles, library, config). To avoid touching
the shared `~/.config/OpenToonz/stuff` of the system install, the fork uses a
private copy:

```sh
cp -r stuff runtime/stuff          # runtime/ is git-ignored
export TOONZROOT=$PWD/runtime/stuff   # or: toonzscript --stuff runtime/stuff ...
```

Without `--stuff`/`$TOONZROOT`, `toonzscript` falls back to the folder
registered in `~/.config/OpenToonz/SystemVar.ini` (same as the GUI).

## toonzscript

```
toonzscript [--stuff DIR] script.js [args...]
toonzscript [--stuff DIR] -e 'code' [args...]     # prints the value of the last expression
toonzscript [--stuff DIR] - [args...] < script.js
```

* Defaults to `QT_QPA_PLATFORM=offscreen`; needs no X/Wayland display, no GL.
* QScriptEngine runs on the main thread (no worker thread / evaluateOnMainThread).
* Exit code: 0 on success, 1 on uncaught JS exception (message, file:line and
  backtrace on stderr), `n` on `exit(n)`, 2 usage error, 3 stuff folder missing.
* Globals: `print(...)` (stdout), `warning(...)` (stderr), `run(path)` (relative to
  the calling script), `exit(code)`, `args` (array of strings), `scriptPath`,
  `readFile(path)`, `writeFile(path, text)`, plus all bindings below.
