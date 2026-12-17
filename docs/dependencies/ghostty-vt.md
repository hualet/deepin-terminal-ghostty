# Bundled libghostty-vt

The shared library at `lib/libghostty-vt.so` and the entire `lib/include/ghostty`
public header tree are one dependency artifact set. Replace both from the same
upstream install tree; do not mix versions or retain obsolete headers.

## Pinned inputs

- Upstream: https://github.com/ghostty-org/ghostty, tag `vt-1.1.0`.
- libghostty-vt is released and tagged separately from the Ghostty app, with
  `vt-X.Y.Z` tags and its own semantic version. The previous pin was the app
  tag `v1.4.0`; from 1.0.0 on, pin the `vt-` tag instead.
- Peeled commit: `58deb5fb92503433c9da25047f9e7932b0ef1a2c`.
- Library version: `1.1.0`. `ghostty_version()`, `ghostty_build_info()` and the
  `GHOSTTY_VT_VERSION` header macro all report it.
- Zig: `0.17.1`, `x86_64-linux` distribution. `build.zig.zon` declares
  `minimum_zig_version = "0.17.0"`; 0.17.1 is the version upstream's own
  release builds use (`flake.nix`, `flatpak/dependencies.yml`,
  `snap/snapcraft.yaml` and the Dockerfile at the tag).
- Toolchain archive: https://ziglang.org/download/0.17.1/zig-x86_64-linux-0.17.1.tar.xz
- Archive SHA256: `3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a`.
- Published archive size: 57,411,036 bytes.
- Checksum source: https://ziglang.org/download/index.json, entry
  `0.17.1.x86_64-linux`, verified before extracting the toolchain.
- Zig packages: the official `libghostty-vt-1.1.0-deps.tar.gz`,
  SHA256 `a4165a3ad16193a0740eb77d1b1379d43cfd90f42d42a89bf74ce21794eb5ac8`
  (5,865,320 bytes). It holds aro, Highway, translate_c, uucode and wuffs,
  each unpacked into a directory named by its Zig package hash, which is the
  layout `zig build --system` reads. simdutf is vendored in the source.
- Zig's own package fetcher is not used. Through this machine's proxy it got
  `400 Bad Request` from `deps.files.ghostty.org` for every eager package, and
  the previous build had to work around the same fetcher. `--system` disables
  network fetching entirely.
- Checksum source: https://release.files.ghostty.org/libghostty-vt/1.1.0/SHA256SUMS,
  signed as `SHA256SUMS.minisig` with the minisign public key that
  `PACKAGING-LIBGHOSTTY.md` at the tag publishes:
  `RWQlAjJC23149WL2sEpT/l0QKy7hMIFhYdQOFy0Z7z7PbneUgvlsnYcV`.

The dependency build used temporary source and toolchain directories under `/tmp`.
These directories are disposable and may no longer exist; the upstream checkout
and the user's default Zig (`0.16.0`) were not modified.

## Rebuild

Run these commands with network access. Choose empty temporary directories on
subsequent rebuilds.

