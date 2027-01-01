# Asset pipeline

Use one stable ID for each asset. Edit one source. Generate the formats that each product needs before you package it.

## From source to product

1. Find the asset in **Assets & sprites**. Copy its ID.
2. Open the source from its record. Change the drawing, palette, geometry, or timeline there.
3. Generate the outputs for the products that use the asset.
4. Check the dimensions, transparent edges, colors, and animation timing. Compare Light and Dark.
5. Package only the files that the product uses.

A **source** contains the editable design. A **variant** is a file that a program generates for a specific use. Never correct a drawing in a generated file. The next build will replace it.

## Which format to use

| Source | What to edit | What to ship |
|---|---|---|
| Line icons and lettering | SVG paths or the original stroke definitions | SVG for a browser. Use masks or native drawing commands for the launcher. |
| Pixel art | The cell grid, palette, outline rules, and anchor points | Use whole-cell SVG or a lossless bitmap. Use C tables for native drawing. |
| Sprite animation | Poses, layer positions, frame order, and durations | Use the frame data and a packed sprite sheet. Keep the timing with the sheet. |
| Programmed motion | Drawing functions, geometry, and timing | Run the renderer when motion depends on position or input. A poster shows only one moment. |
| Photographs and screenshots | The original photo or a fresh screen capture | Use WebP for web previews. Keep a lossless capture for visual tests. |
| Handhelds | The 3D model and the native drawing specifications | Use GLB for rotation, the drawing code for control hints, and a static image as a fallback. |
| Fonts and sounds | The original font or sound definition | Select the necessary font cut or sound file. Include its license. |

SVG preserves curves when the source contains curves. A pixel SVG describes each region of equal color with a path. The square cells stay square when you enlarge it. The SVG does not add detail to the original grid.

WebP is a delivery format. Use lossless WebP for artwork with sharp edges if the client supports it. Compare file size, decode time, and memory on the target before you select a format.

## Example with the microSD card

The ID is `media/microsd`. The source is `design/library/sources/media/microsd.json`. It contains 18 columns, 22 rows, and a palette. Each character selects one color. A dot leaves a cell empty.

The site icon generator reads this source. The installer uses the same cells for the file list, guide, and card scenes. Zyper carries a smaller version. The generator samples specific cells to keep the contacts, notch, rim, and circuit visible.

The library provides the grid as JSON, an SVG, a native-size PNG, and a lossless WebP. These are outputs of the same design. The launcher's existing Quick Settings drawing uses its own palette in `design/pixel/color/sd.txt`.

Change the grid in the JSON source. Run `make installer-zyper` to rebuild the poses.
Run `python3 installer/tools/pixel-icons.py` for the file list.
Run `python3 design/tools/site-pixel-icons.py` for the site.
Run `make check-installer-zyper` and `python3 installer/tools/pixel-icons.py --check`.
The library build compares both icon outputs with the source cells.

## Request a file by ID

Run `make check-design-review` from the repository root. The local build writes `library/manifest.json` beside the design page. Each ID has a folder with `asset.json` and the available files. All file paths in the manifest start at the library root.

```python
from design.library import AssetLibrary

library = AssetLibrary("build-native/design-review/docs/system/design/library")
card = library.file("media/microsd", "svg")
```

Any build tool that reads JSON can request the same variant. A web build can select the path before it copies its assets.

```js
const card = manifest.assets["media/microsd"];
const file = card.files.webp;
```

The build tool must report a missing ID or required format. Do not guess a filename or substitute an unrelated image.

## Read a record

| Field | Meaning |
|---|---|
| `id` | A stable key. Keep this key when you change the display name. |
| `name` and `group` | Labels for browsing. |
| `kind` | The type of artwork or resource. |
| `source` | The repository path to the source or the existing upstream file. |
| `width` and `height` | The dimensions of the reference image. A resource without image dimensions uses `null`. |
| `files` | The available variants and their paths. |
| `programs` | Animation keys that use this artwork, where the renderer identifies them. |
| `timeline` | For a system sheet, the column count, tile order, and duration of each frame in milliseconds. |

## Adding an asset

Choose a unique ID that describes the asset. Keep the ID independent of theme, file extension, and display language when these are variants of one drawing. Add its source and generation rule. Register its formats in `design/library/export.py`. Add a test for the feature that must survive export.

For a pixel drawing, compare the original and exported cells at 1×. For an animation, check the first frame, the last frame, and the transition between them. For a control, test the focus state and both themes.

## What stays in the original format

The **No SVG** filter in **Assets & sprites** shows the unconverted images.
These include handheld renders, music screens, album artwork, video stills, posters,
Home screenshots, and the original photo. Large composite pictures also keep their original format.

The SVG for a system animation is its still frame. Use the atlas and timeline for playback.
A procedural animation still needs its renderer. The transparent parts let you reuse a prop without the sample controls.

## Current coverage

The catalog gives the design reference and new clients a common lookup. Existing products still use their own build steps and runtime paths. Migrate each consumer when its build can reproduce the existing output. Keep the handheld independent of Node, Python, and the documentation viewer.
