#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the phone page and responder handoff with no network access."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
dns = (root/'src/mdns.c').read_text()
page = (root/'src/mesh_screen.c').read_text()

def body(text, start):
    i = text.index(start)
    return text[i:text.index('\n}', i)+2]

# Preserve the early return for an existing responder. Replace all socket
# operations, including startup and goodbye, with changes to the mock state.
start = body(dns, 'bool mdns_start(').split('if (!if_nametoindex')[0]
stop = body(dns, 'void mdns_stop(').split('if (g.fd')[0]
src = r"""
#include <assert.h>
#include "localaddress.h"
static struct { bool on; char ifname[16], addr[16]; } g;
static unsigned g_claim, g_serial;
static bool ready, link, sharing;
static const char *wifi_ip;
typedef struct { unsigned name_claim, name_seen; char typed[64], local[96]; } mesh_view;
static bool link_holds_radio(void) { return link; }
static bool share_holds_radio(void) { return sharing; }
static bool webway_net_addr(char *s, size_t n)
{
 if (!wifi_ip) return false;
 snprintf(s,n,"%s",wifi_ip);
 return true;
}
bool mdns_ready(void) { return ready && g.on; }
const char *mdns_name_at(const char *ip) { return !strcmp(g.addr,ip) ? "zyperos-2.local" : NULL; }
""" + body(dns, 'const char *mdns_ready_name_on(') + '\n' + start + r"""
 snprintf(g.addr,sizeof g.addr,"%s",addr);
 snprintf(g.ifname,sizeof g.ifname,"%s",ifname);
 g.on=true;
 return true;
}
""" + stop + "g.on=false; }\n" + body(dns,'unsigned mdns_take_idle(') + '\n' + body(dns,'void mdns_drop_idle(') + '\n' + body(page,'static void code_name(') + r"""
int main(void)
{
 mesh_view v = { .typed = "192.168.1.42:8080/mesh" };
 code_name(&v,1);
 assert(!v.local[0] && !g.on);
 wifi_ip="192.168.1.42";
 code_name(&v,1100);
 assert(g.on && v.name_claim && !v.local[0]);
 ready=true;
 code_name(&v,2200);
 assert(!strcmp(v.local,"zyperos-2.local:8080/mesh"));
 ready=false;
 code_name(&v,2220);
 assert(!v.local[0]);
 ready=true;
 wifi_ip="192.168.1.43";
 code_name(&v,3300);
 assert(!g.on && !v.name_claim && !v.local[0]);
 wifi_ip="192.168.1.42";
 link=true;
 code_name(&v,4400);
 assert(!g.on && !v.local[0]);
 link=false;
 code_name(&v,5500);
 assert(v.name_claim && v.local[0]);
 unsigned prior=v.name_claim;
 assert(mdns_start("wlan0",wifi_ip,true));
 mdns_drop_idle(prior);
 assert(g.on && !g_claim);
 assert(!mdns_take_idle(wifi_ip));
 mdns_stop();
 unsigned next=mdns_take_idle(wifi_ip);
 assert(next && next!=prior);
 mdns_drop_idle(prior);
 assert(g.on);
 mdns_drop_idle(next);
 assert(!g.on);
 assert(mdns_start("usb0","10.42.99.45",false));
 assert(!mdns_take_idle(wifi_ip));
 assert(!strcmp(g.ifname,"usb0"));
 assert(!mdns_ready_name_on("wlan0", "10.42.99.45"));
 assert(!mdns_ready_name_on("usb0", "10.42.99.46"));
 assert(!strcmp(mdns_ready_name_on("usb0", "10.42.99.45"), "zyperos-2.local"));
 ready=false;
 assert(!mdns_ready_name_on("usb0", "10.42.99.45"));
 puts("localaddress-owners: ok");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'mock.c'
    path.write_text(src)
    subprocess.run([*shlex.split(os.environ.get('CC','cc')), '-std=c11', '-I'+str(root/'src'),
                    str(path), '-o', 'mock'], cwd=tmp, check=True)
    subprocess.run(['./mock'], cwd=tmp, check=True)
