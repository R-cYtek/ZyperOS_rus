# The buttons rule

A player learns each button one time, on ZyperOS's own screens, and it does the same thing in every app. This page says what each button must do in your app, which buttons are never yours, and how you show a button on the screen.

## The rule

| Button | In every app |
|---|---|
| **A** | Does the thing under the cursor. |
| **B** | Goes back. |
| **X** | Opens Details: a short menu for the item under the cursor. |
| **MENU** | The system's. It opens the menu over your app. |
| **SELECT** | The system's, by this rule. Its press does come to your app, as `ZY_SELECT`, and an app gives it no job. |

No app gives **A**, **B** or **X** another job. A game, whose buttons are its play, keeps the rule in its menus.

## Delete and Favorite are rows of Details

What takes something away or marks it is never a button of its own. It is a row of the Details menu, which **X** opens. `zy_details` draws that menu as the system draws it, and says Favorite and Delete in the player's language.

The word beside **X** in your legend is the system's own word, in the player's language. Take it from `zy_details_word` and do not write it yourself.

The menu takes six rows of the app's own at the most, each with a value at its end where it has one, and one note under the rows. `zy_details` returns the row that the player took, or what else happened: closed, Favorite, Delete.

- **Delete has deleted nothing.** Ask with `zy_ask`, then delete.
- **Draw the frame, then call `zy_details`** in the place of that frame's `zy_present`.
- **Name X in the legend only where Details has a row.**
- **`ZY_DETAILS_CUT`** is what it returns where it cannot show the menu: more than six rows, a row with no words, a note too long for the panel.

## Buttons that never reach an app

**MENU**, the volume keys, the brightness keys and **POWER** are the system's. The library gives your app none of their presses, and an app can press, grab or change none of them, so it cannot break them.

When the player presses **MENU** over your app, the system sends `ZY_EV_PAUSE`, stops the app, and shows its own menu with Continue and Quit. Save at `ZY_EV_PAUSE`: [Saves and folders](saves.md) says how.

The system tells the app before it stops it. `ZY_EV_PAUSE` comes when **MENU** opens the menu over the app and when the handheld is locked: save then, because about 100 ms later the app does not run until `ZY_EV_RESUME`.

On the system's keyboard (`zy_type`), SELECT leaves with nothing taken, and so does **B** on an empty field.

## Read a button by what it is

An app never reads a key code. It asks for a button by its name, and the library knows what each handheld sends.

```c title="main.c"
while (zy_poll(app, &ev)) {
	if (ev.type == ZY_EV_DOWN && ev.button == ZY_A) open_item(cursor);
	if (ev.type == ZY_EV_DOWN && ev.button == ZY_B) go_back();
}
if (zy_button(app, ZY_RIGHT)) x += SPEED;
```

`zy_poll` gives each press one time, in order. `zy_button` says whether a button is down now. Use the first for a choice and the second for movement.

## Not every handheld has every button

Some handhelds have no sticks, and some have no **L3** and **R3**. Ask before you need one, and give the player another way.

```c title="main.c"
if (zy_has(app, ZY_HAS_RSTICK)) aim_with_the_stick();
else aim_with_the_dpad();
```

An app that cannot work without a part says so in its manifest, with a `needs` line. The store then hides it on a handheld that lacks the part.

An app that cannot work without a stick says `needs stick` in its manifest, and the store hides it on a handheld with none. `stick` is a stick of either side. The other word there is, `video`, is in [Video](video.md).

## Show a button as the handheld prints it

The same button can have another mark on another handheld. Never write a button's name in a text of your own. Draw it.

- `zy_legend` draws the row at the foot of a screen: each button's picture and one word.
- `zy_glyph` draws one button, for a screen that teaches it.
- `zy_button_label` gives the printed word, for a sentence such as "Press START".

## Tell the system what your buttons do

The system's menu over your app has a page, All Controls. Its rows are the `control` lines of your manifest.

```keys title="zyper.manifest"
control a Jump
control dpad Walk
```

A button has one line, and its words are 24 characters at the most. [The pack and the manifest](pack.md) has every button's name for these lines.
