// SPDX-License-Identifier: MPL-2.0
use std::{env, path::PathBuf, process::Command};

fn main() {
    let dir = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    for path in ["../dsp", "sysinc", "bridge.cpp", "wasm_libc.c"] {
        println!("cargo:rerun-if-changed={path}");
    }
    for file in [
        "../dsp/Engine.cpp",
        "../dsp/Params.cpp",
        "bridge.cpp",
        "wasm_libc.c",
    ] {
        let obj = dir
            .join(file.rsplit('/').next().unwrap())
            .with_extension("o");
        let mut cc = Command::new("clang");
        if file.ends_with(".cpp") {
            cc.args([
                "-std=c++17",
                "-fno-exceptions",
                "-fno-rtti",
                "-fno-threadsafe-statics",
                "-fno-c++-static-destructors",
            ]);
        }
        let status = cc
            .args([
                "--target=wasm32",
                "-O3",
                "-ffreestanding",
                "-fno-builtin",
                "-nostdinc",
                "-Isysinc",
                "-I../dsp",
                "-c",
                file,
                "-o",
            ])
            .arg(&obj)
            .status()
            .expect("clang with wasm32 support required");
        assert!(status.success(), "failed to compile {file}");
        println!("cargo:rustc-link-arg={}", obj.display());
    }
}
