# Japanese conversion data and evaluation

The live dictionary and bigrams still come from the model release. All extra lookups are local.
The Japanese engine supplies optional labels and transition costs to the shared lattice.
Other languages leave those callbacks empty. Missing metadata disables the extra scoring.
The first 12 ordinary candidates can also be reranked by their neighbours. Explicit selections
remain locked. A single POS pair per spelling is retained, so ambiguous words lose some analyses.

## Regenerating the shipped data

Use Mozc revision `ab464869f9730206a0d79a38490f25a7bc4d727f` and the Japan Post
[UTF-8 ZIP](https://www.post.japanpost.jp/service/search/zipcode/download/utf-zip.html).
The source archive used here had SHA-256 `a091fca4727f031abdf17235f6835984de6e4a8f14b053e9c5424d6aa1108cf4`.
Japan Post updates that URL periodically. Run from the repository root.

```sh
python3 tools/bigram-trainer/single_kanji.py "$MOZC/src/data/single_kanji/single_kanji.tsv" > core/engine/model/SingleKanji.inc
python3 tools/bigram-trainer/japanese_context.py "$MOZC/src/data/dictionary_oss"
python3 tools/bigram-trainer/japanese_postal.py utf_ken_all.zip
```

## Conversion benchmark

Build the Linux targets and use the directory containing the model files.

```sh
platforms/linux/build/JapaneseEval platforms/linux/build/mcbopomofo/Source/Data \
  < "$MOZC/src/data/dictionary_oss/evaluation.tsv" > /tmp/project-key-japanese.tsv
```

Each row reports input, expected text, first conversion and rank for a single selectable span
(0 if unavailable). Use only upstream OK rows with Conversion Expected commands. Compare exact
first results even when the upstream test permits a lower rank. This measures a curated regression
suite, not the frequency of errors in everyday typing. Multiple expected outputs can share an input.
The single-span denominator excludes input that requires several selections. ControllerTest separately
checks real key sequences, commits, private mode, reconversion and corrections.
