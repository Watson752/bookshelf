# bookshelf

A small 3D renderer in C++20 that turns `books.yml` into an animated bookshelf for a GitHub profile README.
Each book slides off the shelf, turns to show its cover, and goes back before the next one comes out.

`reference/` holds an earlier Python version that draws a flat SVG. Use it for the motion, timing and cover lookup. Don't port its drawing code: the point of this version is real lighting and perspective.

## How to work with me

- Write all the code yourself.
- Keep explanations to a line or two.
- Run the tests.
- Commit after each milestone.
- Only stop where I say.

## Decisions already made

- **Ray tracing on the CPU.** GitHub's runners have no graphics card, so no OpenGL or Vulkan.
- **C++20, CMake, warnings on** (`-Wall -Wextra -Wpedantic`). Address and undefined-behaviour sanitizers in debug builds.
- **Libraries:** `stb_image` and `stb_image_write` (read covers, save PNG), `stb_truetype` (text in the image, in Crimson Text, kept in `fonts/`), `libwebp` with its mux and animation parts (animated output), `yaml-cpp` (book list, and the JSON replies from Hardcover and Open Library), `libcurl` (downloads), `doctest` (tests). Own vector and matrix code.
- **Output:** animated WebP, one for light mode and one for dark, because a rendered image can't follow the reader's theme by itself.
- **Same input, same picture.** Fixed random seeds. Hash the inputs (books, covers, source) and skip rendering when the hash hasn't changed. Never decide by comparing images: a compiler update can change a few pixels.
- **Covers are found automatically.** Hardcover by ISBN, then by title and author, then the same in Open Library, then a drawn cover. No cover files of my own. Prefer pictures at least 300 px wide from any source. If there are none, use the best one that is at least 200 px wide. Prefer a real cover, even a small one, to a title page, and never use an almost empty page. Print which source each cover came from.
- **The Hardcover key** comes from `HARDCOVER_TOKEN`. If it is missing, expired or failing, carry on with Open Library. Never print or save it. Test with the saved replies in `tests/samples/`, never with the real key.
- **Thickness** comes from the pages in `books.yml`, or else from Hardcover, or else the median in Open Library's search. Only if none of them knows is it made up.
- **Trace once, colour twice.** From milestone 3, trace books and shadows separately from the background, so each frame is traced once and coloured for both themes.

## Look

- Light background `#f4f0e8`, dark background `#1d252b`, accent red `#c2402e` (`#d65a43` on dark). These match nagare, which sits above the shelf on my profile.
- One soft main light from the upper left, a weak fill light, soft shadows on the shelf, a slight shine on covers.
- Cream page edges, slightly rounded spines, a thin shelf. Calm, not glossy.
- The spine continues the cover: a softened mirror image of its left side, with the title and the author's name. Neither site has pictures of spines.

## Limits

- 900 px wide. README images show at about 600 to 850 px.
- Aim for under 4 MB per file. At most 12 books. On the shelf: read, then reading, then want.
- About 15 to 20 frames a second while a book moves. While it rests, use one long frame: the book stays completely still, without the slow drift in the reference.
- Movement takes about 2 seconds per book at 15 frames a second. If a file is over 4 MB, go in this order: lower the moving quality from 85, but not below 75, where blocks start to show. Then drop to 12 frames a second. Only as a last resort show fewer books, keeping the ones being read first, and give a warning.
- When a book comes to rest, redraw everything it passed through, so compression leaves no trail.
- The full render should take under 5 minutes on a GitHub runner. Use all cores.
- The first frame must look good on its own, since some viewers won't play the animation. Start the loop with the first book already out and showing its cover.

## Suggested layout

```
src/math.hpp      vectors, matrices, rays
src/scene.*       books, shelf, lights, camera
src/trace.*       intersections, shading, shadows
src/animate.*     where each book is at time t
src/output.*      PNG and animated WebP
src/library.*     books.yml
src/covers.*      finding covers, and the record of them
src/edit.*        changes from the form
src/main.cpp      command line
action/           steps of the GitHub Action
tests/
```

## Milestones

1. **Setup.** CMake builds, one test passes, the program saves a PNG with a smooth gradient.
2. **One box.** Camera, rays and a ray-box intersection. A plain box with simple lighting, seen at an angle. Tests for rotation and intersection.
3. **One book.** Cover picture on the front, spine colour, page edges, rounded spine, soft shadow, smooth edges, correct gamma. Use a cover made in code, so no downloads yet. This is the go or no-go point: compare it with `reference/books.svg`.
4. **It turns.** Animated WebP of one book turning, light and dark. Report file size and render time, and compare them with the limits above.
5. **The shelf.** The seven books from `books.yml`, hard-coded, with simple covers made in code. Add the slide, turn and return. Title, author and status as text beside the book.
6. **Real books.** Read `books.yml`. Find covers as described above. If one place fails for any reason, try the next. Save covers in `covers/` and download each only once.
7. **Automatic.** This repo is a reusable GitHub Action (`action.yml`, with its steps in `action/`) plus a demo of seven sample books. My own books live in my profile repo, which uses the action.
   - It publishes both pictures and `covers.yml`, the record of each cover's source and edition, to a separate branch as one commit that is replaced each time.
   - It skips the render when the input hash hasn't changed, and caches the build and the covers. `covers/` itself is never committed.
   - If a cover that worked before can't be downloaded, it stops and the last good shelf stays.
   - The "Run workflow" form edits `books.yml`, commits it and redraws in the same run. What is typed there is plain text: it only goes through environment variables, never into a shell command.

## Credits to keep in the README

- Covers: [Hardcover](https://hardcover.app) and [Open Library](https://openlibrary.org)
- Idea: [mawise/bookshelf](https://github.com/mawise/bookshelf)
- Colours: [monex00/nagare](https://github.com/monex00/nagare)
