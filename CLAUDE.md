# bookshelf

A small 3D renderer in C++20 that turns `books.yml` into an animated bookshelf for a GitHub profile README.
Each book slides off the shelf, turns to show its cover, and goes back before the next one comes out.

`reference/` holds an earlier Python version that draws a flat SVG. Use it for the motion, timing and cover lookup. Don't port its drawing code: the point of this version is real lighting and perspective.

## How to work with me

- One milestone at a time. Stop at the end of each one, show me the image, and wait for me to say go on.
- I'm learning graphics and modern C++. Before new maths (camera, rotation, intersection, lighting), explain the idea in a few sentences.
- Leave the core maths functions for me to write: give me the signature and a failing test, then review what I write. If I say "just do it", write it yourself.
- Keep it simple. No engine, no class hierarchies, no new dependency without asking.

## Decisions already made

- **Ray tracing on the CPU.** GitHub's runners have no graphics card, so no OpenGL or Vulkan.
- **C++20, CMake, warnings on** (`-Wall -Wextra -Wpedantic`). Address and undefined-behaviour sanitizers in debug builds.
- **Libraries:** `stb_image` and `stb_image_write` (read covers, save PNG), `libwebp` with its mux and animation parts (animated output), `yaml-cpp` (book list), `doctest` (tests). Own vector and matrix code.
- **Output:** animated WebP, one for light mode and one for dark, because a rendered image can't follow the reader's theme by itself.
- **Same input, same picture.** Fixed random seeds. Hash the inputs (books, covers, source) and skip rendering when the hash hasn't changed. Never decide by comparing images: a compiler update can change a few pixels.
- **Trace once, colour twice.** From milestone 3, trace books and shadows separately from the background, so each frame is traced once and coloured for both themes.

## Look

- Light background `#f4f0e8`, dark background `#1d252b`, accent red `#c2402e` (`#d65a43` on dark). These match nagare, which sits above the shelf on my profile.
- One soft main light from the upper left, a weak fill light, soft shadows on the shelf, a slight shine on covers.
- Cream page edges, slightly rounded spines, a thin shelf. Calm, not glossy.
- The spine takes its colour from the cover's left edge.

## Limits

- 900 px wide. README images show at about 600 to 850 px.
- Aim for under 3 MB per file. At most 10 books: reading first, then read, then want.
- About 15 to 20 frames a second while a book moves. While it rests, use one long frame: the book stays completely still, without the slow drift in the reference.
- If milestone 4 is over budget, first shorten the movement to about 2 seconds per book at 15 frames a second. Only cut books if that isn't enough.
- The full render should take under 5 minutes on a GitHub runner. Use all cores.
- The first frame must look good on its own, since some viewers won't play the animation. Start the loop with the first book already out and showing its cover.

## Suggested layout

```
src/math.hpp      vectors, matrices, rays
src/scene.*       books, shelf, lights, camera
src/trace.*       intersections, shading, shadows
src/animate.*     where each book is at time t
src/output.*      PNG and animated WebP
src/library.*     books.yml and covers
src/main.cpp      command line
tests/
```

## Milestones

1. **Setup.** CMake builds, one test passes, the program saves a PNG with a smooth gradient.
2. **One box.** Camera, rays and a ray-box intersection. A plain box with simple lighting, seen at an angle. Tests for rotation and intersection.
3. **One book.** Cover picture on the front, spine colour, page edges, rounded spine, soft shadow, smooth edges, correct gamma. Use a cover made in code, so no downloads yet. This is the go or no-go point: compare it with `reference/books.svg`.
4. **It turns.** Animated WebP of one book turning, light and dark. Report file size and render time, and compare them with the limits above.
5. **The shelf.** The seven books from `books.yml`, hard-coded, with simple covers made in code. Add the slide, turn and return. Title, author and status as text beside the book.
6. **Real books.** Read `books.yml`. Look for each cover in this order: own file or link, ISBN, title and author, then a simple drawn cover. If one fails for any reason, including a broken link, try the next (`reference/draw_books.py` doesn't do this). Save covers in `covers/` and download each only once.
7. **Automatic.** GitHub Action that builds, renders and commits when `books.yml` changes. Skip the render when the input hash hasn't changed. Cache the build. README with a `<picture>` tag for light and dark.

## Still open

- Text: render it in the image with `stb_truetype` and an open font, or leave it to the README?
- Downloads: libcurl inside the program, or a separate `curl` step in the action?

## Credits to keep in the README

- Covers: [Open Library](https://openlibrary.org)
- Idea: [mawise/bookshelf](https://github.com/mawise/bookshelf)
- Colours: [monex00/nagare](https://github.com/monex00/nagare)
