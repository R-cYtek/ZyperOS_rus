// SPDX-License-Identifier: GPL-3.0-only
//! What happens when: the player's commands, Nord's answers and the clock go
//! in; what to ask Nord next, and the status, come out. It waits for nothing:
//! main.rs asks Nord on a thread of its own and brings the answer.

use crate::{
    api::ApiError,
    proto::{Cmd, Device, Me, State, Status, Why},
    store::Store,
};
use serde::Deserialize;
use std::path::{Path, PathBuf};

/// How often Nord's own client asks for the list (nordvpn-linux,
/// meshnet/jobs.go)
pub const REFRESH_S: u64 = 2 * 60 * 60;
/// The first wait after no answer; each next one is twice as long
const RETRY_S: u64 = 60;
/// A list this young is shown as it is
const FRESH_S: u64 = 30;
/// Last-seen times go to the card no more often than this
const SEEN_SAVE_S: u64 = 300;
/// The longest name Nord takes
const NICKNAME_MAX: usize = 25;

/// The tunnel (tunnel.rs)
pub trait Net {
    fn new_key(&mut self) -> String;
    fn public_of(&self, secret: &str) -> Option<String>;
    fn up(&mut self, secret: &str, addr: &str) -> bool;
    fn set_map(&mut self, map: &str) -> bool;
    /// The public keys of the devices connected now
    fn connected(&self) -> Vec<String>;
    fn network_changed(&mut self);
    fn down(&mut self);
}

#[derive(Debug, PartialEq, Eq)]
pub enum Ask {
    Register { token: String, public_key: String },
    Map { token: String, id: String },
    Leave { token: String, id: String },
}

pub enum Answer {
    Registered(Result<String, ApiError>),
    Map(Result<String, ApiError>),
    Left,
}

#[derive(Clone, Copy)]
pub struct Now {
    /// Seconds that only go forward
    pub mono: u64,
    pub unix: i64,
}

/// The part of Nord's list the page shows
#[derive(Clone, Default, Deserialize)]
struct Machine {
    public_key: String,
    #[serde(default)]
    hostname: String,
    nickname: Option<String>,
    #[serde(default)]
    os: String,
    #[serde(default)]
    ip_addresses: Vec<String>,
}

#[derive(Clone, Default, Deserialize)]
struct Map {
    #[serde(flatten)]
    me: Machine,
    #[serde(default)]
    peers: Vec<Machine>,
}

impl Machine {
    fn name(&self) -> String {
        match self.nickname.as_deref() {
            Some(n) if !n.is_empty() => n.to_owned(),
            _ => self.hostname.trim_end_matches(".nord").to_owned(),
        }
    }

    fn addr(&self) -> String {
        self.ip_addresses
            .iter()
            .find(|a| a.contains('.'))
            .cloned()
            .unwrap_or_default()
    }
}

fn read_map(text: &str) -> Option<Map> {
    serde_json::from_str::<Map>(text)
        .ok()
        .filter(|m| !m.me.addr().is_empty())
}

pub struct Session<N: Net> {
    net: N,
    path: PathBuf,
    store: Store,
    map: Map,
    connected: Vec<String>,
    state: State,
    why: Why,
    is_up: bool,
    asking: bool,
    /// Signed out while Nord still had to give this machine its name: the token
    /// to leave with
    leaving: Option<String>,
    left_asked: bool,
    /// The token is new, for a machine joined with an older one
    renewing: bool,
    ended: bool,
    next: Option<u64>,
    tries: u32,
    listed: Option<u64>,
    seen_changed: bool,
    seen_saved: Option<u64>,
}

impl<N: Net> Session<N> {
    pub fn new(net: N, path: &Path) -> Session<N> {
        Session {
            net,
            path: path.to_owned(),
            store: Store::load(path),
            map: Map::default(),
            connected: Vec::new(),
            state: State::NeedToken,
            why: Why::None,
            is_up: false,
            asking: false,
            leaving: None,
            left_asked: false,
            renewing: false,
            ended: false,
            next: None,
            tries: 0,
            listed: None,
            seen_changed: false,
            seen_saved: None,
        }
    }

