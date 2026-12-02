"""Replay regression tests. Pass the built AnyController-Inspector executable."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inspector", type=Path)
    inspector = parser.parse_args().inspector.resolve(strict=True)

    with tempfile.TemporaryDirectory(prefix="xcp-replay-") as directory:
        root = Path(directory)
        capture = root / "input.txt"
        descriptor = root / "descriptor.bin"
        # Report 1 carries a button. Report 2 carries X/Y and a four-way hat.
        descriptor.write_bytes(bytes.fromhex(
            "05 01 09 05 A1 01 85 01 05 09 09 02 15 00 25 01 "
            "75 01 95 01 81 02 75 07 95 01 81 01 "
            "85 02 05 01 09 30 09 31 15 00 26 FF 00 75 08 95 02 81 02 "
            "09 39 15 01 25 04 75 08 95 01 81 42 C0"
        ))
        capture.write_text(
            "xcp: ordinary log message 00 00\n"
            "xcp: xcpcapture 0000 01 01\n"
            "xcp: xcpcapture 0001 02 00 FF 02\n"
            "xcp: xcpcapture 0002 02 80 80 05\n",
            encoding="ascii",
        )
        replay = subprocess.run(
            [inspector, "--play", capture, "--descriptor", descriptor],
            check=True, capture_output=True, text=True, timeout=15,
        ).stdout
        assert "3 report(s) decoded, 0 rejected" in replay, replay
        right = next(line for line in replay.splitlines() if "0001" in line)
        neutral = next(line for line in replay.splitlines() if "0002" in line)
        assert "RIGHT" in right and "UP" not in right and "CROSS" in right, right
        assert "RIGHT" not in neutral and "CROSS" in neutral, neutral

        capture.write_text("01 80 80 80 80 00 00 00 08 00 00\n", encoding="ascii")
        unknown = subprocess.run(
            [inspector, "--play", capture], capture_output=True, text=True, timeout=15,
        )
        assert unknown.returncode == 2 and "0 report(s) decoded, 1 rejected" in unknown.stdout

        descriptor.write_bytes(b"\x05")
        rejected = subprocess.run(
            [inspector, "--play", capture, "--descriptor", descriptor],
            capture_output=True, text=True, timeout=15,
        )
        assert rejected.returncode == 1 and "invalid" in rejected.stderr
    print("Inspector replay passed: split report IDs, four-way hat, unknown protocol and invalid descriptor.")


if __name__ == "__main__":
    main()
