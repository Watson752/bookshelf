"""Draws books.yml as a 3D shelf (books.svg). Each book slides out, turns to show its cover, and goes back.

Covers come from Open Library (openlibrary.org). Each one is downloaded once and kept in covers/.
If a book has no cover there, the script draws a simple one.
"""
import base64
import hashlib
import io
import json
import math
import pathlib
import re
import sys
import textwrap
import time
import urllib.parse
import urllib.request
from xml.sax.saxutils import escape

import yaml
from PIL import Image

HERE = pathlib.Path(__file__).parent
COVERS = HERE / "covers"
SEARCH = "https://openlibrary.org/search.json?"
IMAGES = "https://covers.openlibrary.org/b/"
SECONDS = 6                      # time spent on each book
LIMIT = 36                       # most books that fit on the shelf
W, H, SHELF = 900, 450, 415      # picture size, and where the shelf sits
STAGE = (725, 258, 1.5)          # where a book is shown: x, y, size
TILT = math.radians(10)          # how far the camera looks down
OPEN, DRIFT = 58, 12             # how far a book turns, then keeps turning while shown (degrees)
COLOURS = ["#a93a2a", "#2f4858", "#566547", "#9a6d24", "#6b3f4f", "#4a5a63", "#7c4a2d"]
CREAM = "#f4f0e8"
LABEL = {"reading": "Reading now", "read": "Read", "want": "Want to read"}


def load():
    books = yaml.safe_load((HERE / "books.yml").read_text(encoding="utf-8")) or []
    for n, b in enumerate(books, 1):
        if not isinstance(b, dict) or not b.get("title"):
            sys.exit(f"books.yml: book {n} needs a title")
        b["title"], b["author"] = str(b["title"]), str(b.get("author") or "")
        b["status"] = str(b.get("status", "want")).lower()
        if b["status"] not in LABEL:
            sys.exit(f"books.yml: '{b['title']}' has status '{b['status']}'. Use reading, read or want.")
    if not books:
        sys.exit("books.yml has no books yet")
    books.sort(key=lambda b: list(LABEL).index(b["status"]))  # reading first, then read, then want
    if len(books) > LIMIT:
        print(f"Showing the first {LIMIT} of {len(books)} books")
    return books[:LIMIT]


def get(url):
    request = urllib.request.Request(url, headers={"User-Agent": "github-profile-bookshelf"})
    with urllib.request.urlopen(request, timeout=20) as reply:
        return reply.read()


def plain(text):
    return re.sub(r"[^a-z0-9]+", " ", text.lower()).strip()


def find_cover(b):
    """The address of a book's cover: your own link first, then its ISBN, then a title and author search."""
    if b.get("cover"):
        return str(b["cover"])
    if b.get("isbn"):
        return f"{IMAGES}isbn/{re.sub('[^0-9Xx]', '', str(b['isbn']))}-L.jpg?default=false"
    query = {"title": b["title"], "fields": "title,cover_i,edition_count", "limit": 20}
    if b["author"]:
        query["author"] = b["author"]
    found = [d for d in json.loads(get(SEARCH + urllib.parse.urlencode(query)))["docs"] if d.get("cover_i")]
    if not found:
        return None
    same = [d for d in found if plain(d.get("title", "")) == plain(b["title"])]
    best = max(same, key=lambda d: d.get("edition_count", 0)) if same else found[0]
    return f"{IMAGES}id/{best['cover_i']}-L.jpg?default=false"


