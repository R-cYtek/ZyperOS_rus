CHECKS += check-devicegen
#@ handhelds
#| `config/device/<id>.mk` and `<id>.system`, which the cross build, the payload and plastron read,
#| are what each device's `src/device/<id>_build.c` says (`make device-files` writes them); and
#| `config/handhelds`, the one list of the handhelds in the tree, agrees with every other: each id
#| has its profile, build, card folder and `config/device` files, no other file is a handheld's,
#| `config/devices` names none it lacks, and `src/device/handhelds.h` is what it says
#| (`tools/handhelds.py check`)
