#!/usr/bin/env bash
# Puts the pictures and the record of the covers on the output branch, as its only commit.
. "$GITHUB_ACTION_PATH/action/common.sh"
sign_as_actor

# If a site was down, the next run should look for covers again.
inputs=$(hash_inputs)
grep -q '^complete: true$' "$work/covers/covers.yml" || inputs=incomplete

tree=$(for file in "$work/out/books-light.webp" "$work/out/books-dark.webp" "$work/covers/covers.yml"; do
    printf '100644 blob %s\t%s\n' "$(git hash-object -w "$file")" "$(basename "$file")"
done | git mktree)
commit=$(printf 'Draw the bookshelf\n\nInputs: %s\n' "$inputs" | git commit-tree "$tree")
# Only replace what was there at the start of this run.
old=$(git rev-parse --quiet --verify "$published" || true)
git push --quiet --force-with-lease="refs/heads/$BRANCH:$old" origin "$commit:refs/heads/$BRANCH" ||
    fail "Can't publish to the branch $BRANCH. The workflow needs 'permissions: contents: write'. If another run was busy, try again."
echo "Published to the branch $BRANCH."
