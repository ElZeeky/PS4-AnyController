"""Verify exported Companion support reports using a headless simulator binary."""
import argparse
import base64
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
from read_support import read_sections, summarize


def export_report(simulator, sandbox, *, stale):
    fixture = ROOT / "app/tests/fixture"
    data = sandbox / "data"
    shutil.copytree(fixture / "data", data)
    bundle = sandbox / "app0/assets/payload"
    bundle.mkdir(parents=True)
    stub = base64.b64decode((fixture / "app0/assets/payload/AnyController.fixture").read_bytes())
    (bundle / "AnyController.elf").write_bytes(stub)
    installed = data / "payloads"
    installed.mkdir(exist_ok=True)
    (installed / "AnyController.elf").write_bytes(stub)
    status = data / "AnyController.status"
    status.write_bytes(status.read_bytes() + b"\nconnection_reports=0\n"
                       b"config_error=QA_PRIVATE_MARKER\nhid_pressed=FFFFFF\n")
    if stale:
        old = time.time() - 90
        os.utime(status, (old, old))
    (data / "AnyController.log").write_text(
        "xcp: QA_PRIVATE_MARKER\n"
        "xcp: DualSense probe: GET_REPORT(feature 0x05) on iface 3 -> 41\n"
        "xcp: control polling failed (-7)\n"
        + "xcp: read: ep 0x84 ret=0x802400FF transferred=0\n" * 24,
        encoding="ascii",
    )
    script = sandbox / "run.txt"
    script.write_text(
        "wait 20\ntap R1\ntap R1\ntap CROSS\ntap CROSS\nwait 4\ntap CIRCLE\ntap OPTIONS+CIRCLE\n",
        encoding="ascii",
    )
    environment = dict(os.environ, XCP_HOST_ROOT=str(sandbox), XCP_SIM_SCRIPT=str(script))
    subprocess.run([simulator], cwd=ROOT, env=environment, timeout=15, check=True)
    report, = (data / "AnyController/support").glob("*.xcpdiag")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("simulator", type=Path)
    simulator = parser.parse_args().simulator.resolve(strict=True)
    fixtures = list((ROOT / "tests/fixtures/support").glob("*.xcpdiag"))
    assert len(fixtures) >= 6
    for fixture in fixtures:
        assert summarize(read_sections(fixture))
    with tempfile.TemporaryDirectory(prefix="xcp-support-") as temp:
        workspace = Path(temp)
        fresh = export_report(simulator, workspace / "fresh", stale=False)
        sections = read_sections(fresh)
        assert len(sections) == 5
        assert b"connection_reports=0" in sections["payload.txt"]
        assert b"status_readable=yes" in sections["payload.txt"]
        assert b"Recent status: yes" in sections["summary.txt"]
        assert b"Integrity: Size and SHA-256 match" in sections["summary.txt"]
        assert b"Read errors: 24" in sections["transport.txt"]
        assert b"calibration=1 interrupt_input=0 control_input=0 control_failed=1" in sections["transport.txt"]
        assert all(b"QA_PRIVATE_MARKER" not in content and b"hid_pressed" not in content
                   for content in sections.values())
        assert "no decoded input" in summarize(sections)
        stale = read_sections(export_report(simulator, workspace / "stale", stale=True))
        assert "No fresh payload status" in summarize(stale)
        damaged = workspace / "damaged.xcpdiag"
        damaged.write_bytes(fresh.read_bytes().replace(b"Recent status: yes", b"Recent status: xyz", 1))
        try:
            read_sections(damaged)
        except ValueError:
            pass
        else:
            raise AssertionError("Corruption was accepted")
    print(f"Support export passed: {len(fixtures)} legacy fixtures, fresh and stale runs, privacy and integrity.")


if __name__ == "__main__":
    main()
