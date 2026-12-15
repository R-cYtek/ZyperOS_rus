#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The PSP core offers a framebuffer copy only with a copy-image extension
whose own call it loads. mk/build-ppsspp.sh runs this in its build, after
cmake, on the patched tree:

    python3 mk/ppsspp-copy-check.py BUILD_DIR

GLQueueRunner::PerformCopy copies through one pointer, glCopyImageSubDataOES.
Which extensions offer the copy is caps_.framebufferCopySupported in
Common/GPU/OpenGL/thin3d_gl.cpp; which names fill the pointer are the lookups
in gl3stub.c and GLFeatures.cpp. Each extension gives its call its own name
(GL_OES_copy_image glCopyImageSubDataOES, GL_EXT_copy_image
glCopyImageSubDataEXT, GL_NV_copy_image glCopyImageSubDataNV,
GL_ARB_copy_image glCopyImageSubData), and a driver answers the names of the
extensions it has: the PowerVR GE8300's, on the TrimUI Brick and Smart Pro,
has GL_EXT_copy_image alone. PPSSPP v1.20.4 offered the copy with any of the
four, and outside Android loads the OES name alone, so on those handhelds the
first framebuffer copy called address 0 (on 1.1.1, God of War: Chains of
Olympus and Final Fantasy Tactics: The War of the Lions).

Both sides are read as this build compiles them: each file through its own
command in BUILD_DIR/compile_commands.json, with -E, so only the code this
build's #if lines keep is seen (CheckGLExtensions() points the pointer at
the EXT and NV names on Android alone).
"""
import json
import re
import shlex
import subprocess
import sys
from pathlib import Path

CALL = {
    'OES_copy_image': 'glCopyImageSubDataOES',
    'EXT_copy_image': 'glCopyImageSubDataEXT',
    'NV_copy_image': 'glCopyImageSubDataNV',
    'ARB_copy_image': 'glCopyImageSubData',
}
FILES = ('Common/GPU/OpenGL/thin3d_gl.cpp', 'Common/GPU/OpenGL/gl3stub.c',
         'Common/GPU/OpenGL/GLFeatures.cpp')


def preprocessed(build, commands, name):
    """The file as its compile command sees it, after the preprocessor"""
    entry = next((e for e in commands if e['file'].endswith('/' + name)), None)
    if entry is None:
        sys.exit(f'FAIL {name} is not in {build}/compile_commands.json')
    args = entry.get('arguments') or shlex.split(entry['command'])
    out, i = [], 0
    while i < len(args):
        if args[i] == '-o':
            i += 2
            continue
        if args[i] != '-c':
            out.append(args[i])
        i += 1
    run = subprocess.run(out + ['-E'], cwd=entry['directory'], capture_output=True, text=True)
    if run.returncode != 0:
        sys.exit(f'FAIL {name}: the preprocessor failed\n{run.stderr[-2000:]}')
    return run.stdout


def main():
    if len(sys.argv) != 2:
        sys.exit('usage: ppsspp-copy-check.py BUILD_DIR')
    build = Path(sys.argv[1])
    commands = json.loads((build / 'compile_commands.json').read_text())
    text = {f: preprocessed(build, commands, f) for f in FILES}

    offered = set()
    sets = re.findall(r'caps_\.framebufferCopySupported\s*=([^;]*);', text[FILES[0]])
    if not sets:
        sys.exit('FAIL thin3d_gl.cpp sets no caps_.framebufferCopySupported: this check reads nothing')
    for expr in sets:
        offered |= set(re.findall(r'gl_extensions\.(\w+_copy_image)\b', expr))
    unknown = offered - CALL.keys()
    if unknown:
        sys.exit(f'FAIL the copy is offered with {", ".join(sorted(unknown))}, whose call this check does not know')

    loaded = set()
    for f in FILES[1:]:
        loaded |= set(re.findall(r'\bglCopyImageSubDataOES\s*=[^;]*?"(gl\w+)"', text[f]))
    if not loaded:
        sys.exit('FAIL nothing loads glCopyImageSubDataOES in gl3stub.c or GLFeatures.cpp: '
                 'this check reads nothing')

    fails = [f'{ext} offers the framebuffer copy, but {CALL[ext]} is never loaded '
             f'(glCopyImageSubDataOES comes from {", ".join(sorted(loaded))} alone), '
             f'so a driver with {ext} only calls address 0'
             for ext in sorted(offered) if CALL[ext] not in loaded]
    for f in fails:
        print('FAIL', f)
    if fails:
        sys.exit(1)
    print(f'ok   the framebuffer copy is offered with {", ".join(sorted(offered)) or "nothing"}, '
          f'and glCopyImageSubDataOES is loaded as {", ".join(sorted(loaded))}')


main()
