/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * KeyProbe: the J2ME game mk/freej2me-repeat-check.sh runs in FreeJ2ME-Plus.
 *
 * A full-screen Canvas that counts the key events the game gets, as a game
 * does, and paints the counts as colors in five 8x8 squares along the top
 * left, which tools/freej2me-repeat-check.c reads from the frame the core
 * hands its frontend (24-bit color, so each value is exact):
 *
 *   x 0   0x12AB34, a marker: the canvas is up and painted
 *   x 8   keyPressed count << 16 | keyReleased count << 8 | keyRepeated count, all keys, 8 bits each
 *   x 16  keyRepeated count since the last keyPressed
 *   x 24  ms from the last keyPressed to its first keyRepeated (0xFFFFFF: none yet)
 *   x 32  ms from the last keyPressed to its last keyRepeated (0xFFFFFF: none yet)
 */
import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;
import javax.microedition.midlet.MIDlet;

public class KeyProbe extends MIDlet {
	protected void startApp() {
		final Probe probe = new Probe();

		Display.getDisplay(this).setCurrent(probe);
		/* As a game's loop does: paint, and paint again, so the counts are
		 * on screen whatever setCurrent does by itself */
		Thread loop = new Thread() {
			public void run() {
				for (;;) {
					probe.repaint();
					probe.serviceRepaints();
					try {
						Thread.sleep(20);
					} catch (InterruptedException e) {
						return;
					}
				}
			}
		};
		loop.setDaemon(true);
		loop.start();
	}

	protected void pauseApp() {
	}

	protected void destroyApp(boolean unconditional) {
	}

	static final class Probe extends Canvas {
		private int pressed, released, repeated, since;
		private long pressedAt;
		private int first = 0xFFFFFF, last = 0xFFFFFF;

		Probe() {
			setFullScreenMode(true);
		}

		public synchronized void keyPressed(int key) {
			pressed++;
			since = 0;
			pressedAt = System.currentTimeMillis();
			first = last = 0xFFFFFF;
			repaint();
		}

		public synchronized void keyRepeated(int key) {
			int ms = (int) Math.min(0xFFFFFE, System.currentTimeMillis() - pressedAt);
			repeated++;
			since++;
			if (first == 0xFFFFFF) first = ms;
			last = ms;
			repaint();
		}

		public synchronized void keyReleased(int key) {
			released++;
			repaint();
		}

		public synchronized void paint(Graphics g) {
			g.setColor(0x000000);
			g.fillRect(0, 0, getWidth(), getHeight());
			square(g, 0, 0x12AB34);
			square(g, 8, (pressed & 0xFF) << 16 | (released & 0xFF) << 8 | (repeated & 0xFF));
			square(g, 16, Math.min(since, 0xFFFFFF));
			square(g, 24, first);
			square(g, 32, last);
		}

		private static void square(Graphics g, int x, int rgb) {
			g.setColor(rgb);
			g.fillRect(x, 0, 8, 8);
		}
	}
}
