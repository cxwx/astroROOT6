# astro_root6lite

A ROOT 6 port of AstroRoot 5.0 — a C++ library and tool set that brings
astronomical FITS data into the ROOT ecosystem.
Platforms: macOS arm64 / Linux LP64; C++20; ROOT ≥ 6.43.
> Note: this project is a personal-use port from years past. The upstream
> code remains © its original rights holders; for copyright concerns,
> please open an issue.

## Origin (provenance)

- **Upstream**: AstroRoot 5.0 — Reiner Rohlfs, GADC / ISDC (INTEGRAL Science
  Data Centre, Geneva), 2002–2008. Component versions: tf_container 1.2,
  pil 2.1, param_gui_lib 1.3, image_lib 1.1
- **Upstream status**: the original distribution site is gone; a local
  tarball (`astro_root-5.0.tar.gz`, archived 2019-06) is the sole source
- **pil module**: uses **pil 2.2.1** from the ISDC OSA 10.2 source package
  (over the 2.1 bundled with 5.0 it adds the macOS `sscanf "0."` fix —
  exactly what this platform needs)
- **tf_container design document**: the `tf_container.ps` shipped in the
  5.0 package, preserved as PDF (in the repo-external `astroroot/docs/`)

## Features

| Module | Artifacts | Description |
|---|---|---|
| tf_container | `libastroROOT.dylib` + 4 dictionaries | FITS tables/images/groups wrapped as ROOT objects (TFFile/TFTable/TFColumn/TFGroup/TFImage/TFError); `.fits` / `.asro` / `.root` backends interconvert cell-by-cell identically; TFFileIter iterates per cycle |
| pil | `libpil.a` | ISDC parameter system: parameters declared in a `.par` file (type/default/range), passed on the CLI as `param=value`; q-mode prompts on stdin |
| param_gui_lib | `libparam_gui_lib.a` | the same `.par` file auto-generates a parameter form window — one declaration, both CLI and GUI |
| image_lib | `libastroROOT_image.a` + dictionary | FITS image display on a ROOT canvas (sky-coordinate readout under the cursor + DS9 region overlays); the WCSTools libwcs API lands on wcslib 8 via the `wcs_compat` shim |

## Dependencies (external libraries, no vendored sources)

- [ROOT](https://root.cern) ≥ 6.43 (LGPL-2.1, dynamically linked)
- [wcslib](https://www.atnf.csiro.au/people/mcalabre/WCS/) ≥ 8 (LGPL-3) — Homebrew
- [cfitsio](https://heasarc.gsfc.nasa.gov/fitsio/) (NASA free license) — Homebrew
- readline (GPL-3) — Homebrew

The libwcs 3.4 / readline / cfitsio sources bundled with 5.0 are no longer
used; system-maintained versions replace all of them.

## Build

```sh
cmake -S . -B tmp/build
cmake --build tmp/build -j
ctest --test-dir tmp/build --output-on-failure   # 8 smoke tests, all green
cmake --install tmp/build                        # default ~/software/install/, override with -DCMAKE_INSTALL_PREFIX=
```

Build products stay in `tmp/build/`. Install layout: `bin/` (8 tools + the
image dictionary pcm), `lib/` (libastroROOT.dylib + dictionary pcms/rootmaps),
`include/astro_root6lite/` (TF headers). ccache is picked up automatically
when installed; the build works without it.

## Runtime conventions

- PIL-style tools locate `<tool>.par` via `$PFILES`, following the HEASOFT
  two-part convention: `"$HOME/pfiles;$prefix/share/astro_root6lite/parfiles"`
  — before the `;` is the writable user area (colon separates several dirs,
  learn-mode writes land there), after it the read-only system area shipped
  by this install. One-time setup:

  ```sh
  mkdir -p ~/pfiles
  export PFILES="$HOME/pfiles;$HOME/software/install/share/astro_root6lite/parfiles"
  ```

  Without `PFILES` set, PIL falls back to the current directory only (it has
  no built-in install path); the in-tree parameter files in `apps/<tool>/`
  serve development and ctest.
- q-mode parameters not given on the command line prompt on stdin; in batch,
  feed newlines to accept defaults

## Tools

Day-to-day:

| Tool | Purpose | Typical use |
|---|---|---|
| `astro_image` | FITS image viewer — hover reports the J2000 coords under the cursor, DS9 region overlays, box-zoom | `astro_image filename=m51.fits` |
| `tfdump` | inspect a FITS file: elements, headers, data preview — the first tool to point at an unknown file | `tfdump file=xxx.fits` |
| `tf2tree` | convert FITS tables into a ROOT TTree, then analyze with the ordinary ROOT toolchain | `tf2tree inFile=xxx.fits outFile=xxx.root` |

Companions:

| Tool | Purpose |
|---|---|
| `tree2tf` | back-conversion TTree → FITS (round trip is cell-identical; verified by the tests) |
| `tfconvert` | interconvert FITS / ASRO / ROOT (`outFileType=fits/asro/root`) |

ISDC heritage (rarely needed outside the OSA world):

| Tool | Purpose |
|---|---|
| `astroroot` | ROOT interactive interpreter with the tf_container dictionaries pre-loaded — try `TFFile f("xxx.fits"); f.ls()` |
| `tfasro_map` | inspect ASRO files (the ASRO-side `tfdump`) |
| `param_gui` | demo of the parameter GUI: one `.par` file → a form window |

Using the image classes directly from a ROOT macro:

```cpp
AstroImage * img = new AstroImage("xxx.fits");
img->Draw();   // shows on a canvas; hovering reports J2000 coords under the cursor
```

## License

**GPL-3.0** — full text in [LICENSE](LICENSE).

- Upstream code (tf_container / param_gui_lib / image_lib / apps:
  © GADC/ISDC, Reiner Rohlfs; pil 2.2.1: © 1998–2002 ISDC) — the original
  release carried no license text; this repo keeps the original copyright
  headers in the source files and redistributes everything under GPL-3
- The new and modified parts of this repo (wcs_compat shim, CMake build
  system, tests/, porting fixes) — © 2026 astro_root6lite contributors,
  GPL-3
- External libraries are used via dynamic linking; see the dependency list
  above for their licenses