    pub fn ended(&self) -> bool {
        self.ended
    }

    /// With the last list it is up at once, before Nord answers
    pub fn start(&mut self, now: Now) -> Option<Ask> {
        if !self.store.token.is_empty() {
            self.state = State::Joining;
        }
        if !self.store.id.is_empty() {
            if let Some(map) = read_map(&self.store.map) {
                self.use_map(map);
            }
        }
        self.look(now);
        self.ask()
    }

    pub fn command(&mut self, cmd: Cmd, now: Now) -> Option<Ask> {
        match cmd {
            Cmd::Token(token) => {
                if self.store.secret_key.is_empty() {
                    self.store.secret_key = self.net.new_key();
                }
                self.store.token = token;
                self.renewing = !self.store.id.is_empty();
                self.tries = 0;
                self.save();
                // Said with the tunnel up too: a second refusal is then a change
                self.set(State::Joining, Why::None);
                self.ask()
            }
            Cmd::Refresh => {
                let fresh = self.listed.is_some_and(|t| now.mono < t + FRESH_S);
                if self.is_up && fresh {
                    return None;
                }
                let ask = self.ask();
                if self.state == State::Failed && self.asking {
                    self.set(State::Joining, Why::None);
                }
                ask
            }
            Cmd::Network => {
                if self.is_up {
                    self.net.network_changed();
                }
                self.tries = 0;
                self.ask()
            }
            Cmd::SignOut => self.sign_out(),
            Cmd::Quit => {
                self.look(now);
                if self.seen_changed {
                    self.save();
                }
                self.down();
                self.ended = true;
                None
            }
            Cmd::Bad => None,
        }
    }

    pub fn tick(&mut self, now: Now) -> Option<Ask> {
        self.look(now);
        if self.next.is_some_and(|t| now.mono >= t) {
            return self.ask();
        }
        None
    }

    pub fn answer(&mut self, answer: Answer, now: Now) -> Option<Ask> {
        if self.left_asked {
            self.ended = matches!(answer, Answer::Left);
            return None;
        }
        self.asking = false;
        if let Some(token) = self.leaving.take() {
            return match answer {
                Answer::Registered(Ok(id)) => self.leave(token, id),
                _ => {
                    self.ended = true;
                    None
                }
            };
        }
        match answer {
            Answer::Registered(Ok(id)) => {
                self.store.id = id;
                self.tries = 0;
                self.save();
                self.ask()
            }
            Answer::Map(Ok(text)) => {
                match read_map(&text) {
                    Some(map) => {
                        if text != self.store.map {
                            self.store.map = text;
                            self.save();
                        }
                        self.tries = 0;
                        self.renewing = false;
                        self.listed = Some(now.mono);
                        self.next = Some(now.mono + REFRESH_S);
                        self.use_map(map);
                        self.look(now);
                    }
                    None => self.failed(ApiError::Service, now),
                }
                None
            }
            Answer::Map(Err(ApiError::Gone)) => self.gone(),
            Answer::Registered(Err(e)) | Answer::Map(Err(e)) => {
                self.failed(e, now);
                None
            }
            Answer::Left => None,
        }
    }

    pub fn status(&self) -> Status {
        Status {
            state: self.state,
            why: self.why,
            me: Me {
                name: self.map.me.name(),
                addr: self.map.me.addr(),
            },
            devices: self
                .map
                .peers
                .iter()
                .map(|p| Device {
                    name: p.name(),
                    addr: p.addr(),
                    os: p.os.clone(),
                    online: self.connected.contains(&p.public_key),
                    seen: self.store.seen.get(&p.public_key).copied().unwrap_or(0),
                })
                .collect(),
        }
    }

