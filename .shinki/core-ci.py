"""System3-sdl2 producer. CoreKit consumes the Cargo log and validates closure."""
import argparse
import hashlib
import shutil
import sys
import urllib.request
import zipfile
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
TARGET = "x86_64-unknown-linux-gnu"


WINDOWS = "x86_64-pc-windows-msvc"
WEB = "wasm32-unknown-emscripten"
SDL = {
    "SDL2-2.32.10": "af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e",
    "SDL2_ttf-2.24.0": "2dea8ea01e04756ead27e196a681034ed71342562a75b512ea279fcdfde83307",
}


def prepare_windows(out):
    bases, runtime, licenses = [], [], []
    for package, digest in SDL.items():
        name, version = package.split("-")
        filename = f"{name}-devel-{version}-VC.zip"
        archive = out / filename
        if not archive.exists():
            repo = name.replace("2", "")
            url = f"https://github.com/libsdl-org/{repo}/releases/download/release-{version}/{filename}"
            urllib.request.urlretrieve(url, archive)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
            raise ValueError(filename)
        with zipfile.ZipFile(archive) as z:
            z.extractall(out)
        base = out / package
        bases.append(base.as_posix())
        runtime.append(str(base / "lib/x64" / (name + ".dll")))
        licenses.append(dict(source=str(base / "LICENSE.txt"), dest=f"licenses/{name}.txt"))
    for notice in ("win-FTL.txt", "win-harfbuzz.txt"):
        licenses.append(dict(source=str(ROOT / ".shinki/licenses" / notice), dest="licenses/" + notice))
    os.environ["SYSTEM3_SDL_PREFIX"] = ";".join(bases)
    return dict(runtime=runtime, licenses=licenses, package_files=[], ndk_openmp=False)


def build_web(out):
    sys.path.insert(0, str(Path(os.environ["SHINKI_WEB_MANAGER"]) / "Platforms/Web"))
    import web
    build = out / "wasm"
    subprocess.run(["emcmake", "cmake", "-G", "Ninja", "-S", ".shinki", "-B", build,
                    "-Dkit=" + os.environ["SHINKI_COREKIT_ROOT"], "-DCMAKE_BUILD_TYPE=Release",
                    "-DCMAKE_CXX_FLAGS_RELEASE=-O1 -DNDEBUG"], check=True)
    subprocess.run(["cmake", "--build", build, "-j2"], check=True)
    web.package_core(ROOT, ROOT / ".shinki/web/web.json", build, out, "https://localhost")
    shutil.copyfile(out / "v2/system3-sdl2-web.zip", out / "core.zip")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", required=True, choices=[TARGET, WINDOWS, WEB])
    parser.add_argument("--mode", required=True, choices=["standalone"])
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    if args.target == WEB:
        return build_web(args.out)
    if args.target == WINDOWS:
        inputs = prepare_windows(args.out)
    elif os.environ.get("GITHUB_ACTIONS") == "true":
        subprocess.run(["sudo", "apt-get", "install", "-y", "--no-install-recommends",
                        "pax-utils", "python3-pyelftools", "libsdl2-dev",
                        "libsdl2-ttf-dev"], check=True)
    kit = Path(os.environ.get("SHINKI_COREKIT", ROOT.parent / "corekit")).resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    log = args.out / "cargo.jsonl"
    with log.open("wb") as stream:
        subprocess.run(["cargo", "build", "--locked", "--release", "--lib",
                        "--manifest-path", ".shinki/producer/Cargo.toml",
                        "--target", args.target, "--message-format=json"],
                       cwd=ROOT, env=dict(os.environ, SHINKI_COREKIT=str(kit)),
                       stdout=stream, check=True)
    reports = [Path(msg["out_dir"]) / "core-build.json" for msg in
               map(json.loads, log.read_bytes().splitlines())
               if msg.get("reason") == "build-script-executed"
               and (Path(msg["out_dir"]) / "core-build.json").is_file()]
    report, = reports
    manifest = json.loads(report.read_bytes())
    if args.target == WINDOWS:
        report.with_name("native-inputs.json").write_text(json.dumps(inputs), encoding="utf-8")
        return
    library = Path(manifest["native_library"])
    # Match the complete native descriptor against the reviewed candidate.
    runtime = json.loads((ROOT / ".shinki/runtime.json").read_bytes())
    implementation, = runtime["implementations"]
    describe = args.out.resolve() / "describe-core"
    subprocess.run(["cc", "-std=c11", "-I", kit / "Source/FamilyApi/shinki-emu-abi/include",
                    kit / "tools/core-ci/describe_core.c", "-ldl", "-o", describe], check=True)
    subprocess.run([describe, library, implementation["plugin_id"], implementation["family_id"],
                    runtime["display_name"], json.loads((ROOT / ".shinki/web/web.json").read_bytes())["version"]], check=True)
    # Only offer ELF dependencies to CoreKit. Its resolver decides the final closure.
    deps = set()
    for image in [library]:
        paths = subprocess.check_output(["/usr/bin/python3", "/usr/bin/lddtree", "-l", image],
                                        text=True).splitlines()
        for entry in paths[1:]:
            path = Path(entry)
            if not path.is_absolute() or not path.is_file():
                raise RuntimeError(f"unresolved import {entry} in {image}")
            deps.add(path.resolve())
    notices = {}
    if Path("/etc/debian_version").is_file():
        for path in sorted(deps):
            # A merged /usr may retain older /lib paths in the package database.
            names = [str(path)]
            if str(path).startswith("/usr/lib"):
                names.append(str(path)[4:])
            for name in names:
                owner = subprocess.run(["dpkg-query", "-S", name], capture_output=True, text=True)
                if owner.returncode == 0:
                    package = owner.stdout.split(":", 1)[0]
                    break
            else:
                raise RuntimeError(f"no package owner for {path}")
            notice = Path("/usr/share/doc") / package / "copyright"
            notices[package] = dict(source=str(notice.resolve(strict=True)),
                                    dest=f"licenses/debian/{package}/copyright")
    inputs = dict(runtime=sorted(map(str, deps)), licenses=list(notices.values()),
                  package_files=[], ndk_openmp=False)
    report.with_name("native-inputs.json").write_text(json.dumps(inputs), encoding="utf-8")


if __name__ == "__main__":
    main()
