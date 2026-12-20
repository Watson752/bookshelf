# bookshelf

Your reading list as a 3D bookshelf: more pages make a thicker book, and one at a
time they slide out, turn to show their cover, and go back. An
animated picture for your GitHub profile README, ray traced in C++ by a GitHub
Action, redrawn whenever your list changes, that follows the reader's light or
dark theme.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/Watson752/bookshelf/bookshelf/books-dark.webp" />
  <img src="https://raw.githubusercontent.com/Watson752/bookshelf/bookshelf/books-light.webp" width="100%" alt="A 3D bookshelf. One book at a time slides out, turns to show its cover, and goes back" />
</picture>

<sub>Seven sample books, from <a href="books.yml">books.yml</a>.</sub>

## How the shelf is made

You write a list of titles. For each one, the action looks for the cover and the
page count on [Hardcover](https://hardcover.app) if you gave it a key, then on
[Open Library](https://openlibrary.org). If neither has a usable cover, it draws a
simple one.

The shelf is then drawn by a small ray tracer in C++20. It runs on the CPU, since
GitHub's standard machines have no graphics card. For every frame it follows rays
from a camera to the books and the lamp, which gives the perspective, the soft
shadows and the slight shine. The books are traced once and coloured twice, for
light and dark.

The frames become two animated WebP files of at most 4 MB each. Only the parts of
the picture that change are stored. They go on a branch of their own with a single
commit, replaced each time, so old pictures don't fill up your repo.

## The books

| | Driven by |
| --- | --- |
| One book | each entry in `books.yml`, up to twelve |
| Place on the shelf | its `status`: read on the left, then reading, then want. Within those, the order of your list |
| Thickness | its page count. On a full shelf all books get thinner together, so the order stays right |
| Cover | the edition found by ISBN, or else by title and author |
| Spine | the artwork of the cover, continued around the edge, since neither site has pictures of spines |
| Height | varied slightly by title, so the row looks natural. It isn't the real height |
| Red line beside the cover | `status`: Reading now, Read or Want to Read |

## Use it on your profile

Your profile repo is the one with the same name as your username.

1. Add your books to it as `books.yml`:

   ```yaml
   - title: Frankenstein
     author: Mary Shelley
     status: reading

   - title: Flatland
     author: Edwin A. Abbott
     status: read
   ```

2. Copy [examples/profile-workflow.yml](examples/profile-workflow.yml) to
   `.github/workflows/bookshelf.yml`.

3. Push both. The first run takes a few minutes and puts the pictures on a new
   branch called `bookshelf`.

4. Show the shelf in your README, with your username in place of each `USER`:

   ```html
   <picture>
     <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/USER/USER/bookshelf/books-dark.webp" />
     <img src="https://raw.githubusercontent.com/USER/USER/bookshelf/books-light.webp" width="100%" alt="My bookshelf" />
   </picture>
   ```

### Change your shelf without editing files

Open the **Actions** tab, choose **Bookshelf**, press **Run workflow**, and pick one:

- **add**: fill in the title, and preferably the author and status.
- **change status**: fill in the title and the new status. An ISBN typed here is
  saved too, which is a way to fix a wrong cover.
- **remove**: fill in the title.
- **redraw**: nothing to fill in. It draws the shelf again even if nothing changed.

The run updates `books.yml`, commits it in your name, and draws the new shelf.

### Better covers with a Hardcover key

This is optional. Make a key in your Hardcover account settings, save it in your repo
under **Settings > Secrets and variables > Actions** as `HARDCOVER_TOKEN`, and run the
workflow once with **redraw**. Never put the key in a file. If it expires, the shelf
carries on with Open Library.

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

## Limitations

**What it can't show**

- **Twelve books at most.** More would make the spines too thin to read.
- **Not interactive.** A README can only show pictures, so you can't click a book or
  turn it yourself. With twelve books, one full round takes a little over a minute.
- **Spines are invented**, and every book is drawn as a hardcover, paperbacks included.
- **Latin letters only** in the text it draws. The font has no Greek, Cyrillic, Arabic,
  Indian or East Asian letters. Covers in those scripts are fine, as they are pictures.
- **The picture isn't a list.** A screen reader only gets the `alt` text you write, so
  put your titles there or in the README if that matters to you.

**What depends on others**

- **Covers are only as good as the source.** You may get another edition, a worn copy, or
  a library copy with a barcode. An `isbn` usually fixes it. Pictures under 200 px wide
  are skipped.
- **Page counts can be missing.** If no site has one, the thickness is a guess, unless you
  give `pages`.
- **Hardcover's API is in beta and its keys expire.** The shelf then uses Open Library.
- **New pictures can take about five minutes to appear**, because GitHub keeps a copy.

### Bottlenecks

Measured with twelve books on a machine with two CPU cores:

| Step | Time | Grows with |
| --- | --- | --- |
| Tracing the frames | 177 s, or about 15 s a book | books, frames and rays per pixel |
| Writing both WebP files | 7 s a try, 2 tries | how often the result is over 4 MB |

- **Tracing is nearly all of the time.** It uses every core, so a machine with more of
  them is faster.
- **File size comes next.** Twelve books come to about 3.7 MB for each theme, close to the
  limit. If it doesn't fit, the quality of the moving frames goes down first, then the
  frame rate, which means tracing again. Books are only left out as a last resort, and
  the run then shows a warning.
- **Any change redraws everything**, even a new note on one book. If nothing changed, the
  run stops after a few seconds.

## Future work

**Next**

- [ ] Trace only the books that changed, and reuse the rest
- [ ] Download a ready-made program instead of compiling it on the first run
- [ ] A still picture for readers who turned on reduced motion
- [ ] Write the `alt` text from the list
- [ ] Paperbacks, with a thin cover and a flat spine

**Later**

- [ ] An interactive page, drawn from the same `books.yml`, that the README picture links to
- [ ] A web page to search for books, preview the shelf and copy the list
- [ ] Import from Goodreads, and reading status from Hardcover
- [ ] Your own pictures for covers and spines
- [ ] Several shelves, for lists longer than twelve
- [ ] Fonts for more scripts, and more colour themes

Ideas and fixes are welcome in the [issues](https://github.com/Watson752/bookshelf/issues).

## Run locally

Needs CMake, a C++20 compiler, libwebp, yaml-cpp and libcurl.

```sh
cmake --preset release && cmake --build --preset release
./build/release/bookshelf books.yml out       # out/books-light.webp and out/books-dark.webp
ctest --preset release
```

## Credits

- Covers: [Hardcover](https://hardcover.app) and [Open Library](https://openlibrary.org)
- Idea: [mawise/bookshelf](https://github.com/mawise/bookshelf)
- Colours, and the layout of this page: [monex00/nagare](https://github.com/monex00/nagare)
- Font: [Crimson Text](https://fonts.google.com/specimen/Crimson+Text), under the [Open Font License](fonts/OFL.txt)

## License

[MIT](LICENSE)
