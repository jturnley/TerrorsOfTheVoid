"""Builds a Nexus Mods page: the graphics, the BBCode to paste, and a preview. Python 3.10+, no packages needed.

    python build.py new "My Mod"        start a page in pages/my-mod
    python build.py pages/my-mod        draw the graphics, write the BBCode and the preview
    python build.py links pages/my-mod  after uploading: read the image links from the mod's Nexus gallery, then build
"""
import argparse
import hashlib
import html
import http.server
import inspect
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

KIT = Path(__file__).resolve().parent
ENGINE = KIT / "engine"
NAME = re.compile(r"[a-z0-9-]+")
PASTE = "PASTE-LINK-OF-"
PICTURE_TYPES = {".png", ".jpg", ".jpeg", ".webp"}


class PageError(Exception):
    """Something in the page's own files has to be corrected."""


def read_text(path):
    try:
        return path.read_text(encoding="utf-8-sig").replace("\r\n", "\n")
    except UnicodeDecodeError:
        raise PageError(f"{path.name} is not saved as UTF-8; save it again with that encoding") from None


def read_json(path):
    try:
        return json.loads(read_text(path))
    except json.JSONDecodeError as e:
        raise PageError(f"{path.name}, line {e.lineno}: {e.msg}") from None


# ---------------------------------------------------------------- the page

