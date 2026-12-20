#!/usr/bin/env bash
# Finds the covers and draws both pictures.
. "$GITHUB_ACTION_PATH/action/common.sh"

# The published record decides which covers to use. The saved pictures only spare downloads.
mkdir -p "$work/covers"
rm -f "$work/covers/covers.yml"
if git rev-parse --quiet --verify "$published" >/dev/null; then
    git show "$published:covers.yml" >"$work/covers/covers.yml" || fail "The output branch has no covers.yml. Delete that branch to start again."
fi
run_program "$work/log" "$BOOKS" "$work/out" "$MOST_BOOKS" "$work/covers"
echo "covers=$(sha256sum <"$work/covers/covers.yml" | cut -d ' ' -f 1)" >>"$GITHUB_OUTPUT"
