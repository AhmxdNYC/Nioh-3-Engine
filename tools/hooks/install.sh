#!/bin/sh
# Puts the repo's git hooks into this clone (all its worktrees). Never replaces a different hook that is already there.
here=$(cd "$(dirname "$0")" && pwd) || exit 1
dir="$(git -C "$here" rev-parse --git-common-dir)/hooks"
mkdir -p "$dir"
if [ -f "$dir/pre-commit" ] && ! grep -qE "Rule lint|Link lint" "$dir/pre-commit"; then
  echo "A different pre-commit hook is already in $dir; not replaced." >&2; exit 1
fi
cp "$here/pre-commit" "$dir/pre-commit" && chmod +x "$dir/pre-commit" && echo "Installed: $dir/pre-commit"
