#!/bin/sh
# Puts the repo's git hooks into this clone (all its worktrees). Never replaces a different hook that is already there.
here=$(cd "$(dirname "$0")" && pwd) || exit 1
dir="$(cd "$here" && cd "$(git rev-parse --git-common-dir)" && pwd)/hooks"
mkdir -p "$dir"
for h in pre-commit commit-msg; do
  if [ -f "$dir/$h" ] && ! grep -qE "Rule lint|Link lint|User-approved" "$dir/$h"; then
    echo "A different $h hook is already in $dir; not replaced." >&2; exit 1
  fi
done
for h in pre-commit commit-msg; do
  cp "$here/$h" "$dir/$h" && chmod +x "$dir/$h" && echo "Installed: $dir/$h" || exit 1
done