```sh
curl -fL https://ziglang.org/download/index.json -o /tmp/ghostty-vt-1.1.0-zig-index.json
curl -fL https://ziglang.org/download/0.17.1/zig-x86_64-linux-0.17.1.tar.xz \
  -o /tmp/zig-x86_64-linux-0.17.1.tar.xz
printf '%s  %s\n' \
  3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a \
  /tmp/zig-x86_64-linux-0.17.1.tar.xz | sha256sum -c -
tar -xJf /tmp/zig-x86_64-linux-0.17.1.tar.xz -C /tmp

mkdir -p /tmp/ghostty-vt-1.1.0-release/deps
cd /tmp/ghostty-vt-1.1.0-release
base=https://release.files.ghostty.org/libghostty-vt/1.1.0
curl -fL "$base/SHA256SUMS" -o SHA256SUMS
curl -fL "$base/SHA256SUMS.minisig" -o SHA256SUMS.minisig
minisign -V -P RWQlAjJC23149WL2sEpT/l0QKy7hMIFhYdQOFy0Z7z7PbneUgvlsnYcV -m SHA256SUMS
curl -fL "$base/libghostty-vt-1.1.0-deps.tar.gz" -o libghostty-vt-1.1.0-deps.tar.gz
grep 'libghostty-vt-1.1.0-deps.tar.gz$' SHA256SUMS | sha256sum -c -
tar -xzf libghostty-vt-1.1.0-deps.tar.gz -C deps

mkdir -p /tmp/ghostty-vt-1.1.0-58deb5fb9
git -C /home/hualet/projects/g/ghostty archive \
  58deb5fb92503433c9da25047f9e7932b0ef1a2c \
  | tar -x -C /tmp/ghostty-vt-1.1.0-58deb5fb9
cd /tmp/ghostty-vt-1.1.0-58deb5fb9
export ZIG_GLOBAL_CACHE_DIR=/tmp/ghostty-vt-1.1.0-build-cache
/tmp/zig-x86_64-linux-0.17.1/zig build \
  --prefix /tmp/ghostty-vt-1.1.0-install \
  --system /tmp/ghostty-vt-1.1.0-release/deps/libghostty-vt-1.1.0-deps \
  -Demit-lib-vt=true -Demit-themes=false \
  -Doptimize=fast -Dtarget=x86_64-linux-gnu.2.36 -Dcpu=baseline \
  -Dsimd=true -Dvt-features=+kitty-graphics \
  -Dlib-version-string=1.1.0 \
  -j8
```

`minisign` was not installed on the build machine, so this build verified the
signature with a short Ed25519 script instead: the main signature covers
`BLAKE2b-512(SHA256SUMS)`, the global signature covers
`signature || trusted_comment`, and the key id in both must match the public
key. A tampered copy of `SHA256SUMS` and a different key were both rejected.

The source comes from `git archive` of the tag commit, and the version is
passed explicitly because a `git archive` export has no git metadata for the
build to read the `vt-` tag from. Without `-Dlib-version-string` the build
reports `1.1.0-dev`. The official source tarball
`libghostty-vt-1.1.0.tar.gz` (SHA256
`e6bc7f1299b57c74c61fbf8d8a05cc102974d0a848731dae568bb7a362eee570`) was
checked against the same commit: of its 1,421 files, 1,420 are byte-identical
to the tag and the one extra file is `LIB_VERSION` (`1.1.0`). Building from
either source gives the same inputs.

The optimization spelling is `fast` in Zig 0.17, not `ReleaseFast`. The explicit
x86_64 baseline CPU avoids instructions specific to the build machine. The glibc
2.36 target preserves the previous artifact's maximum required glibc version.
SIMD remains enabled with upstream runtime CPU dispatch. All VT feature gates
remain at their defaults, with Kitty graphics explicitly enabled. Tmux control
mode is disabled by upstream's `GhosttyZig.zig`, which sets the VT module's
`oniguruma` option to `false`. Themes are excluded because Qt supplies its own UI
and resources. The upstream command also emits a static library; this project
bundles only the shared library and installed public headers.

`ZIG_GLOBAL_CACHE_DIR` must be a new, empty directory when `--system` is used.
With Zig 0.17, `--system` fails with "reached unreachable code" when the global
cache holds an archive of an optional package that libghostty-vt doesn't use.

## Bundled artifact verification

Measured from the installed shared library before staging:

| Property | Result |
| --- | --- |
| ELF architecture | x86-64, Linux GNU, baseline CPU build |
| Library version | `1.1.0` |
| Optimization | `GHOSTTY_OPTIMIZE_RELEASE_FAST` (`3`) |
| SIMD / Kitty graphics / tmux control mode | enabled / enabled / disabled |
| SONAME | `libghostty-vt.so.1`, was `libghostty-vt.so.0` |
| DT_NEEDED | `libm.so.6`, `libc.so.6` |
| Highest required glibc symbol version | `GLIBC_2.36`, unchanged from the previous artifact |
| Exported functions | 211, all `ghostty_*`, no other exports |
| Symbol versions | `GHOSTTY_VT_1.0` (209 functions), `GHOSTTY_VT_1.1` (2) |
| Shared library size | 12,725,920 bytes, debug info kept as before |
| Shared library SHA256 | `b7386de2865c822359399933ef677b2f4c4f4370f0a58100e061b27410d71047` |
| Installed public headers | 36 headers |
| Header tree SHA256 | `95b505cc6b5aa2f022ef9bb86c2c5109e33c2a431b3f5ef07038debb66f3169b` |

