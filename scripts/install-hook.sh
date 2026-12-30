#!/usr/bin/env bash
# Install the git pre-commit hook (runs the native unit tests before each commit).
#
# Usage:
#   ./scripts/install-hook.sh

. "$(dirname "${BASH_SOURCE[0]}")/_common.sh"

case "${1-}" in
  '') ;;
  -h | --help) show_help; exit 0 ;;
  *) bad_option "$1" ;;
esac

cd "$REPO_ROOT"
# The common dir also covers git worktrees, where .git is a file.
if ! git_dir="$(git rev-parse --git-common-dir 2>/dev/null)"; then
  write_fail 'Not a git repository.'
  exit 1
fi

target="$git_dir/hooks/pre-commit"
mkdir -p "$git_dir/hooks"
tr -d '\r' <"$SCRIPT_DIR/hooks/pre-commit" >"$target"
chmod +x "$target"
write_ok "Pre-commit hook installed: $target"
