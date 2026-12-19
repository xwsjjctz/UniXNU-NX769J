#!/usr/bin/env python3
"""Run host-only A750 tests with the real Adreno ring. No phone or vendor firmware."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

DEVICE = Path(__file__).resolve().parents[1]
PIN = "76b488fe62149d1ebf59ad74d27ffb07f4a3df07"


def run(*args):
    subprocess.run(list(map(str, args)), check=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--driver", type=Path, default=DEVICE / ".cache/Adreno740")
    ap.add_argument("--core", type=Path, default=DEVICE.parent / "UniXNU")
    ap.add_argument("--zig-wsl", action="store_true", help="compile with Python ziglang on Windows and run in WSL")
    ap.add_argument("--linux-inputs", action="store_true", help="also verify the cached Linux sources")
    args = ap.parse_args()
    core = args.core.resolve()
    driver = args.driver.resolve()
    rev = subprocess.check_output(["git", "-C", driver, "rev-parse", "HEAD"], text=True).strip()
    if rev != PIN:
        raise SystemExit(f"Expected Adreno740 {PIN}, found {rev}")
    pins = json.loads((DEVICE / "scripts/data/nx769j-adreno-inputs.json").read_text())
    if args.linux_inputs:
        files = pins["linux"]["files"]
        for name, digest in files.items():
            path = DEVICE / ".cache/adreno-source" / name
            if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
                raise SystemExit(f"Missing or mismatched Linux input: {name}")
        print(f"PASS: {len(files)} Linux inputs", flush=True)
    cache = DEVICE / ".cache"
    cache.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as temp:
        root = Path(temp)
        src = root / "driver"
        shutil.copytree(driver, src, ignore=shutil.ignore_patterns(".git"))
        for patch in sorted((DEVICE / "patches/drivers/Adreno740").glob("*.patch")):
            run("git", "-C", src, "apply", patch)
        for name in pins["adreno740_sources"]:
            if not (src / name).is_file():
                raise SystemExit(f"Missing driver file: {name}")
        print("PASS: iOS 16 driver patches and source inventory", flush=True)
        (root / "IOKit").mkdir()
        for name in ("IOLib.h", "IOTypes.h"):
            (root / "IOKit" / name).write_text('#include "XnuMemoryFixture.h"\n')
        # The host has no GPU. Substitute only the ARM barrier in the test copy.
        preempt = src / "NativeAdrenoPreempt.cpp"
        preempt.write_text(preempt.read_text().replace('__asm__ volatile("dsb sy":::"memory");',
                                                       '__atomic_thread_fence(__ATOMIC_SEQ_CST);'))
        pm = core / "kits/AdrenoPM4"
        cc, cxx = ["cc"], ["c++"]
        if args.zig_wsl:
            zig = [sys.executable, "-m", "ziglang"]
            target = ["-target", "x86_64-linux-musl"]
            cc, cxx = zig + ["cc"] + target, zig + ["c++"] + target
        run(*cc, "-c", pm / "AdrenoPM4.c", "-o", root / "pm4.o")
        for test in (src / "tests/test_ring.cpp", DEVICE / "package/tests/gpu-ring-test.cpp"):
            exe = root / test.stem
            run(*cxx, "-std=c++17", "-I", root, "-I", src, "-I", src / "tests", "-I", pm,
                "-I", DEVICE / "package/gpu", test, src / "NativeAdrenoRing.cpp", preempt,
                root / "pm4.o", "-o", exe)
            if args.zig_wsl:
                subprocess.run(["wsl.exe", "-d", "Ubuntu", "--", "./" + exe.name], cwd=root, check=True)
            else:
                run(exe)


if __name__ == "__main__":
    main()
