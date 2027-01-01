# ZyperOS developer docs

## Build for ZyperOS

<!-- if apps -->
Build an app on your computer, change ZyperOS or add a handheld. Start with a small app and try it on three screen shapes.
<!-- else
Change the system itself, bring ZyperOS to a new handheld, or find out how it works. Each page here answers one question, and a check holds every file, every command and every link that a page names.
-->
<!-- end -->

<!-- if apps -->
- [Make your first app](../sdk/docs/start.md)
<!-- else
- [Run it on your computer](contributing/start-here.md)
-->
<!-- end -->
- [See how it works](system/start.md)

On a Mac or Linux. You need no handheld.

## What do you want to do?

Each path starts at a page that needs nothing before it.

<!-- if apps -->
- [Make an app or a game](../sdk/docs/start.md)

  Use the C SDK to draw a screen, read the buttons and save your progress.

  Starts with *Your first app*
<!-- end -->

- [Change ZyperOS](contributing/start-here.md)

  Run the launcher in a window on your computer, change something, pick an item on the Board, and open a pull request.

  Starts with *Start here*

- [Bring ZyperOS to a new handheld](porting/before-you-start.md)

  From the name of its chip to a release with your handheld in it: what to collect, the order of the work, and what proves each step.

  Starts with *Before you start*

<!-- if apps -->
<!-- else
- **Make an app or a game**

  Write it with the app SDK, try it on your computer as each handheld, and send it to the store.

  Opens with *ZyperOS 1.1.3*
-->
<!-- end -->

- [Report a problem or test a build](https://zyperos.com/board)

  Post what broke, with your handheld and your version. A test build has its tests there too.

  Starts with *The ZyperOS Board*

## Look something up

<!-- if apps -->
- [The app SDK](../sdk/include/zyper/zyper.h)

  Find functions, types and examples from `zyper.h`.

  *Made from the header*

- [The zyper command](../sdk/docs/commands.md)

  new, build, run, check, pack and push, each whole.

  *The SDK's own file*
<!-- end -->

- [The parts](system/parts.md)

  What runs on the handheld, and what each folder of the repository is.

  *How ZyperOS works*

- [From power-on to the home](system/start.md)

  Each stage of a start, and what it reads.

  *How ZyperOS works*

- [Words we use](system/words.md)

  Diatom, plastron, a slot, a shelf: what each name means here.

  *How ZyperOS works*

- [Find something to do](contributing/find-work.md)

  How the Board works for a developer, from an item to a release.

  *Contribute*

- [Where to ask](contributing/ask.md)

  The Discord's channels for development, and what to put in a question.

  *Contribute*

- [Test a build](contributing/test-a-build.md)

  Get a test build, answer its tests from your handheld, and send your report.

  *Contribute*

- [Translate ZyperOS](contributing/translate.md)

  Fix a translation, add a string, and see your words on a screen.

  *Contribute*

- [The checks](reference/checks.md)

  What each check holds, and which files it reads.

  *Made from the checks' own files*

- [Contributing to ZyperOS](../CONTRIBUTING.md)

  What a pull request needs, and the rule of the root cause.

  *The repository's own file*

## How these docs are made

### Beside the code

Each page is a text file in the ZyperOS repository. A change to the code and the change to its page are one pull request. Every page has a link to its file.

### Held by a check

A page that names a file, a command or another page which does not exist fails `make check-docs`. So does a reference table that is behind the code.

### For people and for programs

Every page is also plain text, at the same address with `.md` at its end.
