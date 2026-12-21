# isobus-vt-kit

Reusable pieces for putting an ISOBUS Virtual Terminal (VT) screen on a tractor display, built on [AgIsoStack++](https://github.com/Open-Agriculture/AgIsoStack-plus-plus). It also keeps a record of what real terminals support and how they misbehave.

It came out of [LiquidBlockage](https://github.com/bjorgee2/LiquidBlockage), a row flow monitor, so that the next ISOBUS project starts from what we already know.

| Part | What it is | Where it runs |
|---|---|---|
| `vtkit::core` | `PoolWriter`: writes ISO 11783-6 object pools laid out for the terminal's mask, soft key size, fonts and VT version. Also the terminal knowledge base and rejection decoding. | Anywhere, no dependencies |
| `vtkit::host` | `validate_pool` (AgIsoStack++'s VT server parser plus version, bounds and font checks) and `render_mask_svg` previews | PC, tests and CI |
| `vtkit::esp` | `VtSession` (connection, per-terminal upload, value cache, operator input, VT swap and selection), log sink, TWAI bus-off recovery, bus monitor | ESP32 with ESP-IDF |

## The common point: terminals and lessons

- **[`terminals/terminals.json`](terminals/terminals.json)** is the single source of truth for every terminal we've tested: VT version, data mask size, soft key size and count, fonts, setup steps and quirks. `tools/gen_terminals.py` generates `src/terminals_data.inc` (compiled in: `known_terminals()`, `match_terminal()`) and [docs/TERMINALS.md](docs/TERMINALS.md). CI fails if they're out of sync.
- **[docs/LESSONS.md](docs/LESSONS.md)** explains the problems found on real terminals and how the library deals with them.

### Adding a terminal

1. Connect, then run your firmware's VT diagnostics (`VtSession::print_diagnostics()` prints exactly what to record).
2. Add an entry to `terminals/terminals.json`. Use `"status": "reported"` until a pool has loaded on it, then `"verified"`.
3. Run `python3 tools/gen_terminals.py` and commit all three files.
4. Add anything surprising to `docs/LESSONS.md`.

## Using it

### Writing a pool

```cpp
#include "vtkit/pool_writer.hpp"

std::vector<std::uint8_t> build(const vtkit::Target &t)
{
	vtkit::PoolWriter w(t, vtkit::Design{480, 72}); // draw in 480 px masks, 72 px keys
	w.use_mask_coordinates();
	// ... emit the working set, masks and objects (see pool_writer.hpp)
	return w.ok() ? w.take() : std::vector<std::uint8_t>{};
}
```

Coordinates and font sizes are given in design pixels. The writer scales them to the target and picks the best font the terminal has. The pool is always the same size whatever the target is, which the VT upload needs.

### On an ESP32 (ESP-IDF)

Add a dependency to your project's `main/idf_component.yml` and `REQUIRES isobus-vt-kit` in `main/CMakeLists.txt`:

```yaml
dependencies:
  idf: ">=5.0"
  isobus-vt-kit:
    git: https://github.com/bjorgee2/isobus-vt-kit.git
    version: v0.3.0
```

`idf.py build` downloads the release and records the exact commit in `dependencies.lock`. Commit that file. To upgrade, change `version` and rebuild.

The component also builds AgIsoStack++ at the revision this library is tested with (`cmake/agisostack.cmake`) and exports its headers. You don't need a separate component for it:

- **AgIsoStack++ source:** downloaded at configure time. Set the environment variable `AGISOSTACK_DIR` to use your own checkout instead.
- **Projects that already build AgIsoStack++** as a component named `agisostack` can set `VTKIT_EXTERNAL_AGISOSTACK=1` to use theirs.

**Working on the library and a project together:** replace `git`/`version` with `path: ../../isobus-vt-kit` (your local checkout, relative to `main/`) and don't commit that change. Tag a new release when the library change is done.

[`examples/hello_vt`](examples/hello_vt) is a complete, minimal project: one screen, one soft key. Copy it to start a new one. Set the CAN pins and your NAME.

The component manager that comes with ESP-IDF 5.4 works. If the build fails with `--interface_version: invalid choice`, the Python environment has a newer, incompatible `idf-component-manager`. Fix it with `pip install "idf-component-manager~=2.0"` in the ESP-IDF environment.

Using it:

```cpp
#include "vtkit/vt_session.hpp"

vtkit::install_log_sink();
// ... start the CAN stack, create your InternalControlFunction icf
vtkit::answer_address_claim_requests(icf);

vtkit::VtSession vt;
vtkit::SessionOptions o;
o.workingSetId = 1000; o.initialMask = 1001; o.labelPrefix = "XY";
vt.begin(icf, build, o);

// every update:
if (vt.poll(20)) { /* just (re)connected: everything will be sent again */ }
if (vt.connected()) { vt.set_number(2001, value); }
```

With more than one VT, `vt.next_vt()` (e.g. from a "NEXT VT" soft key) moves the screens to the next one. `vt.vts()` lists them. Store `vt.vt_name()` after a connection and pass it as `SessionOptions::preferredVt` next time to start on the same VT. A VT that is switched off or swapped is replaced automatically.

The session used to live in `vtkit::esp` (`vtkit/esp/vt_session.hpp`). Those names still work; they are aliases of the portable ones.

### On Arduino (PlatformIO), e.g. Portenta Machine Control

The same VtSession runs without threads: AgIsoStack++ is built with `CAN_STACK_DISABLE_THREADS`, and your `loop()` drives everything. In `platformio.ini`:

```ini
lib_deps =
    isobus-vt-kit=https://github.com/bjorgee2/isobus-vt-kit.git#v0.3.0
build_flags =
    -DCAN_STACK_DISABLE_THREADS
```

The library's `library.json` builds AgIsoStack++ (from `AGISOSTACK_DIR`, `third_party/`, or a git clone of the pinned revision; needs git) and exports its headers. You provide:

- a `isobus::CANHardwarePlugin` for your board's CAN driver;
- a clock: `isobus::SystemTiming::override_time_source(&yourTimeSource)` (e.g. from `millis()`), before starting the stack;
- where log lines go: `vtkit::set_log_output(fn)` (default: `printf`);
- in `loop()`: `isobus::CANHardwareInterface::update();` then `vt.poll(20)` and your screen updates. `poll()` also runs the VT client.

`SessionOptions::keyPressAndHold = true` reports press, hold and release of soft keys and buttons (`Event::value` = 1, 2, 0) instead of releases only, for hold-to-save buttons.

[ESP32-PWM-Output](https://github.com/bjorgee2/ESP32-PWM-Output) (Portenta Machine Control) uses it this way.

### On a PC

```sh
cmake -S . -B build && cmake --build build -j   # downloads AgIsoStack++ (or -DAGISOSTACK_DIR=...)
ctest --test-dir build --output-on-failure
build/vtkit_iop_preview pool.iop out/   # validate a pool and render its masks
```

With `-DVTKIT_HOST_TOOLS=OFF`, only `vtkit::core` and its tests are built (no AgIsoStack++).

Without threads (as on Arduino), `vtkit::session` and its tests against the simulated VT:

```sh
cmake -S . -B build-nothreads -DCAN_STACK_DISABLE_THREADS=ON && cmake --build build-nothreads -j
ctest --test-dir build-nothreads --output-on-failure
```

`vtkit::sim` (`vtkit/host/sim_vt.hpp`) is a frame-level simulated VT with no dependencies, for testing firmware against: address claim, VT status, the connection handshake, pool upload over TP/ETP (keeps the uploaded pool), command responses, the last value of every object and the active mask, soft key / button / numeric entry events, Language Command, power off/on and a rejected pool. Feed it the frames your firmware sends and deliver the ones it returns.

In your own CMake project (host tests, tools):

```cmake
include(FetchContent)
FetchContent_Declare(isobus_vt_kit
  GIT_REPOSITORY https://github.com/bjorgee2/isobus-vt-kit.git
  GIT_TAG v0.3.0)
FetchContent_MakeAvailable(isobus_vt_kit)
target_link_libraries(my_tests PRIVATE vtkit::host)   # or vtkit::core
```

To build against a local checkout instead: `-DFETCHCONTENT_SOURCE_DIR_ISOBUS_VT_KIT=/path/to/isobus-vt-kit`. If your project already adds AgIsoStack++ (`isobus::Isobus`), vtkit uses it.

```cpp
std::size_t n = 0;
const vtkit::TerminalProfile *terminals = vtkit::known_terminals(n);
for (std::size_t i = 0; i < n; i++)
{
	vtkit::Target t;
	t.vtVersion = terminals[i].vtVersion;
	t.maskPixels = terminals[i].maskPixels;
	t.softKeyWidth = terminals[i].softKeyWidth;
	t.softKeyHeight = terminals[i].softKeyHeight;
	auto r = vtkit::host::validate_pool(build(t), t);   // r.ok, r.problems
}
```
