#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Move this branch and its Kodi branch to the current CoreELEC, then pin Kodi
# and the add-ons. Nothing is pushed without --push.
#
#   tools/am9/update.sh          rebase and pin locally
#   tools/am9/update.sh --pin    only pin the latest Kodi and add-on commits
#   tools/am9/update.sh --push   the same, then push both branches
set -euo pipefail

CE_URL="${CE_URL:-https://github.com/CoreELEC/CoreELEC.git}"
CE_BRANCH="${CE_BRANCH:-coreelec-22}"
KODI_UP_URL="${KODI_UP_URL:-https://github.com/CoreELEC/xbmc.git}"
KODI_URL="${KODI_URL:-https://github.com/albaintor/xbmc-corelec.git}"
KODI_BRANCH="${KODI_BRANCH:-am9-video-processor}"
KODI_ARCHIVE="${KODI_ARCHIVE:-https://github.com/albaintor/xbmc-corelec/archive}"
ADDON_URL="${ADDON_URL:-https://github.com/albaintor/kodi-video-processing-am9.git}"
ADDON_BRANCH="${ADDON_BRANCH:-kodi-api}"
ADDON_ARCHIVE="${ADDON_ARCHIVE:-https://github.com/albaintor/kodi-video-processing-am9/archive}"
DTM_URL="${DTM_URL:-https://github.com/albaintor/kodi-video-processing-dtm.git}"
DTM_BRANCH="${DTM_BRANCH:-main}"
DTM_ARCHIVE="${DTM_ARCHIVE:-https://github.com/albaintor/kodi-video-processing-dtm/archive}"

die() { echo "error: $*" >&2; exit 1; }

push=no rebase=yes
for arg; do
  case "$arg" in
    --push) push=yes ;;
    --pin) rebase=no ;;
    *) die "unknown option $arg" ;;
  esac
done

cd "$(git rev-parse --show-toplevel)"
KODI_DIR="${KODI_DIR:-$PWD/../xbmc-corelec}"
KODI_MK=projects/Amlogic-ce/packages/mediacenter/kodi/package.mk
ADDON_MK=projects/Amlogic-ce/packages/mediacenter/am9-video-processing/package.mk
DTM_MK=projects/Amlogic-ce/packages/mediacenter/kodi-video-processing-dtm/package.mk
branch=$(git symbolic-ref --short HEAD) || die "check out the branch to update"
[ -z "$(git status --porcelain --untracked-files=no)" ] || die "commit or stash your changes first"

version() { sed -n 's/^PKG_VERSION="\(.*\)"/\1/p'; }

if [ ! -e "$KODI_DIR/.git" ]; then
  echo "Cloning the Kodi branch to $KODI_DIR"
  git clone -q --filter=blob:none --branch "$KODI_BRANCH" "$KODI_URL" "$KODI_DIR"
fi
kodi() { git -C "$KODI_DIR" "$@"; }
[ -z "$(kodi status --porcelain --untracked-files=no)" ] || die "$KODI_DIR has uncommitted changes"
kodi fetch -q "$KODI_URL" "$KODI_BRANCH"
kodi checkout -q -B "$KODI_BRANCH" FETCH_HEAD
kodi_remote=$(kodi rev-parse HEAD)
ce_remote=$(git ls-remote origin "refs/heads/$branch" | cut -f1)

