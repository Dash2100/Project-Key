"""Compare immediate Enter latency and committed text on the same frozen sample."""
import csv
from pathlib import Path
import subprocess
import sys

from run import check_frozen, to_keys


def sample(root):
    keys = []
    for path in sorted((root / "tests/fair").glob("fresh-2026-12-c*-typed.tsv")):
        check_frozen(path)
        with path.open(encoding="utf-8", newline="") as stream:
            rows = csv.DictReader(stream, delimiter="\t", quoting=csv.QUOTE_NONE)
            keys.extend(to_keys(row["zhuyin"]) for row in rows)
    if len(keys) != 5700:
        sys.exit(f"Expected 5700 inputs, got {len(keys)}")
    return "".join(line + "\n" for line in keys[::19]).encode("ascii")


def main():
    root = Path(__file__).resolve().parents[2]
    models = Path(sys.argv[2]) if len(sys.argv) > 2 else root / "tools/bigram-trainer/.cache"
    command = [sys.argv[1], (models / "data.txt").as_posix(), (models / "bigram.bin").as_posix()]
    inputs = sample(root)
    reference = None
    for mode in ("sync", "strict", "wide"):
        print(f"RefineReplay {mode}", flush=True)
        output = subprocess.run([*command, mode], input=inputs, stdout=subprocess.PIPE, check=True).stdout
        lines = output.splitlines()
        if len(lines) != 300 or any(b"\t" not in line for line in lines):
            sys.exit("Incomplete replay output")
        text = [line.rsplit(b"\t", 1)[0] for line in lines]
        if reference is None:
            reference = text
        elif text != reference:
            mismatches = sum(a != b for a, b in zip(text, reference))
            sys.exit(f"{mode}: {mismatches} commits differ from sync")
    print("All 300 commits match sync")


if __name__ == "__main__":
    main()