    fn set(&mut self, state: State, why: Why) {
        self.state = state;
        self.why = why;
    }

    /// A card that is full or gone costs the next start its list, not this one
    fn save(&mut self) {
        let _ = self.store.save(&self.path);
        self.seen_changed = false;
    }

    /// The next thing Nord has to say, one at a time
    fn ask(&mut self) -> Option<Ask> {
        if self.asking
            || self.ended
            || self.left_asked
            || self.leaving.is_some()
            || self.store.token.is_empty()
        {
            return None;
        }
        let token = self.store.token.clone();
        let ask = if self.store.id.is_empty() {
            Ask::Register {
                token,
                public_key: self.net.public_of(&self.store.secret_key)?,
            }
        } else {
            Ask::Map {
                token,
                id: self.store.id.clone(),
            }
        };
        self.asking = true;
        self.next = None;
        Some(ask)
    }

    fn use_map(&mut self, map: Map) {
        let addr = map.me.addr();
        if self.is_up && addr != self.map.me.addr() {
            self.down();
        }
        self.map = map;
        if !self.is_up {
            self.is_up = self.net.up(&self.store.secret_key, &addr);
        }
        if self.is_up && self.net.set_map(&self.store.map) {
            match self.store.token.is_empty() {
                true => self.set(State::KnownOnly, Why::Token),
                false => self.set(State::Up, Why::None),
            }
        } else {
            self.down();
            self.set(State::Failed, Why::Tunnel);
        }
    }

    fn down(&mut self) {
        if self.is_up {
            self.net.down();
        }
        self.is_up = false;
        self.connected.clear();
    }

    fn failed(&mut self, e: ApiError, now: Now) {
        let wait = RETRY_S
            .saturating_mul(1 << self.tries.min(16))
            .min(REFRESH_S);
        self.next = Some(now.mono + wait);
        self.tries += 1;
        match e {
            ApiError::Token => {
                self.store.token.clear();
                self.save();
                self.next = None;
                let state = if self.is_up {
                    State::KnownOnly
                } else {
                    State::NeedToken
                };
                self.set(state, Why::Token);
            }
            _ if self.why == Why::Tunnel => {}
            _ if self.is_up && self.state != State::Joining => {}
            ApiError::Offline => self.set(State::Joining, Why::Offline),
            ApiError::Full => {
                self.next = None;
                self.set(State::Failed, Why::Full);
            }
            ApiError::Service | ApiError::Gone => self.set(State::Failed, Why::Service),
        }
    }

    /// Nord knows no such machine. With a token given just now it is another
    /// account's, and joins there; else the player took it off their network.
    fn gone(&mut self) -> Option<Ask> {
        self.down();
        self.map = Map::default();
        if std::mem::take(&mut self.renewing) {
            self.store.id.clear();
            self.store.map.clear();
            self.store.seen.clear();
            self.save();
            self.set(State::Joining, Why::None);
            return self.ask();
        }
        self.forget();
        self.set(State::NeedToken, Why::Removed);
        None
    }

    fn forget(&mut self) {
        self.store = Store::default();
        self.map = Map::default();
        self.next = None;
        self.listed = None;
        self.seen_changed = false;
        let _ = Store::forget(&self.path);
    }

    fn sign_out(&mut self) -> Option<Ask> {
        let (token, id) = (self.store.token.clone(), self.store.id.clone());
        self.down();
        self.forget();
        self.set(State::NeedToken, Why::None);
        if !token.is_empty() && !id.is_empty() {
            return self.leave(token, id);
        }
        if self.asking {
            self.leaving = Some(token);
        } else {
            self.ended = true;
        }
        None
    }

    fn leave(&mut self, token: String, id: String) -> Option<Ask> {
        self.left_asked = true;
        Some(Ask::Leave { token, id })
    }

