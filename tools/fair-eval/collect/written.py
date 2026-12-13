"""Join the pieces the three models wrote (gen-brief.md) into <dir>/<register>.jsonl, one per register, for make_testset.py.

usage: written.py DIR      DIR holds <model>/<register>.txt, one piece per line

Each piece becomes a document {"url": "written:<model>:<register>:<line>", "body"}, so a row's source names its writer.
Prints the line counts, and what the format rules of the brief would reject; nothing is dropped or changed here.
"""
import json, re, sys
from pathlib import Path

ALLOWED = re.compile(r"^[一-鿿，。？！、；：「」]+$")
root = Path(sys.argv[1])
models = sorted(d.name for d in root.iterdir() if d.is_dir())
for register in sorted({f.stem for m in models for f in (root / m).glob("*.txt")}):
    records, counts = [], []
    for model in models:
        lines = (root / model / f"{register}.txt").read_text(encoding="utf-8").splitlines()
        counts.append(f"{model} {len(lines)}")
        records += [dict(url=f"written:{model}:{register}:{n}", body=line) for n, line in enumerate(lines, 1)]
    bodies = [r["body"] for r in records]
    odd = sum(1 for b in bodies if not ALLOWED.match(b))
    not_big5 = sorted({c for b in bodies for c in b if not c.encode("big5", "ignore")})
    with (root / f"{register}.jsonl").open("w", encoding="utf-8", newline="\n") as f:
        for r in records:
            f.write(json.dumps(r, ensure_ascii=False) + "\n")
    print(f"{register:10} {', '.join(counts)}; other characters in {odd} lines; repeated {len(bodies) - len(set(bodies))}; outside Big5: {''.join(not_big5)}")
