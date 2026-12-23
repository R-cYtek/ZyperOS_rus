// SPDX-License-Identifier: GPL-3.0-only
//! The loop: ZyperOS's lines, Nord's answers, the tunnel's news and the clock,
//! one after another into the session, and its status out at each change.
//! Asking Nord can take 20 seconds, so a thread of its own does it.

use crate::{
    api::Api,
    proto::{command, status, Cmd},
    session::{nickname, Answer, Ask, Net, Now, Session},
};
use std::{
    io::{BufRead, BufReader, Write},
    os::unix::net::UnixStream,
    sync::mpsc::{channel, Receiver, RecvTimeoutError, Sender},
    thread,
    time::{Duration, Instant, SystemTime, UNIX_EPOCH},
};

/// How long it sleeps with nothing to do. A game stops the program, and its
/// clocks have moved on when it comes back.
const TICK: Duration = Duration::from_secs(60);
/// ZyperOS reads its socket at once; one that does not is stuck
const WRITE_TIMEOUT: Duration = Duration::from_secs(5);

enum Event {
    Cmd(Cmd),
    Answer(Answer),
    /// A device came or went
    News,
}

/// Until ZyperOS says quit, closes the socket, or the player signs out.
/// `session` gets what the tunnel calls when a device came or went.
pub fn run<N, F>(stream: UnixStream, api: Api, name: &str, session: F)
where
    N: Net,
    F: FnOnce(Box<dyn Fn() + Send>) -> Session<N>,
{
    let (events, inbox) = channel();
    let (asks, asked) = channel();
    let news = events.clone();
    let mut session = session(Box::new(move || {
        let _ = news.send(Event::News);
    }));
    let Ok(reader) = stream.try_clone() else {
        return;
    };
    let _ = stream.set_write_timeout(Some(WRITE_TIMEOUT));
    let answers = events.clone();
    let name = nickname(name);
    thread::spawn(move || read(reader, events));
    thread::spawn(move || ask_nord(api, &name, asked, answers));
    turn(stream, &mut session, inbox, asks);
}

fn turn<N: Net>(
    mut out: UnixStream,
    session: &mut Session<N>,
    inbox: Receiver<Event>,
    asks: Sender<Ask>,
) {
    let begun = Instant::now();
    let now = || Now {
        mono: begun.elapsed().as_secs(),
        unix: SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map_or(0, |d| d.as_secs() as i64),
    };
    let mut said = String::new();
    let mut ask = session.start(now());
    loop {
        if let Some(ask) = ask.take() {
            let _ = asks.send(ask);
        }
        if let Some(ways) = session.ways() {
            eprintln!("zyper-meshnet: {ways}");
        }
        let line = status(&session.status());
        if line != said {
            let _ = out.write_all(format!("{line}\n").as_bytes());
            said = line;
        }
        if session.ended() {
            return;
        }
        ask = match inbox.recv_timeout(TICK) {
            Ok(Event::Cmd(cmd)) => session.command(cmd, now()),
            Ok(Event::Answer(answer)) => session.answer(answer, now()),
            Ok(Event::News) | Err(RecvTimeoutError::Timeout) => session.tick(now()),
            Err(RecvTimeoutError::Disconnected) => session.command(Cmd::Quit, now()),
        };
    }
}

fn read(stream: UnixStream, events: Sender<Event>) {
    let mut lines = BufReader::new(stream);
    let mut line = Vec::new();
    while matches!(lines.read_until(b'\n', &mut line), Ok(n) if n > 0) {
        let cmd = std::str::from_utf8(&line).map_or(Cmd::Bad, |l| command(l.trim_end()));
        if events.send(Event::Cmd(cmd)).is_err() {
            return;
        }
        line.clear();
    }
    let _ = events.send(Event::Cmd(Cmd::Quit));
}

