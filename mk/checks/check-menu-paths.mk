CHECKS += check-menu-paths
#| every `MENU > System > About ZyperOS` that a page of docs/ or sdk/docs/ or a text of res/strings names is in
#| the menu: the tab and the row are read from `src/sys_menu.c`, the names after them from
#| res/strings, so a row that moves takes the texts with it. First it judges eight paths it knows,
#| four of them wrong. `tools/menu-paths-check.py --released` looks at the site, README.md, the
#| Board and the Discord texts as well: they say what the released version has, so that run belongs
#| to a release's day

check-menu-paths:
	@python3 tools/menu-paths-check.py