Every exported function carries a symbol version from 1.0.0 on. The SONAME
contains only the major version, so it changes only with a new major release;
minor and patch releases only add to the library. The 1.4.0 artifact exported
621 functions, 410 of them non-public symbols; 1.1.0 exports the public API
only.

The header tree digest hashes sorted include-relative paths, each followed by a
NUL byte and the binary SHA256 digest of that file:

```sh
(cd lib/include && find . -type f | sed 's#^\./##' | LC_ALL=C sort \
  | while IFS= read -r f; do
      printf '%s\0' "$f"; sha256sum "$f" | cut -d' ' -f1 | xxd -p -r
    done | sha256sum)
```

The digest recorded for the 1.4.0 header tree does not reproduce with this
command, so it was computed differently. Compare header trees from this
version on with the command above. Independently of the digest, all 36
installed headers were compared byte for byte with `include/` at the tag commit
and none differ.

The whole `lib` directory was staged from one install prefix and exchanged
atomically to avoid a mixed library and header state. The installed VT set
omits the top-level app-embedding `ghostty.h` and `module.modulemap`; programs
only include `<ghostty/vt.h>`.

Verify the binary properties with:

```sh
readelf -h lib/libghostty-vt.so
readelf -d lib/libghostty-vt.so
objdump -T lib/libghostty-vt.so | rg GLIBC_
sha256sum lib/libghostty-vt.so
```

## API changes adopted in the Qt integration

libghostty-vt 1.0.0 made the C ABI stable and regularized the API. The Qt
wrapper was migrated to the new names and shapes; no terminal behavior was
intended to change.

- Renamed enumerators: `GHOSTTY_MODE_SYNC_OUTPUT` is
  `GHOSTTY_MODE_SYNCHRONIZED_OUTPUT`, `GHOSTTY_MODE_PASTE_EVENTS` is
  `GHOSTTY_MODE_KITTY_PASTE_EVENTS`, `GHOSTTY_SCROLL_VIEWPORT_*` is
  `GHOSTTY_TERMINAL_SCROLL_VIEWPORT_*`, and `GHOSTTY_RENDER_STATE_*_OPTION_DIRTY`
  is `GHOSTTY_RENDER_STATE_*_OPT_DIRTY`.
- `GhosttyRenderStateImageLayer` became `GhosttyImageLayer` in `types.h`, with
  `GHOSTTY_IMAGE_LAYER_*` values.
- `GhosttyStyle` is a fixed 16-byte struct without a `size` field. Its `bool`
  members became bits in `flags` (`GHOSTTY_STYLE_FLAG_*`) and the underline
  style moved to bits 8 to 10 (`GHOSTTY_STYLE_UNDERLINE()`). The renderer
  unpacks the flags into locals once per cell.
- `GhosttyGridRef` and every effect callback payload (clipboard read and write,
  desktop notification, progress report, program status, semantic prompt) are
  frozen layouts without a `size` field. They are zero-initialized and the
  `size` checks were removed. The `*Reply` structs and `GhosttyPaste`,
  `GhosttyMouseEncoderSize` and `GhosttyRenderStateColors` are still sized.
- `ghostty_key_encoder_setopt*` and `ghostty_mouse_encoder_setopt*` are
  `ghostty_*_encoder_set*`, and the setters on key events, mouse events and
  encoders now return `GhosttyResult`. `logGhosttyFailure()` in
  `TerminalWidget.cpp` logs a warning for each failure. So does
  `ghostty_terminal_scroll_viewport()`.
