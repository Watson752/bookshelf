#!/usr/bin/env bash
# Checks the inputs, and finds out whether the published pictures are still right.
. "$GITHUB_ACTION_PATH/action/common.sh"

[ "$GITHUB_REF_TYPE" = branch ] && [[ "$GITHUB_REF" == refs/heads/* ]] || fail "Run this on a branch, not on a tag or a pull request."
git rev-parse --git-dir >/dev/null 2>&1 || fail "Put actions/checkout before this action."
[[ "$MOST_BOOKS" =~ ^([1-9]|1[0-2])$ ]] || fail "most-books has to be a number from 1 to 12."
git check-ref-format --branch "$BRANCH" >/dev/null 2>&1 || fail "The output branch doesn't have a valid name."
# The output branch is overwritten, so it can't be one with real work on it.
default=$(jq -r '.repository.default_branch // ""' "$GITHUB_EVENT_PATH")
if [ "$BRANCH" = "$GITHUB_REF_NAME" ] || [ "$BRANCH" = "$default" ]; then
    fail "The output branch is overwritten each time, so it can't be $BRANCH. Choose another name."
fi

go_to_newest
[ -f "$BOOKS" ] || fail "There is no file $BOOKS."

rm -rf "$work"
mkdir -p "$work"
git update-ref -d "$published"
found=0
git ls-remote --exit-code origin "refs/heads/$BRANCH" >/dev/null || found=$?
before=""
if [ "$found" -eq 0 ]; then
    git fetch --quiet --depth=1 origin "+refs/heads/$BRANCH:$published" || fail "Can't fetch the branch $BRANCH."
    before=$(git log -1 --format=%B "$published" | sed -n 's/^Inputs: //p')
    [ -n "$before" ] || fail "The branch $BRANCH exists already and doesn't hold a bookshelf. Choose another name, so nothing gets lost."
elif [ "$found" -ne 2 ]; then  # 2 means there is no such branch yet
    fail "Can't reach the repository."
fi

needed=yes
if [ -z "$BOOK_CHANGE" ] && [ "$before" = "$(hash_inputs)" ]; then
    needed=no
    echo "Nothing has changed, so the shelf stays as it is."
fi
system=$(. /etc/os-release && echo "$ID-$VERSION_ID-$(uname -m)")
{
    echo "needed=$needed"
    # The folder counts too, because the program remembers where its font is.
    echo "build-key=bookshelf-build-$system-$(hash_of CMakeLists.txt src fonts third_party)-$(echo "$source_folder" | sha256sum | cut -c 1-8)"
} >>"$GITHUB_OUTPUT"
