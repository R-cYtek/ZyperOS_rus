# Your first app

Build a small C app on your computer. Try it on three screen shapes. The last step is optional and needs a handheld that can start your own apps.

## 1. Install the tools

Use Git, a C compiler, make, pkg-config, SDL2, SDL2_ttf and Python 3. The desktop tutorial needs no handheld compiler.

```sh title="Terminal, on a Mac"
xcode-select --install
brew install pkg-config sdl2 sdl2_ttf
```

```sh title="Terminal, on Debian or Ubuntu"
sudo apt install git build-essential pkg-config libsdl2-dev libsdl2-ttf-dev python3
```

## 2. Get the SDK

This tutorial uses the SDK from [ZyperOS 1.1.3-rc.2](https://github.com/tarikbc/ZyperOS/releases/tag/v1.1.3-rc.2). It reports API level 1. The planned API level 2 is separate.

Start in a folder where you can create two new folders, `ZyperOS` and `lantern-run`.

```sh title="Terminal"
git clone --branch v1.1.3-rc.2 --depth 1 --filter=blob:none --sparse https://github.com/tarikbc/ZyperOS
cd ZyperOS
git sparse-checkout set sdk tools src design/fonts design/systems/system-icons
export PATH="$PWD/sdk/bin:$PATH"
cd ..
zyper version
```

```out
zyper 0.1.0, API level 1, the SDK at /home/you/ZyperOS/sdk
```

> The `export` line lasts until you close the terminal. Put it in your shell's start file to keep it.

## 3. Make an app and run it

```sh title="Terminal"
zyper new "Lantern Run"
cd lantern-run
zyper run
```

```out
made lantern-run: Lantern Run (lantern-run)
run it: zyper run lantern-run
```

A window opens with a square in it. Your keyboard is the handheld's buttons.

| Keys | Buttons |
|---|---|
| The arrow keys | The d-pad |
| <kbd>X</kbd> and <kbd>Z</kbd> | **A** and **B** |
| <kbd>S</kbd> and <kbd>A</kbd> | **X** and **Y** |
| <kbd>Q</kbd> <kbd>W</kbd> <kbd>E</kbd> <kbd>R</kbd> | **L1** **R1** **L2** **R2** |
| <kbd>Return</kbd> | **START** |
| <kbd>Backspace</kbd> or the right <kbd>Shift</kbd> | **SELECT** |

**L3** and **R3** have no key.

Move the square with the arrow keys. Close the window. Run `zyper run` again: the square is where you left it.

![The new app in its window: a light square on a dark ground](shots/first-app-new.png "The app that `zyper new` makes, on a 640 x 480 screen.")

## 4. Read what you have

Open `main.c`. It is about 120 lines, and this loop is all of the app:

```c title="main.c"
while (running) {
	while (zy_poll(app, &ev)) {
		switch (ev.type) {
		case ZY_EV_PAUSE:
			save(app, x, y);
			break;
		case ZY_EV_QUIT:
			save(app, x, y);
			running = false;
			break;
		default:
			break;
		}
	}
	if (zy_button(app, ZY_LEFT)) x -= SPEED;
	if (zy_button(app, ZY_RIGHT)) x += SPEED;
	if (zy_button(app, ZY_UP)) y -= SPEED;
	if (zy_button(app, ZY_DOWN)) y += SPEED;
	keep_in(&x, &y);
	draw(app, x, y);
	zy_present(app);
}
```

Every app has this shape:

- **It reads what happened.** `zy_poll` gives one event at a time until there is none.
- **It saves when the system says so.** `ZY_EV_PAUSE` comes when the player opens the menu over your app. `ZY_EV_QUIT` comes when the app must leave. The square came back in step 3 because of these two lines.
- **It draws and shows one frame.** `zy_present` waits for the screen, so the loop runs once for each frame.

## 5. Make it look like ZyperOS

The new app draws with colors of its own. Now you use the player's theme, the system's typeface and the system's key legend. In `main.c`, replace the whole `draw` function with this one:

<!-- wide -->

```c title="main.c"
static void draw(zy_app *app, int x, int y)
{
	SDL_Renderer *ren = zy_renderer(app);
	const zy_theme *theme = zy_theme_of(app);
	const zy_hint hints[] = { { ZY_GLYPH_DPAD, "Walk" }, { ZY_A, "Light" } };
	const bool lit = zy_button(app, ZY_A);

	/* The player's own theme: its ground, and its accent while A is held */
	SDL_SetRenderDrawColor(ren, theme->ground.r, theme->ground.g, theme->ground.b, 255);
	SDL_RenderClear(ren);
	zy_fill_round(app, x, y, SIDE, SIDE, 16, lit ? theme->accent : theme->raised);
	zy_text(app, ZY_TEXT_TITLE, scr->safe, scr->safe, theme->text, "Lantern Run");
	zy_legend(app, hints, 2);
}
```

The old `draw` was the only code that called the small `px` function near the top of the file. Delete `px` too, or the compiler warns that nothing uses it.

Then give **A** the system's sound. Add one case to the `switch` in the loop:

```c title="main.c"
case ZY_EV_DOWN:
	if (ev.button == ZY_A) zy_sound(app, ZY_SOUND_ACCEPT);
	break;
```

Run it again with `zyper run`. Hold <kbd>X</kbd>, which is **A**.

![The app with the title Lantern Run, a lime square, and a legend at the foot that says Walk and Light](shots/first-app-look.png "The same app after step 5. The legend shows each button as this handheld prints it.")

You wrote no color, no font size and no button picture. The theme gave the colors. `ZY_TEXT_TITLE` is the size the system writes a title in. `zy_legend` drew the d-pad and **A** as the handheld prints them.

> A computer has no system sounds, so `zy_sound` is silent in the window. You hear it on a handheld.

## 6. See it on other screens

Handhelds differ. Some screens are 4:3, some are 16:9, and one is square. An app never asks which handheld it runs on. It lays out in units, and a screen is 768 units high on every handheld.

<!-- wide -->

```sh title="Terminal"
zyper run --as smartpro      # a 16:9 screen of 1280 x 720
zyper run --as r36splus      # a square screen of 720 x 720
ZY_THEME=dark zyper run      # the player's dark theme
```

![The app in the dark theme on a 4:3 screen](shots/first-app-dark.png "4:3, in the dark theme.")

![The app on a wide 16:9 screen](shots/first-app-wide.png "16:9, with `--as smartpro`.")

![The app on a square screen](shots/first-app-square.png "Square, with `--as r36splus`.")

The title, the square and the legend are right on all three, and you changed nothing. `zyper run --as nothing` lists every handheld that `zyper` knows.

## 7. Check it

Run `zyper check` to check your source files. You can complete this step while outside submissions remain closed.

```sh title="Terminal"
zyper check
```

```out
zyper.manifest: OK (lantern-run, build 1)
warning: zyper.manifest: by is still "Your Name"
warning: zyper.manifest: source is still the template's address
icon.png: OK (256 x 256, a 16 grid at 16 pixels a cell, 4 colors)
warning: shots: none yet: the store shows one to five pictures of the app, shots/1.png to 5.png
warning: LICENSE: it still says YEAR YOUR NAME
license: OK (MIT)
paths: OK (no source file names a folder of the system's)
size: OK (2211 bytes before they are packed)
programs: not built for the handhelds yet (zyper build --device)
lantern-run passes, with 4 to see to before the catalog (zyper check --strict refuses them)
```

The four warnings cover your name, source address, pictures and license. [What the catalog checks](rules.md) explains each rule.

## 8. Put it on your handheld

You can finish the tutorial on your computer. For this optional step, use a USB data cable and a handheld image that permits your pack.

Check [which images can start your app](what-an-app-is.md#an-app-never-asks-which-handheld-it-is-on) first. A successful copy does not guarantee that an app will start.

The handheld build needs an aarch64 Linux compiler with the target libraries. The pack needs `mksquashfs` from squashfs-tools 4.4 or later.

1. Follow [the compiler instructions](handheld.md#the-compiler-one-time) for your computer.
2. On the handheld, open **MENU > About > About ZyperOS**. On its first page, hold **L2** and **R2** together for five seconds. Developer Mode is now on.
3. On the R36S and the handhelds of its family, also turn on **SSH over USB** on Developer Mode's page. It is off as it ships.
4. Plug the handheld into your computer. Then, in the app's folder:

```sh title="Terminal"
zyper push
```

`zyper push` builds the app and copies `lantern-run-1.zyper` over the cable.

Open **Apps** on the handheld. Start **Lantern Run**. Press **A** to light the lantern.

[On a handheld](handheld.md) has every step of this, and what to do when it does not work.

## 9. Where to go next

Your app runs, reads the buttons, saves, and looks like ZyperOS. These pages come next:

- [The buttons rule](buttons.md): A, B and X on every screen, and the Details menu.
- [Saves and folders](saves.md): where an app writes, and when to save.
- [On a handheld](handheld.md): Developer Mode, your key, and what `zyper push` does.
- [A script for the buttons](script.md): drive your app from a file, and take its pictures for the store.
- [The pack and the manifest](pack.md): what is in a `.zyper` file, and every key of `zyper.manifest`.
- [What the catalog checks](rules.md): each rule, before you send the app.
- [The commands](commands.md): `zyper new`, `build`, `run`, `check`, `pack` and `push`, each whole.

The [five examples](examples.md) cover buttons, lists, saves, networking and video.
