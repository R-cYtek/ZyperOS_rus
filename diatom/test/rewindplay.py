"""A game of the stub core with battery RAM, played and left by itself, for
test/rewindsaves.py and test/rewindlimits.py: Play is one game, with what it
ran and said and its files after."""
import os, signal, socket, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, f"{ROOT}/../tools")
import scratch  # noqa: E402
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = scratch.folder("diatom-rewindplay-")
OLD, NOW = 11, 77             # the battery RAM before the game saves, and after
fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

def read(path):
    try: return open(path, "rb").read()
    except OSError: return None

class Play:
    """One game in `folder`: what it ran and said, and its files after"""
    def __init__(self, folder, frames, script="", words="", refuse="", apart=False, save=None, then=(), cut=None, link=False, own="", core=STUB, clip=None, most=60):
        self.dir = f"{TMP}/{folder}"
        os.makedirs(self.dir, exist_ok=True)
        rom = f"{self.dir}/game.gb"
        open(rom, "wb").write(b"\0" * 32768)
        n = len([f for f in os.listdir(self.dir) if f.endswith(".out")])
        log, given, out, sock = (f"{self.dir}/{n}.{e}" for e in ("ran", "given", "out", "sock"))
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
                   DIATOM_TEST_CLOCK="0", DIATOM_INPUT_SCRIPT=script, STUBCORE_SAVE="64", STUBCORE_INPUT_LOG=log,
                   STUBCORE_GIVEN_LOG=given, STUBCORE_REFUSE_STATE=refuse)
        if apart: env["STUBCORE_SAVE_APART"] = "1"
        if save: env["STUBCORE_SAVE_WRITE"] = save
        if link: env["STUBCORE_LINK"] = "1"
        # A core by this name that keeps the save to itself, in game.own
        if clip: os.makedirs(f"{self.dir}/clipsaves", exist_ok=True)
        if own: env.update(STUBCORE_NAME=own, STUBCORE_SAVE_OWN=f"{self.dir}/game.own")
        with open(out, "w") as f:
            p = subprocess.Popen([BIN, "--socket", sock, "--save", self.dir, "--system", self.dir],
                                 env=env, stdout=f, stderr=subprocess.STDOUT)
        end = time.time() + most
        while not os.path.exists(sock) and time.time() < end: time.sleep(0.01)
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.connect(sock)
        said = b""
        s.sendall(f"RUN\tcore={core}\trom={rom}\tsaves={self.dir}\texit_state={self.dir}/game.auto.state\t"
                  f"rewind=30\tslow=0.5\thotkeys=rewind:l2\trewsave=1\t{words}\n".encode() if not clip else
                  f"RUN\tcore={core}\trom={rom}\tsaves={self.dir}/clipsaves\tpreview={self.dir}/paused.bmp\tslow=0.5\t"
                  f"hotkeys=rewind:l2\tclip={clip}\t{words}\n".encode())
        s.setblocking(False)
        def ran():
            try: return [int(l.split()[0]) for l in open(log) if l.endswith("\n")]
            except OSError: return []
        while time.time() < end and p.poll() is None:
            try: said += s.recv(65536)
            except BlockingIOError: pass
            self.heard = said
            for t in [t for t in then if t[0](self, ran(), out)]:
                then = [u for u in then if u is not t]
                s.setblocking(True); s.sendall(t[1]); s.setblocking(False)
            if cut and cut in said: break
            if not cut and not then and len(ran()) > frames: break
            time.sleep(0.005)
        if cut:
            p.send_signal(signal.SIGKILL)          # the battery went empty
        else:
            s.setblocking(True)
            s.sendall(b"STOP\n")
            while time.time() < end and p.poll() is None and "frames in" not in open(out, errors="replace").read(): time.sleep(0.01)
            s.settimeout(0.2)
            try:
                while part := s.recv(65536): said += part
            except OSError: pass
            s.settimeout(5)
            s.sendall(b"QUIT\n")
        try: p.wait(20)
        except subprocess.TimeoutExpired: p.kill()
        self.ran, self.said = ran(), said.decode(errors="replace")
        self.text = open(out, errors="replace").read()
        self.given = [l.strip() for l in open(given)] if os.path.exists(given) else []
        self.save, self.state, self.rew = (read(f"{self.dir}/game.{e}") for e in ("srm", "auto.state", "auto.rew"))
        self.own = read(f"{self.dir}/game.own")
        self.battery = sorted(set(self.save)) if self.save else None

def older(folder):
    """A battery save on the card from before: what the game has until its 850th frame"""
    os.makedirs(f"{TMP}/{folder}", exist_ok=True)
    open(f"{TMP}/{folder}/game.srm", "wb").write(bytes([OLD]) * 64)

def fresh(folder, apart=False):
    """The game played for 900 frames, saved at the 850th, left: its folder"""
    older(folder)
    a = Play(folder, 900, save=f"850:{NOW}", apart=apart)
    if not a.state or not a.rew or a.battery != [OLD + NOW if apart else NOW]:
        check(f"{folder}: a game left with a save, a state and its tape", False, (a.battery, a.text[-900:]))
    return a

RESUME = lambda folder: f"resume={TMP}/{folder}/game.auto.state\tlasttime=always"
def last(p): return p.ran[-1] if p.ran else -1

def ended(name):
    print(f"{name}: {len(fails)} failed" if fails else f"{name}: ok")
    sys.exit(bool(fails))
