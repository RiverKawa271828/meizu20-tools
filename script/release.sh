#!/bin/sh
# release.sh — meizu20-tools release ceremony, one shot.
#
#   commit (if dirty) -> tag v<pkgver>-r<pkgrel> -> push -> deterministic
#   git-archive tarball -> GitHub Release carrying the tarball -> pmaports
#   APKBUILD bump (pkgrel + _rel pin) -> abuild checksum -> optional build.
#
# The pmaports APKBUILD pins the release asset by URL, so the release MUST
# be published before checksum runs (assets of a published release are
# anonymously fetchable from the build chroot; drafts are not).
#
# Usage:
#   script/release.sh [-m "commit message"] [--notes "release notes"]
#                     [--rel N] [--no-build]
#
#   --rel N   pin pkgrel/tag to N instead of bumping (bootstrap after the
#             repo split, or deliberate republish at the same number).
#             Also skips the APKBUILD edit when the _rel pin block is not
#             present yet (bootstrap APKBUILD rewrite is manual).
#
# Env:
#   NURA_WORK          workspace root holding pmos_linux/ + nura-meizu-m2381/
#                      (default $HOME/work; sandbox shells must export the
#                      HOST path — sandbox HOME differs)
#   NURA_PMB_WRAPPER   pmbootstrap wrapper
#                      (default $NURA_WORK/nura-meizu-m2381/script/pmbootstrap-meizu.sh)
#   GH_CONFIG_DIR      gh credentials (sandbox: export host ~/.config/gh)
#
# Completion discipline: this script waits on its own steps and checks
# artifacts on disk (checksum line landed, apk exists) — no pipeline-exit
# guesses (nura rule: judge completion by artifacts, not return codes of
# wrapped units).
set -eu

REPO=$(cd "$(dirname "$0")/.." && pwd)
NURA_WORK="${NURA_WORK:-$HOME/work}"
APORT="$NURA_WORK/pmos_linux/pmos/pmaports/device/downstream/meizu20-tools"
APKBUILD="$APORT/APKBUILD"
WRAPPER="${NURA_PMB_WRAPPER:-$NURA_WORK/nura-meizu-m2381/script/pmbootstrap-meizu.sh}"
APK_DIR="${NURA_APK_DIR:-$NURA_WORK/pmos_linux/pmos/.pmbootstrap/packages/edge/aarch64}"
GH_USER=RiverKawa271828

MSG=""; NOTES=""; REL=""; BUILD=1
while [ $# -gt 0 ]; do
	case "$1" in
	-m) MSG="$2"; shift 2 ;;
	--notes) NOTES="$2"; shift 2 ;;
	--rel) REL="$2"; shift 2 ;;
	--no-build) BUILD=0; shift ;;
	*) echo "unknown arg: $1" >&2; exit 2 ;;
	esac
done

die() { echo "FATAL: $*" >&2; exit 1; }
say() { echo "[release] $*"; }

command -v gh >/dev/null 2>&1 || die "gh not found"
command -v python3 >/dev/null 2>&1 || die "python3 not found"
[ -f "$APKBUILD" ] || die "APKBUILD not found: $APKBUILD (export NURA_WORK?)"
[ -f "$WRAPPER" ] || die "wrapper not found: $WRAPPER (export NURA_WORK?)"
cd "$REPO"

# 1 ── commit if dirty
if [ -n "$(git status --porcelain)" ]; then
	[ -n "$MSG" ] || die "dirty tree: pass -m \"commit message\" or commit first"
	git add -A
	git commit -m "$MSG"
fi
SHA=$(git rev-parse --short HEAD)

# 2 ── read identity from the APKBUILD
PKGNAME=$(sed -n 's/^pkgname="\{0,1\}\([^"]*\)"\{0,1\}$/\1/p' "$APKBUILD" | head -1)
PKGVER=$(sed -n 's/^pkgver="\{0,1\}\([^"]*\)"\{0,1\}$/\1/p' "$APKBUILD" | head -1)
CURL=$(sed -n 's/^pkgrel=\([0-9][0-9]*\)$/\1/p' "$APKBUILD")
[ -n "$PKGNAME" ] && [ -n "$PKGVER" ] && [ -n "$CURL" ] \
	|| die "cannot read pkgname/pkgver/pkgrel from $APKBUILD"

# 3 ── target pkgrel + tag
if [ -n "$REL" ]; then
	NREL="$REL"
	[ "$NREL" -ge "$CURL" ] || die "--rel $NREL is below current pkgrel $CURL"
