"""Build a local native candidate through CoreKit, including closure and ZIP checks."""
import argparse
from pathlib import Path
import os
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("kit", type=Path)
parser.add_argument("target")
parser.add_argument("output", type=Path)
args = parser.parse_args()
kit = args.kit.resolve()
tools = kit / "tools/core-ci"
calls = "\n".join(p.read_text(encoding="utf8") for p in (root / ".github/workflows").glob("*.yml")
                  if "core-publish.yml@" in p.read_text(encoding="utf8"))
pins = set(re.findall(r"core-(?:ci|publish)\.yml@([0-9a-f]{40})", calls))
rev = subprocess.check_output(["git", "-C", kit, "rev-parse", "HEAD"], text=True).strip()
if pins != {rev}:
    raise ValueError("Use the exact CoreKit revision from the release workflow")
producer, = set(re.findall(r"^ +producer: ([\w.-]+)$", calls, re.M))
plugin, = set(re.findall(r"^ +plugin-id: ([\w.-]+)$", calls, re.M))
attribution, = (root / ".shinki").glob("*attribution.json")
commit = subprocess.check_output(["git", "-C", root, "rev-parse", "HEAD"], text=True).strip()
repo = subprocess.check_output(["git", "-C", root, "remote", "get-url", "origin"], text=True).strip().removesuffix(".git")
env = dict(os.environ, SHINKI_COREKIT_ROOT=str(kit), SHINKI_COREKIT=str(kit),
           COREKIT_REV=rev, CORE_ATTRIBUTION=str(attribution), RUSTUP_TOOLCHAIN="stable")


def run(*cmd):
    subprocess.run(cmd, cwd=root, env=env, check=True)


out = args.output.resolve()
out.mkdir(parents=True, exist_ok=False)
stage = out / "artifact"
run(sys.executable, "-B", ".shinki/core-ci.py", "--target", args.target,
    "--mode", "standalone", "--out", out)
common = ["--source", root, "--producer", producer, "--plugin-id", plugin,
          "--target", args.target, "--mode", "standalone", "--cargo-messages", out / "cargo.jsonl"]
run("cargo", "run", "--locked", "--manifest-path", kit / "Cargo.toml",
    "-p", "shinki-emu-core-closure", "--target", "host-tuple", "--",
    "--corekit", kit, *common, "--output", out / "closure.json")
run(sys.executable, "-B", tools / "stage_core.py", *common, "--commit", commit,
    "--repo", repo, "--attribution", attribution, "--closure", out / "closure.json", "--output", stage)
run(sys.executable, "-B", tools / "verify_core_asset.py", stage,
    "--target", args.target, "--plugin-id", plugin, "--mode", "standalone")
print(stage / "receipt.json")
