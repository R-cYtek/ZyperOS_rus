/* SPDX-License-Identifier: GPL-3.0-only */
package org.recompile.mobile;

import java.lang.reflect.Proxy;
import javax.sound.sampled.*;

/* A hardware-free Java Sound mixer. Exercise the actual FreeJ2ME patch's
 * choice of line, per-line save, and reopen using both supported APIs. */
class Mobile {
    static final int LOG_ERROR = 1, LOG_WARNING = 2;
    static void log(int level, String message) { throw new AssertionError(message); }
}

class AudioSystem {
    static final int NOT_SPECIFIED = -1;
    static final Mixer.Info DEFAULT = new Mixer.Info("default", "test", "game", "1") {};
    static int open, running, created, bytes;
    static Mixer.Info[] getMixerInfo() { return new Mixer.Info[] { DEFAULT }; }
    static Mixer getMixer(Mixer.Info info) {
        return (Mixer) Proxy.newProxyInstance(Mixer.class.getClassLoader(), new Class<?>[]{Mixer.class},
            (m, method, args) -> {
                if (method.getName().equals("isLineSupported")) return true;
                if (!method.getName().equals("getLine")) throw new AssertionError(method);
                Class<?> type = ((Line.Info)args[0]).getLineClass();
                created++;
                boolean[] active = {false};
                return Proxy.newProxyInstance(type.getClassLoader(), new Class<?>[]{type},
                    (l, call, a) -> {
                        switch (call.getName()) {
                        case "open": open++; break;
                        case "start": if (!active[0]) running++; active[0] = true; break;
                        case "stop": if (active[0]) running--; active[0] = false; break;
                        case "close": if (active[0]) throw new AssertionError("close before stop"); open--; break;
                        case "isRunning": return active[0];
                        case "isControlSupported": return false;
                        case "getBufferSize": return 4096;
                        case "write": bytes += (int)a[2]; return a[2];
                        case "getLongFramePosition": return 0L;
                        case "getFramePosition": return 10;
                        case "getFrameLength": return 100;
                        case "setFramePosition": if ((int)a[0] != 10) throw new AssertionError("clip position"); break;
                        case "addLineListener": case "removeLineListener": break;
                        default: throw new AssertionError(call);
                        }
                        return null;
                    });
            });
    }
}

public class RelayProbe {
    public static void main(String[] args) throws Exception {
        SoundRelay relay = new SoundRelay();
        Mixer m = relay.getMixer(relay.getMixerInfo()[0]);
        AudioFormat mono = new AudioFormat(22050, 16, 1, true, false);
        AudioFormat stereo = new AudioFormat(44100, 16, 2, true, false);
        SourceDataLine a = (SourceDataLine)m.getLine(new DataLine.Info(SourceDataLine.class, mono));
        SourceDataLine b = (SourceDataLine)m.getLine(new DataLine.Info(SourceDataLine.class, stereo));
        Clip c = (Clip)m.getLine(new DataLine.Info(Clip.class, stereo));
        a.open(mono, 4096);
        b.open(stereo, 4096);
        c.open(stereo, new byte[400], 0, 400);
        a.start();
        c.start();
        a.write(new byte[64], 0, 64);
        b.write(new byte[128], 0, 128);
        if (AudioSystem.open != 3 || AudioSystem.running != 2) throw new AssertionError("lines");
        SoundRelay.letGo();
        if (AudioSystem.open != 0 || AudioSystem.running != 0) throw new AssertionError("held");
        SoundRelay.goOn();
        if (AudioSystem.open != 3 || AudioSystem.running != 2 || AudioSystem.created != 6 ||
            AudioSystem.bytes != 384) throw new AssertionError("restore");
        a.stop(); c.stop();
        a.close(); b.close(); c.close();
        if (AudioSystem.open != 0) throw new AssertionError("leak");
        System.out.println("ok: two Java Sound streams and a clip release and restore independently");
    }
}
