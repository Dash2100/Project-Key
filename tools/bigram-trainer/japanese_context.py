"""Build japanese-context.bin and JapaneseCorrections.inc from a Mozc dictionary_oss directory."""
import pathlib
import struct
import sys
import json

src = pathlib.Path(sys.argv[1])
root = pathlib.Path(__file__).resolve().parents[2]
ids = (src / "id.def").read_text().splitlines()
assert "人名" in ids[1921] and "地域" in ids[1924] and "地域" in ids[1928]
entries = {}
files = sorted(src.glob("dictionary0?.txt"))
assert len(files) == 10
for path in files:
    for line in path.read_text().splitlines():
        kana, left, right, cost, word = line.split("\t")[:5]
        if len(kana) > 8 or " " in word:
            continue
        left, right, cost = int(left), int(right), int(cost)
        flags = int(1921 <= left <= 1923) | (int(1924 <= left <= 1928) << 1)
        key = "-".join(kana) + " " + word
        old = entries.get(key)
        if old:
            flags |= old[3]
            if old[0] <= cost:
                cost, left, right = old[:3]
        entries[key] = cost, left, right, flags

def fingerprint(key):
    value = 14695981039346656037
    for byte in key.encode():
        value = ((value ^ byte) * 1099511628211) & 0xffffffffffffffff
    return value

with (root / "core/data/japanese-context.bin").open("wb") as out:
    with (src / "connection_single_column.txt").open() as matrix:
        size = int(next(matrix))
        assert size == len(ids) and size < 4096
        out.write(struct.pack("<4sII", b"JPC1", size, len(entries)))
        costs = bytes(max(0, min(255, (int(x) + 4096) // 64)) for x in matrix)
        assert len(costs) == size * size
        out.write(costs)
    previous = -1
    for key, (_, left, right, flags) in sorted((fingerprint(k), v) for k, v in entries.items()):
        assert key > previous
        previous = key
        out.write(struct.pack("<QI", key, left | (right << 12) | (flags << 24)))
print(len(entries), "words")
with (root / "core/engine/model/JapaneseCorrections.inc").open("w", encoding="utf-8", newline="\n") as out:
    out.write("// Mozc dictionary_oss/reading_correction.tsv. See THIRD_PARTY_NOTICES.md.\n")
    for line in (src / "reading_correction.tsv").read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        word, error, correct = line.split("\t")[:3]
        out.write("    {" + ", ".join(json.dumps(x, ensure_ascii=False) for x in (error, word, correct)) + "},\n")
