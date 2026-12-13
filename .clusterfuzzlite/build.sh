#!/bin/bash -eu
# Builds VibeType's fuzz targets for ClusterFuzzLite. CC, CFLAGS and
# LIB_FUZZING_ENGINE come from the builder image (sanitizer and coverage
# flags included); only the engine library is built, no window or service.
cmake -S "$SRC/vibetype" -B build -DCMAKE_BUILD_TYPE=Debug \
  -DVT_BUILD_UI=OFF -DVT_BUILD_TESTS=OFF -DVT_BUILD_BENCH=OFF -DVT_OPTIMIZE=OFF \
  -DVT_BUILD_FUZZ=ON
cmake --build build --parallel --target fuzz_chord_file fuzz_import fuzz_keys
for t in fuzz_chord_file fuzz_import fuzz_keys; do
  cp "build/$t" "$OUT/"
done
# Seed corpora: the built-in chord packs, and a few small examples.
zip -qj "$OUT/fuzz_chord_file_seed_corpus.zip" "$SRC"/vibetype/dicts/*.toml
zip -qj "$OUT/fuzz_import_seed_corpus.zip" "$SRC"/vibetype/fuzz/corpus/import/*
zip -qj "$OUT/fuzz_keys_seed_corpus.zip" "$SRC"/vibetype/fuzz/corpus/keys/*
