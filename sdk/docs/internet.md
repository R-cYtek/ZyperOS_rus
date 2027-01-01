# Use the internet

An app that asks for the internet gets the network: sockets, libcurl for HTTP and HTTPS, the system's list of trusted certificates, a name lookup that no frame waits for, and the network's state. This page says what works, the pattern that does it safely, and what is not there, so that you can decide if your app can be made today.

## Ask first

The manifest asks, with a reason that the player reads before the install.

```keys title="zyper.manifest"
asks internet Fetches the text at the address you give it
```

The app asks `zy_allowed` before it opens a socket. With a no, it says so in words and tries nothing. On a handheld the box refuses a socket to an app without the permission: `socket` fails with `EPERM`. The app says the same for that.

```c title="main.c"
if (!zy_allowed(app, "internet")) {
	/* say it in words, and offer what still works */
}
```

`internet` is the handheld's whole network: the internet, every device of the home network, and the handheld's own address. [The box and permissions](box.md) says what that reaches. In the store, a maintainer decides an app's first use of it, and the pull request's form asks what each permission is for. Say there what the app sends and to whom.

## What works today

| | |
|---|---|
| HTTP and HTTPS | libcurl, which every handheld has. An app that includes `<curl/curl.h>` is linked with it. Give it the system's certificates: `curl_easy_setopt(c, CURLOPT_CAINFO, zy_ca_file(app))`. [A library of your own](libraries.md) says what your computer needs for it. |
| Sockets | TCP and UDP, IPv4 and IPv6, as the C library gives them, but for `MSG_PEEK`: a receive with it fails with `EPERM`. Read the bytes and keep them. |
| A name's addresses | `zy_lookup_start` asks for them on a thread of the library's, and `ZY_EV_LOOKUP` says that the answer is there. The C library's `getaddrinfo` holds the frame until the name server answers. |
| The network's state | `zy_net` says not allowed, off, on with no network, or up. `ZY_EV_NET` comes when it changes. |
| Wi-Fi that is off | An app cannot turn Wi-Fi on, but the player can without leaving the app. While the app says `zy_net_wanted(app, true)` and there is no network, **MENU** has **Turn On Wi-Fi** right under **Continue**. |
| The date | A handheld whose date is wrong refuses every server's certificate, the right ones too. Ask `zy_clock_set` before the first request. While it says false, tell the player to set **Date & Time** in Settings. |

A request takes as long as the network makes it, so none belongs in your loop. The SDK's `network` example fetches one small text over plain HTTP, with sockets alone, so that every step can be read in one file. It is the pattern to copy, for libcurl too.

![The example Network before its first fetch: the address, the line that says nothing is fetched yet, and the legend](../examples/network/shots/1.png "sdk/examples/network")

- **No frame waits.** The fetch runs on a thread of the app's own. The thread touches nothing of SDL's drawing and nothing of the library. The loop looks one time a frame if it is done, and draws a ring that turns until then.
- **Sockets that never block.** Every wait is a `poll` of a tenth of a second, so **B** stops a fetch at once. The time-out of 10 seconds is the app's own.
- **A fetch that is left.** **B**, and the app's end, do not wait for the thread. The fetch is handed to the thread with one atomic exchange, and the thread frees it when it ends.
- **Every state in words.** Not allowed, no network, nothing at the address, a slow answer, no answer, an answer that is no text. Each has its own sentence on the screen.
- **An answer held to a size.** The example keeps 1024 bytes of the text and takes status 200 alone. An address that answers over HTTPS only has its own sentence.
- **A script can wait for it.** The app calls `zy_mark(app, "fetched")` when it takes a result. A script then says `until fetched` and never counts frames against the network: [A script for the buttons](script.md).

## Try every state with no internet

The example has a small server for your own computer.

```sh title="Terminal"
python3 serve.py          # a server on this computer; it prints its address
zyper run                 # X for Details > Change Address, type that address, then A
```

`zyper run` allows an app everything that its manifest asks for. To see the screen of a player who said no, start the app with `ZY_ALLOWED` empty.

## What an app cannot do yet

| | |
|---|---|
| A fetch in one call | `libzyper` has no fetch call, and none is planned: the fetch is libcurl's, on a thread of your own. |
| To turn Wi-Fi on or off | Wi-Fi is the player's. `zy_net_wanted` puts the row into the menu, and the player presses it. |
| To tell a sign-in page apart | A network that answers every request with its own sign-in page looks like a server that sent the wrong text. |

## Rules for an app with the internet

- **It works with a no.** An app that was not allowed the internet says so and does what it still can.
- **It says what it sends.** In the manifest's reason, and in the pull request.
- **It holds an answer to a size.** An answer must not fill the memory.
- **It checks who answers**, when it does HTTPS: the certificate against the server's name. libcurl does it by itself. Never turn that check off.
- **Its checks use no internet.** The example's own check fetches from `serve.py` on the same computer.
