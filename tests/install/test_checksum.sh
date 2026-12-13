#!/bin/sh
# Checks that install/install.sh refuses an unchecked download
# (VT-REQ-SEC-003). A stand-in `curl` earlier in PATH serves the release
# archive given in $ARCHIVE and, depending on FAKE_SUM, a checksum that is
# missing, wrong, not a SHA-256, or right.
#   ARCHIVE=path/to/vibetype-<os>-<arch>.tar.gz sh tests/install/test_checksum.sh
set -eu
: "${ARCHIVE:?set ARCHIVE to a release archive}"
here="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/bin"

if command -v sha256sum >/dev/null 2>&1; then
  real="$(sha256sum "$ARCHIVE" | cut -d' ' -f1)"
else
  real="$(shasum -a 256 "$ARCHIVE" | cut -d' ' -f1)"
fi

cat > "$work/bin/curl" <<SHIM
#!/bin/sh
out=""; url=""
while [ \$# -gt 0 ]; do
  case "\$1" in
    -o) out="\$2"; shift 2 ;;
    --proto|--tlsv1.2|-f|-L|-s|-S|-fL|-fsSL|-sSL) [ "\$1" = --proto ] && shift; shift ;;
    -*) shift ;;
    *) url="\$1"; shift ;;
  esac
done
case "\$url" in
  *.sha256)
    case "\$FAKE_SUM" in
      missing) exit 22 ;;
      wrong) printf '%064d  x\n' 0 > "\$out" ;;
      notsha) printf 'not a checksum\n' > "\$out" ;;
      right) printf '%s  x\n' "$real" > "\$out" ;;
    esac ;;
  *) cp "$ARCHIVE" "\$out" ;;
esac
SHIM
chmod +x "$work/bin/curl"

fails=0
run() { # mode, expected status (ok|fail), text the output must contain
  prefix="$work/prefix-$1"
  set +e
  out="$(PATH="$work/bin:$PATH" FAKE_SUM="$1" VIBETYPE_PREFIX="$prefix" VIBETYPE_NO_SERVICE=1 \
         VIBETYPE_YES=1 VIBETYPE_VERSION=v0.0.0 sh "$here/install/install.sh" 2>&1)"
  status=$?
  set -e
  ok=1
  if [ "$2" = fail ]; then
    [ $status -ne 0 ] || ok=0
    [ ! -e "$prefix/bin/vibetype" ] || ok=0
  else
    printf '%s\n' "$out" | grep -q "Checksum OK" || ok=0
  fi
  printf '%s\n' "$out" | grep -q "$3" || ok=0
  if [ $ok = 1 ]; then echo "ok   $1"; else echo "FAIL $1 (status $status)"; printf '%s\n' "$out" | tail -5; fails=$((fails + 1)); fi
}

run missing fail "cannot download the checksum"
run wrong   fail "checksum mismatch"
run notsha  fail "is not a SHA-256"
run right   ok   "Checksum OK"
[ $fails -eq 0 ]