if [ "$rebase" = yes ]; then
  git fetch -q "$CE_URL" "$CE_BRANCH"
  ce_new=$(git rev-parse FETCH_HEAD)
  ce_old=$(git merge-base HEAD "$ce_new")
  kodi_new=$(git show "$ce_new:$KODI_MK" | version)
  # CoreELEC rewrites its Kodi branch: the common ancestor is not our base.
  # Take the last version it released that our branch contains.
  releases=$(git log --format=%H -40 "$ce_new" -- "$KODI_MK" |
    while read -r commit; do git show "$commit:$KODI_MK" | version; done)
  kodi_old=$(kodi rev-list -n 5000 HEAD | grep -Fx "$releases" | head -n 1 || true)
  [ -n "$kodi_old" ] || die "no CoreELEC release found under $KODI_BRANCH"
  echo "CoreELEC ${ce_old:0:10} -> ${ce_new:0:10}, Kodi ${kodi_old:0:10} -> ${kodi_new:0:10}"

  if [ "$kodi_old" != "$kodi_new" ]; then
    kodi fetch -q "$KODI_UP_URL" "$kodi_new"
    kodi branch -f "backup/$KODI_BRANCH" HEAD
    # Replay one commit: an old conflict must not return with an early commit.
    if [ "$(kodi rev-list --count "$kodi_old..HEAD")" -gt 1 ]; then
      message=$(kodi log --reverse --format=%B "$kodi_old..HEAD")
      author=$(kodi log --reverse --format='%an <%ae>' "$kodi_old..HEAD" | sed -n 1p)
      kodi reset -q --soft "$kodi_old"
      kodi commit -q --author="$author" -m "$message"
    fi
    kodi rebase -q --onto "$kodi_new" "$kodi_old" ||
      die "resolve the conflict in $KODI_DIR, push the branch, then run: $0 --pin"
  fi

  if [ "$ce_old" != "$ce_new" ]; then
    git branch -f "backup/$branch" HEAD
    # Upstream changes the Kodi version at every update. Keep ours, it is pinned below.
    attributes=$(git rev-parse --git-path info/attributes)
    mkdir -p "$(dirname "$attributes")"
    grep -qs "^$KODI_MK " "$attributes" || echo "$KODI_MK merge=am9-pin" >> "$attributes"
    git config merge.am9-pin.name "keep the pinned Kodi"
    git config merge.am9-pin.driver "git merge-file -q --theirs %A %O %B"
    git rebase -q --onto "$ce_new" "$ce_old" ||
      die "resolve the conflict, run git rebase --continue, then $0 --pin"
  fi
fi

if [ "$push" = yes ] && [ "$(kodi rev-parse HEAD)" != "$kodi_remote" ]; then
  kodi push -q "--force-with-lease=$KODI_BRANCH:$kodi_remote" "$KODI_URL" "HEAD:refs/heads/$KODI_BRANCH"
  kodi_remote=$(kodi rev-parse HEAD)
fi

pin() { # recipe commit archive
  local file sum
  [ "$(version < "$1")" != "$2" ] || return 0
  file=$(mktemp)
  curl -fsSL -o "$file" "$3/$2.tar.gz" || { rm -f "$file"; die "$3/$2.tar.gz is not available"; }
  sum=$(sha256sum "$file" | cut -d' ' -f1)
  rm -f "$file"
  sed -i "s/^PKG_VERSION=.*/PKG_VERSION=\"$2\"/;s/^PKG_SHA256=.*/PKG_SHA256=\"$sum\"/" "$1"
  echo "Pinned $(basename "$(dirname "$1")") ${2:0:10}"
}
if [ "$(kodi rev-parse HEAD)" = "$kodi_remote" ]; then
  pin "$KODI_MK" "$kodi_remote" "$KODI_ARCHIVE"
else
  echo "Kodi ${kodi_remote:0:10} was rebased locally. Run with --push to publish and pin it."
fi
addon=$(git ls-remote "$ADDON_URL" "refs/heads/$ADDON_BRANCH" | cut -f1)
[ -n "$addon" ] || die "$ADDON_BRANCH not found"
pin "$ADDON_MK" "$addon" "$ADDON_ARCHIVE"
dtm=$(git ls-remote "$DTM_URL" "refs/heads/$DTM_BRANCH" | cut -f1)
[ -n "$dtm" ] || die "$DTM_BRANCH of the tone mapping add-on not found"
pin "$DTM_MK" "$dtm" "$DTM_ARCHIVE"
git diff --quiet || git commit -q -a -m "am9: pin Kodi and the video processing add-ons"

if [ "$push" = yes ]; then
  git push -q "--force-with-lease=$branch:$ce_remote" origin "HEAD:refs/heads/$branch"
  echo "Pushed $branch and $KODI_BRANCH"
fi
echo "Rebuild with: ./scripts/clean kodi && make image && ./scripts/build_mt am9-video-processing && ./scripts/build_mt kodi-video-processing-dtm"
