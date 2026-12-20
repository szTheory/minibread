#!/bin/sh
# Cut a release at the milestone-close gate.
#
# Verifies the tree is clean, HEAD is origin/main, and the tag does not exist;
# then creates an annotated vX.Y.Z tag from VERSION and pushes it. The push
# triggers .github/workflows/release.yml, which gates, rehearses and publishes.
#
# Usage: tools/cut-release.sh [--dry-run]
set -eu

ROOT=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

DRY_RUN=false
case "${1:-}" in
    '') ;;
    --dry-run) DRY_RUN=true ;;
    *) printf '%s\n' "Usage: $0 [--dry-run]" >&2; exit 2 ;;
esac

[ -z "$(git status --porcelain)" ] || {
    printf '%s\n' 'error: working tree is not clean' >&2
    exit 1
}

BRANCH=$(git branch --show-current)
[ "$BRANCH" = "main" ] || {
    printf '%s\n' "error: cut releases from main (currently on '$BRANCH')" >&2
    exit 1
}

VERSION=$(sed -n '1p' VERSION)
TAG="v$VERSION"

if git rev-parse --verify --quiet "refs/tags/$TAG" >/dev/null; then
    printf '%s\n' "error: tag $TAG already exists" >&2
    exit 1
fi

if git remote get-url origin >/dev/null 2>&1; then
    git fetch --quiet origin main
    if ! git rev-parse --verify --quiet origin/main >/dev/null; then
        printf '%s\n' 'error: origin/main does not exist' >&2
        exit 1
    fi
    [ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] || {
        printf '%s\n' 'error: HEAD is not origin/main; push first' >&2
        exit 1
    }
else
    printf '%s\n' 'warning: no origin remote; the tag will be local only' >&2
fi

NOTES="docs/releases/$TAG.md"
[ -f "$NOTES" ] || {
    printf '%s\n' "error: missing curated release notes: $NOTES" >&2
    exit 1
}

git tag -a "$TAG" -m "MiniBread $TAG"

if [ "$DRY_RUN" = true ]; then
    printf '%s\n' "dry run: created local tag $TAG (not pushed)"
    exit 0
fi

git push origin "$TAG"
printf '%s\n' "pushed $TAG — the Release workflow will gate, rehearse and publish it"
