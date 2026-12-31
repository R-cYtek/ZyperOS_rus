# Prepare for the store

The [public catalog](https://github.com/tarikbc/ZyperOS-Apps) builds each app of the store from its source. Its README says when it takes apps from other makers. You can prepare your app at any time.

## Before you send it

1. Test all three screen shapes with [the desktop runner](test.md).
2. Test your app on a [compatible handheld](handheld.md).
3. Enter your name in `LICENSE` and the manifest's `by` field.
4. Enter your repository address in `source`.
5. Add one to five pictures in `shots/`. [The pictures](rules.md#the-pictures) shows how to take them.
6. Run `zyper check --strict` from the app folder.
7. Correct each warning before submission.
8. Publish the source, then push a tag for the version. The last command below prints the commit for your entry.

```sh title="Terminal"
git tag v1.0.0
git push origin HEAD v1.0.0
git rev-parse "v1.0.0^{commit}"
```

Use the account that owns the source repository when possible. A different sender needs an ownership review.

## What your repository must have

| | |
|---|---|
| An open license | Its SPDX name in the manifest, its text in `LICENSE`. |
| A tag for the version | The catalog builds the commit that the tag points at. |
| Everything the build needs | The build has no network: no download in a build step, and no submodule. A file too large for a repository, such as a typeface, can come from its own project's release, once the catalog's list names it: the catalog's CONTRIBUTING has how. |
| Nothing of your computer | The same commit must make the same pack two times. A date, a random number or a path of your computer in the program makes two packs, and is refused. |

- **No `build` folder.** That folder is `zyper`'s own to make, and the catalog leaves out one that comes with a source.
- **Pictures at 640 x 480 or 1024 x 768**, one to five, taken from the app itself.

## The pull request

Use one pull request for one app in `ZyperOS-Apps`. Add only `apps/<id>/app.txt` for a new app. The example shows the file format.

```keys title="apps/lantern-run/app.txt"
id        lantern-run
source    https://git.example.org/ana/lantern-run
tag       v1.0.0
commit    3f1c9e0d2b7a4c58e6f1a9d0b2c3e4f5a6b7c8d9
subdir    .
tested    r36s
```

| Line | What you write |
|---|---|
| `id` | The id in your `zyper.manifest`. It is also the folder's name. |
| `source` | Your repository: an `https://` address that anyone can clone, the same as in your manifest. |
| `tag` | The version's tag. |
| `commit` | The commit that the tag points at, its full hash. |
| `subdir` | The folder of the repository that has `zyper.manifest`. `.` for its top. |
| `tested` | The handhelds you ran it on, by [their ids](handhelds.md), with a space between them. Name at least one. |

The name, the version, the build number, the license and what the app asks for are read from your manifest at that commit. You do not write them again.

List only the handhelds you tested. Explain why the app needs each permission. Complete the catalog's pull request form.

## How review works

1. A maintainer starts the checks of your pull request. The catalog then builds your source commit twice without network access and compares the two packs.
2. The catalog posts a report on the pull request. [What the catalog checks](rules.md) describes the checks.
3. If a check fails, correct the source in your repository. Update the tag and commit in the same pull request.
4. After the checks pass, the [ZyperOS Board](https://zyperos.com/board) shows the app, its source and its permissions.
5. The store owner must approve every new app and every update. A clear report gives no automatic approval.
6. The Board checks the exact commit and report again before the merge. A changed commit requires a new decision.
7. After the merge, the catalog builds and signs the release, and the store lists the app. [Some images](what-an-app-is.md#an-app-never-asks-which-handheld-it-is-on) do not start it yet.

## A new version

Increase `build` in your manifest. Create a tag for the new version. Change `tag` and `commit` in your existing `app.txt` in a new pull request.

The handheld compares build numbers. An update that needs more permissions asks the player first. The player can keep the old version.

## Take an app out

You can close your pull request before a merge. After publication, you can request removal on the Board or submit a pull request that deletes the entry. The store will stop offering the app. Installed copies can still run.

A maintainer can also stop a build. When a handheld reads the new list, it blocks that build and every older build.

An open report, hold or refusal stays with the app until a maintainer resolves it.