    /// Who is connected now, and since when each was last seen
    fn look(&mut self, now: Now) {
        if !self.is_up {
            return;
        }
        let connected = self.net.connected();
        for key in &connected {
            self.store.seen.insert(key.clone(), now.unix);
        }
        self.seen_changed |= !connected.is_empty() || connected != self.connected;
        let left = self.connected.iter().any(|k| !connected.contains(k));
        self.connected = connected;
        let rested = self
            .seen_saved
            .map_or(true, |t| now.mono >= t + SEEN_SAVE_S);
        if left && self.seen_changed && rested {
            self.seen_saved = Some(now.mono);
            self.save();
        }
    }
}

/// A handheld's name in the form Nord takes for a nickname: a to z, 0 to 9 and
/// single hyphens between them. Empty when nothing is left of it.
pub fn nickname(name: &str) -> String {
    let mut out = String::new();
    for c in name.to_ascii_lowercase().chars() {
        if c.is_ascii_alphanumeric() {
            out.push(c);
        } else if !out.is_empty() && !out.ends_with('-') {
            out.push('-');
        }
    }
    out.truncate(NICKNAME_MAX);
    out.trim_end_matches('-').to_owned()
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::proto::{Cmd, State, Why};
    use std::{cell::RefCell, path::PathBuf, rc::Rc};

    #[derive(Default)]
    struct Seen {
        up: Vec<(String, String)>,
        maps: Vec<String>,
        moved: usize,
        downs: usize,
        broken: bool,
        connected: Vec<String>,
    }

    #[derive(Clone, Default)]
    struct FakeNet(Rc<RefCell<Seen>>);

    impl Net for FakeNet {
        fn new_key(&mut self) -> String {
            "SECRET".into()
        }
        fn public_of(&self, secret: &str) -> Option<String> {
            Some(format!("public-of-{secret}"))
        }
        fn up(&mut self, secret: &str, addr: &str) -> bool {
            self.0.borrow_mut().up.push((secret.into(), addr.into()));
            !self.0.borrow().broken
        }
        fn set_map(&mut self, map: &str) -> bool {
            self.0.borrow_mut().maps.push(map.into());
            true
        }
        fn connected(&self) -> Vec<String> {
            self.0.borrow().connected.clone()
        }
        fn network_changed(&mut self) {
            self.0.borrow_mut().moved += 1;
        }
        fn down(&mut self) {
            self.0.borrow_mut().downs += 1;
        }
    }

    struct Bench {
        net: FakeNet,
        path: PathBuf,
        s: Session<FakeNet>,
    }

    fn at(mono: u64) -> Now {
        Now {
            mono,
            unix: 1_797_990_000 + mono as i64,
        }
    }

    fn bench(name: &str, store: Option<Store>) -> Bench {
        let path =
            std::env::temp_dir().join(format!("zyper-session-{}-{name}.json", std::process::id()));
        Store::forget(&path).unwrap();
        if let Some(s) = store {
            s.save(&path).unwrap();
        }
        let net = FakeNet::default();
        let s = Session::new(net.clone(), &path);
        Bench { net, path, s }
    }

    fn map(peers: &[(&str, &str, &str)]) -> String {
        let peers: Vec<_> = peers
            .iter()
            .map(|(key, name, ip)| {
                serde_json::json!({"public_key": key, "hostname": format!("{name}.nord"), "nickname": "",
                                   "os": "macos", "ip_addresses": [ip]})
            })
            .collect();
        serde_json::json!({"public_key": "me", "hostname": "x-himalayas.nord", "nickname": "pixel-2",
                           "ip_addresses": ["100.64.0.10"], "peers": peers})
        .to_string()
    }

    fn joined(name: &str) -> Bench {
        bench(
            name,
            Some(Store {
                token: "tok".into(),
                secret_key: "SECRET".into(),
                id: "ID".into(),
                map: map(&[("k1", "den-pc", "100.64.0.100")]),
                ..Default::default()
            }),
        )
    }

    fn ask_map() -> Option<Ask> {
        Some(Ask::Map {
            token: "tok".into(),
            id: "ID".into(),
        })
    }

    #[test]
    fn never_signed_in_asks_nothing_and_writes_nothing() {
        let mut b = bench("never", None);
        assert_eq!(b.s.start(at(0)), None);
        assert_eq!(b.s.tick(at(100_000)), None);
        assert_eq!(b.s.status().state, State::NeedToken);
        assert!(!b.path.exists());
        assert!(b.net.0.borrow().up.is_empty());
    }

    #[test]
    fn a_token_joins() {
        let mut b = bench("join", None);
        b.s.start(at(0));
        assert_eq!(
            b.s.command(Cmd::Token("tok".into()), at(1)),
            Some(Ask::Register {
                token: "tok".into(),
                public_key: "public-of-SECRET".into()
            })
        );
        assert_eq!(b.s.status().state, State::Joining);
        assert_eq!(
            b.s.answer(Answer::Registered(Ok("ID".into())), at(2)),
            ask_map()
        );
        assert_eq!(b.s.status().state, State::Joining);
        assert_eq!(
            b.s.answer(
                Answer::Map(Ok(map(&[("k1", "den-pc", "100.64.0.100")]))),
                at(3)
            ),
            None
        );
        let st = b.s.status();
        assert_eq!((st.state, st.why), (State::Up, Why::None));
        assert_eq!(
            (st.me.name.as_str(), st.me.addr.as_str()),
            ("pixel-2", "100.64.0.10")
        );
        assert_eq!(
            (st.devices[0].name.as_str(), st.devices[0].addr.as_str()),
            ("den-pc", "100.64.0.100")
        );
        assert_eq!(
            b.net.0.borrow().up,
            [("SECRET".to_string(), "100.64.0.10".to_string())]
        );
        assert_eq!(Store::load(&b.path).id, "ID");
    }

    #[test]
    fn a_cut_after_the_registration_goes_on_with_the_same_machine() {
        let mut b = bench("cut", None);
        b.s.start(at(0));
        b.s.command(Cmd::Token("tok".into()), at(1));
        b.s.answer(Answer::Registered(Ok("ID".into())), at(2));
        let mut again = Session::new(FakeNet::default(), &b.path);
        assert_eq!(again.start(at(0)), ask_map());
        assert_eq!(again.status().state, State::Joining);
    }

    #[test]
    fn a_refused_token_is_dropped_and_said() {
        let mut b = bench("refused", None);
        b.s.start(at(0));
        b.s.command(Cmd::Token("tok".into()), at(1));
        assert_eq!(
            b.s.answer(Answer::Registered(Err(ApiError::Token)), at(2)),
            None
        );
        assert_eq!(
            (b.s.status().state, b.s.status().why),
            (State::NeedToken, Why::Token)
        );
        assert_eq!(b.s.tick(at(100_000)), None);
        assert_eq!(Store::load(&b.path).token, "");
    }

    #[test]
    fn a_full_account_waits_for_the_player() {
        let mut b = bench("full", None);
        b.s.start(at(0));
        b.s.command(Cmd::Token("tok".into()), at(1));
        b.s.answer(Answer::Registered(Err(ApiError::Full)), at(2));
        assert_eq!(
            (b.s.status().state, b.s.status().why),
            (State::Failed, Why::Full)
        );
        assert_eq!(b.s.tick(at(100_000)), None);
        assert!(matches!(
            b.s.command(Cmd::Refresh, at(100_001)),
            Some(Ask::Register { .. })
        ));
        assert_eq!(b.s.status().state, State::Joining, "the page waits");
        b.s.answer(Answer::Registered(Err(ApiError::Full)), at(100_002));
        assert_eq!(b.s.status().state, State::Failed);
    }

    #[test]
    fn no_answer_while_joining_is_tried_again_ever_less_often() {
        let mut b = bench("offline", None);
        b.s.start(at(0));
        b.s.command(Cmd::Token("tok".into()), at(0));
        b.s.answer(Answer::Registered(Err(ApiError::Offline)), at(0));
        assert_eq!(
            (b.s.status().state, b.s.status().why),
            (State::Joining, Why::Offline)
        );
        assert_eq!(b.s.tick(at(59)), None);
        assert!(b.s.tick(at(60)).is_some());
        assert_eq!(b.s.tick(at(61)), None, "one at a time");
        b.s.answer(Answer::Registered(Err(ApiError::Offline)), at(60));
        assert_eq!(b.s.tick(at(179)), None);
        assert!(b.s.tick(at(180)).is_some());
        for _ in 0..20 {
            b.s.answer(Answer::Registered(Err(ApiError::Offline)), at(1000));
            assert!(b.s.tick(at(1000 + REFRESH_S)).is_some());
        }
    }

    #[test]
    fn a_saved_network_is_up_before_nord_answers_and_without_it() {
        let mut b = joined("saved");
        assert_eq!(b.s.start(at(0)), ask_map());
        assert_eq!(b.s.status().state, State::Up);
        b.s.answer(Answer::Map(Err(ApiError::Offline)), at(20));
        assert_eq!(
            (b.s.status().state, b.s.status().why),
            (State::Up, Why::None)
        );
        assert_eq!(b.net.0.borrow().up.len(), 1);
    }

    #[test]
    fn the_list_is_asked_every_two_hours_and_at_a_new_network() {
        let mut b = joined("hours");
        b.s.start(at(0));
        let m = map(&[]);
        b.s.answer(Answer::Map(Ok(m.clone())), at(0));
        assert_eq!(b.s.tick(at(REFRESH_S - 1)), None);
        assert_eq!(b.s.tick(at(REFRESH_S)), ask_map());
        b.s.answer(Answer::Map(Ok(m)), at(REFRESH_S));
        assert_eq!(b.s.command(Cmd::Network, at(REFRESH_S + 5)), ask_map());
        assert_eq!(b.net.0.borrow().moved, 1);
        assert_eq!(b.net.0.borrow().up.len(), 1, "the tunnel stays");
    }

    #[test]
    fn a_page_opened_twice_asks_once() {
        let mut b = joined("twice");
        b.s.start(at(0));
        b.s.answer(Answer::Map(Ok(map(&[]))), at(1));
        assert_eq!(b.s.command(Cmd::Refresh, at(20)), None);
        assert_eq!(b.s.command(Cmd::Refresh, at(31)), ask_map());
    }

    #[test]
    fn an_ended_token_keeps_the_known_devices_and_asks_no_more() {
        let mut b = joined("ended");
        b.s.start(at(0));
        assert_eq!(b.s.answer(Answer::Map(Err(ApiError::Token)), at(1)), None);
        let st = b.s.status();
        assert_eq!(
            (st.state, st.why, st.devices.len()),
            (State::KnownOnly, Why::Token, 1)
        );
        assert_eq!(b.net.0.borrow().downs, 0);
        assert_eq!(b.s.tick(at(100_000)), None);
        assert_eq!(b.s.command(Cmd::Refresh, at(100_001)), None);
        assert_eq!(b.s.command(Cmd::Network, at(100_002)), None);
        let mut again = Session::new(FakeNet::default(), &b.path);
        assert_eq!(again.start(at(0)), None);
        assert_eq!(again.status().state, State::KnownOnly);
    }

    #[test]
    fn a_new_token_is_answered_each_time() {
        let mut b = joined("again");
        b.s.start(at(0));
        b.s.answer(Answer::Map(Err(ApiError::Token)), at(1));
        for _ in 0..2 {
            assert_eq!(b.s.status().state, State::KnownOnly);
            b.s.command(Cmd::Token("tok".into()), at(2));
            assert_eq!(b.s.status().state, State::Joining, "the page waits");
            b.s.answer(Answer::Map(Err(ApiError::Token)), at(3));
        }
        b.s.command(Cmd::Token("tok".into()), at(4));
        b.s.answer(Answer::Map(Err(ApiError::Offline)), at(5));
        assert_eq!(
            (b.s.status().state, b.s.status().why),
            (State::Joining, Why::Offline)
        );
        assert_eq!(b.net.0.borrow().downs, 0, "its devices stay connected");
    }

    #[test]
    fn a_new_token_goes_on_with_the_same_machine() {
        let mut b = joined("renew");
        b.s.start(at(0));
        b.s.answer(Answer::Map(Err(ApiError::Token)), at(1));
        assert_eq!(
            b.s.command(Cmd::Token("new".into()), at(2)),
            Some(Ask::Map {
                token: "new".into(),
                id: "ID".into()
            })
        );
        b.s.answer(Answer::Map(Ok(map(&[]))), at(3));
        assert_eq!(b.s.status().state, State::Up);
        assert_eq!(Store::load(&b.path).token, "new");
    }

    #[test]
    fn a_token_of_another_account_joins_that_one() {
        let mut b = joined("other");
        b.s.start(at(0));
        b.s.answer(Answer::Map(Err(ApiError::Token)), at(1));
        b.s.command(Cmd::Token("new".into()), at(2));
        assert_eq!(
            b.s.answer(Answer::Map(Err(ApiError::Gone)), at(3)),
            Some(Ask::Register {
                token: "new".into(),
                public_key: "public-of-SECRET".into()
            })
        );
        assert_eq!(b.s.status().state, State::Joining);
        assert!(b.s.status().devices.is_empty());
    }

    #[test]
    fn removed_in_nords_app_is_signed_out_here() {
        let mut b = joined("removed");
        b.s.start(at(0));
        assert_eq!(b.s.answer(Answer::Map(Err(ApiError::Gone)), at(1)), None);
        let st = b.s.status();
        assert_eq!(
            (st.state, st.why, st.devices.len()),
            (State::NeedToken, Why::Removed, 0)
        );
        assert_eq!(b.net.0.borrow().downs, 1);
        assert!(!b.path.exists());
    }

    #[test]
    fn no_tunnel_is_said_and_tried_again_by_the_player() {
        let mut b = joined("tunnel");
        b.net.0.borrow_mut().broken = true;
        b.s.start(at(0));
        assert_eq!(
            (b.s.status().state, b.s.status().why),
            (State::Failed, Why::Tunnel)
        );
        b.s.answer(Answer::Map(Ok(map(&[]))), at(1));
        assert_eq!(
            (b.s.status().state, b.s.status().why),
            (State::Failed, Why::Tunnel)
        );
        b.net.0.borrow_mut().broken = false;
        b.s.command(Cmd::Refresh, at(40));
        b.s.answer(Answer::Map(Ok(map(&[]))), at(41));
        assert_eq!(b.s.status().state, State::Up);
    }

    #[test]
    fn a_list_that_is_no_list_keeps_the_old_one() {
        let mut b = joined("nolist");
        b.s.start(at(0));
        b.s.answer(Answer::Map(Ok("<html>".into())), at(1));
        assert_eq!(
            (b.s.status().state, b.s.status().devices.len()),
            (State::Up, 1)
        );
        assert!(Store::load(&b.path).map.contains("den-pc"));
    }

    #[test]
    fn sign_out_tells_nord_and_leaves_nothing() {
        let mut b = joined("out");
        b.s.start(at(0));
        b.s.answer(Answer::Map(Ok(map(&[]))), at(1));
        assert_eq!(
            b.s.command(Cmd::SignOut, at(2)),
            Some(Ask::Leave {
                token: "tok".into(),
                id: "ID".into()
            })
        );
        assert!(!b.path.exists());
        assert_eq!(b.net.0.borrow().downs, 1);
        assert_eq!(b.s.status().state, State::NeedToken);
        assert!(!b.s.ended());
        b.s.answer(Answer::Left, at(3));
        assert!(b.s.ended());
        assert!(!b.path.exists());
    }

    #[test]
    fn sign_out_while_joining_takes_the_new_machine_off_too() {
        let mut b = bench("outjoin", None);
        b.s.start(at(0));
        b.s.command(Cmd::Token("tok".into()), at(1));
        assert_eq!(b.s.command(Cmd::SignOut, at(2)), None);
        assert!(!b.s.ended());
        assert_eq!(
            b.s.answer(Answer::Registered(Ok("ID".into())), at(3)),
            Some(Ask::Leave {
                token: "tok".into(),
                id: "ID".into()
            })
        );
        b.s.answer(Answer::Left, at(4));
        assert!(b.s.ended());
        assert!(!b.path.exists());
    }

    #[test]
    fn sign_out_waits_for_its_own_answer() {
        let mut b = joined("outmap");
        b.s.start(at(0));
        assert!(matches!(
            b.s.command(Cmd::SignOut, at(1)),
            Some(Ask::Leave { .. })
        ));
        assert_eq!(b.s.answer(Answer::Map(Ok(map(&[]))), at(2)), None);
        assert!(!b.s.ended(), "that was the list, asked before");
        assert!(!b.path.exists());
        b.s.answer(Answer::Left, at(3));
        assert!(b.s.ended());
    }

    #[test]
    fn a_token_of_another_account_joins_with_no_tunnel_too() {
        let mut b = joined("othertunnel");
        b.net.0.borrow_mut().broken = true;
        b.s.start(at(0));
        b.s.answer(Answer::Map(Err(ApiError::Token)), at(1));
        b.s.command(Cmd::Token("new".into()), at(2));
        assert!(matches!(
            b.s.answer(Answer::Map(Err(ApiError::Gone)), at(3)),
            Some(Ask::Register { .. })
        ));
    }

    #[test]
    fn sign_out_with_no_token_ends_at_once() {
        let mut b = joined("outended");
        b.s.start(at(0));
        b.s.answer(Answer::Map(Err(ApiError::Token)), at(1));
        assert_eq!(b.s.command(Cmd::SignOut, at(2)), None);
        assert!(b.s.ended());
        assert!(!b.path.exists());
    }

    #[test]
    fn last_seen_is_when_it_was_last_connected() {
        let mut b = joined("seen");
        b.s.start(at(0));
        assert_eq!(
            (b.s.status().devices[0].online, b.s.status().devices[0].seen),
            (false, 0)
        );
        b.net.0.borrow_mut().connected = vec!["k1".into()];
        b.s.tick(at(10));
        assert_eq!(
            (b.s.status().devices[0].online, b.s.status().devices[0].seen),
            (true, at(10).unix)
        );
        b.s.tick(at(50));
        b.net.0.borrow_mut().connected.clear();
        b.s.tick(at(60));
        assert_eq!(
            (b.s.status().devices[0].online, b.s.status().devices[0].seen),
            (false, at(50).unix)
        );
        b.s.command(Cmd::Quit, at(61));
        assert!(b.s.ended());
        assert_eq!(b.net.0.borrow().downs, 1);
        assert_eq!(Store::load(&b.path).seen["k1"], at(50).unix);
    }

    #[test]
    fn a_name_nord_takes() {
        assert_eq!(nickname("Pixel 2"), "pixel-2");
        assert_eq!(nickname("  RG35XX  SP! "), "rg35xx-sp");
        assert_eq!(nickname("Tarik's -- Brick_"), "tarik-s-brick");
        assert_eq!(nickname("ação"), "a-o");
        assert_eq!(nickname("ゲーム"), "");
        assert_eq!(nickname(&"abcde ".repeat(9)), "abcde-abcde-abcde-abcde-a");
    }
}
