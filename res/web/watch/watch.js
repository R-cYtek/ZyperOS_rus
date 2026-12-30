/* SPDX-License-Identifier: GPL-3.0-only */
/* Share Screen in a browser (index.html): the handheld's picture and sound by
 * WebRTC from zystream, which is all of the other end (src/zystream/).
 *
 * The door: the address a QR code gave has a key after its #, and this page
 * sends it; an address typed by hand has none, and the gate asks for the PIN
 * on the handheld's screen. With either, the page sends what its browser
 * offers and is answered with where and how to listen. Nothing else is said
 * over HTTP: the pictures and the sound come by UDP, each as a stream of its
 * own, so the browser shows a picture the moment it has it and does not hold
 * it back for the sound (zystream's sdp.h says why).
 *
 * The frame's own (res/web/play/frame.js, window.FRAME): the words, the gate
 * with its boxes, and the states that take the page. Their names are in the
 * block below and nowhere else in this file. */
'use strict';

/* ---- the frame (res/web/play/frame.js) ----------------------------------- */
const FR = FRAME;
const F = {
	t: FR.t,
	tn: FR.tn,
	/* Under the bar, which goes on saying whose screen it was */
	fullPage: (title, line) => FR.fullPage(title, line, { under: true }),
	clearPage: () => FR.clearPage(),
	gate: FR.gate,
	/* The status dot: on, wait (dim and breathing), warn or off */
	dot: (page, how) => { page.dataset.dot = how; },
};

const $ = (id) => document.getElementById(id);
const page = $('watch'), video = $('screen');
const RETRY_MS = 2000;          /* how often a page that lost the handheld asks again */
const STALL_MS = 5000;          /* nothing received for this long: the share is gone */

let pc = null, sound = null, door = '', name = '', retry = 0, checking = false;

document.title = F.t('watch.name');

let state = '', gateShown = false;   /* connecting, live, full, ended, unsupported, or gate (the PIN's boxes are up) */

function show(s) {
	state = s;
	F.dot(page, s === 'live' ? 'on' : s === 'connecting' ? 'wait' : s === 'full' ? 'warn' : 'off');
	page.dataset.state = s;
	/* The exit button goes away with the picture. Leave either kind of full screen with it. */
	if (s !== 'live') fullLeave();
	$('state').textContent = s === 'live' ? (name || F.t('watch.name')) : s === 'gate' || s === 'unsupported' ? F.t('watch.name')
		: s === 'full' ? F.t('watch.state.full') : s === 'ended' ? F.t('watch.state.ended') : F.t('watch.state.connecting');
	if (s === 'ended') F.fullPage(F.t('watch.state.ended'), F.t('watch.ended_line'));
	else if (s === 'unsupported') F.fullPage(F.t('watch.name'), F.t('watch.old_browser'));
	else F.clearPage();
}

/* ---- the sound's switch --------------------------------------------------
 * A browser plays nothing before a tap. The switch is the tap; the frame
 * remembers the choice for the next visit, and a remembered "on" starts with
 * the first touch or key on the page, since it still needs one. */
let wantSound = FR.sound.on();
function soundApply() {
	if (!sound) return;
	sound.muted = !wantSound;
	if (wantSound) sound.play().catch(() => { /* no touch yet: the first one tries again */ });
}
FR.sound.bind($('sound'), { on: F.t('watch.sound_on'), off: F.t('watch.sound_off') }, (on) => { wantSound = on; soundApply(); });
function firstTouch() { if (wantSound && sound && sound.paused) soundApply(); }
document.addEventListener('pointerdown', firstTouch);
/* A TV's remote has no pointer: Enter is the tap, and turns the switch */
document.addEventListener('keydown', (e) => {
	lightUp();
	if (e.key === 'Enter' && !gateShown && e.target === document.body) $('sound').click();
	else firstTouch();
});

/* ---- full screen ------------------------------------------------------------
 * For a finger or a mouse, never for a TV's remote, whose browser has nothing
 * around the page. The page takes the screen, and turns to the picture's side
 * where a phone's browser lets a page ask that. An iPhone's has no full screen
 * for a page, only for a video, in its own player with its own way out. It
 * can stop the picture on return, so resume a live share. A browser with
 * neither gets no button. */
