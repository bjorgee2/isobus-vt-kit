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

Add the repository as a component. The component name is the folder name, so check it out as `isobus-vt-kit`. In your project `CMakeLists.txt`, before `project()`:

```cmake
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../third_party/isobus-vt-kit")
```

The component needs an `agisostack` component that builds AgIsoStack++ (see LiquidBlockage's `firmware/components/agisostack`). Then:

```cpp
vtkit::esp::install_log_sink();
// ... start the CAN stack, create your InternalControlFunction icf
vtkit::esp::answer_address_claim_requests(icf);

vtkit::esp::VtSession vt;
vtkit::esp::SessionOptions o;
o.workingSetId = 1000; o.initialMask = 1001; o.labelPrefix = "XY";
vt.begin(icf, build, o);

// every update:
if (vt.poll(20)) { /* just (re)connected: everything will be sent again */ }
if (vt.connected()) { vt.set_number(2001, value); }
```

With more than one VT, `vt.next_vt()` (e.g. from a "NEXT VT" soft key) moves the screens to the next one. `vt.vts()` lists them. Store `vt.vt_name()` after a connection and pass it as `SessionOptions::preferredVt` next time to start on the same VT. A VT that is switched off or swapped is replaced automatically.

### On a PC

```sh
tools/fetch_agisostack.sh          # or -DAGISOSTACK_DIR=/path/to/checkout
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
build/vtkit_iop_preview pool.iop out/   # validate a pool and render its masks
```

Without AgIsoStack++, only `vtkit::core` and its tests are built.

In your own CMake project:

```cmake
add_subdirectory(third_party/isobus-vt-kit vtkit)
target_link_libraries(my_tests PRIVATE vtkit::host)   # or vtkit::core
```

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
