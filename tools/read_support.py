"""Verify a Companion support report and extract it to a new directory."""
import argparse
import hashlib
import io
from pathlib import Path


def read_sections(path):
    with path.open("rb") as source:
        raw = source.read(4 * 1024 * 1024 + 1)
    if len(raw) > 4 * 1024 * 1024:
        raise ValueError("Report exceeds 4 MiB")
    stream = io.BytesIO(raw)
    if stream.readline() != b"XCPDIAG 1\n":
        raise ValueError("Unknown report format")
    sections = {}
    while True:
        header = stream.readline(256)
        if header == b"END\n":
            break
        fields = header.decode("ascii").split()
        if len(fields) != 4 or fields[0] != "SECTION":
            raise ValueError("Invalid section header")
        _, name, count, expected = fields
        if name not in {"summary.txt", "companion.jsonl", "payload.txt", "transport.txt", "tester.txt"} or name in sections:
            raise ValueError("Unexpected section name")
        if not count.isdecimal() or int(count) > len(raw):
            raise ValueError("Invalid section length")
        data = stream.read(int(count))
        if len(data) != int(count) or hashlib.sha256(data).hexdigest() != expected.lower():
            raise ValueError(f"Damaged section: {name}")
        sections[name] = data
    if stream.read(1) or not {"summary.txt", "companion.jsonl"} <= sections.keys():
        raise ValueError("Incomplete or malformed report")
    return sections


def read_fields(data, separator):
    fields = {}
    for line in data.decode("utf-8", errors="replace").splitlines():
        key, found, value = line.partition(separator)
        if found:
            fields[key.strip()] = "".join(c for c in value.strip() if " " <= c <= "~")[:160]
    return fields


def summarize(sections):
    summary = read_fields(sections["summary.txt"], ":")
    status = read_fields(sections.get("payload.txt", b""), "=")
    if summary.get("Recent status") == "no":
        result = "No fresh payload status. Check that the payload started before assigning a USB failure."
    elif summary.get("USB device reported") == "no":
        result = "No USB source selected in the current status."
    elif summary.get("Decoded reports") == "no":
        result = "USB source selected, but no decoded input for this connection."
    elif summary.get("Decoded reports") != "yes":
        result = "Decoded input is unconfirmed in this report."
    elif summary.get("Virtual pad ready") == "no":
        result = "Input decoded, but the virtual pad did not report ready."
    elif summary.get("Virtual pad ready") != "yes":
        result = "Input decoded. Virtual pad readiness is unconfirmed."
    else:
        result = "Input decoded. Verify player assignment and game response manually."

    return "\n".join((
        f"Firmware: {status.get('firmware', 'unknown')}",
        f"Payload: {status.get('version', 'unknown')} ({status.get('build', 'unknown')})",
        f"USB VID:PID: {status.get('ids', 'unknown')}",
        f"Decoded reports for this connection: {status.get('connection_reports', 'unknown')}",
        f"Payload integrity: {summary.get('Integrity', 'unknown')}",
        result,
    ))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path)
    parser.add_argument("output", type=Path, nargs="?", help="Directory to create")
    parser.add_argument("--summary", action="store_true", help="Print verified diagnostic evidence")
    args = parser.parse_args()
    if not args.output and not args.summary:
        parser.error("provide an output directory or use --summary")
    try:
        sections = read_sections(args.report)
        if args.output:
            args.output.mkdir()
            for name, data in sections.items():
                (args.output / name).write_bytes(data)
        if args.summary:
            print(summarize(sections))
    except (ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
