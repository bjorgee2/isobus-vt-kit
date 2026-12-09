# Changelog

Versions are git tags (`vX.Y.Z`). Projects pin one in `main/idf_component.yml`
(ESP-IDF) or `FetchContent_Declare(... GIT_TAG ...)` (CMake).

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
