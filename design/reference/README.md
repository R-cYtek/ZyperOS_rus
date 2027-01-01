# Design system reference

Run `make design-review` from the repository root.
Open `build-native/design-review/docs/system/design/index.html` in a browser.
The preview needs no web server.
Use Chrome or Safari with JavaScript and WebAssembly.

Use the same tools as `make native`, plus Python 3.12 or later, Pillow with WebP,
Emscripten, Node 20 or later, and Playwright with Chrome or Chromium.
The browser runs without a window. It draws the live scene previews and exports
transparent sprites from the drawing functions. Install the local build tools
once if your environment lacks Playwright.

```sh
npm install --prefix build-native/design-tools playwright
build-native/design-tools/node_modules/.bin/playwright install chromium
```

Set `CHROME` to select a Chrome executable. On macOS, the build uses the standard
Chrome location when it exists. Set `NODE_PATH` for a separate Playwright install.

Use `make design-review PYREVIEW=python3.13` to select a Python installation.

## Integration

Run `make check-docs-review` to build the full documentation site.
Open `/docs/system/design/` on the preview server. The docs provide
navigation, search, the language menu, and the theme switch.
See [the documentation guide](../../mk/docsite/README.md) for preview commands.

The offline file keeps its own English navigation. Both editions use the
same section list, components, tokens, and renderer. The launcher draws
the screen examples in each language. Each capture uses a temporary card.

## Components and screens

Use **Components** to try a control. Open its C function name to inspect
the declaration, the relevant design rule, and a screen that uses it.
These examples use HTML, the launcher tokens, and the original artwork.
They do not run the launcher or change a device setting.

Add a row to `components.json` for each new demonstration.
Give it a stable key, a title, a hint, the source module, the C function,
the design section, and the example screen. Add the interaction to
`components.js`. Use `components.css` for the preview. The build checks the
declaration in the C header and resolves the links.

Use **Screens** to compare complete launcher screens in Light and Dark.
Use **Handhelds** to inspect each device. Select **Drawings** to rotate
the tutorial drawing and highlight a control. The drawer uses the same
`td_model` as the tutorial and the Controls tab.

Each model uses its own launcher profile. Select a button glyph to
turn the drawing and highlight the corresponding control. The launcher
renders the glyph from the profile's button table. A handheld without
a MENU key uses its configured shortcut. The default on RX6H is R3.

The local build exports screen captures for every language. Run
`make docs-media` after you change native drawings, captures or media.
The website reads this export and the current Markdown at build time.

## Sources

- `build.py` reads the design rules with the site's Markdown renderer.
  It uses full heading names because some section numbers occur twice.
  The page reads the same `tokens.js` as the launcher examples.
- `screens.py` takes current screenshots from the native launcher in both themes.
  It uses temporary cards with sample games and status values.
- `handhelds.py` builds the model viewer and compiles the launcher drawings.
  The drawing mode uses each model's supported range of angles.
- [The asset pipeline](../library/README.md) defines the common ID, file variants,
  and consumer lookup. The library ZIP includes its manifest and original formats.
- `parts.py` runs the scene and parts exporters. The animation pack includes
  the source index, isolated artwork, SVG variants, and license notices.
- `catalog.py` draws cell art and stroke glyphs. Each entry links to the
  source. Alternate export sizes share one entry. Handheld posters link
  to the source GLB. Large music screens use smaller WebP previews.
- `motion.py` reads the original system atlases and frame times. It builds
  sample loops with the launcher rig and decodes the boot frames. The
  progress examples simulate a copy. Walking speeds are samples.
- `installer.py` packs the installer sprites, reads scene layers, and adapts
  the original drawing code for isolated HTML stages. The sample controls
  supply layout only. The stages have no access to a card or app settings.
  Sunrise ends at the start of the transition into the desktop controls.
- `clock.c` compiles the launcher scene renderer for the browser. The viewer
  chooses a scene and a sample date. The weather examples use the 2026
  calendar. The rare events use a fixed sky flag.
- `player.js` advances visible canvases with one animation clock.
  `reference.js` supplies navigation, search, examples and inspection controls.

Use `make check-design-review` to build the page and verify its source links,
frame tables, asset files and token names. Keep generated files out of Git.