class Page:
    def __init__(self, folder):
        self.folder = folder
        self.config = read_json(folder / "page.json")
        self.themes = read_json(ENGINE / "themes.json")
        self.words = read_json(ENGINE / "words.json")
        self.title = self.check_config()
        for key, value in self.config.get("headings", {}).items():
            self.words[key] = {**self.words.get(key, {}), **value}
        self.theme = self.read_theme()
        self.links = self.read_links()
        self.pieces = {}
        self.files = []
        self.todo = []
        self.expanding = []
        self.originals = set()  # names under which the untouched screenshots may be uploaded too

    def check_config(self):
        """Stops with the name of the entry that is wrong. Returns the title as a list of lines."""
        def need(ok, what):
            if not ok:
                raise PageError(f"page.json: {what}")

        def words(value):
            return isinstance(value, str) or isinstance(value, dict) and all(isinstance(v, str) for v in value.values())

        need(isinstance(self.config, dict), "the whole file must be one { ... } object")
        for group in ("headings", "subheadings", "images", "videos", "buttons"):
            entries = self.config.get(group, {})
            need(isinstance(entries, dict), f'"{group}" must be an object')
            for key, entry in entries.items():
                need(isinstance(entry, dict), f'"{key}" in "{group}" must be an object such as {{"en": "..."}}')
                for field in ("en", "ru", "icon", "file", "picture", "youtube", "url", "opens"):
                    need(isinstance(entry.get(field), (str, type(None))), f'"{field}" of "{key}" in "{group}" must be text')
                for field in ("caption", "title", "label"):
                    need(entry.get(field) is None or words(entry[field]), f'"{field}" of "{key}" in "{group}" must be text')
                need(group != "buttons" or entry.get("label"), f'button "{key}" needs a "label"')
        hero = self.config.get("hero")
        need(isinstance(hero, dict), '"hero" is missing')
        title = hero.get("title")
        title = [title] if isinstance(title, str) else title
        need(isinstance(title, list) and 1 <= len(title) <= 3 and all(isinstance(t, str) and t.strip() for t in title),
             "hero.title must be one to three lines of text")
        need(hero.get("tagline") is None or words(hero["tagline"]), "hero.tagline must be text")
        for field in ("picture", "icon"):
            need(isinstance(hero.get(field), (str, type(None))), f"hero.{field} must be text")
        theme = self.config.get("theme", "void")
        need(isinstance(theme, (str, dict)), '"theme" must be a name or an object')
        glyph = theme.get("glyph", "") if isinstance(theme, dict) else ""
        need(isinstance(glyph, str) or isinstance(glyph, dict) and isinstance(glyph.get("path"), str),
             'theme.glyph must be the name of an icon or {"path": "..."}')
        need(isinstance(self.config.get("game", ""), str), '"game" must be text')
        return title

    def read_theme(self):
        want = self.config.get("theme", "void")
        if isinstance(want, str):
            want = {"base": want}
        base = want.get("base", "void")
        if base not in self.themes:
            raise PageError(f'there is no theme called "{base}"; use one of {", ".join(self.themes)}')
        theme = {**self.themes[base], **want}
        for key in ("ink", "panel", "bone", "line", "accent", "accent2"):
            if not re.fullmatch(r"#[0-9a-fA-F]{6}", str(theme[key])):
                raise PageError(f'theme: {key} must be a colour such as "#f0672a"')
        glyph = theme["glyph"]
        if isinstance(glyph, dict) and not re.fullmatch(r"[MmLlHhVvCcSsQqTtAaZz0-9eE\s,.+-]+", glyph.get("path", "")):
            raise PageError("theme: glyph.path must be the d of an SVG path")
        self.glyph = "custom" if isinstance(glyph, dict) else glyph
        return theme

    def read_links(self):
        links = {}
        path = self.folder / "links.txt"
        if path.exists():
            for line in read_text(path).splitlines():
                name, sep, url = line.partition("=")
                if sep and url.strip() and not line.lstrip().startswith("#"):
                    links[name.strip().removesuffix(".png")] = url.strip()
        return links

    def entry(self, group, key):
        try:
            return self.config.get(group, {})[key]
        except KeyError:
            raise PageError(f'"{key}" is used in the text but is not in "{group}" in page.json') from None

    @staticmethod
    def say(value, lang):
        if isinstance(value, dict):
            return value.get(lang) or value.get("en") or ""
        return value or ""

    def file(self, path, owner):
        if not path:
            self.todo.append(f"{owner}: no picture yet, a drawn placeholder is shown")
            return None
        full = next((p.resolve() for p in (self.folder / path, self.folder / "pictures" / path) if p.is_file()),
                    (self.folder / path).resolve())
        if full.suffix.lower() not in PICTURE_TYPES:
            raise PageError(f"{owner}: {path} is not a PNG, JPG or WebP picture")
        if not full.is_file():
            raise PageError(f"{owner}: {full} does not exist")
        if full not in self.files:
            self.files.append(full)
        return self.files.index(full)

    def piece(self, kind, name, **more):
        """Registers a graphic and returns its [img] tag, or its link if the caller builds the tag."""
        if not NAME.fullmatch(name):
            raise PageError(f'"{name}": names may only have small letters a-z, digits and hyphens')
        spec = {"type": kind, "name": name, **more}
        if self.pieces.setdefault(name, spec) != spec:
            raise PageError(f'two different graphics would both be called "{name}"')
        return self.links.get(name, PASTE + name)

    # -------------------------------------------------------- shortcodes

    def expand(self, source, lang="en"):
        path = self.folder / source
        if not path.is_file():
            raise PageError(f"{path} does not exist")
        if path.resolve() in self.expanding:
            raise PageError(f"{source} includes itself")
        self.expanding.append(path.resolve())
        text = read_text(path)

        def note(match):
            if "{#" in match[0].strip()[2:]:
                raise PageError(f"{source}, line {text.count(chr(10), 0, match.start()) + 1}: this note is not closed with #}}")
            return ""

        # a note on lines of its own goes with its line, one inside a line leaves the rest
        text = re.sub(r"^[ \t]*\{#.*?#\}[ \t]*(?:\n|\Z)|\{#.*?#\}", note, text, flags=re.S | re.M)

        def one(match):
            name, _, rest = match[1].partition(":")
            args = [a.strip() for a in rest.split("|")] if rest else []
            handler = getattr(self, "code_" + name.strip(), None)
            if handler is None:
                raise PageError(f"{source}: there is no block called {match[0]}")
            try:
                inspect.signature(handler).bind(lang, *args)
            except TypeError:
                raise PageError(f"{source}: {match[0]} has too many or too few names") from None
            return handler(lang, *args)

        text = re.sub(r"\{\{\s*([^{}]+?)\s*\}\}", one, text).strip()
        self.expanding.pop()
        # the box of a spoiler is a little narrower than the page, so rows need smaller pictures to stay in one line
        return re.sub(r"\[spoiler\].*?\[/spoiler\]", lambda m: m[0].replace("width=475]", "width=463]").replace("width=316]", "width=307]"),
                      text, flags=re.S | re.I)

    def code_accent(self, lang):
        return self.theme["accent"]

    def code_hero(self, lang):
        hero = self.config["hero"]
        spec = {"title": self.title, "tagline": self.say(hero.get("tagline"), lang), "icon": hero.get("icon") or self.glyph}
        if hero.get("picture"):
            spec["file"] = self.file(hero["picture"], "hero")
        name = "hero" if lang == "en" else f"hero-{lang}"
        return f"[center][img]{self.piece('hero', name, **spec)}[/img][/center]"

    def code_heading(self, lang, key):
        if key not in self.words:
            raise PageError(f'heading "{key}" is not known; add it to "headings" in page.json')
        word = self.words[key]
        name = f"heading-{key}" + ("" if lang == "en" else f"-{lang}")
        return f"[img]{self.piece('heading', name, label=self.say(word, lang), icon=word.get('icon', self.glyph))}[/img]"

    def code_sub(self, lang, key):
        sub = self.entry("subheadings", key)
        name = f"sub-{key}" + ("" if lang == "en" else f"-{lang}")
        return f"[img]{self.piece('sub', name, label=self.say(sub, lang), icon=sub.get('icon', self.glyph))}[/img]"

    def code_separator(self, lang):
        return f"[center][img]{self.piece('separator', 'separator')}[/img][/center]"

    def code_end(self, lang):
        return f"[center][img]{self.piece('end', 'end', icon=self.glyph)}[/img][/center]"

    def picture(self, lang, key, size):
        image = self.entry("images", key)
        caption = self.say(image.get("caption"), lang)
        name = f"picture-{key}" + ("" if size == "full" else f"-{size}")
        baked = caption if size == "half" else ""
        if baked and lang != "en" and baked != self.say(image.get("caption"), "en"):
            name += f"-{lang}"
        url = self.piece("picture", name, size=size, label=baked, file=self.file(image.get("file"), f"image {key}"))
        self.originals.add(f"original-{key}")
        opens = image.get("opens") or self.links.get(f"original-{key}") or (url if size == "full" else "")
        img = f"[img width=475]{url}[/img]" if size == "half" else f"[img]{url}[/img]"
        return f"[url={opens}]{img}[/url]" if opens else img, url, caption

    def code_image(self, lang, key):
        cell, _, caption = self.picture(lang, key, "full")
        text = f"\n[size=2][color={self.theme['line']}]{caption}[/color][/size]" if caption else ""
        return f"[center]{cell}{text}[/center]"

    def code_pair(self, lang, left, right):
        return "[center]" + " ".join(self.picture(lang, key, "half")[0] for key in (left, right)) + "[/center]"

    def code_side(self, lang, key):
        _, url, _ = self.picture(lang, key, "side")
        return f"[img=left]{url}[/img]"

    def youtube(self, key):
        value = str(self.entry("videos", key).get("youtube") or "")
        match = re.search(r"(?:v=|youtu\.be/|embed/|shorts/|live/|^)([\w-]{11})(?![\w-])", value)
        if not match:
            if value:
                raise PageError(f'video {key}: "{value}" is not a YouTube link or id')
            self.todo.append(f"video {key}: no YouTube link yet")
            return PASTE + "video-" + key
        return match[1]

    def card(self, lang, key, size):
        video = self.entry("videos", key)
        name = f"video-{key}" + ("" if size == "full" else f"-{size}") + ("" if lang == "en" else f"-{lang}")
        note = {} if size == "half" else {"note": {"ru": "Смотреть на YouTube"}.get(lang, "Watch on YouTube")}
        url = self.piece("video", name, size=size, label=self.say(video.get("title"), lang) or "VIDEO",
                         file=self.file(video.get("picture"), f"video {key}"), **note)
        return f"https://www.youtube.com/watch?v={self.youtube(key)}", url

    def code_video(self, lang, key):
        link, url = self.card(lang, key, "full")
        return f"[center][url={link}][img]{url}[/img][/url][/center]"

    def code_videos(self, lang, left, right):
        cells = [self.card(lang, key, "half") for key in (left, right)]
        return "[center]" + " ".join(f"[url={k}][img width=475]{u}[/img][/url]" for k, u in cells) + "[/center]"

    def code_embed(self, lang, *keys):
        if not keys:
            raise PageError("{{embed: ...}} needs the name of a video")
        return "[center]" + "".join(f"[youtube]{self.youtube(k)}[/youtube]" for k in keys) + "[/center]"

    def code_buttons(self, lang, *keys):
        cells = []
        for key in keys:
            button = self.entry("buttons", key)
            name = f"button-{key}"
            label = self.say(button["label"], lang)
            if lang != "en" and label != self.say(button["label"], "en"):
                name += f"-{lang}"
            url = self.piece("button", name, label=label)
            link = button.get("url")
            if not link:
                self.todo.append(f"button {key}: no link yet")
            cells.append(f"[url={link or PASTE + name}][img width=316]{url}[/img][/url]")
        return "[center]" + " ".join(cells) + "[/center]"

    def print_of(self, name):
        """Changes when the graphic will look different."""
        spec = dict(self.pieces[name])
        if spec.get("file") is not None:
            spec["file"] = hashlib.sha256(self.files[spec["file"]].read_bytes()).hexdigest()
        theme = {k: v for k, v in self.theme.items() if k != "base" and (k != "glyph" or spec.get("icon") == "custom")}
        parts = json.dumps([spec, theme], sort_keys=True).encode() + (ENGINE / "art.js").read_bytes()
        return hashlib.sha256(parts).hexdigest()

    def changed(self):
        """Uploaded graphics that look different now. Remembers how each one looked when its link was filled in."""
        path = self.folder / "uploaded.json"
        old = read_json(path) if path.exists() else {}
        now = {}
        for name in self.pieces:
            link = self.links.get(name)
            if link:
                now[name] = old[name] if old.get(name, [None])[0] == link else [link, self.print_of(name)]
        if now != old:
            path.write_text(json.dumps(now, indent=1), encoding="utf-8", newline="\n")
        return [n for n, (_, look) in now.items() if look != self.print_of(n)]

    def code_include(self, lang, source):
        found = re.search(r"\.([a-z]{2})\.bbcode$", source)
        return self.expand(source, found[1] if found else lang)


