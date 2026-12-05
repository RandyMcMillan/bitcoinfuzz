"""Replay fixed SpecLock inputs and require actual library responses."""

import argparse
import os
import struct
import subprocess
import tempfile
from pathlib import Path

MODULE_NAMES = ("Bitcoin", "Btcd", "Gocoin")


def subsidy(height):
    return struct.pack("<BQ", 3, height)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("modules", nargs="+", choices=MODULE_NAMES)
    modules = set(parser.parse_args().modules)

    def shared(sats):
        return dict.fromkeys(MODULE_NAMES, sats)

    cases = [
        (subsidy(0), shared("5000000000")),
        (subsidy(209999), shared("5000000000")),
        (subsidy(210000), shared("2500000000")),
        (subsidy(33 * 210000 - 1), shared("1")),
        (subsidy(33 * 210000), shared("0")),
        (subsidy(2**31 - 1), shared("0")),
        (subsidy(2**31), {"Gocoin": "0"}),
        (subsidy(2**32 - 1), {"Gocoin": "0"}),
        (subsidy(2**32), {}),
        (subsidy(210000)[:-1], {}),
        (struct.pack("<BQ", 4, 210000), {}),
    ]
    env = {**os.environ, "FUZZ": "spec_lock", "LOG_OUTPUTS": "1"}
    print("=== SpecLock subsidy replay ===", flush=True)
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "input"
        for data, expected in cases:
            expected = {name: sats for name, sats in expected.items() if name in modules}
            path.write_bytes(data)
            run = subprocess.run(
                ["./bitcoinfuzz", str(path)], env=env, text=True, capture_output=True
            )
            if run.returncode:
                raise SystemExit(run.stdout + run.stderr)
            lines = run.stdout.splitlines()
            # libFuzzer may replay a fixed input for leak detection.
            replies = {
                (name.removeprefix("Module: "), result)
                for name, result in zip(lines, lines[1:])
                if name.startswith("Module: ")
            }
            want = {(name, f"Result: {sats}") for name, sats in expected.items()}
            if replies != want:
                raise SystemExit(f"input={data.hex()} expected={expected}\n{run.stdout}")
            print(f"{data.hex()} -> {expected}")
    print("=== SpecLock subsidy replay passed ===")


if __name__ == "__main__":
    main()
