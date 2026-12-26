# Nexus page kit

One design for all your Nexus pages. You write the text and name your pictures and videos; the kit draws matching graphics, writes the BBCode to
paste, and shows the page on your computer first. It needs Python 3.10 or newer and Edge, Chrome or Brave. Nothing is installed.

## Make a page

1. **Start.** `python build.py new "My Mod"` makes `pages/my-mod`.
2. **Write.** The text goes in `description.bbcode` (Russian: `description.ru.bbcode`), names, pictures, videos and links in `page.json`, screenshots
   in `pictures`. Replace everything between `<<` and `>>`.
3. **Build.** `python build.py pages/my-mod`, then open `out/preview.html`. The build lists what is still missing and warns about text that will be
   too small on a phone.
4. **Upload** the files in `out/graphics` to the image gallery of your mod's page on Nexus. Title each picture with its file name, such as
   `heading-features`.
5. **Fill in the links.** Put `mod_id`, the number in your page's address, in `page.json` and run `python build.py links pages/my-mod`. It reads the
   links from the public gallery and builds again. If the page is not published yet, copy them by hand into `pages/my-mod/links.txt`, which already lists
   every graphic, and run `python build.py pages/my-mod` again.
6. **Paste.** Press *Copy BBCode* in the preview, switch the Nexus description editor to its BBCode source view, paste, and check the page before saving.

If a graphic changes later, the build names it until its link changes. Upload it again, delete the old one from the gallery, and repeat step 5.

## Blocks

| Block | Gives |
|---|---|
| `{{hero}}` | Banner with the mod's name and tagline |
| `{{heading: features}}` | Section heading with its icon |
| `{{sub: first}}` | Smaller heading, from `subheadings` |
| `{{separator}}`, `{{end}}` | Thin divider, end mark |
| `{{image: main}}` | Wide picture with a caption; opens larger when clicked |
| `{{pair: before \| after}}` | Two pictures side by side, stacked on a phone |
| `{{side: detail}}` | Small square picture with the text beside it |
| `{{video: trailer}}` | Wide card with a play mark; opens YouTube |
| `{{videos: a \| b}}` | Two half-width video cards |
| `{{embed: a \| b}}` | YouTube players in the page. Nexus draws them at half width, so use them in twos |
| `{{buttons: github \| bugs}}` | Link buttons, three to a row |
| `{{include: description.ru.bbcode}}` | Another text file. `.ru.` in its name gives Russian graphics |
| `{{accent}}` | The theme's colour, for `[color={{accent}}]` |

Everything else is ordinary Nexus BBCode. `{# Notes to yourself #}` are left out.

**Headings with English and Russian built in:** overview, features, creatures, loot, locations, how-it-works, gallery, videos, requirements, installation,
settings, compatibility, performance, known-issues, faq, recommended, changelog, languages, permissions, support, credits. Add or change one in `page.json`:

```json
"headings": {"rings": {"en": "THE TWO RINGS", "ru": "ДВА КОЛЬЦА", "icon": "loot"}}
```

## Look

`theme` picks the colours: `void` (ember), `frost`, `verdant`, `gold`, `crimson` or `steel`. Change any part of one:

```json
"theme": {"base": "steel", "accent": "#d65cff", "glyph": "book"}
```

`glyph` is the mod's own mark in the banner and at the end: any icon name from `ICON` in `engine/art.js`, or `{"path": "..."}`, the outline of an SVG drawn between
-30 and 30. `hero.picture` puts a screenshot behind the banner; `hero.icon` changes only the banner's mark.

## Pictures and videos

- Name a screenshot by its file in `pictures`: `"main": {"file": "main.jpg", "caption": {"en": "What it shows"}}`.
- Screenshots: PNG, JPG or WebP, 1920 wide or more. Pairs are cut to 16:9 and side pictures to a square, from the middle.
- Pictures in a pair open nothing by default. To make them open the full screenshot, also upload it to the gallery, titled `original-` and its name in `page.json`
  (`original-before`). Wide pictures use such an original too.
- A video's `youtube` can be a link or an id, and its `picture` a screenshot from the video.

## Why it works this way

- **Host the graphics on Nexus.** The site also shows pictures from Imgur or GitHub, but Vortex replaces them with a placeholder.
- **In Vortex, players become plain links.** Video cards stay pictures, so prefer them for the video that matters.
- Graphics are transparent and twice the size of the text column (960), so they stay sharp and suit both the site and Vortex.
- One set of headings can serve several mods with the same theme: copy its lines from one `links.txt` to another.
- The preview copies measured sizes and colours of the site, but only the real page shows exactly what Nexus does with line breaks.

`python test_build.py` runs the kit's tests.