fn ask_nord(api: Api, name: &str, asked: Receiver<Ask>, answers: Sender<Event>) {
    for ask in asked {
        let answer = match ask {
            Ask::Register { token, public_key } => {
                let id = api.register(
                    &token,
                    if name.is_empty() { "zyperos" } else { name },
                    &public_key,
                );
                if let (Ok(id), false) = (&id, name.is_empty()) {
                    // Another device may have the name already: Nord's own name for this one stays
                    let _ = api.rename(&token, id, name);
                }
                Answer::Registered(id)
            }
            Ask::Map { token, id } => Answer::Map(api.map(&token, &id)),
            Ask::Leave { token, id } => {
                let _ = api.unregister(&token, &id);
                Answer::Left
            }
        };
        if answers.send(Event::Answer(answer)).is_err() {
            return;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{
        api::Api,
        proto::LINE_MAX,
        session::{Net, Session},
        store::Store,
    };
    use std::{
        io::{BufRead, BufReader, Write},
        os::unix::net::UnixStream,
        path::PathBuf,
        process::{Child, Command, Stdio},
        thread::{self, JoinHandle},
        time::Duration,
    };

    struct FakeNet;

    impl Net for FakeNet {
        fn new_key(&mut self) -> String {
            "SECRETKEY".into()
        }
        fn public_of(&self, _: &str) -> Option<String> {
            Some("PUBLICKEY".into())
        }
        fn up(&mut self, _: &str, _: &str) -> bool {
            true
        }
        fn set_map(&mut self, _: &str) -> bool {
            true
        }
        fn connected(&self) -> Vec<crate::session::Peer> {
            Vec::new()
        }
        fn network_changed(&mut self) {}
        fn down(&mut self) {}
    }

    struct Rig {
        nord: Child,
        to: UnixStream,
        from: BufReader<UnixStream>,
        path: PathBuf,
        end: Option<JoinHandle<()>>,
        lines: String,
    }

    impl Drop for Rig {
        fn drop(&mut self) {
            let _ = self.nord.kill();
            let _ = self.nord.wait();
        }
    }

    impl Rig {
        fn new(name: &str) -> Rig {
            let mut nord = Command::new("python3")
                .arg(concat!(
                    env!("CARGO_MANIFEST_DIR"),
                    "/../tools/nord-fake.py"
                ))
                .stdout(Stdio::piped())
                .spawn()
                .unwrap();
            let mut port = String::new();
            BufReader::new(nord.stdout.take().unwrap())
                .read_line(&mut port)
                .unwrap();
            let api = Api::new(&format!("http://127.0.0.1:{}/v1", port.trim()));
            let path =
                std::env::temp_dir().join(format!("zyper-run-{}-{name}.json", std::process::id()));
            Store::forget(&path).unwrap();
            let (ours, theirs) = UnixStream::pair().unwrap();
            ours.set_read_timeout(Some(Duration::from_secs(10)))
                .unwrap();
            let state = path.clone();
            let end = thread::spawn(move || {
                run(theirs, api, "Pixel 2", |_| Session::new(FakeNet, &state))
            });
            Rig {
                nord,
                to: ours.try_clone().unwrap(),
                from: BufReader::new(ours),
                path,
                end: Some(end),
                lines: String::new(),
            }
        }

        fn say(&mut self, line: &str) {
            self.to.write_all(format!("{line}\n").as_bytes()).unwrap();
        }

        /// The first status in this state
        fn wait(&mut self, state: &str) -> serde_json::Value {
            loop {
                let mut line = String::new();
                assert!(
                    self.from.read_line(&mut line).unwrap() > 0,
                    "ended before {}",
                    state
                );
                self.lines += &line;
                let v: serde_json::Value = serde_json::from_str(&line).unwrap();
                if v["state"] == state {
                    return v;
                }
            }
        }

        fn join(&mut self) -> serde_json::Value {
            self.wait("need_token");
            self.say(&format!(r#"{{"do":"token","token":"{}"}}"#, "a".repeat(64)));
            self.wait("up")
        }
    }

    #[test]
    fn a_join_and_a_sign_out() {
        let mut r = Rig::new("join");
        let up = r.join();
        assert_eq!(up["self"]["name"], "pixel-2");
        assert_eq!(up["devices"][0]["name"], "den-pc");
        let id = Store::load(&r.path).id;
        assert!(!id.is_empty());
        r.say(r#"{"do":"signout"}"#);
        r.wait("need_token");
        r.end.take().unwrap().join().unwrap();
        assert!(!r.path.exists());
        for secret in ["a".repeat(64).as_str(), "SECRETKEY", "PUBLICKEY", &id] {
            assert!(!r.lines.contains(secret));
        }
    }

    #[test]
    fn it_ends_with_zyperos() {
        let mut r = Rig::new("eof");
        r.join();
        r.to.shutdown(std::net::Shutdown::Both).unwrap();
        r.end.take().unwrap().join().unwrap();
        assert!(!Store::load(&r.path).id.is_empty(), "still signed in");
    }

    #[test]
    fn what_it_does_not_know_changes_nothing() {
        let mut r = Rig::new("bad");
        r.wait("need_token");
        r.say("nonsense");
        r.say(&"x".repeat(LINE_MAX * 3));
        r.to.write_all(b"\xff\xfe\n").unwrap();
        r.say(&format!(r#"{{"do":"token","token":"{}"}}"#, "a".repeat(64)));
        r.wait("up");
        r.say(r#"{"do":"quit"}"#);
        r.end.take().unwrap().join().unwrap();
    }
}
