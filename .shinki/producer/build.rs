use serde_json::json;
use std::{env, fs, path::PathBuf, process::Command};

fn run(cmd: &mut Command) {
    assert!(
        cmd.status().expect("launch native build").success(),
        "{cmd:?}"
    );
}

fn main() {
    let target = env::var("TARGET").unwrap();
    assert_eq!(target, "x86_64-unknown-linux-gnu");
    let root = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
        .join("../..")
        .canonicalize()
        .unwrap();
    let kit = PathBuf::from(env::var_os("SHINKI_COREKIT").expect("use .shinki/core-ci.py"));
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let build = out.join("cmake");
    println!("cargo:rerun-if-env-changed=SHINKI_COREKIT");
    println!("cargo:rerun-if-changed=build.rs");
    println!(
        "cargo:rerun-if-changed={}",
        kit.join("Source/FamilyApi/shinki-emu-abi/include")
            .display()
    );
    for input in [
        "COPYING.txt",
        ".shinki/DISTRIBUTION.md",
        ".shinki/source.json",
        ".shinki/licenses",
        "src",
        "deps",
        ".shinki/adapter.cpp",
        ".shinki/CMakeLists.txt",
        ".shinki/hooks.h",
    ] {
        println!("cargo:rerun-if-changed={}", root.join(input).display());
    }
    run(Command::new("cmake")
        .arg("-S")
        .arg(root.join(".shinki"))
        .arg("-B")
        .arg(&build)
        .args([
            "-G",
            "Ninja",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_CXX_STANDARD=17",
        ])
        .arg(format!("-Dkit={}", kit.display())));
    run(Command::new("cmake").arg("--build").arg(&build).args([
        "--parallel",
        "2",
        "--target",
        "system3",
    ]));
    let asset =
        |src: PathBuf, dest: &str| json!({"source":src.canonicalize().unwrap(),"dest":dest});
    let library = build
        .join("core/libshinki_emu_system3_sdl2.so")
        .canonicalize()
        .unwrap();
    let report = json!({
        "plugin_id":"system3-sdl2", "target":target,"artifact_kind":"native-shared","native_library":library,
        "resources":[],
        "licenses":[asset(root.join("COPYING.txt"),"licenses/COPYING.txt"),
            asset(root.join(".shinki/DISTRIBUTION.md"),"licenses/DISTRIBUTION.md"),
            asset(root.join(".shinki/source.json"),"licenses/source.json"),
            asset(root.join(".shinki/licenses/CoreKit-MIT.txt"),"licenses/CoreKit-MIT.txt"),
            asset(root.join(".shinki/licenses/CoreKit-APACHE.txt"),"licenses/CoreKit-APACHE.txt"),
            asset(root.join(".shinki/licenses/CoreKit-GPL-3.0.txt"),"licenses/CoreKit-GPL-3.0.txt"),
            asset(root.join("deps/ymfm/LICENSE"),"licenses/ymfm/LICENSE"),
            asset(root.join("deps/dr_libs/dr_mp3.h"),"licenses/dr_libs/dr_mp3.h"),
            asset(root.join("deps/stb/stb_vorbis.h"),"licenses/stb/stb_vorbis.h")]
    });
    fs::write(
        out.join("core-build.json"),
        serde_json::to_vec(&report).unwrap(),
    )
    .unwrap();
}