- The mouse encoder rejects `GHOSTTY_MOUSE_ENCODER_OPT_SIZE` with a zero cell
  dimension. The cell size is not known when the encoders are created, so the
  size is only seeded there when it is already valid; the resize path sets it.
- `ghostty_key_event_set_utf8()` takes a `GhosttyString` by value. The key,
  mouse and focus encoders write into `uint8_t` buffers.
- `ghostty_formatter_terminal_new()` no longer takes an options struct.
  `exportVtContent()` sets `GHOSTTY_FORMATTER_OPT_EMIT`, `_UNWRAP`, `_TRIM` and
  `_EXTRAS` with `ghostty_formatter_set()`; the previous struct enabled every
  extra, which is `GHOSTTY_FORMATTER_EXTRAS_ALL`.
- `GHOSTTY_RENDER_STATE_ROW_CELLS_DATA_GRAPHEMES_BUF` fills a
  `GhosttyCodepointBuffer` (`ptr`, `cap`, `len`) instead of a bare
  `uint32_t *`. A bare pointer still compiles through `void *` and would
  corrupt memory, so this was checked by reading the headers, not by the
  compiler.
- Kitty image pixels are read with `GHOSTTY_KITTY_GRAPHICS_IMAGE_DATA_PIXELS`,
  a `GhosttyString`. It returns `GHOSTTY_NO_VALUE` until the pixels arrive, so
  a partially transmitted image is skipped as before. The other
  `GHOSTTY_KITTY_IMAGE_DATA_*` keys are `GHOSTTY_KITTY_GRAPHICS_IMAGE_DATA_*`.
- `testBundledEngineBuild` asserts that `GHOSTTY_VT_VERSION`, `ghostty_version()`
  and `ghostty_build_info()` agree on `1.1.0`. A header and library from
  different releases, or a `-dev` build, fails it.

Two of these would not have been caught by a failed build: the `void *` value
type of a `get`/`set` key, and a setter whose return value was ignored. Every
function, struct, enum, callback typedef and `get`/`set` key the project uses
was therefore compared between the two header trees with scripts, not only
compiled.

## Packaging

- The SONAME changed from `libghostty-vt.so.0` to `libghostty-vt.so.1`. CMake
  detects the SONAME with `readelf` and stages the library under that name,
  and `dh_makeshlibs` follows it, so the package ships
  `/usr/lib/<triplet>/libghostty-vt.so.1` and declares
  `libghostty-vt 1` in its shlibs control file. The only hand-written change
  is in `debian/rules`: `dh_dwz --exclude` now matches `libghostty-vt.so`
  instead of a versioned name, so it keeps skipping the Zig-built library
  when the next major release changes the SONAME again.
- `dpkg-buildpackage -us -uc -b` was run on a copy of the source tree. The
  package built with the library at its new name, its `Depends` names no other
  libghostty-vt or qtghostty package, and `dwz` received the executables and
  `libqtghostty` but not `libghostty-vt.so.1`.
- `PACKAGING-LIBGHOSTTY.md` asks packagers to list the third-party code linked
  into the library. `deps/libghostty-vt-third-party.json` at the tag lists
  Highway 1.2.0, simdutf 9.0.0, translate_c 2.0.0, uucode 0.2.0 and wuffs
  0.4.0-alpha.10 as linked, and aro 0.0.0 as build-only. `debian/copyright`
  does not list libghostty-vt or these components yet.

## Verification

Baseline: with the 1.4.0 artifacts, the app and all tests built and all 12
CTest entries passed.

After the upgrade, the app and all test binaries build with no errors or
warnings. The complete CTest suite passed across the two prompt environments
below: TerminalWidget passed all 251 cases and the other 11 entries passed.
MainWindow passes 147 cases and skips one, `testControlServiceReleasesNameWhenObjectRegistrationFails`,
because a running terminal already owns the control service name on the
session bus; the 1.4.0 baseline skips it the same way. Changed C++ passes
clang-format. `git diff --check` is clean for the project's own files; it
reports trailing whitespace in `render.h` and `terminal.h`, which is
upstream's and matches the tag byte for byte.

