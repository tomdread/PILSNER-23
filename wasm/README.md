# PILSNER-23 in a browser

This MPL-2.0 module runs the C++17 engine and all eight factory presets by
ERROR KIT (swtdr34mz). No JUCE or ARTomOS code is linked. The freestanding
headers and allocator are adapted from the tomdread/HEXENKESSEL wasm-engine
branch. One audio thread owns each instance.

Use Clang with the wasm32 target and Rust with wasm32-unknown-unknown installed.
From this directory run

    RUSTFLAGS="--remap-path-prefix=$HOME=home" cargo build --locked --release --target wasm32-unknown-unknown

Serve target/wasm32-unknown-unknown/release/pilsner23_wasm.wasm as pilsner23.wasm.
It takes no imports. Use web_alloc and web_free for worklet buffers.
The pilsner23_ functions in bridge.cpp expose normalized parameters in Params.h
order. The web version offers every integer loop length from 1 to 16 beats.
MIDI events are 8 bytes (little-endian frame, length, three data bytes).
Cable records are source, destination and colour bytes in Engine.h order.
The program snapshot contains four 289-byte loops, each with a count and up
to 96 hits (16-bit little-endian beat in units of 1/4096, 8-bit velocity).
The 16 status bytes hold run, preset, record mask, training, two register bytes,
LFO, one reserved byte, four levels and four loop positions.
