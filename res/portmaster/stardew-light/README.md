# The light patch for Stardew Valley

`StardewLight.dll` is a patch for Stardew Valley's port, loaded by the port's
own MonoGame. It draws the game's light and the rain's tints in one step with
the way to the panel, in place of one layer each over a world of 1366 x 1025.
What it does and why is at the top of `StardewLight.cs`.

Measured on an R36S on 1 January 2027, in play, in one start of the game, each
place four times for 6 seconds: with it, without, without, with. The means of
the two and two:

| | Frames a second | GPU, ms a frame |
|---|---|---|
| The town in the rain | 30.7 to 37.0 | 24.4 to 15.4 |
| The town by day | no light to draw | 11.2 both ways |
| The farm by day | no light to draw | 12.4 both ways |

The picture is the same but for rounding. Six moments were drawn both ways: a
house, the town in the rain, a menu over it, the farm in the rain, a mine and the
farm at 22:00. In the world no point differs by more than 1 of 255. Up to 146 of
the panel's 307,200 do in the game's bar and its quest mark, whose small
animations go on between two pictures, as many as with the game's own way twice.

## Where it is used

`stardewvalley.txt` names it to the port, where the port draws with the GPU
driver's own OpenGL (`libgl_ZyperOS.txt`). Then the file decides:

- the game is Stardew Valley 1.6.15.24356, and the MonoGame is the port's. Both
  are known by the id their compiler gave them;
- the game has no mods: no SMAPI, and no other patch on the methods it follows;
- the GPU is a Mali-G31 and the panel 640 x 480;
- a small picture comes out the same both ways, drawn once before the first use.

In every other case the game draws as it did, and the port's `log.txt` says why
in a line with "ZyperOS, the light". After an error it is off until the game
ends. A start that ended within 120 frames of the first use of one of its programs
leaves `stardew-light` in the handheld's own data folder: the next start goes
without, and the one after it tries once more. After a second time ten starts go
without before the next try.

It changes no file of the game or the port, and it never opens the saves.

To take in a new version of the game or the port: play it both ways, then put
its id in `StardewLight.cs` and build.

## The file

Built by hand, as the image build has no C# compiler: `build.sh`, with the
compiler of Mono 6.12.0.122, the runtime PortMaster gives the port. It reads
two libraries of the port for their names only, and nothing of them goes into
the file. The licence is MIT. The file has the SHA-256 of its source in it, and
`StardewLight.sums` has the sums of both: `make check-pmlibgl` fails when one of
them changed without the other.
