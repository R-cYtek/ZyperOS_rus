/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MESHSEAL_H
#define ZYPEROS_MESHSEAL_H

#include <stdbool.h>
#include <stddef.h>

/* A token sent from a phone (res/web/mesh.js), sealed on its way.
 *
 * The page is plain HTTP, and the token opens the player's account with the
 * service. The code on the handheld's screen carries a key of its own after
 * the address's #, which a browser sends to nobody, so only the phone that
 * scanned it and this handheld have it: another device on the Wi-Fi that
 * listens gets nothing. It does not stop one that changes the page itself on
 * its way. An address typed by hand has no key, and its page says so.
 *
 *     1.NONCE.HIDDEN.TAG       each in lower-case hex
 *
 * HIDDEN is the token under a stream of HMAC-SHA-256 blocks, "NONCE:0",
 * "NONCE:1"..., and TAG the HMAC-SHA-256 of "NONCE:HIDDEN", each with its own
 * key, the HMAC of a word under the code's. A browser gives a page over HTTP
 * no cipher (crypto.subtle), and SHA-256 is the one both ends have. */
#define MESHSEAL_KEY 22   /* letters of base64url: 132 bits */

/* Whether a body is a sealed one */
bool meshseal_is(const char *body);
/* The token in it. False, and `out` empty, when it is not this key's, was
 * changed, or does not fit. */
bool meshseal_open(const char *key, const char *body, char *out, size_t n);
/* A new key, from the kernel's random bytes. False when there are none. */
bool meshseal_key(char out[MESHSEAL_KEY + 1]);

#endif
