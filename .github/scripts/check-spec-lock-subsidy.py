"""Replay fixed SpecLock inputs and require actual library responses."""

import os
import struct
import subprocess
import tempfile
from pathlib import Path


def subsidy(height):
    return struct.pack("<BQ", 3, height)


def main():
    cases = [
        (subsidy(0), {"Btcd": "5000000000"}),
        (subsidy(209999), {"Btcd": "5000000000"}),
        (subsidy(210000), {"Btcd": "2500000000"}),
        (subsidy(33 * 210000 - 1), {"Btcd": "1"}),
        (subsidy(33 * 210000), {"Btcd": "0"}),
        (subsidy(2**31 - 1), {"Btcd": "0"}),
        (subsidy(2**31), {}),
        (subsidy(2**32), {}),
        (subsidy(210000)[:-1], {}),
        (struct.pack("<BQ", 4, 210000), {}),
    ]
    env = {**os.environ, "FUZZ": "spec_lock", "LOG_OUTPUTS": "1"}
    print("=== SpecLock subsidy replay ===", flush=True)
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "input"
        for data, expected in cases:
            path.write_bytes(data)
            run = subprocess.run(
                ["./bitcoinfuzz", str(path)], env=env, text=True, capture_output=True
            )
            if run.returncode:
                raise SystemExit(run.stdout + run.stderr)
            lines = run.stdout.splitlines()
            replies = [
                (name.removeprefix("Module: "), result)
                for name, result in zip(lines, lines[1:])
                if name.startswith("Module: ")
            ]
            if sorted(replies) != sorted((k, "Result: " + v) for k, v in expected.items()):
                raise SystemExit(f"input={data.hex()} expected={expected}\n{run.stdout}")
            print(f"{data.hex()} -> {expected}")
    print("=== SpecLock subsidy replay passed ===")


if __name__ == "__main__":
    main()
