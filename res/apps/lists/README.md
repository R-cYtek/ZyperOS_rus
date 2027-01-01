# The store's list, as an image brings it

`apps-<level>.txt` here is a list the catalog published, byte for byte with
its `sign` line. plastron puts it in the image of each device with the store,
at `/usr/share/zyperos/catalog/` (store/store.h, `STORE_IMAGE_LISTS`).

A system with a new API level finds no list of that level on the card. Until
it has been on a network once, it would know no stop. The image's list is
for that time: what may start, and what the store says of each app. Get Apps
shows what can be installed after the first refresh, as before. The card's
own list holds as soon as it is as new, and both are checked against the keys
in the image at each read.

- Take the file from the catalog's latest release, after the level's first
  publish and before the images are built:
  `https://github.com/tarikbc/ZyperOS-Apps/releases/latest/download/apps-<level>.txt`.
- Never write or change one by hand, and never give a list of another level
  this level's name: `make check-zystore` refuses both.
- With a list here, there must be one for this system's level (`ZY_API`). When
  the level goes up, take the older file away until the new level's list is
  published.
- With no file here an image brings no list, and works as before.