else
	NREL=$((CURL + 1))
fi
TAG="v$PKGVER-r$NREL"
TB="$PKGNAME-$PKGVER-r$NREL.tar.gz"

say "repo $GH_USER/$PKGNAME @ $SHA -> tag $TAG (pkgrel $CURL -> $NREL)"

# 4 ── tag + push (remote tag = source of truth: if the release tag already
# exists remotely, adopt it — a rerun after a failed mid-ceremony must not
# rewrite history, and script-only commits past the tag are not packaged)
RTSHA=$(git ls-remote origin "refs/tags/$TAG" | cut -f1)
if [ -n "$RTSHA" ]; then
	say "tag $TAG already on remote ($(echo "$RTSHA" | cut -c1-8)) — adopting"
	git tag -f "$TAG" "$RTSHA"
else
	git tag "$TAG" HEAD
	git push origin master
	git push origin "$TAG"
fi
git push origin master || true

# 5 ── deterministic tarball + GitHub release (published, not draft)
git archive --format=tar.gz --prefix="${TB%.tar.gz}/" "$TAG" -o "$TB"
if [ -n "$NOTES" ]; then
	gh release create "$TAG" "$TB" --title "$TAG" --notes="$NOTES" \
		|| die "gh release create failed (tag already released? rerun manually)"
else
	gh release create "$TAG" "$TB" --title "$TAG" \
		|| die "gh release create failed (tag already released? rerun manually)"
fi
rm -f "$TB"

# 6 ── APKBUILD bump (anchored edits; skip on bootstrap pin)
if [ "$NREL" != "$CURL" ] || grep -q '^_rel=' "$APKBUILD"; then
	python3 - "$APKBUILD" "$NREL" <<'EOF'
import re, sys
p, n = sys.argv[1], sys.argv[2]
s = open(p).read()
s2 = re.sub(r'(?m)^pkgrel=\d+$', f'pkgrel={n}', s, count=1)
assert s2 != s, "pkgrel anchor missing"
s3 = re.sub(r'(?m)^_rel=\d+$', f'_rel={n}', s2, count=1)
assert s3 != s2, "_rel pin anchor missing"
open(p, 'w').write(s3)
EOF
	say "APKBUILD bumped: pkgrel/_rel = $NREL"
else
	say "bootstrap: _rel pin block absent, APKBUILD untouched"
fi

# 7 ── checksum (fetches the fresh asset; verifies sha512sums landed)
# The wrapper is submit-and-return (systemd-run, no --pipe): poll for the
# sha512 line actually changing, never trust the wrapper exit (nura rule:
# judge completion by artifacts on disk).
OSUM=$(awk '/^sha512sums=/{f=1;next} f&&/^[^ ]/{f=0} f' "$APKBUILD" | head -1)
"$WRAPPER" checksum "$PKGNAME"
for i in $(seq 1 60); do
	NSUM=$(awk '/^sha512sums=/{f=1;next} f&&/^[^ ]/{f=0} f' "$APKBUILD" | head -1)
	[ -n "$NSUM" ] && [ "$NSUM" != "$OSUM" ] && break
	pgrep -f 'pmbootstrap.py.*checksum' >/dev/null 2>&1 || sleep 1
	sleep 4
done
[ -n "$NSUM" ] && [ "$NSUM" != "$OSUM" ] \
	|| die "checksum did not update sha512sums (asset fetch failed?)"
say "sha512sums updated: ${NSUM%% *}"

# 8 ── build (same discipline: poll the apk landing, not the wrapper exit)
if [ "$BUILD" = 1 ]; then
	MARKER=$(mktemp)
	"$WRAPPER" build "$PKGNAME" --force
	APK="$APK_DIR/$PKGNAME-$PKGVER-r$NREL.apk"
	for i in $(seq 1 200); do
		[ -f "$APK" ] && [ "$APK" -nt "$MARKER" ] && break
		pgrep -f 'pmbootstrap.py.*build' >/dev/null 2>&1 || 			pgrep -f 'abuild' >/dev/null 2>&1 || sleep 1
		sleep 5
	done
	[ -f "$APK" ] && [ "$APK" -nt "$MARKER" ] \
		|| die "apk did not land: $APK (check: pmbootstrap log)"
	rm -f "$MARKER"
	say "apk on disk: $APK"
fi

say "DONE  tag=$TAG  sha=$SHA  asset=$TB"
say "next: record the new tools version in nura MANIFEST/AGENTS (narrative),"
say "      deploy = apk leg (script/upgrade.sh or devpush+apk add)"