const fullButton = $('full'), view = document.querySelector('.watch .view');
const FULL_LIT_MS = 3000;       /* the bar and the way out, after a tap (--t-hold-controls) */
const TWICE_MS = 350;           /* two taps are a double tap (frame.js's DOUBLE_TAP_MS) */
const finger = navigator.maxTouchPoints > 0 && matchMedia('(any-pointer: coarse)').matches;
const fullWay = !(finger || matchMedia('(hover: hover)').matches) ? null
	: page.requestFullscreen && document.fullscreenEnabled ? 'page'
	: video.webkitEnterFullscreen && video.webkitExitFullscreen ? 'video' : null;
let unlit = 0, tapped = -TWICE_MS;

function fullOn() { return document.fullscreenElement === page || video.webkitDisplayingFullscreen === true; }
function lightUp() {
	if (document.fullscreenElement !== page) return;
	clearTimeout(unlit);
	page.classList.add('lit');
	unlit = setTimeout(() => page.classList.remove('lit'), FULL_LIT_MS);
}
function fullLeave() {
	if (document.fullscreenElement === page) document.exitFullscreen().catch((e) => console.warn('exitFullscreen', e));
	else if (video.webkitDisplayingFullscreen) video.webkitExitFullscreen();
}
async function fullEnter() {
	if (state !== 'live' || fullButton.hidden) return;
	try {
		if (fullWay === 'video') { video.webkitEnterFullscreen(); return; }
		await page.requestFullscreen();
	} catch (e) { console.warn('Full screen', e); return; }
	/* The share may have ended while the browser handled the request. */
	if (state !== 'live') { fullLeave(); return; }
	if (finger && video.videoWidth > video.videoHeight && screen.orientation && screen.orientation.lock) {
		/* If the phone refuses the turn, keep full screen the way it is. */
		try { await screen.orientation.lock('landscape'); }
		catch (e) { console.debug('Landscape unavailable', e); }
	}
}
function fullToggle() { if (fullOn()) fullLeave(); else fullEnter(); }
/* The picture as it runs: a browser may have stopped it */
function pictureOn() {
	if (state === 'live' && video.srcObject && video.paused)
		video.play().catch((e) => console.warn('Resume video', e));
}

if (fullWay) {
	/* Keep the translated name of the toggle stable. aria-pressed gives its state. */
	fullButton.title = fullButton.getAttribute('aria-label');
	/* The native player's answer depends on the stream, after metadata. */
	function offerFull(available) {
		fullButton.hidden = !available;
		page.classList.toggle('has-full', available);
	}
	if (fullWay === 'page') offerFull(true);
	else video.addEventListener('loadedmetadata', () => offerFull(video.webkitSupportsFullscreen));
	fullButton.addEventListener('click', fullToggle);
	document.addEventListener('fullscreenchange', () => {
		tapped = -TWICE_MS;
		fullButton.setAttribute('aria-pressed', String(fullOn()));
		lightUp();
	});
	video.addEventListener('webkitbeginfullscreen', () => {
		if (state !== 'live') fullLeave();
		else fullButton.setAttribute('aria-pressed', 'true');
	});
	video.addEventListener('webkitendfullscreen', () => {
		fullButton.setAttribute('aria-pressed', 'false');
		if (state === 'live') { pictureOn(); soundApply(); }
	});
	document.addEventListener('pointerdown', pictureOn);
	/* One tap on the picture shows the bar and the way out for a moment, two
	 * are the button; a mouse shows them as it moves */
	view.addEventListener('pointerup', (e) => {
		if (state !== 'live' || fullButton.hidden || !e.isPrimary || e.button) return;
		if (e.timeStamp - tapped < TWICE_MS) { tapped = -TWICE_MS; fullToggle(); return; }
		tapped = e.timeStamp;
		lightUp();
	});
	page.addEventListener('pointermove', (e) => { if (e.pointerType === 'mouse') lightUp(); });
}

/* ---- the gate: the frame's, with this page's way through it --------------- */
F.gate({
	onPin(digits) {
		checking = true;
		door = 'pin=' + digits;
		connect();
	},
});
function gateUp(msg) { gateShown = true; show('gate'); F.gate.up(msg || ''); }
function gateDown() { if (gateShown) F.gate.down(); gateShown = false; }

/* ---- the link -------------------------------------------------------------- */
function hangUp() {
	received = -1;
	receivedAt = performance.now();
	if (pc) { pc.ontrack = pc.onconnectionstatechange = null; pc.close(); }
	pc = null;
}

/* The lines of the browser's offer that zystream reads, and no others: its
 * server takes 4 KB for a request, and a whole offer is larger */
