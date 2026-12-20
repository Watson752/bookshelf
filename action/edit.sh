#!/usr/bin/env bash
# Changes the book list as asked in the form, and commits it. The program reads the form from
# the BOOK_ variables itself.
. "$GITHUB_ACTION_PATH/action/common.sh"
sign_as_actor

for attempt in 1 2 3; do
    run_program "$work/message" edit "$BOOKS"
    if git diff --quiet -- "$BOOKS"; then
        echo "The book list stays the same."
        exit 0
    fi
    git commit --quiet --only -F "$work/message" -- "$BOOKS"
    if git push --quiet origin "HEAD:refs/heads/$GITHUB_REF_NAME"; then
        exit 0
    fi
    echo "Couldn't push the change (attempt $attempt)."
    sleep "$attempt"
    go_to_newest  # without our commit, so the change is made again on top
done
fail "Can't push the change to $GITHUB_REF_NAME. The workflow needs 'permissions: contents: write', and the branch must not be protected."