Rendering was compared between the old engine with the old sources and the new
engine with the migrated sources. A temporary probe, built from the same source
against both, fed 17 scenes through the PTY path and rendered each to an image:
text styles, CJK and emoji, Kitty images in every layer, the 16-color matrix,
256-color and truecolor gradients, palette redefinition, bidirectional and
complex scripts with DEC graphics, selection, six cursor states, a full-screen
TUI and a scrolled viewport. On the offscreen platform and on the real xcb
platform at device pixel ratio 2, no pixel differs in any scene, and the
`visibleText()` and `exportVtContent()` dumps are byte-identical.

Input encoding was compared the same way. Synthetic key events for every
letter, digit, punctuation and navigation key under 14 modifier sets, in 14
keyboard modes (application cursor keys, application keypad, modifyOtherKeys
and seven Kitty keyboard protocol flag sets), plus focus reporting and paste
with and without bracketed paste, produced identical byte streams. Of 912 mouse
reports across 13 tracking-mode combinations, 30 differ, and all 30 are a
motion report for the cell of the report before it that the new engine no
longer sends. That is upstream's fix in 1.0.2: the encoder used to forget the
last cell on every `ghostty_mouse_encoder_set_from_terminal()` call, so a
click came out as press, motion, release. `testMouseTrackingClickStaysPressThenRelease`
covers it; it fails against the 1.4.0 engine with exactly that sequence.

Qt tests need a writable home and a deterministic shell prompt: `/bin/sh`'s
usual prompt contaminates output assertions, while an empty prompt starves the shell
readiness test. A nonprinting reset sequence supplies a prompt without changing
screen contents. MainWindow tests require visible prompt text to detect a ready
background shell, so run those with a normal prompt in a separate CTest invocation:

```sh
cmake -B build -DBUILD_TESTING=ON
cmake --build build -j2
mkdir -p /tmp/ghostty-vt-1.1.0-test-home
env HOME=/tmp/ghostty-vt-1.1.0-test-home SHELL=/bin/sh \
  PS1="$(printf '\033[0m')" PS2='' QT_QPA_PLATFORM=offscreen \
  ctest --test-dir build -R '^TerminalWidget$' --output-on-failure
env HOME=/tmp/ghostty-vt-1.1.0-test-home SHELL=/bin/sh \
  PS1='$ ' PS2='' QT_QPA_PLATFORM=offscreen \
  ctest --test-dir build -E '^TerminalWidget$' --output-on-failure
```

## Engine changes inherited from upstream

Beyond the mouse encoder fix above, these come from the engine and were not
reproduced here; they are what upstream's release notes for 1.0.0 to 1.1.0
list as relevant to an embedder.

- Crash and hang fixes on resize and on insert and delete lines when rows hold
  many graphemes or hyperlinks, and on scrolling with thousands of hyperlinks
  in one memory page.
- Kitty graphics: a chunked transmission counts against
  `GHOSTTY_TERMINAL_OPT_KITTY_IMAGE_STORAGE_LIMIT` as each chunk arrives, not
  only once it is complete, and an image that is being replaced stays visible
  until the replacement finishes.
- Scrollback with a line limit no longer causes page-fault storms; a line
  limit now performs like the byte limit.
- glibc's `memset`, `memcpy` and `memmove` replace Zig's on glibc targets, and
  CSI parameter parsing and UTF-8 recovery are cheaper.

## Integration boundary

Qt owns drawing, input, clipboard presentation and application composition.
Kitty image file, temporary-file and shared-memory media remain disabled. No
new 1.1 capability is wired in by this upgrade. Upstream added
`GHOSTTY_TERMINAL_DATA_MOUSE_SHIFT_CAPTURE` and
`GHOSTTY_TERMINAL_DATA_MODIFY_OTHER_KEYS_STATE_2`, a Win32 input-mode key
encoder option, render-state overscan and row identity, and a two-phase
render-state update (`ghostty_render_state_begin_update()` and
`ghostty_render_state_end_update()`) for embedders that read the terminal from
another thread.
