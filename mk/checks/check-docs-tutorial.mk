CHECKS += check-docs-tutorial
#| the docs' tutorial "Your first app" (sdk/docs/start.md), run as a reader runs it, in a scratch
#| folder with no window: the page's own code blocks, taken out of the Markdown in their order:
#| `zyper version` and `zyper new` print what the page says; the new app answers a button script,
#| writes its picture and saves when told to leave; the loop the page shows is the template's; the
#| page's `draw` in the template's place, with the `case` for A's sound, builds with no warning; the
#| app runs as each handheld the page names and in the dark theme; `zyper check` prints the page's
#| block line for line. The commands of "On a handheld" for a Mac with Docker run with stand-ins for
#| curl and docker: the tutorial's release, unpacked only with a right checksum, and `zyper build
#| --device` starts that image and volume. All of it on the SDK of the release that the page's clone
#| line names, taken out of that tag with git (the tree's own version with no tag yet: the tree; any
#| other missing tag fails). `make docs-shots`
#| writes the page's pictures from the same run

check-docs-tutorial:
	@python3 tools/docs-tutorial-check.py

# The tutorial's pictures, written again from the app it makes (sdk/docs/shots)
docs-shots:
	@python3 tools/docs-tutorial-check.py --shots sdk/docs/shots
