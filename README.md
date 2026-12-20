# bookshelf

Your reading list as a small animated 3D bookshelf, for your GitHub profile README.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/Watson752/bookshelf/bookshelf/books-dark.webp" />
  <img src="https://raw.githubusercontent.com/Watson752/bookshelf/bookshelf/books-light.webp" width="100%" alt="A 3D bookshelf. One book at a time slides out, turns to show its cover, and goes back" />
</picture>

You list your books in one file. A GitHub Action finds the covers, draws the shelf, and draws it again whenever the list changes. There are no covers to collect, and no key is needed.

## Add it to your profile

Your profile repo is the one with the same name as your username.

**1. Add your books** as `books.yml`:

```yaml
- title: Frankenstein
  author: Mary Shelley
  status: reading

- title: Flatland
  author: Edwin A. Abbott
  status: read
```

**2. Add the workflow** as `.github/workflows/bookshelf.yml`. If your default branch isn't `main`, change that line.

```yaml
name: Bookshelf

on:
  push:
    branches: [main]
    paths: [books.yml, .github/workflows/bookshelf.yml]
  workflow_dispatch:
    inputs:
      change:
        description: What to do
        type: choice
        options: [add, change status, remove, redraw]
      title:
        description: Title
      author:
        description: Author
      status:
        description: Status, for add and change status
        type: choice
        options: [Want to Read, Reading now, Read]
      isbn:
        description: ISBN of your edition (optional)

# One at a time, and the rest wait for their turn.
concurrency:
  group: bookshelf
  queue: max

permissions:
  contents: write

jobs:
  draw:
    runs-on: ubuntu-latest
    timeout-minutes: 20
    steps:
      - uses: actions/checkout@v7
      - uses: Watson752/bookshelf@v1
        with:
          hardcover-key: ${{ secrets.HARDCOVER_TOKEN }}
          change: ${{ inputs.change }}
          title: ${{ inputs.title }}
          author: ${{ inputs.author }}
          status: ${{ inputs.status }}
          isbn: ${{ inputs.isbn }}
```

**3. Push both files.** The first run takes a few minutes and puts the pictures on a new branch called `bookshelf`.

**4. Show the shelf** in your README. Replace `USER` with your username, in both places:

```html
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/USER/USER/bookshelf/books-dark.webp" />
  <img src="https://raw.githubusercontent.com/USER/USER/bookshelf/books-light.webp" width="100%" alt="My bookshelf" />
</picture>
```

### Optional: a Hardcover key

Without a key, covers come from Open Library. With a key for [Hardcover](https://hardcover.app), the action looks there first, and also gets the page counts from there, which set how thick each book is. Make a key in your Hardcover account settings, then save it in your repo under **Settings > Secrets and variables > Actions** as `HARDCOVER_TOKEN`. Run the workflow once with **redraw**. If the key expires, the shelf carries on with Open Library.

## Change your shelf without editing files

1. Open the **Actions** tab of your repo and choose **Bookshelf** on the left.
2. Press **Run workflow**.
3. Choose what to do:
   - **add**: fill in the title, and preferably the author and status.
   - **change status**: fill in the title and the new status. An ISBN typed here is saved too, which is a way to fix a wrong cover.
   - **remove**: fill in the title.
   - **redraw**: nothing to fill in. It draws the shelf again even if nothing changed.
4. Press the green **Run workflow** button.

The run updates `books.yml`, commits it in your name, and draws the new shelf. Capitals in the title don't matter. If the book isn't there, or is already there, the run stops and its page says so. The README may show the old picture for about five more minutes, because GitHub keeps a copy.

## Options

For each book in `books.yml`:

| Option | Meaning |
| --- | --- |
| `title` | The only one you must give |
| `author` | Shown beside the cover, and helps to find the right one |
| `status` | `read`, `reading` or `want`. Without it, `want` |
| `isbn` | Use this if the cover is wrong. Put it in quotes: `"9780141439471"` |
| `pages` | Sets how thick the book is. Without it, the number comes from Hardcover or Open Library |
| `note` | One short line of your own, shown under the author |

For the action, under `with:`:

| Input | Default | Meaning |
| --- | --- | --- |
| `books` | `books.yml` | Path to the list |
| `hardcover-key` | none | Key for Hardcover |
| `branch` | `bookshelf` | Branch for the pictures. It is overwritten each time, so give it a name of its own |
| `most-books` | `12` | Most books to show, from 1 to 12. If your list is longer, books you are reading stay first, then read ones, then wanted ones |

`change`, `title`, `author`, `status` and `isbn` carry what was typed into the form.

## How it works

It is a small ray tracer in C++20 that runs on the CPU, since GitHub's machines have no graphics card. For every frame it follows rays from a camera to the books and the lamp, which gives the perspective, the soft shadows and the slight shine.

- **Covers** come from Hardcover, by ISBN and then by title and author, then from Open Library in the same way. Pictures at least 300 px wide come first, then smaller ones down to 200 px. If there is nothing that big, it draws a simple cover.
- **Spines** continue the artwork of the cover, because neither site has pictures of spines.
- **Light and dark** are two files. The books are traced once and coloured twice.
- **Size** stays under 4 MB a file. Only the parts of the picture that change are stored. If that isn't enough, the quality goes down a little, then the frame rate. Books are only left out as a last resort, and the run then shows a warning.
- **The `bookshelf` branch** has one commit, replaced each time, so old pictures don't fill up your repo. Its `covers.yml` records the source and edition of each cover, so your covers stay the same from run to run.
- **If something goes wrong**, the last good shelf stays. That includes a cover that worked before and can't be downloaded now.
- **If nothing changed**, the run stops after a few seconds.

To run it on your own computer, install CMake, a C++20 compiler, libwebp, yaml-cpp and libcurl:

```sh
cmake --preset release && cmake --build --preset release
./build/release/bookshelf books.yml out
ctest --preset release
```

## Credits

- Covers: [Hardcover](https://hardcover.app) and [Open Library](https://openlibrary.org)
- Idea: [mawise/bookshelf](https://github.com/mawise/bookshelf)
- Colours: [monex00/nagare](https://github.com/monex00/nagare)
- Font: [Crimson Text](https://fonts.google.com/specimen/Crimson+Text), under the [Open Font License](fonts/OFL.txt)

The code is under the [MIT License](LICENSE).
