# Shared by the steps in action.yml.
set -euo pipefail

source_folder=$(cd "$GITHUB_ACTION_PATH" && pwd)
work="$RUNNER_TEMP/bookshelf"  # build/, covers/ and out/
program="$work/build/bookshelf"
published=refs/bookshelf/published  # the output branch, as it was at the start

# Shows a message on the page of the run. $1 is error or warning.
announce() {
    local text=$2
    text=${text//'%'/'%25'}
    text=${text//$'\r'/'%0D'}
    text=${text//$'\n'/'%0A'}
    echo "::$1 title=Bookshelf::$text"
}

fail() {
    announce error "$1"
    exit 1
}

# Runs the program. GitHub acts on printed lines such as "::error::", and a title could look like
# one, so that is switched off meanwhile. Standard output also goes to the file named first.
run_program() {
    local output=$1 pause status=0
    shift
    pause=$(od -An -N16 -tx1 /dev/urandom | tr -d ' \n')
    echo "::stop-commands::$pause"
    "$program" "$@" 2>"$work/problem" | tee "$output" || status=$?
    echo "::$pause::"
    local problem
    problem=$(<"$work/problem")
    problem=${problem#bookshelf: }
    [ "$status" -eq 0 ] || fail "$problem"
    [ -z "$problem" ] || announce warning "$problem"
}

# One number for a set of files: their names and what is in them.
hash_of() {
    (cd "$source_folder" && find "$@" -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum | cut -d ' ' -f 1)
}

# Everything that decides what the pictures look like.
hash_inputs() {
    {
        sha256sum <"$BOOKS"
        hash_of CMakeLists.txt src fonts third_party action
        echo "$MOST_BOOKS $HAS_KEY"
    } | sha256sum | cut -d ' ' -f 1
}

# Commits are made by whoever started the run.
sign_as_actor() {
    export GIT_AUTHOR_NAME=$GITHUB_ACTOR GIT_COMMITTER_NAME=$GITHUB_ACTOR
    export GIT_AUTHOR_EMAIL="$GITHUB_ACTOR_ID+$GITHUB_ACTOR@users.noreply.github.com"
    export GIT_COMMITTER_EMAIL=$GIT_AUTHOR_EMAIL
}

# Moves to the newest commit of the branch: another run may have changed the list meanwhile.
go_to_newest() {
    git fetch --quiet --depth=1 origin "refs/heads/$GITHUB_REF_NAME" || fail "Can't fetch the branch $GITHUB_REF_NAME."
    git reset --quiet --keep FETCH_HEAD || fail "Can't move to the newest commit. Did an earlier step change files?"
}
