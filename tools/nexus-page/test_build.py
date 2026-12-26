"""Tests of the kit that need no browser and no network: python test_build.py"""
import json
import re
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import build

PAGE = {"hero": {"title": ["A", "B"]}, "theme": "void",
        "images": {"a": {"caption": {"en": "One", "ru": "Раз"}}, "b": {}},
        "videos": {"v": {"youtube": "https://youtu.be/dQw4w9WgXcQ?t=3", "title": {"en": "V"}}, "none": {}},
        "subheadings": {"s": {"en": "S"}}, "buttons": {"g": {"label": "G", "url": "https://example.com/"}}}


class Kit(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.folder = Path(self.temp.name)

    def page(self, text="", links="", ru="", **changes):
        (self.folder / "page.json").write_text(json.dumps({**PAGE, **changes}), encoding="utf-8")
        (self.folder / "description.bbcode").write_text(text, encoding="utf-8")
        (self.folder / "d.ru.bbcode").write_text(ru, encoding="utf-8")
        (self.folder / "links.txt").write_text(links, encoding="utf-8")
        return build.Page(self.folder)

    def expand(self, *args, **kw):
        return self.page(*args, **kw).expand("description.bbcode")

    def stops(self, text, *args, **kw):
        with self.assertRaisesRegex(build.PageError, text):
            self.expand(*args, **kw)

    def test_links_are_used(self):
        self.assertEqual(self.expand("{{heading: features}}", "heading-features.png = https://x/a.png\n# note = no"),
                         "[img]https://x/a.png[/img]")

    def test_pictures(self):
        self.assertEqual(self.expand("{{pair: a | b}}").count("[url="), 0)
        self.assertIn("[url=https://x/o.png][img width=475]", self.expand("{{pair: a | b}}", "original-a = https://x/o.png"))
        self.assertIn("[url=PASTE-LINK-OF-picture-a][img]", self.expand("{{image: a}}"))

    def test_russian_graphics(self):
        page = self.page("{{heading: faq}}{{include: d.ru.bbcode}}", ru="{{heading: faq}}{{pair: a | b}}")
        page.expand("description.bbcode")
        self.assertEqual(page.pieces["heading-faq-ru"]["label"], "ВОПРОСЫ")
        self.assertEqual(page.pieces["picture-a-half-ru"]["label"], "Раз")
        self.assertIn("picture-b-half", page.pieces)

    def test_youtube(self):
        for link in ("dQw4w9WgXcQ", "https://www.youtube.com/watch?list=a&v=dQw4w9WgXcQ&t=1", "https://www.youtube.com/shorts/dQw4w9WgXcQ"):
            out = self.expand("{{embed: v}}", videos={"v": {"youtube": link}})
            self.assertEqual(out, "[center][youtube]dQw4w9WgXcQ[/youtube][/center]")
        self.stops("not a YouTube link", "{{embed: v}}", videos={"v": {"youtube": "https://vimeo.com/1"}})

    def test_mistakes_stop_the_build(self):
        self.stops("no block called", "{{nope}}")
        self.stops('not in "images"', "{{image: nope}}")
        self.stops("too many or too few", "{{pair: a}}")
        self.stops("does not exist", "{{image: a}}", images={"a": {"file": "no.png"}})
        self.stops("no theme called", theme="nope")
        self.stops("must be a colour", theme={"accent": "red"})

    def test_notes_are_left_out(self):
        self.assertEqual(self.expand("{# one\n{{nope}} #}\n  {# two #}\ntext{# three #}!"), "text!")
        self.stops("line 1: this note is not closed", "{# open\nimportant\n{# next #}\n")

    def test_leftovers_are_found(self):
        self.assertEqual(len(build.check("{{heading: faq}\n[code]{{x}}[/code]\n#}")), 2)

    def test_wrong_page_json(self):
        for text, change in (("hero", {"hero": None}), ("hero.title", {"hero": {}}), ("hero.title", {"hero": {"title": 5}}),
                             ("needs a", {"buttons": {"x": {}}}), ('"main" in "images"', {"images": {"main": "a.png"}}),
                             ("headings", {"headings": []}), ("theme", {"theme": 5}), ("glyph", {"theme": {"glyph": {"path": 5}}}),
                             ('"file" of "a"', {"images": {"a": {"file": 5}}}), ("game", {"game": 7})):
            with self.subTest(text):
                self.stops("page.json.*" + re.escape(text), "x", **change)
        (self.folder / "page.json").write_text("[]")
        with self.assertRaisesRegex(build.PageError, "whole file"):
            build.Page(self.folder)
        (self.folder / "page.json").write_text('{"a": "Пустота"}', encoding="cp1251")
        with self.assertRaisesRegex(build.PageError, "page.json is not saved as UTF-8"):
            build.Page(self.folder)

    def test_includes(self):
        self.stops("includes itself", "{{include: d.ru.bbcode}}", ru="{{include: description.bbcode}}")
        out = self.expand("{{pair: a | b}}[spoiler]{{include: d.ru.bbcode}}[/spoiler]", ru="{{pair: a | b}}")
        self.assertEqual((out.count("width=475"), out.count("width=463")), (2, 2))

    def test_pictures_folder(self):
        (self.folder / "pictures").mkdir()
        (self.folder / "pictures" / "x.png").touch()
        for path in ("x.png", "pictures/x.png"):
            page = self.page("{{image: a}}", images={"a": {"file": path}})
            page.expand("description.bbcode")
            self.assertEqual([f.name for f in page.files], ["x.png"])

    def test_changed_graphics_are_remembered(self):
        def look(links, **changes):
            page = self.page("{{heading: faq}}{{end}}", links, **changes)
            page.expand("description.bbcode")
            return page.changed()
        self.assertEqual(look("heading-faq = https://x/1"), [])
        for _ in range(2):  # not only the first time
            self.assertEqual(look("heading-faq = https://x/1", theme="gold"), ["heading-faq"])
        self.assertEqual(look("heading-faq = https://x/2", theme="gold"), [])

    def test_ready_only_when_nothing_is_left(self):
        def said(**changes):
            self.page("{{hero}}", "hero = https://staticdelivery.nexusmods.com/a.png", **changes)
            with mock.patch("build.draw", return_value=({"hero": b""}, [])), mock.patch("builtins.print") as out:
                build.build(self.folder)
            return " ".join(str(a) for call in out.call_args_list for a in call.args)
        self.assertNotIn("Ready", said(hero={"title": "A", "tagline": "<<short line>>"}))
        (self.folder / "uploaded.json").unlink()
        self.assertIn("Ready", said(hero={"title": "A"}))

    def test_browser_that_fails(self):
        page = self.page("{{end}}")
        page.expand("description.bbcode")
        before = set(Path(tempfile.gettempdir()).glob("nexus-page-*"))
        for program, text in (("C:/nope/x.exe", "could not start"), (r"C:\Windows\System32\whoami.exe", "closed before")):
            with mock.patch.dict("os.environ", NEXUS_PAGE_BROWSER=program), self.assertRaisesRegex(build.PageError, text):
                build.draw(page)
        self.assertEqual(set(Path(tempfile.gettempdir()).glob("nexus-page-*")), before)

    def test_links_from_the_gallery(self):
        self.page("{{heading: faq}}{{pair: a | b}}{{end}}", "# mine\nend = https://x/old.png\n# spare = https://x/s.png\nown = https://x/own.png", mod_id=5)
        gallery = [{"id": "1", "title": "heading-faq", "url": "https://x/1.png"}, {"id": "12", "title": "Heading-FAQ.png ", "url": "https://x/12.png"},
                   {"id": "3", "title": None, "url": "https://x/3.png"}, {"id": "4", "title": "original-a", "url": "https://x/4.png"}]
        answer = mock.MagicMock()
        answer.__enter__.return_value.read.return_value = json.dumps({"data": {"gallery_images": gallery}})
        with mock.patch("urllib.request.urlopen", return_value=answer), mock.patch("build.build"), mock.patch("builtins.print"):
            build.fetch_links(self.folder)
        self.assertEqual(build.Page(self.folder).links, {
            "heading-faq": "https://x/12.png", "original-a": "https://x/4.png", "end": "https://x/old.png", "own": "https://x/own.png"})
        text = (self.folder / "links.txt").read_text(encoding="utf-8")
        self.assertTrue("# mine" in text and "# spare = https://x/s.png" in text)

    def test_check(self):
        self.assertEqual(build.check("[b][i]a[/i][/b][list][*]x[/list][line][code][b][/code]"), [])
        self.assertIn("never closed", build.check("[b]a")[0])
        self.assertIn("not the last one", build.check("[b][i]a[/b]")[0])

    def test_preview_is_safe(self):
        out = build.to_html('<script>x</script>[url=javascript:x]a[/url][url=https://a/"b]c[/url][img]x" onerror="y[/img]', {})
        self.assertNotIn("<script", out)
        self.assertNotIn("javascript:", out)
        self.assertNotIn('" onerror', out)

    def test_nested_lists(self):
        out = re.sub(r"\s", "", build.to_html("[list]\n[*]a\n[list=1]\n[*]b\n[/list]\n[*]c\n[/list]", {}))
        self.assertEqual(out, "<ul><li>a<ol><li>b</ol><li>c</ul>")

    def test_shipped_pages(self):
        for folder in [build.KIT / "starter", *(p.parent for p in (build.KIT / "pages").glob("*/page.json"))]:
            with self.subTest(folder.name):
                self.assertEqual(build.check(build.Page(folder).expand("description.bbcode")), [])

    def test_every_heading_has_both_languages(self):
        for key, word in build.read_json(build.ENGINE / "words.json").items():
            self.assertTrue(word["en"] and re.search("[А-Я]", word["ru"]) and word["icon"], key)


if __name__ == "__main__":
    unittest.main()