function needed(sdp) {
	return sdp.split(/\r?\n/).filter((l) => /^(m=|a=mid:|a=fingerprint:)/.test(l)
		|| (/^a=rtpmap:/.test(l) && /H264|opus/.test(l)) || (/^a=fmtp:/.test(l) && /profile-level-id/.test(l))).join('\r\n') + '\r\n';
}

function again() {
	clearTimeout(retry);
	retry = setTimeout(connect, RETRY_MS);
}

async function connect() {
	clearTimeout(retry);
	hangUp();
	if (!door) { gateUp(''); return; }
	let res;
	try {
		pc = new RTCPeerConnection();
		for (const kind of ['video', 'audio']) {
			const tr = pc.addTransceiver(kind, { direction: 'recvonly' });
			/* Show and play at once: a network at home loses little, and late is worse than lost here */
			try { tr.receiver.jitterBufferTarget = 0; } catch (e) { /* a browser without it */ }
		}
		pc.ontrack = (e) => {
			if (e.track.kind === 'video') { video.srcObject = new MediaStream([e.track]); return; }
			sound = sound || new Audio();
			sound.srcObject = new MediaStream([e.track]);
			soundApply();
		};
		pc.onconnectionstatechange = () => {
			if (pc && (pc.connectionState === 'failed' || pc.connectionState === 'closed')) lost();
		};
		await pc.setLocalDescription(await pc.createOffer());
		res = await fetch('offer?' + door, { method: 'POST', body: needed(pc.localDescription.sdp), cache: 'no-store' });
		if (res.status === 400 && await res.text() === 'offer') {
			checking = false;
			door = '';
			hangUp();
			gateDown();
			show('unsupported');
			return;
		}
	} catch (e) {
		/* The handheld did not answer: off, asleep, or on another network now */
		if (checking) { checking = false; F.gate.unreachable(); return; }
		lost();
		return;
	}
	const typed = checking;
	checking = false;
	if (res.status === 403) {
		const why = (await res.text()).split(' ');
		hangUp();
		if (!typed && door.startsWith('k=')) { door = ''; show('ended'); again(); return; }   /* the key is an old share's */
		door = '';
		gateShown = true;
		show('gate');
		if (!typed) F.gate.up('');
		else if (why[0] === 'closed') F.gate.closed(F.t('watch.pin_closed'));
		else if (why[0] === 'locked') F.gate.locked();
		else F.gate.wrong(why[0] === 'wrong' ? Number(why[1]) : NaN);
		return;
	}
	if (res.status === 503) { hangUp(); gateDown(); show('full'); again(); return; }
	if (!res.ok) { lost(); return; }
	name = res.headers.get('X-Zyper-Name') || '';
	gateDown();
	if (state !== 'live') show('connecting');
	try {
		await pc.setRemoteDescription({ type: 'answer', sdp: await res.text() });
	} catch (e) {
		lost();
	}
}

/* The share is gone, or not there yet: say so, and ask again by itself */
function lost() {
	hangUp();
	if (!door) return;
	show('ended');
	again();
}

video.addEventListener('playing', () => show('live'));
/* The picture's own shape, which is not every handheld's 4:3, and can change as the share goes */
function shape() { if (video.videoWidth && video.videoHeight) page.style.setProperty('--shape', String(video.videoWidth / video.videoHeight)); }
video.addEventListener('loadedmetadata', shape);
video.addEventListener('resize', shape);
/* Is the share still there? The sender gives a picture at least once a second
 * even while the handheld's screen stands still, so bytes come all the time.
 * The video's own clock runs on without pictures, and a link that broke is
 * only "disconnected" for half a minute: neither says it. What was received
 * does. */
let received = -1, receivedAt = 0;
setInterval(async () => {
	if (!pc || (state !== 'live' && state !== 'connecting')) return;
	const mine = pc;
	let bytes = 0;
	try {
		for (const s of (await mine.getStats()).values()) if (s.type === 'inbound-rtp' && s.kind === 'video') bytes = s.bytesReceived || 0;
	} catch (e) { return; }
	if (mine !== pc) return;
	const now = performance.now();
	if (bytes !== received) { received = bytes; receivedAt = now; return; }
	if (now - receivedAt > STALL_MS) lost();
}, 1000);
/* A phone that slept and woke: ask at once */
document.addEventListener('visibilitychange', () => {
	if (!document.hidden && state !== 'live' && door) connect();
});

FR.noZoom(() => false);
if (!window.RTCPeerConnection) {
	show('unsupported');
} else {
	door = location.hash.length > 1 ? 'k=' + encodeURIComponent(location.hash.slice(1)) : '';
	show('connecting');
	connect();
}
