#!/bin/sh
# Builds Project Key's browser WebAssembly demo (dist/projectkey.js + dist/projectkey.wasm).
# Requires Emscripten (emcc) in PATH.
set -eu
cd "$(dirname "$0")"

if ! command -v emcc >/dev/null 2>&1; then
  echo "error: emcc not found in PATH. Install Emscripten (https://emscripten.org/) first." >&2
  exit 1
fi

MCB=../../platforms/macos/build/mcbopomofo
if [ ! -d "$MCB/Source/Engine" ]; then
  ../../tools/fetch-mcbopomofo.sh "$MCB"
fi

mkdir -p dist
DATA="$MCB/Source/Data/data.txt"
[ -f ../../tools/bigram-trainer/.cache/data.txt ] && DATA=../../tools/bigram-trainer/.cache/data.txt

MCB_SRC="
  $MCB/Source/Engine/AssociatedPhrasesV2.cpp
  $MCB/Source/Engine/ByteBlockBackedDictionary.cpp
  $MCB/Source/Engine/McBopomofoLM.cpp
  $MCB/Source/Engine/MemoryMappedFile.cpp
  $MCB/Source/Engine/ParselessLM.cpp
  $MCB/Source/Engine/ParselessPhraseDB.cpp
  $MCB/Source/Engine/PhraseReplacementMap.cpp
  $MCB/Source/Engine/UTF8Helper.cpp
  $MCB/Source/Engine/UserOverrideModel.cpp
  $MCB/Source/Engine/UserPhrasesLM.cpp
  $MCB/Source/Engine/Mandarin/Mandarin.cpp
  $MCB/Source/Engine/gramambular2/reading_grid.cpp
"
CORE_SRC="
  ../../core/engine/model/Lexicon.cpp
  ../../core/engine/model/LatticeDecoder.cpp
  ../../core/engine/engines/Composer.cpp
  ../../core/engine/engines/GridComposer.cpp
  ../../core/engine/engines/zhuyin/ZhuyinComposer.cpp
  ../../core/engine/engines/pinyin/Reading.cpp
  ../../core/engine/engines/pinyin/PinyinIndex.cpp
  ../../core/engine/engines/pinyin/PinyinComposer.cpp
  ../../core/engine/engines/japanese/JapaneseComposer.cpp
  ../../core/engine/model/Bigram.cpp
  ../../core/engine/model/CharModel.cpp
  ../../core/engine/model/SentenceModel.cpp
  ../../core/engine/model/PersonalModel.cpp
  ../../core/engine/model/UserChoices.cpp
  ../../core/engine/model/MixedWords.cpp
  ../../core/engine/model/InputMacro.cpp
"

# shellcheck disable=SC2086
em++ -std=c++20 -O2 \
  wasm_bridge.cpp $CORE_SRC $MCB_SRC \
  -I../../core/engine -I"$MCB/Source/Engine" \
  -s WASM=1 \
  -s MODULARIZE=1 \
  -s EXPORT_NAME=CreateProjectKey \
  -s ALLOW_MEMORY_GROWTH=1 \
  -s MAXIMUM_MEMORY=4GB \
  -s EXPORTED_RUNTIME_METHODS='["ccall","cwrap","UTF8ToString","FS"]' \
  --preload-file "$DATA@/data.txt" \
  --preload-file "../../core/data/mixed-words.txt@/mixed-words.txt" \
  -o dist/projectkey.js

cp index.html dist/index.html
echo "built tools/wasm/dist/projectkey.js + dist/index.html"
