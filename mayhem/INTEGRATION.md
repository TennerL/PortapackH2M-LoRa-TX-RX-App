# Mayhem v2.4.0 integration

These adapters were built and size-checked against the exact upstream
`v2.4.0` tag. The finished `.ppma` files in `../dist` are the recommended way
to install the app; this document is for rebuilding or continuing development.

Copy the files as follows in a clean Mayhem v2.4.0 checkout:

- `main_lora_rx.cpp`, `ui_lora_rx.*`, and `lora_app_shared.hpp` to
  `firmware/application/external/lora_rx/` (rename the main file to `main.cpp`);
- `main_lora_tx.cpp`, `ui_lora_tx.*`, `lora_app_shared.hpp`, `../src/lora_core.cpp`,
  and `../include/lora_core.hpp` to `firmware/application/external/lora_tx/`
  (rename the main file to `main.cpp`);
- `proc_lora_rx.*`, `proc_lora_tx.*`, and `lora_app_shared.hpp` to
  `firmware/baseband/`.

Add the five M0 `.cpp` files to `EXTCPPSRC` and `lora_rx`/`lora_tx` to
`EXTAPPLIST` in `firmware/application/external/external.cmake`.

In `firmware/baseband/CMakeLists.txt`, after external images are selected
(`add_to_firmware` is false), declare:

```cmake
set(MODE_CPPSRC proc_lora_rx.cpp)
DeclareTargets(LRRX lora_rx)
set(MODE_CPPSRC proc_lora_tx.cpp)
DeclareTargets(LRTX lora_tx)
```

Finally add two non-overlapping 32 KiB memory regions to
`firmware/application/external/external.ld` and output sections named
`.external_app_lora_rx` and `.external_app_lora_tx`. Each section must `KEEP`
its `.external_app.app_lora_*.application_information`; include matching
`ui::external_app` symbols, and include `lora_core` in the TX section.

Build with the official Docker workflow and `VERSION_STRING=v2.4.0`. The
baseband binary tags must be `LRRX.bin` and `LRTX.bin` before the application
export step. The resulting files appear in
`build/firmware/application/lora_rx.ppma` and `lora_tx.ppma`.