# ---------------------------------------------------------------- drawing

def find_browser():
    own = os.environ.get("NEXUS_PAGE_BROWSER")
    if own:
        return own
    for root in (os.environ.get(v) for v in ("ProgramFiles(x86)", "ProgramFiles", "LOCALAPPDATA")):
        for tail in (r"Microsoft\Edge\Application\msedge.exe", r"Google\Chrome\Application\chrome.exe",
                     r"BraveSoftware\Brave-Browser\Application\brave.exe"):
            if root and (Path(root) / tail).is_file():
                return str(Path(root) / tail)
    raise PageError("Edge, Chrome or Brave is needed to draw the graphics; set NEXUS_PAGE_BROWSER to its .exe")


def draw(page):
    """Draws every piece in a hidden browser. Returns ({name: png bytes}, warnings)."""
    program = find_browser()
    done, failed, warnings, finished = {}, [], [], threading.Event()
    job = json.dumps({"theme": page.theme, "pieces": list(page.pieces.values())}).encode()

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def send(self, body=b"", kind="text/plain", code=200):
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == "/":
                self.send((ENGINE / "art.html").read_bytes(), "text/html; charset=utf-8")
            elif self.path == "/art.js":
                self.send((ENGINE / "art.js").read_bytes(), "text/javascript; charset=utf-8")
            elif self.path == "/job":
                self.send(job, "application/json")
            elif re.fullmatch(r"/file/\d+", self.path) and int(self.path[6:]) < len(page.files):
                picture = page.files[int(self.path[6:])]
                kind = {".png": "image/png", ".webp": "image/webp"}.get(picture.suffix.lower(), "image/jpeg")
                self.send(picture.read_bytes(), kind)
            else:
                self.send(code=404)

        def do_POST(self):
            body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
            _, action, *name = self.path.split("/")
            if action == "done" and name and name[0] in page.pieces:
                done[name[0]] = body
            elif action == "fail":
                spec = page.pieces.get(name[0], {}) if name else {}
                source = f" ({page.files[spec['file']].name})" if spec.get("file") is not None else ""
                failed.append(f"{name[0] if name else ''}{source}: {body.decode('utf-8', 'replace')}")
            elif action == "end":
                warnings.extend(json.loads(body))
            self.send()
            if action == "end":
                finished.set()

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    profile = tempfile.mkdtemp(prefix="nexus-page-")
    browser = None
    try:
        browser = subprocess.Popen(
            [program, "--headless=new", "--disable-gpu", "--no-first-run", "--disable-extensions",
             f"--user-data-dir={profile}", f"http://127.0.0.1:{server.server_port}/"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        end = time.monotonic() + 60 + 10 * len(page.pieces)
        while not finished.wait(0.5):
            if browser.poll() is not None and not finished.wait(3):
                raise PageError(f"{program} closed before the graphics were drawn")
            if time.monotonic() > end:
                raise PageError("the browser did not finish drawing the graphics")
    except OSError as e:
        raise PageError(f"could not start {program}: {e.strerror or e}") from None
    finally:
        if browser:
            browser.terminate()
            try:
                browser.wait(10)
            except subprocess.TimeoutExpired:
                browser.kill()
        server.shutdown()
        server.server_close()
        shutil.rmtree(profile, ignore_errors=True)
    missing = [n for n in page.pieces if n not in done]
    if failed or missing:
        raise PageError("; ".join(failed) or "not drawn: " + ", ".join(missing))
    return done, warnings


# ---------------------------------------------------------------- checks and preview

PAIRED = {"b", "i", "u", "s", "size", "color", "font", "center", "left", "right", "url", "img", "list", "youtube",
          "quote", "spoiler", "code", "heading"}
TAG = re.compile(r"\[(/?)([a-zA-Z]+)(?:[= ][^\[\]]*)?\]")


def check(bbcode):
    """Finds tags that are not closed or closed in the wrong order."""
    problems, open_tags = [], []
    text = re.sub(r"(\[code\]).*?(\[/code\])", r"\1\2", bbcode, flags=re.S | re.I)
    for match in TAG.finditer(text):
        tag, line = match[2].lower(), text.count("\n", 0, match.start()) + 1
        if tag not in PAIRED:
            continue
        if not match[1]:
            open_tags.append((tag, line))
        elif open_tags and open_tags[-1][0] == tag:
            open_tags.pop()
        else:
            problems.append(f"line {line}: [/{tag}] closes a tag that is not the last one opened")
            if any(t == tag for t, _ in open_tags):
                while open_tags.pop()[0] != tag:
                    pass
    problems += [f"line {line}: [{tag}] is never closed" for tag, line in open_tags]
    problems += [f"line {text.count(chr(10), 0, m.start()) + 1}: {m[0]} is left over from a block or a note"
                 for m in re.finditer(r"\{\{|\}\}|\{#|#\}", text)]
    return problems


def web(url):
    url = html.unescape(url).strip().strip("\"'")
    return html.escape(url if re.match(r"https?://", url) else "#", quote=True)


def to_html(bbcode, pictures):
    """Close to how Nexus draws the tags this kit uses. pictures: {link: local file}."""
    codes = []

    def keep(match):
        codes.append(match[1].strip("\n"))
        return f"\0{len(codes) - 1}\0"

    s = re.sub(r"\[code\](.*?)\[/code\]", keep, html.escape(bbcode, quote=False), flags=re.S | re.I)

    def image(match):
        options, url = match[1] or "", html.unescape(match[2]).strip()
        size = re.search(r"width=(\d+)", options)
        side = re.search(r"=(left|right)$", options)
        return (f'<img src="{html.escape(pictures.get(url, url), quote=True)}" alt=""'
                + (f' width="{size[1]}"' if size else "") + (f' class="{side[1]}"' if side else "") + ">")

    rules = [
        (r"\[img([= ][^\]]*)?\](.*?)\[/img\]", image),
        (r"\[youtube\](.*?)\[/youtube\]", r'<span class="yt"><span>YouTube video<br>\1</span></span>'),
        (r"\[url=([^\]]*)\](.*?)\[/url\]", lambda m: f'<a href="{web(m[1])}" target="_blank" rel="noopener">{m[2]}</a>'),
        (r"\[url\](.*?)\[/url\]", lambda m: f'<a href="{web(m[1])}" target="_blank" rel="noopener">{m[1]}</a>'),
    ]
    for pattern, to in rules:
        s = re.sub(pattern, to, s, flags=re.S | re.I)
    for tag in ("b", "i", "u", "s"):
        s = re.sub(rf"\[(/?){tag}\]", rf"<\1{tag}>", s, flags=re.I)
    s = re.sub(r"\[size=([1-6])\]", r'<span class="s\1">', s, flags=re.I)
    s = re.sub(r"\[color=(#?\w+)\]", r'<span style="color:\1">', s, flags=re.I)
    s = re.sub(r"\[font=([\w \-]+)\]", r"""<span style="font-family:'\1'">""", s, flags=re.I)
    s = re.sub(r"\[/(size|color|font)\]", "</span>", s, flags=re.I)
    s = re.sub(r"\[heading\](.*?)\[/heading\]\n?", r"<h2>\1</h2>", s, flags=re.S | re.I)
    s = re.sub(r"\[line\]\n?", "<hr>", s, flags=re.I)
    s = re.sub(r"\[(center|left|right)\]", r'<div style="text-align:\1">', s, flags=re.I)
    s = re.sub(r"\[/(center|left|right)\]\n?", "</div>", s, flags=re.I)
    s = re.sub(r"\[quote(?:=[^\]]*)?\]\n?", '<div class="quote">', s, flags=re.I)
    s = re.sub(r"\n?\[/quote\]\n?", "</div>", s, flags=re.I)
    s = re.sub(r"\[spoiler\]\n*", "<details><summary>Spoiler: <b>Show</b></summary><div class=\"hidden\">", s, flags=re.I)
    s = re.sub(r"\n*\[/spoiler\]\n?", "</div></details>", s, flags=re.I)
    s = re.sub(r"\[list=1\]\s*", "<ol>", s, flags=re.I)
    s = re.sub(r"\[list\]\s*", "<ul>", s, flags=re.I)
    parts, kinds = [], []
    for part in re.split(r"(<ol>|<ul>|\n?\[/list\]\n?)", s):
        if part in ("<ol>", "<ul>"):
            if kinds and parts:
                parts[-1] = parts[-1].removesuffix("\n")
            kinds.append(part[1:3])
        elif "[/list]" in part:
            part = f"</{kinds.pop() if kinds else 'ul'}>"
        parts.append(part)
    s = re.sub(r"\n?\[\*\]\s*", "<li>", "".join(parts))
    s = s.replace("\n", "<br>\n")
    return re.sub("\0(\\d+)\0", lambda m: f"<pre>{codes[int(m[1])]}</pre>", s)


def write_preview(page, bbcode, out, name):
    pictures = {page.links.get(n, PASTE + n): f"graphics/{n}.png" for n in page.pieces}
    shell = (ENGINE / "preview.html").read_text(encoding="utf-8")
    values = {"TITLE": html.escape(" ".join(page.title)), "PAGE": to_html(bbcode, pictures), "BBCODE": html.escape(bbcode)}
    (out / name).write_text(re.sub(r"%%(TITLE|PAGE|BBCODE)%%", lambda m: values[m[1]], shell), encoding="utf-8", newline="\n")


# ---------------------------------------------------------------- commands

def build(folder):
    page = Page(folder)
    bbcode = page.expand("description.bbcode")
    pngs, warnings = draw(page)
    out, graphics = folder / "out", folder / "out" / "graphics"
    graphics.mkdir(parents=True, exist_ok=True)
    for name, png in pngs.items():
        (graphics / f"{name}.png").write_bytes(png)
    for old in graphics.glob("*.png"):
        if old.stem not in pngs:
            old.unlink()
    (out / "description.bbcode").write_text(bbcode + "\n", encoding="utf-8", newline="\n")
    write_preview(page, bbcode, out, "preview.html")
    changed, mistakes = page.changed(), check(bbcode)
    if not (folder / "links.txt").exists():
        write_links(page, {})

    links = [n for n in page.pieces if n not in page.links]
    outside = [n for n in page.pieces if n in page.links
               and not re.match(r"https://([\w-]+\.)*nexusmods\.com/", page.links[n])]
    drawn = json.dumps(list(page.pieces.values()), ensure_ascii=False)
    texts = sorted({" ".join(t.split()) for t in re.findall(r"<<.*?>>", bbcode + "\n" + drawn, flags=re.S)})
    print(f"{len(pngs)} graphics, the BBCode and the preview are in {out}")
    for title, items in (
            ("Mistakes in the BBCode", mistakes),
            ("Look at these", warnings),
            ("Changed since they were uploaded, so upload them again and update their links", changed),
            ("Not on nexusmods.com, so Vortex will not show them", outside),
            ("Still to fill in", texts + list(dict.fromkeys(page.todo))),
            ("Graphics without a link yet", [", ".join(links)] if links else [])):
        if items:
            print(f"\n{title}:")
            for item in items:
                print("  -", item)
    if not (links or texts or page.todo or changed or mistakes):
        print("\nReady to paste into Nexus.")


def write_links(page, found):
    """Puts new links into links.txt and keeps everything else in it."""
    path = page.folder / "links.txt"
    lines = read_text(path).splitlines() if path.exists() else [
        "# graphic = its link. Filled in by: python build.py links <page>, or by hand."]
    seen = set()
    for i, line in enumerate(lines):
        name, sep, _ = line.partition("=")
        name = name.strip().removesuffix(".png")
        if sep and not line.lstrip().startswith("#"):
            seen.add(name)
            if name in found:
                lines[i] = f"{name} = {found[name]}"
    lines += [f"{n} = {found.get(n, '')}".rstrip() for n in dict.fromkeys([*page.pieces, *found]) if n not in seen]
    path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def fetch_links(folder):
    """Reads the links of the gallery pictures whose title is the name of a graphic."""
    page = Page(folder)
    page.expand("description.bbcode")
    mod, game = page.config.get("mod_id"), page.config.get("game", "skyrimspecialedition")
    if not str(mod or "").isdigit() or not re.fullmatch(r"[a-z0-9]+", game):
        raise PageError("page.json needs mod_id, the number in the address of the mod's page")
    request = urllib.request.Request(f"https://api.nexusmods.com/v3/games/{game}/mods/{mod}",
                                     headers={"User-Agent": "nexus-page-kit"})
    try:
        with urllib.request.urlopen(request, timeout=30) as answer:
            images = json.load(answer)["data"]["gallery_images"]
        if not isinstance(images, list):
            raise ValueError("no gallery in the answer")
    except (OSError, KeyError, TypeError, ValueError) as e:
        raise PageError(f"Nexus did not give the gallery ({e}). A page that is not published yet cannot be read: "
                        "copy the links into links.txt by hand") from None
    found = {}
    for image in images:
        name = (image.get("title") or "").strip().lower().removesuffix(".png")
        if name in page.pieces or name in page.originals:
            if name not in found or int(image["id"]) > int(found[name]["id"]):  # the newest upload wins
                found[name] = image
    write_links(page, {n: i["url"] for n, i in found.items()})
    print(f"{len(set(found) & set(page.pieces))} of {len(page.pieces)} graphics found among the {len(images)} pictures in the gallery")
    build(folder)


def new(title):
    slug = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")
    if not slug:
        raise PageError("give the page a name with letters a-z or digits")
    folder = KIT / "pages" / slug
    if folder.exists():
        raise PageError(f"{folder} already exists")
    shutil.copytree(KIT / "starter", folder, ignore=shutil.ignore_patterns("out", "links.txt", "uploaded.json"))
    path = folder / "page.json"
    words = title.upper().split()
    lines = [" ".join(words)] if len(words) == 1 else [" ".join(words[:(len(words) + 1) // 2]), " ".join(words[(len(words) + 1) // 2:])]
    path.write_text(path.read_text(encoding="utf-8").replace('["YOUR MOD", "NAME HERE"]', json.dumps(lines, ensure_ascii=False)),
                    encoding="utf-8", newline="\n")
    print(f"Edit page.json and the .bbcode files in {folder}\nthen run: python build.py pages/{slug}")


def main():
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("words", nargs="+", metavar="command or page")
    words = parser.parse_args().words
    try:
        if words[0] == "new" and len(words) > 1:
            return new(" ".join(words[1:]))
        fetch = words[0] == "links" and len(words) == 2
        folder = next((p for p in (Path(words[-1]), KIT / words[-1]) if (p / "page.json").is_file()), None)
        if folder is None or not (fetch or len(words) == 1):
            raise PageError(f"{words[-1]} is not a page folder; see python build.py --help")
        (fetch_links if fetch else build)(folder.resolve())
    except PageError as e:
        sys.exit(f"Stopped: {e}")


if __name__ == "__main__":
    main()
