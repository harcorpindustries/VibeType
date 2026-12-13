# OSS-Fuzz's builder image, pinned by digest.
FROM gcr.io/oss-fuzz-base/base-builder@sha256:e96426c2bc4ae3ed9052ee49fbe6e00dae56e5be0b2b272282bf9d36723dcb52
COPY .clusterfuzzlite/requirements.txt /tmp/requirements.txt
RUN python3 -m pip install --no-cache-dir --require-hashes -r /tmp/requirements.txt
COPY . $SRC/vibetype
WORKDIR $SRC/vibetype
COPY .clusterfuzzlite/build.sh $SRC/