def add_cover(b):
    """Saves the cover in covers/ the first time, then reuses it. Changing isbn or cover fetches a new one."""
    key = "|".join(str(b.get(k) or "") for k in ("title", "author", "isbn", "cover"))
    name = (plain(b["title"]).replace(" ", "-")[:40] or "book") + "-" + hashlib.md5(key.encode()).hexdigest()[:6]
    b["file"] = COVERS / f"{name}.jpg"
    if not b["file"].exists():
        try:
            where = find_cover(b)
            if not where:
                print(f"No cover found for '{b['title']}', drawing one")
                return
            local = HERE / where
            data = local.read_bytes() if not where.startswith("http") else get(where)
            picture = Image.open(io.BytesIO(data)).convert("RGB")
            if min(picture.size) < 40:
                raise ValueError("the image is too small")
            picture.thumbnail((260, 420))
            COVERS.mkdir(exist_ok=True)
            picture.save(b["file"], quality=82, optimize=True)
            time.sleep(0.5)  # go easy on Open Library
        except Exception as problem:  # one missing cover should never stop the shelf
            print(f"Couldn't get a cover for '{b['title']}' ({problem}), drawing one")
            return
    picture = Image.open(b["file"]).convert("RGB")
    b["shape"] = picture.width / picture.height
    b["image"] = "data:image/jpeg;base64," + base64.b64encode(b["file"].read_bytes()).decode()
    edge = picture.crop((0, 0, max(picture.width // 8, 1), picture.height)).resize((1, 1), Image.Resampling.BOX)
    b["colour"] = "#%02x%02x%02x" % edge.getpixel((0, 0))  # the spine continues the cover's left edge


def light(colour):
    red, green, blue = (int(colour[k : k + 2], 16) for k in (1, 3, 5))
    return 0.299 * red + 0.587 * green + 0.114 * blue


def vary(text, low, high):
    """A value that looks random but stays the same for the same book."""
    return low + int(hashlib.md5(text.encode()).hexdigest(), 16) % (high - low + 1)


def cut(text, n):
    return text if len(text) <= n else text[: max(n - 1, 1)].rstrip() + "…"


def faces(t, h, d, turn):
    """Transforms that place a book's spine, cover and top at a given turn. Origin: middle of its base."""
    a = math.radians(max(turn, 2))
    c, s, up, flat = math.cos(a), math.sin(a), math.cos(TILT), math.sin(TILT)

    def at(x, z):
        u, v = x - t / 2, z - d / 2
        return u * c + v * s, -h * up - (-u * s + v * c) * flat

    (sx, sy), (cx, cy) = at(0, 0), at(t, 0)
    return (
        f"translate({sx:.1f}px,{sy:.1f}px) skewY({math.degrees(math.atan2(s * flat, c)):.1f}deg) scale({c:.3f},{up:.3f})",
        f"translate({cx:.1f}px,{cy:.1f}px) skewY({math.degrees(math.atan2(-c * flat, s)):.1f}deg) scale({s:.3f},{up:.3f})",
        f"translate({sx:.1f}px,{sy:.1f}px) scale(1,{flat:.3f}) rotate({math.degrees(a):.1f}deg)",
    )


def ease(x):
    x = min(max(x, 0), 1)
    return x * x * (3 - 2 * x)


def pose(p, home, base):
    """Where a book is, how big it is and how far it has turned, p = 0..1 through its time."""
    if p < 0.5:  # up, then across while turning
        up, out, turn = ease(p / 0.11), ease((p - 0.06) / 0.16), ease((p - 0.09) / 0.18)
    else:        # back across, then down
        up, out, turn = ease((1 - p) / 0.11), ease((0.94 - p) / 0.14), ease((0.92 - p) / 0.14)
    drift = DRIFT * min(max((p - 0.27) / 0.51, 0), 1)
    x, y, size = STAGE
    raised = base - 165
    return home + (x - home) * out, base + (raised - base) * up + (y - raised) * out, 1 + (size - 1) * out, (OPEN + drift) * turn


def motif(kind, d, h):
    mid, y = d / 2, h * 0.64
    line = f'fill="none" stroke="{CREAM}" stroke-opacity=".6"'
    if kind == 0:
        return "".join(f'<circle cx="{mid:.0f}" cy="{y:.0f}" r="{r}" {line}/>' for r in (6, 12, 18, 24))
    if kind == 1:
        return f'<circle cx="{mid:.0f}" cy="{y - 6:.0f}" r="15" fill="{CREAM}" fill-opacity=".75"/><path d="M14 {y + 12:.0f}H{d - 14:.0f}M22 {y + 18:.0f}H{d - 22:.0f}" {line}/>'
    if kind == 2:
        q = (d - 28) / 4
        return "".join(f'<path d="M14 {y + k:.0f}q{q / 2:.1f} -8 {q:.1f} 0t{q:.1f} 0t{q:.1f} 0t{q:.1f} 0" {line}/>' for k in (-14, -5, 4, 13))
    return f'<path d="M14 {y + 18:.0f}L{mid - 6:.0f} {y - 20:.0f}L{mid + 12:.0f} {y + 18:.0f}M{mid + 2:.0f} {y - 2:.0f}L{mid + 16:.0f} {y - 14:.0f}L{d - 14:.0f} {y + 18:.0f}" {line}/>'


def shapes(b, t, h, d):
    """The artwork for a book's spine, cover and top, drawn flat."""
    ink, title = b["colour"], escape(b["title"])
    size = max(min(13, t * 0.42, (h - 34) / (len(b["title"]) * 0.53)), min(9, t * 0.45))
    on = "#1d252b" if light(ink) > 165 else CREAM
    spine = (
        f'<rect width="{t:.1f}" height="{h}" fill="{ink}"/><rect width="{t:.1f}" height="{h}" fill="#000" fill-opacity=".16"/>'
        f'<path d="M0 8H{t:.1f}M0 {h - 8}H{t:.1f}" stroke="{on}" stroke-opacity=".55"/>'
        f'<text class="serif" fill="{on}" font-size="{size:.1f}" transform="translate({t / 2:.1f} {h - 15}) rotate(-90)" dy=".35em">'
        f"{escape(cut(b['title'], int((h - 30) / (size * 0.52))))}</text>")
    longest = max(len(w) for w in b["title"].split())
    big = min(15, (d - 20) / (max(longest, 7) * 0.56))
    fit = lambda: textwrap.wrap(b["title"], max(int((d - 18) / (big * 0.54)), 4))
    lines = fit()
    while len(lines) > 4 and big > 9:
        big -= 0.5
        lines = fit()
    if len(lines) > 6:
        lines = lines[:5] + [cut(lines[5] + " " + lines[6], len(lines[5]))]
    art = motif(vary(b["title"] + "m", 0, 3), d, h) if 27 + len(lines) * big * 1.18 < h * 0.48 else ""
    words = "".join(f'<tspan x="{d / 2:.1f}" dy="{0 if k == 0 else big * 1.18:.1f}">{escape(w)}</tspan>' for k, w in enumerate(lines))
    by = min(8.5, (d - 14) / (max(len(b["author"]), 1) * 0.52))
    cover = (
        f'<rect width="{d}" height="{h}" fill="{ink}"/><path d="M5 0V{h}" stroke="#000" stroke-opacity=".25"/>'
        f'<rect x="9" y="7" width="{d - 15}" height="{h - 14}" fill="none" stroke="{CREAM}" stroke-opacity=".4"/>'
        f'<text class="serif mid" fill="{CREAM}" font-size="{big:.1f}" y="27">{words}</text>{art}'
        f'<text class="serif mid" fill="{CREAM}" font-size="{by:.1f}" x="{d / 2:.1f}" y="{h - 14}">{escape(b["author"])}</text>')
    if b.get("image"):
        cover = (
            f'<image href="{b["image"]}" id="{b["id"]}" width="{d}" height="{h}" preserveAspectRatio="xMidYMid slice"/>'
            f'<path d="M4 0V{h}" stroke="#000" stroke-opacity=".22"/><rect width="{d}" height="{h}" fill="none" stroke="#000" stroke-opacity=".25"/>')
    top = (
        f'<rect y="{-d}" width="{t:.1f}" height="{d}" fill="{ink}"/><rect x="2" y="{-d}" width="{t - 4:.1f}" height="{d - 3}" fill="#e9e2d2"/>'
        + "".join(f'<path d="M{2 + (t - 4) * k / 5:.1f} {-d}V-3" stroke="#000" stroke-opacity=".16" stroke-width=".7"/>' for k in range(1, 5)))
    return spine, cover, top


def draw(books):
    n, total, gap = len(books), SECONDS * len(books), 3
    room = (W - 100 - gap * (n - 1)) / n
    wide = (34, 48) if n <= 14 else (26, 42)
    x, css, shelf, stage, words, walk = 50, [], [], [], [], []
    for i, b in enumerate(books):
        b["id"] = f"cover{i}"
        if "image" not in b:
            b["colour"] = COLOURS[vary(b["title"] + "c", 0, len(COLOURS) - 1)]
        while "image" not in b and b["colour"] in [o["colour"] for o in books[max(i - 4, 0):i]]:  # no repeats close together
            b["colour"] = COLOURS[(COLOURS.index(b["colour"]) + 1) % len(COLOURS)]
        t, h = min(vary(b["title"], *wide), room), vary(b["title"] + "h", 124, 152)
        d = round(h * min(max(b.get("shape", 0.68), 0.58), 0.82))
        home, base = x + t / 2, SHELF - d * math.sin(TILT) / 2
        art = shapes(b, t, h, d)
        rest = faces(t, h, d, 0)
        start, end = 100 * i / n, 100 * (i + 1) / n
        pc = lambda p: f"{start + (end - start) * p:.3f}%"

        # On the shelf: hidden while the moving copy is out
        ends = "" if i == 0 else "0%,"
        tail = "" if i == n - 1 else ",100%"
        if n > 1:
            css.append(f"@keyframes s{i}{{{ends + pc(-.0005 * n) + '{opacity:1}' if i else ''}{pc(0)},{pc(.999)}{{opacity:0}}{pc(1)}{tail}{{opacity:1}}}}")
            css.append(f"@keyframes m{i}{{{ends + pc(-.0005 * n) + '{opacity:0}' if i else ''}{pc(0)},{pc(.999)}{{opacity:1}}{pc(1)}{tail}{{opacity:0}}}}")
            css.append(f"@keyframes w{i}{{{ends + pc(.17) + '{opacity:0}'}{pc(.24)},{pc(.78)}{{opacity:1}}{pc(.84)},100%{{opacity:0}}}}" if i else
                       f"@keyframes w0{{0%,{pc(.17)}{{opacity:0}}{pc(.24)},{pc(.78)}{{opacity:1}}{pc(.84)},100%{{opacity:0}}}}")
        else:
            css.append("@keyframes s0{0%,100%{opacity:0}}@keyframes m0{0%,100%{opacity:1}}@keyframes w0{0%,17%{opacity:0}24%,78%{opacity:1}84%,100%{opacity:0}}")
        shelf.append(
            f'<g transform="translate({home:.1f} {base:.1f})" style="animation:s{i} {total}s linear infinite{";opacity:0" if i == 0 else ""}">'
            f'<g style="transform:{rest[2]}">{art[2]}</g><g style="transform:{rest[0]}">{art[0]}</g></g>')

        # The moving copy
        steps = sorted({k / 40 for k in range(0, 12)} | {k / 40 for k in range(31, 41)} | {.35, .45, .55, .65, .75})
        frames = {"g": [], "a": [], "b": [], "c": []}
        for p in steps:
            px, py, size, turn = pose(p, home, base)
            f = faces(t, h, d, turn)
            for key, value in zip("gabc", (f"translate({px:.1f}px,{py:.1f}px) scale({size:.3f})", *f)):
                frames[key].append((p, value))
        for key, seq in frames.items():
            body = "".join(f"{pc(p)}{{transform:{v}}}" for p, v in seq)
            before = f"0%{{transform:{seq[0][1]}}}" if i else ""
            after = "" if i == n - 1 else f"100%{{transform:{seq[-1][1]}}}"
            css.append(f"@keyframes {key}{i}{{{before}{body}{after}}}")
        sx, sy, size, turn = pose(.5, home, base)
        still = faces(t, h, d, turn)
        move = lambda key, v: f'style="transform:{v};animation:{key}{i} {total}s linear infinite"'
        stage.append(
            f'<g style="opacity:{1 if i == 0 else 0};animation:m{i} {total}s linear infinite">'
            f'<g {move("g", f"translate({sx:.1f}px,{sy:.1f}px) scale({size:.3f})")}>'
            f'<g {move("c", still[2])}>{art[2]}</g><g {move("b", still[1])}>{art[1]}</g><g {move("a", still[0])}>{art[0]}</g></g></g>')

        big = min(34, 520 / (max(len(b["title"]), 1) * 0.5))
        rows = [b["title"]] if big >= 24 else textwrap.wrap(b["title"], 40)[:3]
        big = max(big, 24)
        text = "".join(f'<text class="serif ink" x="50" y="{100 + k * 30}" font-size="{big:.1f}">{escape(r)}</text>' for k, r in enumerate(rows))
        low = 100 + (len(rows) - 1) * 30
        words.append(
            f'<g style="opacity:{1 if i == 0 else 0};animation:w{i} {total}s linear infinite"><text class="tag" x="50" y="62">{LABEL[b["status"]]}</text>{text}'
            f'<text class="serif soft" x="50" y="{low + 28}" font-size="16">{escape(cut(b["author"], 60))}</text>'
            f'<text class="serif soft" x="50" y="{low + 52}" font-size="14">{escape(cut(str(b.get("note") or ""), 72))}</text></g>')
        walk.append((start, end, home))
        x += t + gap

    hops = "".join(f"{a:.2f}%,{e - 8 / n:.2f}%{{transform:translateX({m:.1f}px)}}" for a, e, m in walk)
    css.append(f"@keyframes walk{{{hops}100%{{transform:translateX({walk[0][2]:.1f}px)}}}}")
    alt = escape("Reading list: " + ", ".join(b["title"] for b in books), {'"': "&quot;"})
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" role="img" aria-label="{alt}">
<style>
:root{{--paper:{CREAM};--ink:#1d252b;--red:#c2402e}}
@media (prefers-color-scheme:dark){{:root{{--paper:#1d252b;--ink:{CREAM};--red:#d65a43}}}}
.bg{{fill:var(--paper)}}.ink{{fill:var(--ink)}}.soft{{fill:var(--ink);fill-opacity:.75}}
.serif{{font-family:Georgia,'Times New Roman',serif}}.mid{{text-anchor:middle}}
.tag{{fill:var(--red);font:13px 'IBM Plex Mono',ui-monospace,Menlo,Consolas,monospace}}
.shelf{{stroke:var(--ink);stroke-width:2}}
.mark{{fill:var(--red);transform:translateX({walk[0][2]:.1f}px);animation:walk {total}s ease-in-out infinite}}
{"".join(css)}
@media (prefers-reduced-motion:reduce){{*{{animation:none!important}}}}
</style>
<rect class="bg" width="{W}" height="{H}" rx="6"/>
{"".join(words)}
{"".join(shelf)}
<path class="shelf" d="M40 {SHELF + 1}H{W - 40}"/>
<path class="mark" d="M-6 {SHELF + 8}h12v18l-6 -5l-6 5z"/>
{"".join(stage)}
</svg>
'''


if __name__ == "__main__":
    shelf = load()
    for book in shelf:
        add_cover(book)
    for old in set(COVERS.glob("*.jpg")) - {book["file"] for book in shelf}:
        old.unlink()  # tidy up covers of books no longer listed
    (HERE / "books.svg").write_text(draw(shelf), encoding="utf-8")
    print(f"Drew {len(shelf)} books")
