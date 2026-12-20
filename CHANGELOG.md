# Changelog

Versions are git tags (`vX.Y.Z`). Projects pin one in `main/idf_component.yml`
(ESP-IDF) or `FetchContent_Declare(... GIT_TAG ...)` (CMake).

## v0.3.0

- VtSession is portable: `vtkit::VtSession` (`vtkit/vt_session.hpp`), also
  `install_log_sink` and `answer_address_claim_requests`. The `vtkit::esp`
  names and `vtkit/esp/*.hpp` headers remain as aliases.
- Runs without threads (`CAN_STACK_DISABLE_THREADS`, or any Arduino build):
  `poll()` runs the VT client. Clock and logs come from `vtkit/platform.hpp`
  (`esp_timer`/`ESP_LOG` on ESP-IDF, AgIsoStack++'s time source and
  `set_log_output()` elsewhere).
- PlatformIO / Arduino: `library.json`, which builds AgIsoStack++ at the
  pinned revision (`tools/platformio_agisostack.py`). Used by
  ESP32-PWM-Output on the Portenta Machine Control.
- `SessionOptions::keyPressAndHold`: report press / hold / release.
- PoolWriter: Button (type 6) and Object Pointer (type 27) objects; initial
  values for output and input numbers. Validation and SVG previews handle
  both.
- `vtkit::sim`: simulated VT for firmware tests (`vtkit/host/sim_vt.hpp`),
  and `session_tests`, VtSession without threads against it (new CI job).

## v0.2.0

- ESP-IDF component manager support (`idf_component.yml`). Projects add one
  dependency instead of copying the library and an AgIsoStack++ wrapper.
- The ESP-IDF component builds AgIsoStack++ itself, at the pinned revision
  (`cmake/agisostack.cmake`): from `AGISOSTACK_DIR`, `third_party/`, or a
  download at configure time. `VTKIT_EXTERNAL_AGISOSTACK=1` keeps using a
  project's own `agisostack` component.
- Host build downloads AgIsoStack++ when no checkout is given.
- `examples/hello_vt`: minimal ESP-IDF project, built in CI.
- VtSession: moves to another VT without a restart when the VT goes offline
  or is swapped; `next_vt()`, `vts()`, `vt_name()`,
  `SessionOptions::preferredVt` (from 577d76d).

## v0.1.0

- First version split out of LiquidBlockage: pool writer, terminal knowledge
  base, pool validation and SVG previews, ESP32 VT session.
