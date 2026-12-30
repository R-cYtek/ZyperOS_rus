# Packages in plastron's TrimUI Brick image

Made from Buildroot's manifest of a release build by
`scripts/third-party.py`. A release's sources tar carries each one's
license text and source; `THIRD-PARTY.md` says more about the kernel,
the boot loader and the closed parts.

| Package | Version | License | From |
|---|---|---|---|
| 7zip | 26.06 | LGPL-2.1+, BSD-3-Clause (LZFSE, Zstandard), BSD-2-Clause (XXH64) | https://github.com/ip7z/7zip/releases/download/26.06 |
| alsa-lib | 1.2.15.3 | LGPL-2.1+ (library), GPL-2.0+ (aserver) | https://www.alsa-project.org/files/pub/lib |
| alsa-lib (32-bit) | 1.2.15.3 | LGPL-2.1+ (library), GPL-2.0+ (aserver) | https://www.alsa-project.org/files/pub/lib |
| bash | 5.2.37 | GPL-3.0+ | https://ftpmirror.gnu.org/bash |
| bluez-alsa | 4.3.1 | MIT | https://github.com/Arkq/bluez-alsa/archive/v4.3.1 |
| bluez5_utils | 5.79 | GPL-2.0+, LGPL-2.1+ | https://cdn.kernel.org/pub/linux/bluetooth |
| bluez5_utils-headers | 5.79 | GPL-2.0+, LGPL-2.1+ | https://cdn.kernel.org/pub/linux/bluetooth |
| brick-kmods | from its repository | GPL-2.0 (brick-pad, cfg80211, xr829, bluetooth, rfcomm, hci_uart, xradio_bt*), Dual MIT/GPL-2.0 (pvrsrvkm, dc_sunxi) | plastron's build of the Brick's kernel (see THIRD-PARTY.md) |
| brick-rootswitch | from its repository | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| brick-tools | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| busybox | 1.37.0 | GPL-2.0, bzip2-1.0.4 | https://www.busybox.net/downloads |
| bzip2 | 1.0.8 | bzip2 license | https://sourceware.org/pub/bzip2 |
| bzip2 (32-bit) | 1.0.8 | bzip2 license | https://sourceware.org/pub/bzip2 |
| ca-certificates | 20260223 | GPL-2.0+ (script), MPL-2.0 (data) | https://snapshot.debian.org/archive/debian/20260223T202245Z/pool/main/c/ca-certificates |
| cairo | 1.18.4 | LGPL-2.1 or MPL-1.1 (library) | http://cairographics.org/releases |
| dav1d | 1.5.3 | BSD-2-Clause | https://download.videolan.org/pub/videolan/dav1d/1.5.3 |
| dbus | 1.14.10 | AFL-2.1 or GPL-2.0+ (library, tools), GPL-2.0+ (tools) | https://dbus.freedesktop.org/releases/dbus |
| dbus (32-bit) | 1.14.10 | AFL-2.1 or GPL-2.0+ (library, tools), GPL-2.0+ (tools) | https://dbus.freedesktop.org/releases/dbus |
| diatom | from its repository | MPL-2.0 | Diatom, https://github.com/tarikbc/ZyperOS (diatom/) |
| dropbear | 2026.91 | MIT, BSD-2-Clause, Public domain, Unlicense, WTFPL | https://matt.ucc.asn.au/dropbear/releases |
| exfatprogs | 1.2.9 | GPL-2.0+ | https://github.com/exfatprogs/exfatprogs/releases/download/1.2.9 |
| expat | 2.8.1 | MIT | https://github.com/libexpat/libexpat/releases/download/R_2_8_1 |
| expat (32-bit) | 2.8.1 | MIT | https://github.com/libexpat/libexpat/releases/download/R_2_8_1 |
| ffmpeg | 6.1.5 | LGPL-2.1+, libjpeg license | https://ffmpeg.org/releases |
| ffmpeg4-compat | 4.4.9 | LGPL-2.1+, libjpeg license | https://ffmpeg.org/releases |
| flac-compat | 1.3.4 | BSD-3-Clause | https://downloads.xiph.org/releases/flac |
| fluidsynth | 2.4.7 | LGPL-2.1+ | https://github.com/FluidSynth/fluidsynth/archive/v2.4.7 |
| fontconfig | 2.17.1 | fontconfig license | https://gitlab.freedesktop.org/api/v4/projects/890/packages/generic/fontconfig/2.17.1 |
| fontconfig (32-bit) | 2.17.1 | fontconfig license | https://gitlab.freedesktop.org/api/v4/projects/890/packages/generic/fontconfig/2.17.1 |
| freetype | 2.14.3 | FTL or GPL-2.0+ | https://download.savannah.gnu.org/releases/freetype |
| freetype (32-bit) | 2.14.3 | FTL or GPL-2.0+ | https://download.savannah.gnu.org/releases/freetype |
| gauge | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| gcc-final | 15.2.0 | GPL-3.0-with-GCC-exception | https://ftpmirror.gnu.org/gcc/gcc-15.2.0 |
| gcc-final (32-bit) | 15.2.0 | GPL-3.0-with-GCC-exception | https://ftpmirror.gnu.org/gcc/gcc-15.2.0 |
| gl32 | from its repository | GPL-3.0 | ZyperOS, https://github.com/tarikbc/ZyperOS |
| gl32 (32-bit) | from its repository | GPL-3.0 | ZyperOS, https://github.com/tarikbc/ZyperOS |
| glibc | 2.42-67-g4ebd33dd77eabe8d4c45232bed4b42a31d2f9edc | GPL-2.0+ (programs), LGPL-2.1+, BSD-3-Clause, MIT (library) | https://sourceware.org/git/glibc.git |
| glibc (32-bit) | 2.42-67-g4ebd33dd77eabe8d4c45232bed4b42a31d2f9edc | GPL-2.0+ (programs), LGPL-2.1+, BSD-3-Clause, MIT (library) | https://sourceware.org/git/glibc.git |
| gmp | 6.3.0 | LGPL-3.0+ or GPL-2.0+ | https://ftpmirror.gnu.org/gmp |
| grep | 3.12 | GPL-3.0+ | https://ftpmirror.gnu.org/grep |
| harfbuzz | 12.3.2 | MIT, ISC (ucdn library) | https://github.com/harfbuzz/harfbuzz/releases/download/12.3.2 |
| hostapd | 2.11 | BSD-3-Clause | http://w1.fi/releases |
| hwdog | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| icu | 78.2 | ICU License | https://github.com/unicode-org/icu/releases/download/release-78.2 |
| jpeg-turbo | 3.1.2 | IJG (libjpeg), BSD-3-Clause (TurboJPEG), Zlib (SIMD) | https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.1.2 |
| jpeg-turbo (32-bit) | 3.1.2 | IJG (libjpeg), BSD-3-Clause (TurboJPEG), Zlib (SIMD) | https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.1.2 |
| jq | 1.8.1 | MIT (code), ICU (decNumber), CC-BY-3.0 (documentation), BSD-2-Clause (strptime) | https://github.com/jqlang/jq/releases/download/jq-1.8.1 |
| libass | 0.17.4 | ISC | https://github.com/libass/libass/releases/download/0.17.4 |
| libbsd | 0.12.2 | BSD-2-Clause, BSD-3-Clause, BSD-5-Clause, MIT, ISC, Beerware | https://libbsd.freedesktop.org/releases |
| libcap | 2.78 | GPL-2.0 or BSD-3-Clause | https://www.kernel.org/pub/linux/libs/security/linux-privs/libcap2 |
| libcurl | 8.20.0 | curl | https://curl.se/download |
| libcurl (32-bit) | 8.20.0 | curl | https://curl.se/download |
| libdrm | 2.4.131 | MIT | https://dri.freedesktop.org/libdrm |
| libevdev | 1.13.5 | MIT | http://www.freedesktop.org/software/libevdev |
| libevdev (32-bit) | 1.13.5 | MIT | http://www.freedesktop.org/software/libevdev |
| libffi | 3.4.8 | MIT | https://github.com/libffi/libffi/releases/download/v3.4.8 |
| libffi (32-bit) | 3.4.8 | MIT | https://github.com/libffi/libffi/releases/download/v3.4.8 |
| libfribidi | 1.0.16 | LGPL-2.1+ | https://github.com/fribidi/fribidi/releases/download/v1.0.16 |
| libglib2 | 2.86.5 | LGPL-2.1+ | https://download.gnome.org/sources/glib/2.86 |
| libglib2 (32-bit) | 2.86.5 | LGPL-2.1+ | https://download.gnome.org/sources/glib/2.86 |
| libgomp | 15.2.0 | GPL-3.0-with-GCC-exception | https://ftpmirror.gnu.org/gcc/gcc-15.2.0 |
| libimobiledevice | 1.4.0 | LGPL-2.1+ | https://github.com/libimobiledevice/libimobiledevice/releases/download/1.4.0 |
| libimobiledevice-glue | 1.3.2 | LGPL-2.1+ | https://github.com/libimobiledevice/libimobiledevice-glue/releases/download/1.3.2 |
| libmd | 1.1.0 | BSD-2-Clause, BSD-3-Clause, Beerware, ISC, Public Domain | https://archive.hadrons.org/software/libmd |
| libmodplug | d1b97ed0020bc620a059d3675d1854b40bd2608d | Public Domain | https://github.com/Konstanty/libmodplug/archive/d1b97ed0020bc620a059d3675d1854b40bd2608d |
| libmodplug (32-bit) | d1b97ed0020bc620a059d3675d1854b40bd2608d | Public Domain | https://github.com/Konstanty/libmodplug/archive/d1b97ed0020bc620a059d3675d1854b40bd2608d |
| libnet | 1.3 | BSD-2-Clause, BSD-3-Clause | https://github.com/libnet/libnet/releases/download/v1.3 |
| libnl | 3.11.0 | LGPL-2.1+ | https://github.com/thom311/libnl/releases/download/libnl3_11_0 |
| libogg | 1.3.6 | BSD-3-Clause | http://downloads.xiph.org/releases/ogg |
| libogg (32-bit) | 1.3.6 | BSD-3-Clause | http://downloads.xiph.org/releases/ogg |
| libopenssl | 3.6.2 | Apache-2.0 | https://github.com/openssl/openssl/releases/download/openssl-3.6.2 |
| libopenssl (32-bit) | 3.6.2 | Apache-2.0 | https://github.com/openssl/openssl/releases/download/openssl-3.6.2 |
| libplist | 2.7.0 | LGPL-2.1+ | https://github.com/libimobiledevice/libplist/releases/download/2.7.0 |
| libpng | 1.6.58 | Libpng-2.0 | https://downloads.sourceforge.net/project/libpng/libpng16/1.6.58 |
| libpng (32-bit) | 1.6.58 | Libpng-2.0 | https://downloads.sourceforge.net/project/libpng/libpng16/1.6.58 |
| libpthread-stubs | 0.5 | MIT | http://xcb.freedesktop.org/dist |
| libpulse | 17.0 | LGPL-2.1+ | https://freedesktop.org/software/pulseaudio/releases |
| libpulse (32-bit) | 17.0 | LGPL-2.1+ | https://freedesktop.org/software/pulseaudio/releases |
| libsndfile | 1.2.2 | LGPL-2.1+ | https://github.com/libsndfile/libsndfile/releases/download/1.2.2 |
| libsndfile (32-bit) | 1.2.2 | LGPL-2.1+ | https://github.com/libsndfile/libsndfile/releases/download/1.2.2 |
| libtatsu | 1.0.5 | LGPL-2.1+ | https://github.com/libimobiledevice/libtatsu/releases/download/1.0.5 |
| libtheora | 1.2.0 | BSD-3-Clause | http://downloads.xiph.org/releases/theora |
| libtheora (32-bit) | 1.2.0 | BSD-3-Clause | http://downloads.xiph.org/releases/theora |
| libudev-zero | 1.0.5 | ISC | https://github.com/illiliti/libudev-zero/archive/1.0.5 |
| libudev-zero (32-bit) | 1.0.5 | ISC | https://github.com/illiliti/libudev-zero/archive/1.0.5 |
| libusb | 1.0.30 | LGPL-2.1+ | https://github.com/libusb/libusb/releases/download/v1.0.30 |
| libusbmuxd | 2.1.1 | LGPL-2.1+ (library), GPL-2.0+ (tools, not in the image) | https://github.com/libimobiledevice/libusbmuxd/releases/download/2.1.1 |
| libvorbis | 1.3.7 | BSD-3-Clause | https://downloads.xiph.org/releases/vorbis |
| libvorbis (32-bit) | 1.3.7 | BSD-3-Clause | https://downloads.xiph.org/releases/vorbis |
| libxcrypt | 4.5.2 | LGPL-2.1+ | https://github.com/besser82/libxcrypt/releases/download/v4.5.2 |
| libxml2-compat | 2.13.9 | MIT | https://download.gnome.org/sources/libxml2/2.13 |
| libzip | 1.11.4 | BSD-3-Clause | https://libzip.org/download |
| libzip (32-bit) | 1.11.4 | BSD-3-Clause | https://libzip.org/download |
| libzlib | 1.3.2 | Zlib | https://www.zlib.net |
| libzlib (32-bit) | 1.3.2 | Zlib | https://www.zlib.net |
| linux-headers | 4.9.337 | GPL-2.0 | https://cdn.kernel.org/pub/linux/kernel/v4.x |
| linux-headers (32-bit) | 4.9.337 | GPL-2.0 | https://cdn.kernel.org/pub/linux/kernel/v4.x |
| mpg123 | 1.33.4 | LGPL-2.1 | https://downloads.sourceforge.net/project/mpg123/mpg123/1.33.4 |
| mpg123 (32-bit) | 1.33.4 | LGPL-2.1 | https://downloads.sourceforge.net/project/mpg123/mpg123/1.33.4 |
| ncurses | 6.6-20251231 | MIT with advertising clause | https://github.com/ThomasDickey/ncurses-snapshots/archive/v6_6_20251231 |
| openal | 1.24.3 | LGPL-2.0+ | https://github.com/kcat/openal-soft/archive/1.24.3 |
| openal (32-bit) | 1.24.3 | LGPL-2.0+ | https://github.com/kcat/openal-soft/archive/1.24.3 |
| opus | 1.6.1 | BSD-3-Clause | https://downloads.xiph.org/releases/opus |
| opusfile-compat | 0.12 | BSD-3-Clause | https://downloads.xiph.org/releases/opus |
| pcre2 | 10.47 | BSD-3-Clause | https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.47 |
| pcre2 (32-bit) | 10.47 | BSD-3-Clause | https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.47 |
| pixman | 0.46.4 | MIT | https://xorg.freedesktop.org/releases/individual/lib |
| popt | 1.19 | MIT | http://ftp.rpm.org/popt/releases/popt-1.x |
| protobuf-c | 1.5.2 | BSD-2-Clause | https://github.com/protobuf-c/protobuf-c/releases/download/v1.5.2 |
| pvr-ge8300 | 1.19.6345021 | PROPRIETARY | Imagination Technologies: closed, not in the image or its release; ZyperOS Installer gets each player's own copy (see THIRD-PARTY.md) |
| python3 | 3.14.5 | Python-2.0, others | https://python.org/ftp/python/3.14.5 |
| readline | 8.3 | GPL-3.0+ | https://ftpmirror.gnu.org/readline |
| rsync | 3.4.3 | GPL-3.0+ with exceptions | https://rsync.samba.org/ftp/rsync/src |
| sbc | 2.1 | LGPL-2.1+ (library) | https://cdn.kernel.org/pub/linux/bluetooth |
| sdl2 | 2.32.10 | Zlib | http://www.libsdl.org/release |
| sdl2 (32-bit) | 2.32.10 | Zlib | http://www.libsdl.org/release |
| sdl2_gfx | 1.0.4 | Zlib | http://www.ferzkopp.net/Software/SDL2_gfx |
| sdl2_gfx (32-bit) | 1.0.4 | Zlib | http://www.ferzkopp.net/Software/SDL2_gfx |
| sdl2_image | 2.8.12 | Zlib | http://www.libsdl.org/projects/SDL_image/release |
| sdl2_image (32-bit) | 2.8.12 | Zlib | http://www.libsdl.org/projects/SDL_image/release |
| sdl2_mixer | 2.6.3 | Zlib | http://www.libsdl.org/projects/SDL_mixer/release |
| sdl2_mixer (32-bit) | 2.6.3 | Zlib | http://www.libsdl.org/projects/SDL_mixer/release |
| sdl2_net | 2.2.0 | Zlib | http://www.libsdl.org/projects/SDL_net/release |
| sdl2_net (32-bit) | 2.2.0 | Zlib | http://www.libsdl.org/projects/SDL_net/release |
| sdl2_ttf | 2.24.0 | Zlib | http://www.libsdl.org/projects/SDL_ttf/release |
| sdl2_ttf (32-bit) | 2.24.0 | Zlib | http://www.libsdl.org/projects/SDL_ttf/release |
| splash | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| sqlite | 3.51.3 | blessing | https://www.sqlite.org/2026 |
| syncthing | 2.2.0 | MPL-2.0, vendored dependencies licenses probably not listed | https://github.com/syncthing/syncthing/releases/download/v2.2.0 |
| unzip | 6.0 | Info-ZIP | https://snapshot.debian.org/archive/debian/20250311T215724Z/pool/main/u/unzip |
| usbdrive | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| usbmuxd | 78a75a31a6c016782a7aeb82cc14b331a7adbc83 | GPL-2.0 or GPL-3.0 | https://github.com/libimobiledevice/usbmuxd/archive/78a75a31a6c016782a7aeb82cc14b331a7adbc83 |
| usbrole | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| util-linux | 2.41.4 | GPL-2.0+, BSD-4-Clause, LGPL-2.1+ (libblkid, libfdisk, libmount), BSD-3-Clause (libuuid), BSD-2-Clause (xxhash), ISC (rfkill), MIT (hardlink, flock) | https://cdn.kernel.org/pub/linux/utils/util-linux/v2.41 |
| webp | 1.6.0 | BSD-3-Clause | http://downloads.webmproject.org/releases/webp |
| webp (32-bit) | 1.6.0 | BSD-3-Clause | http://downloads.webmproject.org/releases/webp |
| wget | 1.25.0 | GPL-3.0+ | https://ftpmirror.gnu.org/wget |
| wildmidi | 0.5.2 | LGPL-3.0+ | https://github.com/Mindwerks/wildmidi/releases/download/wildmidi-0.5.2 |
| wpa_supplicant | 2.11 | BSD-3-Clause | http://w1.fi/releases |
| x264 | baee400fa9ced6f5481a728138fed6e867b0ff7f | GPL-2.0+ | https://code.videolan.org/videolan/x264.git |
| xr829-firmware | sonic-pad-7f37a7f-trimui-1.1.1 | PROPRIETARY | XRadio: closed, not in the image or its release; ZyperOS Installer gets each player's own copy (see THIRD-PARTY.md) |
| xz | 5.8.3 | Public Domain, BSD-0-Clause, GPL-2.0+, GPL-3.0+, LGPL-2.1+ | https://github.com/tukaani-project/xz/releases/download/v5.8.3 |
| xz (32-bit) | 5.8.3 | Public Domain, BSD-0-Clause, GPL-2.0+, GPL-3.0+, LGPL-2.1+ | https://github.com/tukaani-project/xz/releases/download/v5.8.3 |
| zip | 3.0 | Info-ZIP | https://sourceforge.net/projects/infozip/files/Zip%203.x%20%28latest%29/3.0 |
| zoneinfo | 2026f | Public domain | https://www.iana.org/time-zones/repository/releases |
| zstd | 1.5.7 | BSD-3-Clause or GPL-2.0 | https://github.com/facebook/zstd/releases/download/v1.5.7 |
| zstd (32-bit) | 1.5.7 | BSD-3-Clause or GPL-2.0 | https://github.com/facebook/zstd/releases/download/v1.5.7 |
| zyper-meshnet | 6.2.6 | GPL-3.0-only, vendored dependencies licenses probably not listed | https://github.com/NordSecurity/libtelio/archive/v6.2.6 |
| zyper-tailscale | 1.106.8 | GPL-3.0-only (the program), BSD-3-Clause (Tailscale), vendored dependencies licenses probably not listed | https://github.com/tailscale/tailscale/archive/v1.106.8 |
| zyperos | from its repository | GPL-3.0+ | ZyperOS, https://github.com/tarikbc/ZyperOS |
| zyperos-criu | 4.3.1 | GPL-2.0 | https://github.com/checkpoint-restore/criu/archive/v4.3.1 |
| zyperos-eq | 1.0 | GPL-3.0 (plugin), LGPL-2.1+ (ladspa.h) | plastron, https://github.com/ericreinsmidt/plastron |
| zyperos-eq (32-bit) | 1.0 | GPL-3.0 (plugin), LGPL-2.1+ (ladspa.h) | plastron, https://github.com/ericreinsmidt/plastron |
| zyperos-oneclock | 1.0 | GPL-3.0 | plastron, https://github.com/ericreinsmidt/plastron |
